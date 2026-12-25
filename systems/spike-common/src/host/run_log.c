#include "host/run_log.h"

#include "host/utf8_path.h"

#include <stdarg.h>
#include <stdatomic.h>
#include "host/host_spin.h"
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <time.h>
#ifndef _MSC_VER
#include <sys/time.h>
#endif

#define KIKI_RUN_LOG_PATH_CAPACITY 4096u
#define KIKI_RUN_LOG_STACK_CAPACITY 4096u
#define KIKI_RUN_LOG_FILE_CAPACITY 16u

static atomic_flag run_log_lock = ATOMIC_FLAG_INIT;
typedef struct {
	char path[KIKI_RUN_LOG_PATH_CAPACITY];
	FILE *file;
	uint64_t flushed_ms;
} run_log_file_t;
static run_log_file_t run_log_files[KIKI_RUN_LOG_FILE_CAPACITY];
/* One producer batch and one in flight. Records contain a payload length,
 * a NUL-terminated filename and the exact bytes to append. */
typedef struct {
	size_t used;
	uint64_t dropped;
	unsigned char data[1024u * 1024u];
} log_batch_t;
static log_batch_t batches[2];
static unsigned active_batch;
static const void *run_log_owner;
static char run_log_directory[KIKI_RUN_LOG_PATH_CAPACITY];
static atomic_int run_log_console = 1;
static atomic_uint_fast64_t fallback_epoch;

/* The runtime owns the portable-runtime log portion of the run-artifact
 * contract. Hosts add their own reports, adapter logs, and metadata files.
 * Create every runtime log eagerly so a quiet or early-failing subsystem is
 * represented by an empty file instead of disappearing from the run. */
static const char *const standard_run_logs[] = {
	"led_decode.log",
	"decode_daemon.log",
	"fd_evidence.log",
	"game.log",
	"gl_daemon.log",
	"graphics_stats.log",
	"ic_server.log",
	"nodebus_bridge.log",
	"nodebus_summary.log",
	"open_failures.log",
	"runtime.log",
	"shim_game.log",
	"spi.log",
	"switch_input.log",
	"uart.log",
};

static void lock_run_log(void)
{
	host_spin_lock(&run_log_lock);
}

static void unlock_run_log(void)
{
	atomic_flag_clear_explicit(&run_log_lock, memory_order_release);
}

static int valid_log_name(const char *name)
{
	if (!name || !name[0] || strstr(name, ".."))
		return 0;
	for (const unsigned char *cursor = (const unsigned char *)name;
	     *cursor; cursor++) {
		if ((*cursor >= 'a' && *cursor <= 'z') ||
		    (*cursor >= 'A' && *cursor <= 'Z') ||
		    (*cursor >= '0' && *cursor <= '9') ||
		    *cursor == '_' || *cursor == '-' || *cursor == '.')
			continue;
		return 0;
	}
	return 1;
}

static int make_log_path(
	const char *name, char path[KIKI_RUN_LOG_PATH_CAPACITY])
{
	const char *directory = run_log_directory[0]
		? run_log_directory : getenv("KIKI_RUN_DIR");
	if (!directory || !directory[0] || !valid_log_name(name))
		return -1;
	size_t length = strlen(directory);
	const char *separator =
		length && (directory[length - 1u] == '/' ||
		           directory[length - 1u] == '\\')
			? "" : "/";
	int written = snprintf(
		path, KIKI_RUN_LOG_PATH_CAPACITY, "%s%s%s",
		directory, separator, name);
	return written > 0 &&
	       (size_t)written < KIKI_RUN_LOG_PATH_CAPACITY ? 0 : -1;
}

static void close_files_unlocked(void)
{
	for (size_t index = 0; index < KIKI_RUN_LOG_FILE_CAPACITY; index++) {
		if (run_log_files[index].file)
			(void)fclose(run_log_files[index].file);
		memset(&run_log_files[index], 0, sizeof(run_log_files[index]));
	}
}

/* Keep the streams created for the run instead of reopening each one on
 * its first write. Uncommon extra logs can still use a temporary stream. */
static FILE *open_log_unlocked(const char *path, run_log_file_t **slot)
{
	*slot = NULL;
	for (size_t i = 0; i < KIKI_RUN_LOG_FILE_CAPACITY; ++i) {
		run_log_file_t *entry = &run_log_files[i];
		if (entry->file && !strcmp(entry->path, path)) {
			*slot = entry;
			return entry->file;
		}
		if (!entry->file && !*slot) *slot = entry;
	}
	FILE *file = kiki_path_fopen(path, "ab");
	if (file && *slot) {
		memcpy((*slot)->path, path, strlen(path) + 1u);
		(void)setvbuf(file, NULL, _IOFBF, 16384u);
		(*slot)->file = file;
	}
	return file;
}

static int ensure_standard_logs_unlocked(void)
{
	for (size_t i = 0; i < sizeof(standard_run_logs) / sizeof(standard_run_logs[0]); ++i) {
		char path[KIKI_RUN_LOG_PATH_CAPACITY];
		run_log_file_t *slot;
		if (make_log_path(standard_run_logs[i], path) != 0)
			return -1;
		FILE *file = open_log_unlocked(path, &slot);
		if (!file || (!slot && fclose(file) != 0))
			return -1;
	}
	return 0;
}

int kiki_run_log_acquire_directory(const void *owner, const char *directory)
{
	if (!owner || !directory || !directory[0] ||
	    strlen(directory) >= sizeof(run_log_directory))
		return -1;
	lock_run_log();
	if (run_log_owner) {
		int same = run_log_owner == owner && !strcmp(run_log_directory, directory);
		unlock_run_log();
		return same ? 0 : -1;
	}
	close_files_unlocked();
	atomic_store_explicit(&fallback_epoch, 0, memory_order_release);
	(void)snprintf(run_log_directory, sizeof(run_log_directory), "%s", directory);
	run_log_owner = owner;
	if (ensure_standard_logs_unlocked() != 0) {
		close_files_unlocked();
		run_log_owner = NULL;
		run_log_directory[0] = '\0';
		unlock_run_log();
		return -1;
	}
	unlock_run_log();
	return 0;
}

void kiki_run_log_release_directory(const void *owner)
{
	if (!owner)
		return;
	/* The session has joined its worker and all log producers. */
	kiki_run_log_drain(owner);
	lock_run_log();
	if (run_log_owner == owner) {
		close_files_unlocked();
		run_log_owner = NULL;
		run_log_directory[0] = '\0';
	}
	unlock_run_log();
}

/* Evidence rings (see run_log.h). 2 MiB each holds a few minutes of the
 * video trace; a ring is allocated on its first append. */
#define KIKI_RUN_LOG_EVIDENCE_BYTES (2u * 1024u * 1024u)
typedef struct {
	const char *name;
	char *data;
	size_t head;   /* next write position */
	size_t fill;   /* bytes held, at most the capacity */
} evidence_ring_t;
static evidence_ring_t evidence_rings[] = {
	{ "game.log", NULL, 0, 0 },
	{ "decode_daemon.log", NULL, 0, 0 },
	{ "shim_game.log", NULL, 0, 0 },
};

static evidence_ring_t *evidence_ring_for(const char *name)
{
	if (!name)
		return NULL;
	for (size_t index = 0;
	     index < sizeof(evidence_rings) / sizeof(evidence_rings[0]); index++)
		if (!strcmp(evidence_rings[index].name, name))
			return &evidence_rings[index];
	return NULL;
}

/* Caller holds the run-log lock. */
static void evidence_append_unlocked(
	const char *name, const void *bytes, size_t length)
{
	evidence_ring_t *ring = evidence_ring_for(name);
	if (!ring || !bytes || !length)
		return;
	if (!ring->data) {
		ring->data = (char *)malloc(KIKI_RUN_LOG_EVIDENCE_BYTES);
		if (!ring->data)
			return;
	}
	const char *source = (const char *)bytes;
	if (length > KIKI_RUN_LOG_EVIDENCE_BYTES) {
		source += length - KIKI_RUN_LOG_EVIDENCE_BYTES;
		length = KIKI_RUN_LOG_EVIDENCE_BYTES;
	}
	size_t first = KIKI_RUN_LOG_EVIDENCE_BYTES - ring->head;
	if (first > length)
		first = length;
	memcpy(ring->data + ring->head, source, first);
	if (length > first)
		memcpy(ring->data, source + first, length - first);
	ring->head = (ring->head + length) % KIKI_RUN_LOG_EVIDENCE_BYTES;
	ring->fill += length;
	if (ring->fill > KIKI_RUN_LOG_EVIDENCE_BYTES)
		ring->fill = KIKI_RUN_LOG_EVIDENCE_BYTES;
}

/* Caller holds the run-log lock. Writes the ring's bytes in order. */
static int evidence_write_unlocked(const evidence_ring_t *ring, FILE *file)
{
	if (!ring->data || !ring->fill)
		return 0;
	size_t start = (ring->head + KIKI_RUN_LOG_EVIDENCE_BYTES - ring->fill) %
		KIKI_RUN_LOG_EVIDENCE_BYTES;
	size_t first = KIKI_RUN_LOG_EVIDENCE_BYTES - start;
	if (first > ring->fill)
		first = ring->fill;
	size_t written = fwrite(ring->data + start, 1, first, file);
	if (ring->fill > first)
		written += fwrite(ring->data, 1, ring->fill - first, file);
	return written == ring->fill ? 1 : 0;
}

static uint64_t run_log_now_ms(void)
{
#ifdef _MSC_VER
	struct timespec now;
	if (timespec_get(&now, TIME_UTC) != TIME_UTC)
		return 0;
	return (uint64_t)now.tv_sec * 1000ull +
	       (uint64_t)now.tv_nsec / 1000000ull;
#else
	struct timeval now;
	if (gettimeofday(&now, NULL) != 0)
		return 0;
	return (uint64_t)now.tv_sec * 1000ull +
	       (uint64_t)now.tv_usec / 1000ull;
#endif
}

static size_t write_to_file(const char *name, const char *prefix,
	size_t prefix_length, const void *bytes, size_t length, uint64_t now)
{
	char path[KIKI_RUN_LOG_PATH_CAPACITY];
	if (!bytes || (!length && !prefix_length) || make_log_path(name, path) != 0)
		return 0;
	run_log_file_t *slot;
	FILE *file = open_log_unlocked(path, &slot);
	if (!file)
		return 0;
	size_t written = prefix_length ? fwrite(prefix, 1, prefix_length, file) : 0;
	if (written == prefix_length)
		written += fwrite(bytes, 1, length, file);
	if (!slot) {
		(void)fclose(file);
	} else {
		/* Keep live logs readable without flushing every line of a burst.
		 * Closing the run drains even an otherwise quiet stream. */
		if (now >= slot->flushed_ms + 1000u) {
			(void)fflush(file);
			slot->flushed_ms = now;
		}
	}
	return written;
}

/* Called under run_log_lock. Runtime producers never wait for the disk.
 * Standalone tools without a session worker retain direct file semantics. */
static size_t append_unlocked(const char *name, const char *prefix,
	size_t prefix_length, const void *bytes, size_t length, uint64_t now)
{
	if (!run_log_owner)
		return write_to_file(name, prefix, prefix_length, bytes, length, now);
	if (!bytes || (!length && !prefix_length) || !valid_log_name(name))
		return 0;

	log_batch_t *batch = &batches[active_batch];
	size_t name_size = strlen(name) + 1;
	size_t available = sizeof(batch->data) - batch->used;
	size_t header = sizeof(uint32_t) + name_size;
	if (header > available || prefix_length > available - header ||
	    length > available - header - prefix_length) {
		batch->dropped++;
		return 0;
	}
	uint32_t size = (uint32_t)(prefix_length + length);
	unsigned char *p = batch->data + batch->used;
	memcpy(p, &size, sizeof(size));
	memcpy(p + sizeof(size), name, name_size);
	if (prefix_length) memcpy(p + header, prefix, prefix_length);
	memcpy(p + header + prefix_length, bytes, length);
	batch->used += header + size;
	return size;
}

/* Exactly one consumer per directory. Only the consumer touches FILEs while
 * the session is active. The next batch can fill while this one drains. */
void kiki_run_log_drain(const void *owner)
{
	lock_run_log();
	log_batch_t *batch = &batches[active_batch];
	if (!owner || owner != run_log_owner || (!batch->used && !batch->dropped)) {
		unlock_run_log();
		return;
	}
	active_batch ^= 1u;
	unlock_run_log();

	uint64_t now = run_log_now_ms();
	for (size_t offset = 0; offset < batch->used;) {
		uint32_t size;
		memcpy(&size, batch->data + offset, sizeof(size));
		const char *name = (const char *)batch->data + offset + sizeof(size);
		offset += sizeof(size) + strlen(name) + 1;
		if (write_to_file(name, NULL, 0, batch->data + offset, size, now) != size)
			batch->dropped++;
		offset += size;
	}
	if (batch->dropped) {
		char warning[96];
		int length = snprintf(warning, sizeof(warning),
			"[run-log] dropped %llu records\n", (unsigned long long)batch->dropped);
		if (length > 0)
			(void)write_to_file("runtime.log", NULL, 0, warning, (size_t)length, now);
	}
	batch->used = 0;
	batch->dropped = 0;
}

size_t kiki_run_log_write(
	const char *log_name, const void *bytes, size_t length)
{
	lock_run_log();
	evidence_append_unlocked(log_name, bytes, length);
	size_t written = append_unlocked(log_name, NULL, 0, bytes, length, run_log_now_ms());
	unlock_run_log();
	return written;
}

int kiki_run_log_set_directory(const char *directory_utf8)
{
	if (directory_utf8 &&
	    strlen(directory_utf8) >= KIKI_RUN_LOG_PATH_CAPACITY)
		return -1;
	lock_run_log();
	if (run_log_owner) {
		unlock_run_log();
		return -1;
	}
	close_files_unlocked();
	if (directory_utf8 && directory_utf8[0])
		memcpy(run_log_directory, directory_utf8,
			strlen(directory_utf8) + 1u);
	else
		run_log_directory[0] = '\0';
	unlock_run_log();
	return 0;
}

static const char *focused_log_for(const char *message)
{
	if (!message)
		return NULL;
	/* The reference keeps EEPROM traffic in shim_game.log and bridge frames
	 * in nodebus_bridge.log. EEPROM callers therefore select shim_game.log
	 * directly instead of relying on this subsystem-prefix mirror. */
	if (!strncmp(message, "[nodebus]", 9))
		return "nodebus_bridge.log";
	/* [devbus] lines live in shim_game.log on the reference (shim_devbus.c
	 * emits them through SHIM_LOG); no mirror here. */
	if (!strncmp(message, "[devbus]", 8))
		return NULL;
	if (!strncmp(message, "[uart]", 6) ||
	    !strncmp(message, "[a64-uart]", 10) ||
	    !strncmp(message, "[arm32-uart]", 12))
		return "uart.log";
	/* The one-shot idle-image diagnostic lives in shim_game.log on the
	 * reference (shim_ioctl.c:223); only live SPI traffic mirrors. */
	if (!strncmp(message, "[spi] channel", 13))
		return NULL;
	if (!strncmp(message, "[spi]", 5))
		return "spi.log";
	/* Only the marshal statistics mirror: the reference's graphics_stats.log
	 * carries [gl_marshal_stats]/[gl_marshal_sync_ops] exclusively, while its
	 * "[gl] …" SHIM_LOG lines stay in shim_game.log (shim_gl.c:1784). */
	if (!strncmp(message, "[gl_marshal", 11) ||
	    !strncmp(message, "[fbo]", 5) ||
	    !strncmp(message, "[present]", 9))
		return "graphics_stats.log";
	/* "[decoder_patch]" is a shim patch-status line (shim_game.log on the
	 * reference); only the decode daemon's own "[decode..." traffic mirrors. */
	if (!strncmp(message, "[decoder_patch]", 15))
		return NULL;
	/* "[video_upload]" is SHIM_LOG-only on the reference (shim_gl.c:1234,
	 * :1275) — it must not mirror into decode_daemon.log. */
	if (!strncmp(message, "[video_upload]", 14))
		return NULL;
	if (!strncmp(message, "[video", 6) ||
	    !strncmp(message, "[decode", 7))
		return "decode_daemon.log";
	if (!strncmp(message, "[switch", 7))
		return "switch_input.log";
	return NULL;
}

static int format_message(
	char stack[KIKI_RUN_LOG_STACK_CAPACITY], char **message,
	size_t *length, const char *format, va_list arguments)
{
	if (!message || !length || !format)
		return -1;
	va_list measured;
	va_copy(measured, arguments);
	int needed = vsnprintf(
		stack, KIKI_RUN_LOG_STACK_CAPACITY, format, measured);
	va_end(measured);
	if (needed < 0)
		return -1;
	*length = (size_t)needed;
	if (*length < KIKI_RUN_LOG_STACK_CAPACITY) {
		*message = stack;
		return needed;
	}
	*message = (char *)malloc(*length + 1u);
	if (!*message)
		return -1;
	va_list expanded;
	va_copy(expanded, arguments);
	int written = vsnprintf(*message, *length + 1u, format, expanded);
	va_end(expanded);
	if (written < 0) {
		free(*message);
		*message = NULL;
		return -1;
	}
	return written;
}

/* The KikiDebian reference prefixes every archived log line with the elapsed
 * run time and the wall clock:
 *     +00:00:03.541 (17:40:15 2026/07/23) - [shim] bridge RESP ...
 * Matching that format makes a Unicorn run archive diff directly against a
 * QEMU one. Only the per-run FILES carry the prefix — the stream (stderr)
 * output that CI parses is written verbatim, before this point. The run
 * epoch comes from KIKI_RUN_EPOCH_MS (set by the harness beside
 * KIKI_RUN_DIR) and falls back to first use. */
static uint64_t run_log_epoch_ms(void)
{
	const char *configured = getenv("KIKI_RUN_EPOCH_MS");
	if (configured && configured[0]) {
		char *end = NULL;
		unsigned long long parsed = strtoull(configured, &end, 10);
		if (end && !*end && parsed)
			return (uint64_t)parsed;
	}

	/* A process may reuse the loaded runtime across successive runs.
	 * KIKI_RUN_EPOCH_MS is per-run, so only cache the fallback used by hosts
	 * that do not provide that epoch. */
	uint64_t epoch = atomic_load_explicit(
		&fallback_epoch, memory_order_acquire);
	if (!epoch) {
		uint64_t now = run_log_now_ms();
		if (atomic_compare_exchange_strong_explicit(
			    &fallback_epoch, &epoch, now,
			    memory_order_release, memory_order_acquire))
			epoch = now;
	}
	return epoch;
}

static size_t run_log_prefix_tagged(char prefix[80], int shim_tag, uint64_t now_ms)
{
	uint64_t epoch = run_log_epoch_ms();
	uint64_t elapsed = now_ms > epoch ? now_ms - epoch : 0;
	time_t seconds = (time_t)(now_ms / 1000ull);
	struct tm local;
#if defined(_WIN32)
	if (localtime_s(&local, &seconds) != 0)
		memset(&local, 0, sizeof(local));
#else
	if (!localtime_r(&seconds, &local))
		memset(&local, 0, sizeof(local));
#endif
	int written = snprintf(
		prefix, 80,
		"+%02llu:%02llu:%02llu.%03llu (%02d:%02d:%02d %04d/%02d/%02d) - %s",
		(unsigned long long)(elapsed / 3600000ull),
		(unsigned long long)(elapsed / 60000ull % 60ull),
		(unsigned long long)(elapsed / 1000ull % 60ull),
		(unsigned long long)(elapsed % 1000ull),
		local.tm_hour, local.tm_min, local.tm_sec,
		local.tm_year + 1900, local.tm_mon + 1, local.tm_mday,
		shim_tag ? "[shim] " : "");
	return written > 0 && written < 80 ? (size_t)written : 0;
}

static int write_formatted(FILE *stream, const char *log_name,
	int shim_tag, const char *format, va_list arguments)
{
	char stack[KIKI_RUN_LOG_STACK_CAPACITY];
	char *message = NULL;
	size_t length = 0;
	int result = format_message(stack, &message, &length, format, arguments);
	if (result < 0) return result;
	if (stream && length && kiki_run_log_console_enabled())
		(void)fwrite(message, 1, length, stream);
	char prefix[80];
	uint64_t now = run_log_now_ms();
	size_t n = run_log_prefix_tagged(prefix, shim_tag, now);
	const char *focused = focused_log_for(message);
	lock_run_log();
	evidence_append_unlocked(log_name, prefix, n);
	evidence_append_unlocked(log_name, message, length);
	(void)append_unlocked(log_name, prefix, n, message, length, now);
	if (focused && strcmp(focused, log_name))
		(void)append_unlocked(focused, prefix, n, message, length, now);
	unlock_run_log();
	if (message != stack) free(message);
	return result;
}

/* Timestamped line WITHOUT the "[shim] " token — the reference's
 * shim_log_write_timestamped_to_file shape (spi_shim.c:385-401), used by the
 * gl_marshal statistics that populate graphics_stats.log. */
int kiki_run_log_stats_printf(const char *log_name, const char *format, ...)
{
	va_list arguments;
	va_start(arguments, format);
	int result = write_formatted(NULL, log_name, 0, format, arguments);
	va_end(arguments);
	return result;
}

static int run_log_has_directory(void)
{
	if (run_log_directory[0])
		return 1;
	const char *configured = getenv("KIKI_RUN_DIR");
	return configured && configured[0];
}

int kiki_run_log_fprintf(
	FILE *stream, const char *log_name, const char *format, ...)
{
	if (!kiki_run_log_console_enabled() && !run_log_has_directory() &&
	    !evidence_ring_for(log_name))
		return 0;
	va_list arguments;
	va_start(arguments, format);
	int result = write_formatted(stream, log_name, 1, format, arguments);
	va_end(arguments);
	return result;
}

int kiki_run_log_evidence_printf(const char *log_name, const char *format, ...)
{
	if (!evidence_ring_for(log_name))
		return 0;
	char stack[KIKI_RUN_LOG_STACK_CAPACITY];
	char *message = NULL;
	size_t length = 0;
	va_list arguments;
	va_start(arguments, format);
	int result = format_message(
		stack, &message, &length, format, arguments);
	va_end(arguments);
	if (result < 0)
		return result;
	char prefix[80];
	size_t prefix_length = run_log_prefix_tagged(prefix, 1, run_log_now_ms());
	lock_run_log();
	if (prefix_length)
		evidence_append_unlocked(log_name, prefix, prefix_length);
	evidence_append_unlocked(log_name, message, length);
	unlock_run_log();
	if (message != stack)
		free(message);
	return result;
}

void kiki_run_log_evidence_write(
	const char *log_name, const void *bytes, size_t length)
{
	if (!evidence_ring_for(log_name))
		return;
	lock_run_log();
	evidence_append_unlocked(log_name, bytes, length);
	unlock_run_log();
}

int kiki_run_log_evidence_dump(const char *directory_utf8, const char *reason)
{
	if (!directory_utf8 || !directory_utf8[0])
		return -1;
	(void)kiki_path_mkdir(directory_utf8, 0755u);
	int written = 0;
	lock_run_log();
	for (size_t index = 0;
	     index < sizeof(evidence_rings) / sizeof(evidence_rings[0]); index++) {
		const evidence_ring_t *ring = &evidence_rings[index];
		if (!ring->data || !ring->fill)
			continue;
		char path[KIKI_RUN_LOG_PATH_CAPACITY];
		int count = snprintf(path, sizeof(path), "%s/%s", directory_utf8, ring->name);
		if (count <= 0 || (size_t)count >= sizeof(path))
			continue;
		FILE *file = kiki_path_fopen(path, "wb");
		if (!file)
			continue;
		written += evidence_write_unlocked(ring, file);
		(void)fclose(file);
	}
	unlock_run_log();
	char path[KIKI_RUN_LOG_PATH_CAPACITY];
	int count = snprintf(path, sizeof(path), "%s/reason.txt", directory_utf8);
	if (count > 0 && (size_t)count < sizeof(path)) {
		FILE *file = kiki_path_fopen(path, "wb");
		if (file) {
			(void)fprintf(file, "%s\n", reason ? reason : "(no reason)");
			(void)fclose(file);
			written++;
		}
	}
	return written ? 0 : -1;
}

void kiki_run_log_set_console(int enabled)
{
	atomic_store_explicit(&run_log_console, enabled ? 1 : 0, memory_order_relaxed);
}

int kiki_run_log_console_enabled(void)
{
	return atomic_load_explicit(&run_log_console, memory_order_relaxed);
}

int kiki_run_log_printf(const char *log_name, const char *format, ...)
{
	va_list arguments;
	va_start(arguments, format);
	int result = write_formatted(NULL, log_name, 1, format, arguments);
	va_end(arguments);
	return result;
}

int kiki_run_log_host_printf(
	const char *log_name, const char *label, const char *format, ...)
{
	char stack[KIKI_RUN_LOG_STACK_CAPACITY];
	char *message = NULL;
	size_t length = 0;
	va_list arguments;
	va_start(arguments, format);
	int result = format_message(
		stack, &message, &length, format, arguments);
	va_end(arguments);
	if (result < 0)
		return result;

	uint64_t now_ms = run_log_now_ms();
	time_t seconds = (time_t)(now_ms / 1000ull);
	struct tm local;
#if defined(_WIN32)
	if (localtime_s(&local, &seconds) != 0)
		memset(&local, 0, sizeof(local));
#else
	if (!localtime_r(&seconds, &local))
		memset(&local, 0, sizeof(local));
#endif
	char prefix[80];
	int prefix_result = snprintf(
		prefix, sizeof(prefix),
		"%02d:%02d:%02d.%03llu %s ",
		local.tm_hour, local.tm_min, local.tm_sec,
		(unsigned long long)(now_ms % 1000ull),
		label && label[0] ? label : "INFO");
	if (prefix_result < 0 || (size_t)prefix_result >= sizeof(prefix)) {
		if (message != stack)
			free(message);
		return -1;
	}
	size_t prefix_length = (size_t)prefix_result;
	if (length > SIZE_MAX - prefix_length) {
		if (message != stack)
			free(message);
		return -1;
	}
	lock_run_log();
	size_t written = append_unlocked(log_name, prefix, prefix_length, message, length, now_ms);
	unlock_run_log();
	if (message != stack)
		free(message);
	return written == prefix_length + length ? result : -1;
}
