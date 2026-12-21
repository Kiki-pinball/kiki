#ifndef KIKI_DISPLAY_D3D11_H
#define KIKI_DISPLAY_D3D11_H

#include <stddef.h>
#include <stdint.h>

#ifdef __cplusplus
extern "C" {
#endif

#define KIKI_DISPLAY_D3D11_SLOT_COUNT 6u

typedef struct kiki_display_d3d11 kiki_display_d3d11_t;

/* Create a 6-slot shared D3D11 RGBA8 texture ring on ANGLE's D3D11 device.
 *
 * share_kind:
 *   1 = KIKI_DISPLAY_SHARE_D3D11_SHARED_HANDLE (exports DXGI shared HANDLEs)
 *   2 = KIKI_DISPLAY_SHARE_D3D11_SRV (opens handles on host's D3D11 device and
 *       exports ID3D11ShaderResourceView* pointers)
 *   3 = KIKI_DISPLAY_SHARE_D3D12_RESOURCE (opens NT shared handles on host's
 *       D3D12 device and exports ID3D12Resource* pointers with ID3D11Fence
 *       producer-completion gating)
 *
 * flags:
 *   bit 0 = KIKI_DISPLAY_SHARE_FLAG_SRGB (create DXGI_FORMAT_R8G8B8A8_UNORM_SRGB
 *           SRVs on D3D11 consumer device; keep TYPELESS backing on D3D12)
 *   bit 1 = KIKI_DISPLAY_SHARE_FLAG_HOST_HANDLE_IS_DEVICE_CHILD
 *           (host_graphics_handle is an ID3D11DeviceChild* on D3D11 or an
 *           ID3D12DeviceChild* / ID3D12Resource* on D3D12; otherwise raw device*)
 *   bit 2 = KIKI_DISPLAY_SHARE_FLAG_BOTTOM_LEFT_ORIGIN
 *           (place bottom row at row 0, matching bottom-left texture UVs)
 *
 * Returns NULL when D3D11 sharing is unavailable (non-Windows, adapter mismatch,
 * invalid arguments, or texture/view creation failure). */
kiki_display_d3d11_t *kiki_display_d3d11_create(
	void *angle_d3d11_device, uint32_t width, uint32_t height,
	uint32_t share_kind, uint32_t flags, uintptr_t host_graphics_handle,
	uint64_t generation);

void kiki_display_d3d11_retain_device(void *d3d11_device);
void kiki_display_d3d11_release_device(void *d3d11_device);

void kiki_display_d3d11_retain(kiki_display_d3d11_t *shared);
void kiki_display_d3d11_release(kiki_display_d3d11_t *shared);

/* Resets published frame sequence and updates generation (e.g. checkpoint restore). */
void kiki_display_d3d11_reset(kiki_display_d3d11_t *shared, uint64_t new_generation);

/* Producer (ANGLE GL worker thread) API. */
void *kiki_display_d3d11_get_angle_texture(
	const kiki_display_d3d11_t *shared, uint32_t slot);
int kiki_display_d3d11_begin_write(
	kiki_display_d3d11_t *shared, uint32_t *out_slot,
	uint64_t *out_generation);
void kiki_display_d3d11_flush_producer(kiki_display_d3d11_t *shared);
/* Flushes ANGLE's immediate context and, for D3D12 sharing, waits until the
 * producer GPU fence confirms completion. Returns 1 on confirmed completion,
 * 0 on fence/wait/device failure. */
int kiki_display_d3d11_flush_producer_wait(kiki_display_d3d11_t *shared);
/* Releases a slot reservation acquired by begin_write() without publishing a
 * frame (e.g. GL blit error). When gpu_work_issued is non-zero on D3D12,
 * signals a fence (or quarantines the slot on Signal failure) before clearing
 * the write reservation so in-flight GPU work cannot be overwritten. */
void kiki_display_d3d11_abort_write(
	kiki_display_d3d11_t *shared, uint32_t slot, int gpu_work_issued);
uint64_t kiki_display_d3d11_commit_write(
	kiki_display_d3d11_t *shared, uint32_t slot,
	uint64_t expected_generation, uint64_t presented_us);

/* Consumer (host main/render thread) API. */
uint32_t kiki_display_d3d11_width(const kiki_display_d3d11_t *shared);
uint32_t kiki_display_d3d11_height(const kiki_display_d3d11_t *shared);
uint32_t kiki_display_d3d11_share_kind(const kiki_display_d3d11_t *shared);
int kiki_display_d3d11_has_producer_fence(const kiki_display_d3d11_t *shared);
uint32_t kiki_display_d3d11_flags(const kiki_display_d3d11_t *shared);
uint64_t kiki_display_d3d11_generation(const kiki_display_d3d11_t *shared);
uintptr_t kiki_display_d3d11_initial_resource(const kiki_display_d3d11_t *shared);

/* Releases any slots in release_slot_mask (bit i = slot i; UINT32_MAX releases
 * all previously pinned slots except the newly acquired slot), then acquires
 * the newest published frame (> after_sequence) and pins its slot until later
 * released. Returns 1 if a newer frame was acquired, 0 otherwise. */
int kiki_display_d3d11_acquire_frame(
	kiki_display_d3d11_t *shared, uint64_t after_sequence,
	uint32_t release_slot_mask, uint32_t *out_slot, uint64_t *out_sequence,
	uint64_t *out_presented_us, uintptr_t *out_resource,
	uint64_t *out_generation);

void kiki_display_d3d11_get_stats(
	const kiki_display_d3d11_t *shared,
	uint64_t *out_published_frames, uint64_t *out_read_frames,
	uint64_t *out_latest_sequence);

#ifdef __cplusplus
}
#endif

#endif
