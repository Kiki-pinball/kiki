#include <stddef.h>
#include <stdarg.h>
#include <stdint.h>

#include "video/kiki_video_protocol.h"
#include <pthread.h>
#include <time.h>
#include <string.h>

/*
 * Spike 2's executable imports these Vivante fbdev helpers directly.  A
 * headless runtime still has to satisfy their ABI before the game can reach
 * hardware discovery.  The handles are deliberately opaque tagged values:
 * the game only passes them back through its EGL setup, and no host display is
 * created or accessed.
 */
#define KIKI_FBDEV_DISPLAY_TAG UINT32_C(0xfb000000)
#define KIKI_FBDEV_WINDOW_TAG UINT32_C(0x00010000)
/* The panel geometry reported to the guest. This is NOT the size the runtime
 * presents (spike2_gl_guest.c's KIKI_LCD_WIDTH/HEIGHT); it is the surface the
 * guest lays its own UI out in, which the GL bridge then stretches to the
 * presented LCD through the full-surface viewport substitution below.
 *
 * Radium picks its layout from a fixed four-entry panel table — index 0
 * 1920x1080, 1 1360x768, 2 1024x600, 3 800x480 — through a per-build selector
 * function. Every Spike 2 image checked returns the constant 1 (1360x768)
 * unconditionally: Deadpool LE 1.16.0 (selector 0x52b6a0), Godzilla LE 1.14.0
 * (0x5b7bc0), Munsters Pro 1.28.0 (0x4694b0) and King Kong LE 0.97.0
 * (0x68d840) are all `mov r0,#1; bx lr`.
 *
 * Radium builds its projection from the geometry reported here while its
 * widgets stay in that layout space, so the two have to agree: report anything
 * else and the UI is drawn at layout size inside a larger projection, i.e.
 * letterboxed into a corner. A title whose selector returns another index is
 * declared per profile (machine_primary_display_t): the runtime passes its
 * panel as KIKI_SPIKE2_PRIMARY_DISPLAY=<width>x<height> and display index 0
 * reports that instead, see kiki_spike2_primary_display below. James Bond
 * 007 60th Anniversary LE 1.11.0 is the first, with the table's 800x480
 * entry for its 7" playfield LCD. */
#define KIKI_FBDEV_PANEL_WIDTH 1360
#define KIKI_FBDEV_PANEL_HEIGHT 768
#define KIKI_EGL_DISPLAY ((void *)(uintptr_t)UINT32_C(0x65676c44))
#define KIKI_EGL_CONFIG ((void *)(uintptr_t)UINT32_C(0x65676c43))
#define KIKI_EGL_CONTEXT ((void *)(uintptr_t)UINT32_C(0x65676c58))
/* Surface handles carry the fbdev display index in their low byte so a swap
 * can tell the primary LCD window from a secondary one (see eglSwapBuffers). */
#define KIKI_EGL_SURFACE_BASE UINT32_C(0x65676c00)
#define KIKI_EGL_SUCCESS UINT32_C(0x3000)

typedef void (*kiki_proc_t)(void);
extern void *dlsym(void *handle, const char *name);
extern int open(const char *path, int flags, ...);
extern int close(int descriptor);
extern int ioctl(int descriptor, unsigned long request, ...);
extern int fsync(int descriptor);
extern long write(int descriptor, const void *buffer, unsigned long length);
extern long read(int descriptor, void *buffer, unsigned long length);
extern int unlink(const char *path);
extern void *malloc(size_t bytes);
extern void free(void *memory);
extern void *memcpy(void *destination, const void *source, size_t bytes);
extern int memcmp(const void *left, const void *right, size_t bytes);
extern void *memset(void *destination, int value, size_t bytes);
extern void kiki_gl_guest_present(void);
extern void kiki_gl_guest_present_secondary(int width, int height);
extern void kiki_gl_guest_bind_window(unsigned window);
extern char *getenv(const char *name);
static int text_equal(const char *left, const char *right)
{
	if (!left || !right)
		return 0;
	while (*left && *left == *right) {
		left++;
		right++;
	}
	return *left == *right;
}

static int unit_rate_enabled(void)
{
	return text_equal(getenv("KIKI_VIDEO_UNIT_RATE"), "1");
}

void g_printerr(const char *format, ...);
static void video_trace(const char *what, uint64_t a, uint64_t b, uint64_t c)
{
	if (!text_equal(getenv("KIKI_VIDEO_TIMING"), "1")) return;
	struct timespec now = { 0, 0 };
	(void)clock_gettime(CLOCK_MONOTONIC, &now);
	g_printerr("[video] %llu %s %llu %llu %llu\n",
		(unsigned long long)now.tv_sec * 1000u + now.tv_nsec / 1000000u, what,
		(unsigned long long)a, (unsigned long long)b, (unsigned long long)c);
}

/* Spike 2 checks the game/connectivity microSD through access(2) and then
 * launches hdparm to obtain its sector count. The in-process kernel has no
 * child-process model, so libc system() cannot run that helper. Synthesize the
 * one verified read-only query in the preloaded guest shim and leave every
 * other command on libc's existing failure path.
 *
 * The 62,533,296-sector geometry is the 32 GB-class card response used by the
 * retired reference emulator. It clears the shared >28,999,999-sector gate
 * without exposing a host device or accepting a guest-controlled redirect. */
static int write_spike2_microsd_geometry(void)
{
	static const char output[] =
		"/dev/mmcblk2:\n geometry = 30515/64/32, "
		"sectors = 62533296, start = 0\n";
	enum {
		KIKI_O_WRONLY = 1,
		KIKI_O_CREAT = 0100,
		KIKI_O_TRUNC = 01000,
	};
	int descriptor = open(
		"/tmp/xs", KIKI_O_WRONLY | KIKI_O_CREAT | KIKI_O_TRUNC, 0644);
	if (descriptor < 0)
		return -1;
	unsigned long total = 0;
	while (total < sizeof(output) - 1u) {
		long written = write(
			descriptor, output + total,
			(unsigned long)(sizeof(output) - 1u) - total);
		if (written <= 0)
			break;
		total += (unsigned long)written;
	}
	int flush_result = fsync(descriptor);
	int close_result = close(descriptor);
	return total == sizeof(output) - 1u && flush_result == 0 &&
	       close_result == 0 ? 0 : -1;
}

__attribute__((visibility("default")))
int system(const char *command)
{
	if (text_equal(
		    command,
		    "/sbin/hdparm -g /dev/mmcblk2 > /tmp/xs"))
		return write_spike2_microsd_geometry();
	if (text_equal(command, "/bin/rm /tmp/xs"))
		return unlink("/tmp/xs");
	int (*real_system)(const char *command) =
		(int (*)(const char *))dlsym((void *)(intptr_t)-1, "system");
	return real_system ? real_system(command) : -1;
}

#include "platforms/spike2/guest/headless/spike2_video_transport.inc"
#include "platforms/spike2/guest/headless/spike2_video_adapter.inc"
#include "platforms/spike2/guest/headless/spike2_direct_media.inc"

/*
 * The shim owns the entire guest PCM and mixer ABI. Pace the primary
 * stream so an audio producer cannot monopolize the guest scheduler.
 *
 * Spike 2 boards carry a second SGTL5000 ("sgtl5000center", ALSA ctl
 * "cabinet") that drives the cabinet speaker. A stream opened on it goes to
 * /dev/kiki-audio-cabinet, paced the same way, and the host mixes it in. When
 * the runtime has no such device the stream is dropped unpaced, as before.
 */
struct kiki_pcm_handle {
	uint32_t tag;
	uint32_t primary;
	uint32_t cabinet;
	uint32_t open;
	int device_fd;
	uint32_t deadline_valid;
	uint32_t fractional_nanoseconds;
	struct timespec deadline;
};

#define KIKI_PCM_HANDLE_COUNT 4u
static struct kiki_pcm_handle kiki_pcm_handles[KIKI_PCM_HANDLE_COUNT];
static struct kiki_pcm_handle *kiki_primary_pcm;
static int time_before(
	const struct timespec *left, const struct timespec *right)
{
	return left->tv_sec < right->tv_sec ||
	       (left->tv_sec == right->tv_sec &&
	        left->tv_nsec < right->tv_nsec);
}

static void add_nanoseconds(
	struct timespec *value, uint32_t nanoseconds)
{
	value->tv_nsec += (long)nanoseconds;
	while (value->tv_nsec >= 1000000000L) {
		value->tv_nsec -= 1000000000L;
		value->tv_sec++;
	}
}

static int valid_pcm_handle(const struct kiki_pcm_handle *handle)
{
	for (uint32_t index = 0; index < KIKI_PCM_HANDLE_COUNT; index++)
		if (handle == &kiki_pcm_handles[index])
			return handle->open &&
			       handle->tag == UINT32_C(0x50434d30) + index;
	return 0;
}

static void pace_pcm(
	struct kiki_pcm_handle *pcm, unsigned long frames)
{
	struct timespec now;
	if (!pcm || !frames || clock_gettime(1, &now) != 0)
		return;
	struct timespec late_limit = pcm->deadline;
	add_nanoseconds(&late_limit, UINT32_C(250000000));
	if (!pcm->deadline_valid || time_before(&late_limit, &now)) {
		pcm->deadline = now;
		pcm->deadline_valid = 1;
		pcm->fractional_nanoseconds = 0;
	}

	/* 1e9 / 44100 = 22675 + 32500 / 44100. Keeping the remainder
	 * makes the accumulated deadline exact without pulling 64-bit division
	 * helpers into this freestanding ARMHF shim. */
	uint32_t remainder = pcm->fractional_nanoseconds +
		(uint32_t)frames * UINT32_C(32500);
	uint32_t nanoseconds = (uint32_t)frames * UINT32_C(22675) +
		remainder / UINT32_C(44100);
	pcm->fractional_nanoseconds = remainder % UINT32_C(44100);
	add_nanoseconds(&pcm->deadline, nanoseconds);

	if (time_before(&now, &pcm->deadline)) {
		struct timespec duration = pcm->deadline;
		duration.tv_sec -= now.tv_sec;
		duration.tv_nsec -= now.tv_nsec;
		if (duration.tv_nsec < 0) {
			duration.tv_nsec += 1000000000L;
			duration.tv_sec--;
		}
		(void)nanosleep(&duration, (struct timespec *)0);
	}
}

static int pcm_name_has(const char *name, const char *word)
{
	for (; *name; name++) {
		uint32_t index = 0;
		while (word[index] && name[index] == word[index])
			index++;
		if (!word[index])
			return 1;
	}
	return 0;
}

static int pcm_name_starts(const char *name, const char *prefix)
{
	while (*prefix && *name == *prefix) {
		name++;
		prefix++;
	}
	return !*prefix && (!*name || *name == ',');
}

/* The cabinet card as the game's asound.conf and raw ALSA spell it. */
static int cabinet_pcm_name(const char *name)
{
	return name && (pcm_name_has(name, "center") ||
		pcm_name_has(name, "cabinet") ||
		pcm_name_starts(name, "hw:1") ||
		pcm_name_starts(name, "plughw:1"));
}

__attribute__((visibility("default")))
int snd_pcm_open(void **pcm, const char *name, int stream, int mode)
{
	(void)stream;
	(void)mode;
	if (!pcm)
		return -22;
	struct kiki_pcm_handle *handle = (struct kiki_pcm_handle *)0;
	for (uint32_t index = 0; index < KIKI_PCM_HANDLE_COUNT; index++) {
		if (!kiki_pcm_handles[index].open) {
			handle = &kiki_pcm_handles[index];
			handle->tag = UINT32_C(0x50434d30) + index;
			break;
		}
	}
	if (!handle)
		return -24;
	handle->open = 1;
	handle->cabinet = (uint32_t)cabinet_pcm_name(name);
	handle->primary = !handle->cabinet &&
		kiki_primary_pcm == (struct kiki_pcm_handle *)0;
	if (handle->primary)
		kiki_primary_pcm = handle;
	handle->device_fd = -1;
	handle->deadline_valid = 0;
	handle->fractional_nanoseconds = 0;
	*pcm = handle;
	return 0;
}

__attribute__((visibility("default")))
int snd_pcm_close(void *pcm)
{
	struct kiki_pcm_handle *handle = (struct kiki_pcm_handle *)pcm;
	if (!valid_pcm_handle(handle))
		return -22;
	if (handle->device_fd >= 0)
		(void)close(handle->device_fd);
	handle->device_fd = -1;
	handle->deadline_valid = 0;
	if (kiki_primary_pcm == handle)
		kiki_primary_pcm = (struct kiki_pcm_handle *)0;
	handle->primary = 0;
	handle->cabinet = 0;
	handle->open = 0;
	return 0;
}

__attribute__((visibility("default")))
int snd_pcm_prepare(void *pcm)
{
	struct kiki_pcm_handle *handle = (struct kiki_pcm_handle *)pcm;
	if (!valid_pcm_handle(handle))
		return -22;
	if (handle->primary || handle->cabinet) {
		handle->deadline_valid = 0;
		handle->fractional_nanoseconds = 0;
	}
	return 0;
}

__attribute__((visibility("default")))
int snd_pcm_drain(void *pcm)
{
	(void)pcm;
	return 0;
}

__attribute__((visibility("default")))
int snd_pcm_nonblock(void *pcm, int nonblock)
{
	(void)pcm;
	(void)nonblock;
	return 0;
}

__attribute__((visibility("default")))
long snd_pcm_avail(void *pcm)
{
	(void)pcm;
	return 4096;
}

__attribute__((visibility("default")))
long snd_pcm_writei(void *pcm, const void *buffer, unsigned long frames)
{
	struct kiki_pcm_handle *handle = (struct kiki_pcm_handle *)pcm;
	if (!valid_pcm_handle(handle))
		return -22;
	if (handle->primary && frames) {
		if (handle->device_fd < 0)
			handle->device_fd = open("/dev/kiki-audio", 1);
		if (handle->device_fd >= 0 && buffer)
			(void)write(handle->device_fd, buffer, frames * 4u);
		pace_pcm(handle, frames);
	} else if (handle->cabinet && frames) {
		/* -2: this runtime has no cabinet device; do not retry every write. */
		if (handle->device_fd == -1) {
			handle->device_fd = open("/dev/kiki-audio-cabinet", 1);
			if (handle->device_fd < 0)
				handle->device_fd = -2;
		}
		if (handle->device_fd >= 0) {
			if (buffer)
				(void)write(handle->device_fd, buffer, frames * 4u);
			pace_pcm(handle, frames);
		}
	}
	return (long)frames;
}

__attribute__((visibility("default")))
size_t snd_pcm_hw_params_sizeof(void)
{
	return 1024;
}

#define KIKI_ALSA_PARAMS_NOOP(name) \
	__attribute__((visibility("default"))) \
	int name(void *pcm, void *params) \
	{ \
		(void)pcm; \
		(void)params; \
		return 0; \
	}

KIKI_ALSA_PARAMS_NOOP(snd_pcm_hw_params)
KIKI_ALSA_PARAMS_NOOP(snd_pcm_hw_params_any)
KIKI_ALSA_PARAMS_NOOP(snd_pcm_hw_params_current)

__attribute__((visibility("default")))
int snd_pcm_hw_params_set_access(void *pcm, void *params, int access)
{
	(void)pcm; (void)params; (void)access; return 0;
}

__attribute__((visibility("default")))
int snd_pcm_hw_params_set_format(void *pcm, void *params, int format)
{
	(void)pcm; (void)params; (void)format; return 0;
}

__attribute__((visibility("default")))
int snd_pcm_hw_params_set_channels(
	void *pcm, void *params, unsigned channels)
{
	(void)pcm; (void)params; (void)channels; return 0;
}

__attribute__((visibility("default")))
int snd_pcm_hw_params_set_rate(
	void *pcm, void *params, unsigned rate, int direction)
{
	(void)pcm; (void)params; (void)rate; (void)direction; return 0;
}

__attribute__((visibility("default")))
int snd_pcm_hw_params_set_rate_near(
	void *pcm, void *params, unsigned *rate, int *direction)
{
	(void)pcm; (void)params;
	if (rate) *rate = 44100;
	if (direction) *direction = 0;
	return 0;
}

__attribute__((visibility("default")))
int snd_pcm_hw_params_set_buffer_size(
	void *pcm, void *params, unsigned long frames)
{
	(void)pcm; (void)params; (void)frames; return 0;
}

__attribute__((visibility("default")))
int snd_pcm_hw_params_set_period_size(
	void *pcm, void *params, unsigned long frames, int direction)
{
	(void)pcm; (void)params; (void)frames; (void)direction; return 0;
}

__attribute__((visibility("default")))
int snd_pcm_hw_params_get_channels(const void *params, unsigned *channels)
{
	(void)params;
	if (channels) *channels = 2;
	return 0;
}

__attribute__((visibility("default")))
int snd_pcm_hw_params_get_rate(
	const void *params, unsigned *rate, int *direction)
{
	(void)params;
	if (rate) *rate = 44100;
	if (direction) *direction = 0;
	return 0;
}

__attribute__((visibility("default")))
int snd_pcm_hw_params_get_format(const void *params, int *format)
{
	(void)params;
	if (format) *format = 2;
	return 0;
}

__attribute__((visibility("default")))
int snd_pcm_hw_params_get_period_size(
	const void *params, unsigned long *frames, int *direction)
{
	(void)params;
	if (frames) *frames = 1764;
	if (direction) *direction = 0;
	return 0;
}

__attribute__((visibility("default")))
int snd_pcm_hw_params_get_buffer_size(
	const void *params, unsigned long *frames)
{
	(void)params;
	if (frames) *frames = 3528;
	return 0;
}

__attribute__((visibility("default")))
int snd_pcm_hw_params_get_period_time(
	const void *params, unsigned *microseconds, int *direction)
{
	(void)params;
	if (microseconds) *microseconds = 40000;
	if (direction) *direction = 0;
	return 0;
}

#undef KIKI_ALSA_PARAMS_NOOP

#include "platforms/spike/guest/alsa_mixer.inc"

/* The runtime announces a profile-declared secondary display as
 * KIKI_SPIKE2_SECONDARY_DISPLAY=<fbdev index>x<width>x<height>; without it
 * every window but the LCD is a phantom whose swaps are dropped. */
static int kiki_secondary_parsed;
static int kiki_secondary_index = -1;
static int kiki_secondary_width;
static int kiki_secondary_height;

static int parse_decimal(const char **cursor)
{
	int value = 0;
	int digits = 0;
	while (**cursor >= '0' && **cursor <= '9') {
		value = value * 10 + (**cursor - '0');
		(*cursor)++;
		digits++;
	}
	return digits ? value : -1;
}

/* The runtime announces a profile-declared primary panel as
 * KIKI_SPIKE2_PRIMARY_DISPLAY=<width>x<height> when a title's only screen is
 * not the standard backbox LCD; display index 0 then reports that size and
 * the GL bridge lays out and presents at it, 1:1. */
static int kiki_primary_parsed;
static int kiki_primary_width;
static int kiki_primary_height;

static void resolve_primary_display(void)
{
	if (kiki_primary_parsed)
		return;
	kiki_primary_parsed = 1;
	const char *value = getenv("KIKI_SPIKE2_PRIMARY_DISPLAY");
	if (!value)
		return;
	int width = parse_decimal(&value);
	if (width <= 0 || *value++ != 'x')
		return;
	int height = parse_decimal(&value);
	if (height <= 0 || *value != '\0')
		return;
	kiki_primary_width = width;
	kiki_primary_height = height;
}

/* Shared with spike2_gl_guest.c, which sizes its layout and its presents from
 * the same answer. Returns 1 and the panel size when a primary panel is
 * declared, 0 when the standard backbox LCD applies. */
int kiki_spike2_primary_display(int *width, int *height)
{
	resolve_primary_display();
	if (kiki_primary_width <= 0 || kiki_primary_height <= 0)
		return 0;
	if (width)
		*width = kiki_primary_width;
	if (height)
		*height = kiki_primary_height;
	return 1;
}

static void resolve_secondary_display(void)
{
	if (kiki_secondary_parsed)
		return;
	kiki_secondary_parsed = 1;
	const char *value = getenv("KIKI_SPIKE2_SECONDARY_DISPLAY");
	if (!value)
		return;
	int index = parse_decimal(&value);
	if (index <= 0 || *value++ != 'x')
		return;
	int width = parse_decimal(&value);
	if (width <= 0 || *value++ != 'x')
		return;
	int height = parse_decimal(&value);
	if (height <= 0 || *value != '\0')
		return;
	kiki_secondary_index = index;
	kiki_secondary_width = width;
	kiki_secondary_height = height;
}

static int fbdev_index(const void *handle)
{
	return (int)((uintptr_t)handle & 0xffu);
}

__attribute__((visibility("default")))
void *fbGetDisplayByIndex(int index)
{
	return (void *)(uintptr_t)(KIKI_FBDEV_DISPLAY_TAG | ((uint32_t)index & 0xffu));
}

/* Radium asks the fbdev helper for the panel size once and keeps it as its
 * display surface's dimensions; every later consumer derives from that copy
 * rather than re-querying. Reporting 0x0 therefore does not stay contained.
 * Radium falls back to its layout size for the projection, so the menus still
 * looked right, but the operator device-test pages that draw themselves through
 * the legacy 128x32 page pipeline size their sprite as
 * (surface_width, surface_width / 4) with no such fallback: a zero width
 * collapsed the quad to a point, and those pages presented black even though
 * their texture uploaded correctly. Other consumers divide by these values and
 * produced infinities. */
__attribute__((visibility("default")))
void fbGetDisplayGeometry(void *display, int *width, int *height)
{
	resolve_secondary_display();
	int secondary = kiki_secondary_index > 0 &&
		fbdev_index(display) == kiki_secondary_index;
	int primary_width = KIKI_FBDEV_PANEL_WIDTH;
	int primary_height = KIKI_FBDEV_PANEL_HEIGHT;
	(void)kiki_spike2_primary_display(&primary_width, &primary_height);
	if (width)
		*width = secondary ? kiki_secondary_width : primary_width;
	if (height)
		*height = secondary ? kiki_secondary_height : primary_height;
}

__attribute__((visibility("default")))
void *fbCreateWindow(
	void *display, int x, int y, int width, int height)
{
	(void)x;
	(void)y;
	(void)width;
	(void)height;
	return (void *)((uintptr_t)display | KIKI_FBDEV_WINDOW_TAG);
}

/*
 * Never pass the tagged fbdev handles into the real Vivante/Mesa EGL stack.
 * These are the twelve EGL entry points imported directly by Godzilla.  They
 * establish a benign headless context so display initialization can complete
 * without touching a host GPU or window system.
 */
__attribute__((visibility("default")))
void *eglGetDisplay(void *native_display)
{
	(void)native_display;
	return KIKI_EGL_DISPLAY;
}

__attribute__((visibility("default")))
unsigned eglInitialize(void *display, int *major, int *minor)
{
	(void)display;
	if (major)
		*major = 1;
	if (minor)
		*minor = 5;
	return 1;
}

__attribute__((visibility("default")))
unsigned eglBindAPI(unsigned api)
{
	(void)api;
	return 1;
}

__attribute__((visibility("default")))
unsigned eglChooseConfig(
	void *display, const int *attributes, void **configs,
	int config_size, int *config_count)
{
	(void)display;
	(void)attributes;
	if (config_count)
		*config_count = 1;
	if (configs && config_size > 0)
		configs[0] = KIKI_EGL_CONFIG;
	return 1;
}

__attribute__((visibility("default")))
void *eglCreateContext(
	void *display, void *config, void *shared_context, const int *attributes)
{
	(void)display;
	(void)config;
	(void)shared_context;
	(void)attributes;
	return KIKI_EGL_CONTEXT;
}

__attribute__((visibility("default")))
void *eglCreateWindowSurface(
	void *display, void *config, void *native_window, const int *attributes)
{
	(void)display;
	(void)config;
	(void)attributes;
	/* fbCreateWindow tags the native window with its fbdev display index. */
	return (void *)(uintptr_t)(KIKI_EGL_SURFACE_BASE |
	                           ((uintptr_t)native_window & 0xffu));
}

__attribute__((visibility("default")))
unsigned eglMakeCurrent(
	void *display, void *draw, void *read, void *context)
{
	(void)display;
	(void)read;
	(void)context;
	kiki_gl_guest_bind_window((unsigned)fbdev_index(draw));
	return 1;
}

/*
 * Radium's DisplayRenderer opens one glWindow per fbdev display it believes
 * exists: index 0 is the LCD, index 2 the CPU board's HDMI output (Star Wars
 * LE 2017's 4.3" playfield LCD, Stranger Things' projector). Each frame it
 * draws the secondary window's scene as a sprite over the default framebuffer
 * and swaps that window, then clears and draws the LCD frame and swaps the
 * primary. Every window shares this shim's single render target, so the
 * secondary swap is captured right here, at the window's native size, as
 * logical display 1; a window no profile declares is a phantom whose swap is
 * dropped (publishing it put a cleared frame between every real LCD frame).
 */
__attribute__((visibility("default")))
unsigned eglSwapBuffers(void *display, void *surface)
{
	(void)display;
	int index = fbdev_index(surface);
	if (index == 0) {
		kiki_gl_guest_present();
		return 1;
	}
	resolve_secondary_display();
	if (index == kiki_secondary_index)
		kiki_gl_guest_present_secondary(
			kiki_secondary_width, kiki_secondary_height);
	return 1;
}

__attribute__((visibility("default")))
unsigned eglTerminate(void *display)
{
	(void)display;
	return 1;
}

__attribute__((visibility("default")))
unsigned eglReleaseThread(void)
{
	return 1;
}

__attribute__((visibility("default")))
int eglGetError(void)
{
	return (int)KIKI_EGL_SUCCESS;
}

extern unsigned kiki_gl_guest_tex_direct(
	unsigned target, int width, int height, unsigned format, void **pixels);
extern unsigned kiki_gl_guest_tex_direct_map(
	unsigned target, int width, int height, unsigned format,
	void **logical, const unsigned *physical);
extern unsigned kiki_gl_guest_tex_direct_invalidate(unsigned target);

static unsigned kiki_glTexDirectVIV(
	unsigned target, int width, int height, unsigned format, void **pixels)
{
	return kiki_gl_guest_tex_direct(
		target, width, height, format, pixels);
}

static unsigned kiki_glTexDirectVIVMap(
	unsigned target, int width, int height, unsigned format,
	void **logical, const unsigned *physical)
{
	return kiki_gl_guest_tex_direct_map(
		target, width, height, format, logical, physical);
}

static unsigned kiki_glTexDirectInvalidateVIV(unsigned target)
{
	return kiki_gl_guest_tex_direct_invalidate(target);
}

__attribute__((visibility("default")))
kiki_proc_t eglGetProcAddress(const char *name)
{
	if (text_equal(name, "glTexDirectVIV"))
		return (kiki_proc_t)kiki_glTexDirectVIV;
	if (text_equal(name, "glTexDirectVIVMap"))
		return (kiki_proc_t)kiki_glTexDirectVIVMap;
	if (text_equal(name, "glTexDirectInvalidateVIV"))
		return (kiki_proc_t)kiki_glTexDirectInvalidateVIV;
	return (kiki_proc_t)0;
}
