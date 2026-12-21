/* LD_PRELOAD stand-in for Kiki's /dev/kiki-video on the host side: a fake
 * decoder that turns each packet into a frame, reorders by PTS with a small
 * delay like a real H.264 decoder, and serves ACQUIRE/RELEASE/RESET/drain. */
#define _GNU_SOURCE
#include <dlfcn.h>
#include <errno.h>
#include <fcntl.h>
#include <pthread.h>
#include <stdarg.h>
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <time.h>
#include <unistd.h>
#include "video/kiki_video_protocol.h"

#define MAX_FDS 64
#define MAX_FRAMES 256
#define REORDER 2
#define SENTINEL_BASE UINT32_C(0x10000000)

typedef struct { uint32_t token; int64_t pts; } pending_t;
typedef struct { uint32_t token; int64_t pts; uint32_t sequence; uint32_t sentinel; int delivered; int released; int used; } frame_t;

static pthread_mutex_t g_lock = PTHREAD_MUTEX_INITIALIZER;
static pthread_cond_t g_changed = PTHREAD_COND_INITIALIZER;
static unsigned g_epoch;
static int g_fds[MAX_FDS];
static uint8_t g_response[MAX_FDS][64];
static size_t g_response_len[MAX_FDS];
static size_t g_response_off[MAX_FDS];
static pending_t g_pending[MAX_FRAMES];
static int g_pending_count;
static frame_t g_frames[MAX_FRAMES];
static uint32_t g_sequence, g_next_sentinel = SENTINEL_BASE + 1;
static int g_terminal;
static uint32_t g_stream;
static int g_packets, g_acquired, g_released;
static uint32_t g_last_packet_token;
static unsigned g_acquire_calls, g_peeks;
static unsigned g_redundant_acquires;
static int g_delivered_last_frame;
static int g_block_frames;
static unsigned g_packet_exchanges;
static uint32_t g_config_hash;
static unsigned g_config_changes;

unsigned fakehost_packet_exchanges(void) { return g_packet_exchanges; }
unsigned fakehost_config_changes(void) { return g_config_changes; }

unsigned fakehost_redundant_acquire_count(void)
{
	pthread_mutex_lock(&g_lock);
	unsigned count = g_redundant_acquires;
	pthread_mutex_unlock(&g_lock);
	return count;
}

unsigned fakehost_packet_count(void)
{
	pthread_mutex_lock(&g_lock);
	unsigned packets = (unsigned)g_packets;
	pthread_mutex_unlock(&g_lock);
	return packets;
}

uint32_t fakehost_last_packet_token(void)
{
	pthread_mutex_lock(&g_lock);
	uint32_t token = g_last_packet_token;
	pthread_mutex_unlock(&g_lock);
	return token;
}

void fakehost_block_frames(int blocked)
{
	pthread_mutex_lock(&g_lock);
	g_block_frames = blocked;
	pthread_cond_broadcast(&g_changed);
	pthread_mutex_unlock(&g_lock);
}

static int (*real_open)(const char *, int, ...);
static ssize_t (*real_read)(int, void *, size_t);
static ssize_t (*real_write)(int, const void *, size_t);
static int (*real_close)(int);

static void init(void)
{
	if (!real_open) real_open = dlsym(RTLD_NEXT, "open");
	if (!real_read) real_read = dlsym(RTLD_NEXT, "read");
	if (!real_write) real_write = dlsym(RTLD_NEXT, "write");
	if (!real_close) real_close = dlsym(RTLD_NEXT, "close");
}

static int slot_of(int fd)
{
	for (int i = 0; i < MAX_FDS; i++) if (g_fds[i] == fd) return i;
	return -1;
}

static void hlog(const char *fmt, ...)
{
	char line[256];
	va_list ap; va_start(ap, fmt);
	int n = vsnprintf(line, sizeof line, fmt, ap);
	va_end(ap);
	if (n > 0) real_write(2, line, (size_t)n);
}

static void emit_oldest_pending(void)
{
	int best = -1;
	for (int i = 0; i < g_pending_count; i++)
		if (best < 0 || g_pending[i].pts < g_pending[best].pts) best = i;
	if (best < 0) return;
	for (int i = 0; i < MAX_FRAMES; i++) {
		if (g_frames[i].used) continue;
		g_frames[i].used = 1; g_frames[i].token = g_pending[best].token;
		g_frames[i].pts = g_pending[best].pts; g_frames[i].sequence = ++g_sequence;
		g_frames[i].delivered = 0; g_frames[i].released = 0; g_frames[i].sentinel = 0;
		break;
	}
	g_pending[best] = g_pending[--g_pending_count];
}

static void clear_all(const char *why)
{
	int held = 0;
	for (int i = 0; i < MAX_FRAMES; i++) {
		if (g_frames[i].used && g_frames[i].delivered && !g_frames[i].released) { held++; continue; }
		g_frames[i].used = 0;
	}
	g_pending_count = 0; g_terminal = 0;
	g_delivered_last_frame = 0;
	g_epoch++;
	pthread_cond_broadcast(&g_changed);
	hlog("[host] %s: cleared frames (%d still held by sentinels)\n", why, held);
}

int fake_open(const char *path, int flags, ...) __asm__("open");
int fake_open(const char *path, int flags, ...)
{
	init();
	mode_t mode = 0;
	if (flags & O_CREAT) { va_list ap; va_start(ap, flags); mode = va_arg(ap, int); va_end(ap); }
	if (strcmp(path, "/dev/kiki-video") != 0)
		return real_open(path, flags, mode);
	int fd = real_open("/dev/null", O_RDWR);
	pthread_mutex_lock(&g_lock);
	for (int i = 0; i < MAX_FDS; i++) if (!g_fds[i]) { g_fds[i] = fd; g_response_len[i] = g_response_off[i] = 0; break; }
	pthread_mutex_unlock(&g_lock);
	return fd;
}

int fake_open64(const char *path, int flags, ...) __asm__("open64");
int fake_open64(const char *path, int flags, ...)
{
	mode_t mode = 0;
	if (flags & O_CREAT) { va_list ap; va_start(ap, flags); mode = va_arg(ap, int); va_end(ap); }
	return fake_open(path, flags, mode);
}

int close(int fd)
{
	init();
	pthread_mutex_lock(&g_lock);
	int s = slot_of(fd);
	if (s >= 0) g_fds[s] = 0;
	pthread_mutex_unlock(&g_lock);
	return real_close(fd);
}

ssize_t read(int fd, void *buf, size_t n)
{
	init();
	pthread_mutex_lock(&g_lock);
	int s = slot_of(fd);
	if (s < 0) { pthread_mutex_unlock(&g_lock); return real_read(fd, buf, n); }
	size_t left = g_response_len[s] - g_response_off[s];
	if (left > n) left = n;
	memcpy(buf, g_response[s] + g_response_off[s], left);
	g_response_off[s] += left;
	pthread_mutex_unlock(&g_lock);
	return (ssize_t)left;
}

ssize_t write(int fd, const void *buf, size_t n)
{
	init();
	pthread_mutex_lock(&g_lock);
	int s = slot_of(fd);
	if (s < 0) { pthread_mutex_unlock(&g_lock); return real_write(fd, buf, n); }
	kiki_video_message_header_t h;
	if (n < sizeof h) { pthread_mutex_unlock(&g_lock); errno = EINVAL; return -1; }
	memcpy(&h, buf, sizeof h);
	const uint8_t *p = (const uint8_t *)buf + sizeof h;
	g_response_len[s] = g_response_off[s] = 0;
	switch (h.op) {
	case KIKI_VIDEO_OP_CONFIG: {
		kiki_video_config_payload_t c; memcpy(&c, p, sizeof c);
		if (getenv("FAKEHOST_REJECT_CONFIG")) {
			hlog("[host] CONFIG rejected for admission-failure test\n");
			pthread_mutex_unlock(&g_lock);
			errno = EAGAIN;
			return -1;
		}
		uint32_t hash = 2166136261u;
		for (uint32_t i = 0; i < c.extradata_bytes; ++i)
			hash = (hash ^ p[sizeof(c) + i]) * 16777619u;
		if (g_config_hash && g_config_hash != hash)
			++g_config_changes;
		g_config_hash = hash;
		g_stream = c.stream_cookie;
		hlog("[host] CONFIG stream=%u extradata=%u\n", c.stream_cookie, c.extradata_bytes);
		break;
	}
	case KIKI_VIDEO_OP_PACKET:
	case KIKI_VIDEO_OP_PACKET_ACQUIRE: {
		g_delivered_last_frame = 0;
		kiki_video_packet_payload_t k; memcpy(&k, p, sizeof k);
		if (k.flags & KIKI_VIDEO_PACKET_FLAG_NULL) {
			while (g_pending_count) emit_oldest_pending();
			g_terminal = 1;
			hlog("[host] DRAIN stream=%u -> terminal (sequence %u)\n", k.stream_cookie, g_sequence);
			if (h.op == KIKI_VIDEO_OP_PACKET_ACQUIRE)
				goto packet_response;
			break;
		}
		if (k.flags & KIKI_VIDEO_PACKET_FLAG_DISCONTINUITY) clear_all("DISCONT packet");
		g_packets++;
		g_last_packet_token = k.token;
		if (g_pending_count < MAX_FRAMES) g_pending[g_pending_count++] = (pending_t){ k.token, (int64_t)k.timestamp_ns };
		if (g_pending_count > REORDER) emit_oldest_pending();
		if (h.op == KIKI_VIDEO_OP_PACKET_ACQUIRE) {
			g_packet_exchanges++;
			goto packet_response;
		}
		break;
	}
	case KIKI_VIDEO_OP_RESET: clear_all("RESET"); break;
	case KIKI_VIDEO_OP_CLOSE_STREAM: clear_all("CLOSE"); break;
	case KIKI_VIDEO_OP_ACQUIRE_FRAME: {
	packet_response:
		g_acquire_calls++;
		kiki_video_acquire_payload_t a;
		if (h.op == KIKI_VIDEO_OP_PACKET_ACQUIRE) {
			memcpy(&a.stream_cookie, p, sizeof(a.stream_cookie));
			a.token = KIKI_VIDEO_ACQUIRE_TOKEN_SYNC;
		} else {
			memcpy(&a, p, sizeof a);
		}
		unsigned epoch = g_epoch;
		while (a.token == KIKI_VIDEO_ACQUIRE_TOKEN_SYNC &&
		       g_block_frames && epoch == g_epoch)
			pthread_cond_wait(&g_changed, &g_lock);
		kiki_video_acquire_response_t r; memset(&r, 0, sizeof r);
		int best = -1;
		for (int i = 0; i < MAX_FRAMES; i++)
			if (g_frames[i].used && !g_frames[i].delivered) { r.pending_frames++; if (best < 0 || g_frames[i].sequence < g_frames[best].sequence) best = i; }
		/* Writes process packets synchronously here. g_pending holds codec
		 * reordering delay, not work still queued for the host worker. */
		r.queued_packets = 0;
		if (a.token == KIKI_VIDEO_ACQUIRE_TOKEN_SYNC) {
			if (g_delivered_last_frame && best < 0)
				g_redundant_acquires++;
			g_delivered_last_frame = r.pending_frames == 1u;
		}
		if (a.token == KIKI_VIDEO_ACQUIRE_TOKEN_PEEK) {
			g_peeks++;
			r.status = KIKI_VIDEO_FRAME_RESPONSE_EAGAIN;
		} else if (g_block_frames) {
			r.status = KIKI_VIDEO_FRAME_RESPONSE_EAGAIN;
		} else if (best >= 0) {
			g_frames[best].delivered = 1; g_frames[best].sentinel = g_next_sentinel++;
			r.status = KIKI_VIDEO_FRAME_RESPONSE_READY; r.sentinel = g_frames[best].sentinel;
			r.width = 1360; r.height = 768; r.stride_bytes = 1360 * 4; r.format = 26; r.pts = g_frames[best].pts;
			g_acquired++;
		} else {
			r.status = g_terminal ? KIKI_VIDEO_FRAME_RESPONSE_EOF : KIKI_VIDEO_FRAME_RESPONSE_EAGAIN;
		}
		memcpy(g_response[s], &r, sizeof r); g_response_len[s] = sizeof r;
		break;
	}
	case KIKI_VIDEO_OP_RELEASE_FRAME: {
		kiki_video_release_payload_t rl; memcpy(&rl, p, sizeof rl);
		for (int i = 0; i < MAX_FRAMES; i++)
			if (g_frames[i].used && g_frames[i].sentinel == rl.sentinel) { g_frames[i].released = 1; g_frames[i].used = 0; g_released++; }
		break;
	}
	default: hlog("[host] unknown op %u\n", h.op); break;
	}
	pthread_mutex_unlock(&g_lock);
	return (ssize_t)n;
}

__attribute__((destructor)) static void report(void)
{
	struct timespec cpu;
	clock_gettime(CLOCK_PROCESS_CPUTIME_ID, &cpu);
	hlog("[host] summary: packets=%d acquired=%d released=%d\n", g_packets, g_acquired, g_released);
	hlog("[host] bridge-work: acquire_calls=%u peeks=%u cpu_ms=%llu\n",
		g_acquire_calls, g_peeks,
		(unsigned long long)cpu.tv_sec * 1000 + cpu.tv_nsec / 1000000);
}
