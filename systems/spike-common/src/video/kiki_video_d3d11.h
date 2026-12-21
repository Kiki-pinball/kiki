#ifndef KIKI_VIDEO_D3D11_H
#define KIKI_VIDEO_D3D11_H

#include <stddef.h>
#include <stdint.h>

#ifdef __cplusplus
extern "C" {
#endif

typedef struct kiki_video_d3d11_converter kiki_video_d3d11_converter_t;
typedef struct kiki_video_d3d11_surface kiki_video_d3d11_surface_t;
typedef struct kiki_video_d3d11_fitter kiki_video_d3d11_fitter_t;

enum kiki_video_d3d11_color_matrix {
	KIKI_VIDEO_D3D11_MATRIX_BT601 = 0,
	KIKI_VIDEO_D3D11_MATRIX_BT709 = 1
};

enum kiki_video_d3d11_sample_range {
	KIKI_VIDEO_D3D11_RANGE_LIMITED = 0,
	KIKI_VIDEO_D3D11_RANGE_FULL = 1
};

/* The converter retains the D3D11 device and caches a video processor for the
 * current display size. Calls return a signed HRESULT: zero on success and a
 * negative value on failure. No software conversion is substituted. */
int32_t kiki_video_d3d11_converter_create(void *device,
	kiki_video_d3d11_converter_t **out_converter, char *error, size_t error_bytes);
void kiki_video_d3d11_converter_destroy(kiki_video_d3d11_converter_t *converter);
/* Releases any cached input views referencing decoder-owned NV12 textures. */
void kiki_video_d3d11_converter_reset_input_cache(
	kiki_video_d3d11_converter_t *converter);

/* Input is a borrowed NV12 texture on the converter's device, with array slice
 * identifying its decoded picture. Display size excludes any decoder padding.
 * The caller supplies its presentation matrix/range explicitly; this function
 * does not reinterpret stream metadata. The returned BGRA texture owns one COM
 * reference and remains valid independently of the input and converter. GPU
 * commands are queued on the device's immediate context, not waited here. */
int32_t kiki_video_d3d11_convert_nv12(kiki_video_d3d11_converter_t *converter,
	void *input_texture, uint32_t input_array_slice,
	uint32_t display_width, uint32_t display_height,
	uint32_t color_matrix, uint32_t sample_range,
	void **out_bgra_texture, char *error, size_t error_bytes);

/* Pooled variant: returns a ref-counted BGRA8 surface owned by the converter's
 * bounded surface pool. The surface and its ID3D11Texture2D remain valid even
 * after converter destruction until the last kiki_video_d3d11_surface_release.
 * While any external reference is held, the pool will not reuse or overwrite
 * the surface. */
int32_t kiki_video_d3d11_convert_nv12_pooled(
	kiki_video_d3d11_converter_t *converter,
	void *input_texture, uint32_t input_array_slice,
	uint32_t display_width, uint32_t display_height,
	uint32_t color_matrix, uint32_t sample_range,
	kiki_video_d3d11_surface_t **out_surface, char *error, size_t error_bytes);

void *kiki_video_d3d11_surface_texture(const kiki_video_d3d11_surface_t *surface);
uint64_t kiki_video_d3d11_surface_id(const kiki_video_d3d11_surface_t *surface);
void kiki_video_d3d11_surface_retain(void *surface);
void kiki_video_d3d11_surface_release(void *surface);
/* Marks the surface non-recyclable and releases one reference so rejected
 * frames are freed immediately instead of lingering in the idle pool. */
void kiki_video_d3d11_surface_discard(void *surface);

/* Cached BGRA8 video-processor scaler/padder for mismatched texture targets.
 * Caches video processor instances by (src_w, src_h, dst_w, dst_h) and pools
 * output BGRA8 surfaces so per-frame texture and VP allocations are avoided. */
int32_t kiki_video_d3d11_fitter_create(void *device,
	kiki_video_d3d11_fitter_t **out_fitter);
void kiki_video_d3d11_fitter_destroy(kiki_video_d3d11_fitter_t *fitter);
int32_t kiki_video_d3d11_fitter_fit_bgra_pooled(
	kiki_video_d3d11_fitter_t *fitter,
	void *source_texture,
	uint64_t source_surface_id,
	uint32_t source_width, uint32_t source_height,
	uint32_t target_width, uint32_t target_height,
	kiki_video_d3d11_surface_t **out_surface);

/* Standalone unpooled BGRA8 fit sharing the same padding/scaling/color policy
 * as kiki_video_d3d11_fitter_fit_bgra_pooled. Returns an owned ID3D11Texture2D. */
int32_t kiki_video_d3d11_fit_bgra(void *device,
	void *source_texture,
	uint32_t source_width, uint32_t source_height,
	uint32_t target_width, uint32_t target_height,
	void **out_bgra_texture);

#ifdef __cplusplus
}
#endif

#endif
