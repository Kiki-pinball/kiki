#ifndef KIKI_SPIKE2_GL_RENDERER_H
#define KIKI_SPIKE2_GL_RENDERER_H

#include <stddef.h>
#include <stdint.h>

#ifdef __cplusplus
extern "C" {
#endif

typedef struct kiki_gl_renderer kiki_gl_renderer_t;
struct kiki_video_manager;
struct kiki_display_d3d11;

/* Primary display capture callback. Receives top-left RGB24 (3 bytes/pixel) by
 * default, or bottom-left opaque RGBA32 (4 bytes/pixel) when
 * capture_rgba32_bottom_left is non-zero. */
typedef void (*kiki_gl_publish_rgb24_t)(
	void *user, const uint8_t *pixels, size_t byte_count,
	uint64_t presented_us);

/* Optional zero-copy destination callbacks for primary RGB24 capture.
 * When both acquire_rgb24 and finish_rgb24 are set, the renderer writes
 * converted top-left RGB24 pixels directly into the returned buffer instead
 * of staging through an internal copy. acquire_rgb24 returns a writable
 * buffer of byte_count bytes (plus an opaque *out_token) or NULL to skip
 * publishing this frame. finish_rgb24 is called exactly once for every
 * non-NULL buffer returned by acquire_rgb24 (commit != 0 publishes with
 * presented_us; commit == 0 aborts without publishing). */
typedef uint8_t *(*kiki_gl_acquire_rgb24_t)(
	void *user, size_t byte_count, void **out_token);
typedef void (*kiki_gl_finish_rgb24_t)(
	void *user, void *token, uint64_t presented_us, int commit);

/* A GL_PRESENT_FLAG_PROJECTOR present: the title's secondary display at its
 * own native size, captured from the (0,0,width,height) corner of the render
 * target. Uses the same pixel format and origin as publish_rgb24 (top-left
 * RGB24 by default, or bottom-left opaque RGBA32 when
 * capture_rgba32_bottom_left is non-zero). Left NULL, secondary presents are
 * counted and dropped. */
typedef void (*kiki_gl_publish_secondary_rgb24_t)(
	void *user, const uint8_t *pixels, uint32_t width,
	uint32_t height, size_t byte_count, uint64_t presented_us);

/* Optional zero-copy destination callbacks for secondary RGB24 capture. */
typedef uint8_t *(*kiki_gl_acquire_secondary_rgb24_t)(
	void *user, uint32_t width, uint32_t height, size_t byte_count,
	void **out_token);
typedef void (*kiki_gl_finish_secondary_rgb24_t)(
	void *user, void *token, uint64_t presented_us, int commit);

typedef struct {
	uint32_t width;
	uint32_t height;
	uint32_t capture_every_n_presents;
	void *capture_user;
	kiki_gl_publish_rgb24_t publish_rgb24;
	kiki_gl_acquire_rgb24_t acquire_rgb24;
	kiki_gl_finish_rgb24_t finish_rgb24;
	struct kiki_video_manager *video_manager;
	/* Set when the guest already presents a top-left-origin frame, so the
	 * capture must NOT apply the default bottom-up->top-down row inversion.
	 * Spike 2 renders bottom-up and leaves this 0. */
	uint32_t present_source_top_down;
	/* Set when the primary panel is mounted upside down (180 degrees): rotate
	 * pixels directly during RGBA conversion. */
	uint32_t present_rotate_180;
	/* Set to publish captured primary/secondary frames as bottom-left-origin
	 * opaque RGBA32 (4 bytes/pixel) instead of top-left RGB24 (3 bytes/pixel). */
	uint32_t capture_rgba32_bottom_left;
	/* Spike 2 has no guest-side GL marshal counter. Emit the equivalent host
	 * present cadence into graphics_stats.log so its Unicorn run keeps the
	 * same diagnostic surface as a guest-side counter. */
	uint32_t emit_host_graphics_stats;
	/* Reference-parity gate: a zero-payload glTexImage2D over a
	 * decoded same-size video texture keeps the last frame. The game re-imports
	 * a frame's sentinel after destroying its EGLImage (oracle cadence:
	 * VIDEO -> non-video -> non-video per fd); the reference daemon issues the
	 * same NULL respecification and llvmpipe retains the pixels, while
	 * ANGLE/D3D11 reallocates and blanks the pane. Spike 2 leaves 0. */
	uint32_t null_teximage_retains_video;
	kiki_gl_publish_secondary_rgb24_t publish_secondary_rgb24;
	kiki_gl_acquire_secondary_rgb24_t acquire_secondary_rgb24;
	kiki_gl_finish_secondary_rgb24_t finish_secondary_rgb24;
	/* Optional expected native size of display 1 (0 if dynamic/absent). */
	uint32_t secondary_width;
	uint32_t secondary_height;
	/* Explicit host opt-out for unconsumed secondary displays: skip CPU
	 * readback and pixel conversion when display 1 is not GPU-shared. */
	uint32_t skip_secondary_capture;
	/* Optional UTF-8 host directory for persistent EGL shader/program binary
	 * caching (EGL_ANDROID_blob_cache). Overridden by KIKI_GL_SHADER_CACHE_DIR. */
	const char *shader_cache_dir;
} kiki_gl_renderer_config_t;

typedef struct {
	uint64_t submitted_batches;
	uint64_t submitted_bytes;
	/* Counted when a guest GL_OP_GL_PRESENT enters the ordered queue, before
	 * the render thread executes it. Synthetic page-flip fallbacks are not
	 * included. */
	uint64_t submitted_presents;
	uint64_t processed_commands;
	uint64_t presents;
	uint64_t captured_frames;
	uint64_t dropped_submissions;
	uint64_t gl_errors;
	uint64_t video_uploads;
	uint64_t video_subimage_uploads;
	uint64_t video_misses;
	uint64_t native_bc_uploads;
	uint64_t shader_cache_hits;
	uint64_t shader_cache_misses;
	uint64_t shader_cache_stores;
	uint64_t shared_gpu_presents;
} kiki_gl_renderer_stats_t;

int kiki_gl_renderer_create(
	const kiki_gl_renderer_config_t *config,
	kiki_gl_renderer_t **out_renderer);
int kiki_gl_renderer_start(kiki_gl_renderer_t *renderer);
void kiki_gl_renderer_stop(kiki_gl_renderer_t *renderer);
void kiki_gl_renderer_destroy(kiki_gl_renderer_t *renderer);
void kiki_gl_renderer_set_boot_present_trace(
	kiki_gl_renderer_t *renderer, int enabled);

/* Commands use graphics/guest/gl_proto.h framing. A synchronous submission
 * returns one heap-owned framed reply; the caller must free it. Asynchronous
 * submissions return no reply and are processed in order by the render thread. */
int kiki_gl_renderer_submit(
	kiki_gl_renderer_t *renderer,
	const void *commands, size_t command_bytes,
	uint8_t **reply, size_t *reply_bytes);

/* As above, additionally returning the sequence of the last guest present in
 * the accepted submission (zero when it contains none). */
int kiki_gl_renderer_submit_tracked(
	kiki_gl_renderer_t *renderer,
	const void *commands, size_t command_bytes,
	uint8_t **reply, size_t *reply_bytes,
	uint64_t *last_submitted_present);

/* Queue the KMS page-flip fallback behind prior GL submissions.
 * A nonzero `required_submitted_present` captures only after an exact,
 * recoverable replay failure; zero always captures. */
int kiki_gl_renderer_request_page_flip_present(
	kiki_gl_renderer_t *renderer, uint64_t required_submitted_present);

const char *kiki_gl_renderer_last_error(
	const kiki_gl_renderer_t *renderer);
uint64_t kiki_gl_renderer_error_count(
	const kiki_gl_renderer_t *renderer);
void kiki_gl_renderer_get_stats(
	const kiki_gl_renderer_t *renderer,
	kiki_gl_renderer_stats_t *stats);
void kiki_gl_renderer_get_bc_caps(
	const kiki_gl_renderer_t *renderer,
	int *has_dxt1, int *has_dxt5);
/* Returns a retained reference to ANGLE's underlying ID3D11Device* when the
 * renderer is initialized on Windows with EGL_ANGLE_image_d3d11_texture and
 * glBlitFramebuffer support, or NULL otherwise. Callers must release a
 * non-NULL return value via kiki_display_d3d11_release_device(). */
void *kiki_gl_renderer_get_d3d11_device(kiki_gl_renderer_t *renderer);
/* Synchronously attaches (shared != NULL) or detaches (shared == NULL) a
 * shared D3D11 display target on the GL worker thread for the given display
 * index (0 = primary, 1 = secondary). When attached, presents for that display
 * blit directly into the shared D3D11 textures on GPU and skip PBO/CPU
 * readback. Returns 0 on success, -1 on failure. */
int kiki_gl_renderer_set_display_shared_for_index(
	kiki_gl_renderer_t *renderer, uint32_t display_index,
	struct kiki_display_d3d11 *shared);
int kiki_gl_renderer_set_display_shared(
	kiki_gl_renderer_t *renderer, struct kiki_display_d3d11 *shared);
/* Drains all queued and in-flight GL commands and pending async PBO captures
 * on the render thread before returning. */
void kiki_gl_renderer_drain(kiki_gl_renderer_t *renderer);
/* Advances the capture epoch and drains queued commands so any pre-reset
 * in-flight PBO captures are discarded rather than published after reset. */
void kiki_gl_renderer_discard_captures(kiki_gl_renderer_t *renderer);
int kiki_gl_renderer_test_fail_next_capture_pbo_map(
	kiki_gl_renderer_t *renderer);
int kiki_gl_renderer_test_fail_next_capture_pbo_unmap(
	kiki_gl_renderer_t *renderer);
int kiki_gl_renderer_test_delay_capture_polls(
	kiki_gl_renderer_t *renderer, unsigned polls);

#ifdef __cplusplus
}
#endif

#endif
