#define WIN32_LEAN_AND_MEAN
#ifndef NOMINMAX
#define NOMINMAX
#endif
#include <windows.h>

#include "video/kiki_video_media_d3d11.h"
#include "video/kiki_video_d3d11.h"

#include <d3d10_1.h>
#include <d3d11.h>
#include <wrl/client.h>

extern "C" {
#include <libavutil/hwcontext.h>
#include <libavutil/hwcontext_d3d11va.h>
}

#include <cstdint>
#include <cstring>
#include <new>

using Microsoft::WRL::ComPtr;

namespace {

class D3D11MultithreadGuard {
public:
	explicit D3D11MultithreadGuard(ID3D10Multithread *lock) : lock_(lock)
	{
		if (lock_)
			lock_->Enter();
	}
	~D3D11MultithreadGuard()
	{
		if (lock_)
			lock_->Leave();
	}
	D3D11MultithreadGuard(const D3D11MultithreadGuard &) = delete;
	D3D11MultithreadGuard &operator=(const D3D11MultithreadGuard &) = delete;
private:
	ID3D10Multithread *lock_;
};

} /* namespace */

struct kiki_video_media_d3d11 {
	ComPtr<ID3D11Device> device;
	ComPtr<ID3D11DeviceContext> context;
	ComPtr<ID3D10Multithread> device_lock;
	ComPtr<ID3D11Texture2D> staging_nv12;
	UINT staging_width = 0;
	UINT staging_height = 0;
	AVBufferRef *hardware_device = nullptr;
	kiki_video_d3d11_converter_t *converter = nullptr;
};

static void lock_d3d11_device(void *lock_context)
{
	static_cast<ID3D10Multithread *>(lock_context)->Enter();
}

static void unlock_d3d11_device(void *lock_context)
{
	static_cast<ID3D10Multithread *>(lock_context)->Leave();
}

extern "C" int kiki_video_media_d3d11_codec_supported(const AVCodec *codec)
{
	if (!codec || (codec->id != AV_CODEC_ID_H264 && codec->id != AV_CODEC_ID_HEVC))
		return 0;
	for (int i = 0;; ++i) {
		const AVCodecHWConfig *config = avcodec_get_hw_config(codec, i);
		if (!config)
			return 0;
		if (config->pix_fmt == AV_PIX_FMT_D3D11 &&
			config->device_type == AV_HWDEVICE_TYPE_D3D11VA &&
			(config->methods & AV_CODEC_HW_CONFIG_METHOD_HW_DEVICE_CTX)) {
			return 1;
		}
	}
}

extern "C" int kiki_video_media_d3d11_create(void *d3d11_device,
	kiki_video_media_d3d11_t **out_hw)
{
	if (out_hw)
		*out_hw = nullptr;
	if (!d3d11_device || !out_hw)
		return -1;

	kiki_video_media_d3d11_t *hw = new (std::nothrow) kiki_video_media_d3d11_t();
	if (!hw)
		return -1;

	auto *device = static_cast<ID3D11Device *>(d3d11_device);
	hw->device = device;
	device->GetImmediateContext(&hw->context);
	if (!hw->context) {
		kiki_video_media_d3d11_destroy(hw);
		return -1;
	}
	if (FAILED(device->QueryInterface(IID_PPV_ARGS(&hw->device_lock)))) {
		kiki_video_media_d3d11_destroy(hw);
		return -1;
	}
	(void)hw->device_lock->SetMultithreadProtected(TRUE);
	if (!hw->device_lock->GetMultithreadProtected()) {
		kiki_video_media_d3d11_destroy(hw);
		return -1;
	}

	hw->hardware_device = av_hwdevice_ctx_alloc(AV_HWDEVICE_TYPE_D3D11VA);
	if (!hw->hardware_device) {
		kiki_video_media_d3d11_destroy(hw);
		return -1;
	}
	auto *device_context = reinterpret_cast<AVHWDeviceContext *>(hw->hardware_device->data);
	auto *hardware = static_cast<AVD3D11VADeviceContext *>(device_context->hwctx);
	device->AddRef();
	hardware->device = device;
	hardware->lock = lock_d3d11_device;
	hardware->unlock = unlock_d3d11_device;
	hardware->lock_ctx = hw->device_lock.Get();
	if (av_hwdevice_ctx_init(hw->hardware_device) < 0) {
		kiki_video_media_d3d11_destroy(hw);
		return -1;
	}

	char error[128] = {};
	if (kiki_video_d3d11_converter_create(d3d11_device, &hw->converter,
		error, sizeof(error)) < 0 || !hw->converter) {
		kiki_video_media_d3d11_destroy(hw);
		return -1;
	}

	*out_hw = hw;
	return 0;
}

extern "C" void kiki_video_media_d3d11_destroy(kiki_video_media_d3d11_t *hw)
{
	if (!hw)
		return;
	kiki_video_d3d11_converter_reset_input_cache(hw->converter);
	av_buffer_unref(&hw->hardware_device);
	kiki_video_d3d11_converter_destroy(hw->converter);
	hw->converter = nullptr;
	hw->staging_nv12.Reset();
	delete hw;
}

extern "C" AVBufferRef *kiki_video_media_d3d11_device_ref(kiki_video_media_d3d11_t *hw)
{
	return (hw && hw->hardware_device) ? av_buffer_ref(hw->hardware_device) : nullptr;
}

extern "C" int kiki_video_media_d3d11_convert_frame(kiki_video_media_d3d11_t *hw,
	const AVFrame *frame, void **out_bgra_texture, void **out_surface_owner,
	void (**out_retain_surface)(void *), void (**out_release_surface)(void *),
	void (**out_discard_surface)(void *), uint64_t *out_surface_id,
	uint32_t *out_width, uint32_t *out_height, uint32_t *out_storage_bytes)
{
	if (out_bgra_texture)
		*out_bgra_texture = nullptr;
	if (out_surface_owner)
		*out_surface_owner = nullptr;
	if (out_retain_surface)
		*out_retain_surface = nullptr;
	if (out_release_surface)
		*out_release_surface = nullptr;
	if (out_discard_surface)
		*out_discard_surface = nullptr;
	if (out_surface_id)
		*out_surface_id = 0;
	if (out_width)
		*out_width = 0;
	if (out_height)
		*out_height = 0;
	if (out_storage_bytes)
		*out_storage_bytes = 0;
	if (!hw || !hw->converter || !frame || !out_bgra_texture ||
		!out_surface_owner || !out_retain_surface || !out_release_surface ||
		!out_discard_surface || !out_surface_id || !out_width || !out_height ||
		!out_storage_bytes || frame->format != AV_PIX_FMT_D3D11 ||
		!frame->data[0] || frame->width <= 0 || frame->height <= 0) {
		return -1;
	}

	/* Fall back to CPU readback + av_frame_apply_cropping when top or left
	 * cropping is present, since the D3D11 converter samples from (0, 0). */
	if (frame->crop_top != 0 || frame->crop_left != 0)
		return -1;
	if (frame->crop_right >= static_cast<size_t>(frame->width) ||
		frame->crop_bottom >= static_cast<size_t>(frame->height))
		return -1;
	uint32_t visible_width = static_cast<uint32_t>(
		static_cast<size_t>(frame->width) - frame->crop_right);
	uint32_t visible_height = static_cast<uint32_t>(
		static_cast<size_t>(frame->height) - frame->crop_bottom);
	if (visible_width == 0 || visible_height == 0 ||
		visible_width > 4096u || visible_height > 2304u) {
		return -1;
	}

	bool is_full_range = frame->color_range == AVCOL_RANGE_JPEG;

	/* Fall back to libswscale for color matrices the D3D11 VideoProcessor
	 * converter does not explicitly represent (e.g. BT.2020, FCC, SMPTE240M). */
	uint32_t color_matrix;
	switch (frame->colorspace) {
	case AVCOL_SPC_BT709:
		color_matrix = KIKI_VIDEO_D3D11_MATRIX_BT709;
		break;
	case AVCOL_SPC_UNSPECIFIED:
	case AVCOL_SPC_BT470BG:
	case AVCOL_SPC_SMPTE170M:
		color_matrix = KIKI_VIDEO_D3D11_MATRIX_BT601;
		break;
	default:
		return -1;
	}

	auto *surface = reinterpret_cast<ID3D11Texture2D *>(frame->data[0]);
	D3D11_TEXTURE2D_DESC desc = {};
	surface->GetDesc(&desc);
	if (desc.Format != DXGI_FORMAT_NV12 ||
		desc.Width < visible_width || desc.Height < visible_height) {
		return -1;
	}
	intptr_t slice_index = reinterpret_cast<intptr_t>(frame->data[1]);
	if (slice_index < 0 || static_cast<UINT>(slice_index) >= desc.ArraySize)
		return -1;

	uint32_t sample_range = is_full_range
		? KIKI_VIDEO_D3D11_RANGE_FULL
		: KIKI_VIDEO_D3D11_RANGE_LIMITED;
	char error[128] = {};
	kiki_video_d3d11_surface_t *pooled_surface = nullptr;
	{
		D3D11MultithreadGuard guard(hw->device_lock.Get());
		if (kiki_video_d3d11_convert_nv12_pooled(hw->converter, surface,
			static_cast<uint32_t>(slice_index), visible_width, visible_height,
			color_matrix, sample_range, &pooled_surface, error, sizeof(error)) < 0 ||
			!pooled_surface) {
			return -1;
		}
	}
	*out_bgra_texture = kiki_video_d3d11_surface_texture(pooled_surface);
	*out_surface_owner = pooled_surface;
	*out_retain_surface = kiki_video_d3d11_surface_retain;
	*out_release_surface = kiki_video_d3d11_surface_release;
	*out_discard_surface = kiki_video_d3d11_surface_discard;
	*out_surface_id = kiki_video_d3d11_surface_id(pooled_surface);
	*out_width = visible_width;
	*out_height = visible_height;
	*out_storage_bytes = visible_width * visible_height * 4u;
	return 0;
}

extern "C" int kiki_video_media_d3d11_download_frame(kiki_video_media_d3d11_t *hw,
	const AVFrame *hw_frame, AVFrame *sw_frame)
{
	if (!hw || !hw->device || !hw->context || !hw->device_lock ||
		!hw_frame || !sw_frame || hw_frame->format != AV_PIX_FMT_D3D11 ||
		!hw_frame->data[0] || hw_frame->width <= 0 || hw_frame->height <= 0) {
		return -1;
	}

	auto *surface = reinterpret_cast<ID3D11Texture2D *>(hw_frame->data[0]);
	D3D11_TEXTURE2D_DESC desc = {};
	surface->GetDesc(&desc);
	if (desc.Format != DXGI_FORMAT_NV12 ||
		desc.Width < static_cast<UINT>(hw_frame->width) ||
		desc.Height < static_cast<UINT>(hw_frame->height)) {
		return -1;
	}
	intptr_t slice_index = reinterpret_cast<intptr_t>(hw_frame->data[1]);
	if (slice_index < 0 || static_cast<UINT>(slice_index) >= desc.ArraySize)
		return -1;

	av_frame_unref(sw_frame);
	sw_frame->format = AV_PIX_FMT_NV12;
	sw_frame->width = hw_frame->width;
	sw_frame->height = hw_frame->height;
	if (av_frame_get_buffer(sw_frame, 0) < 0)
		return -1;

	{
		/* RAII guard guarantees Leave() on every failure or return path. */
		D3D11MultithreadGuard guard(hw->device_lock.Get());
		if (!hw->staging_nv12 || hw->staging_width != desc.Width ||
			hw->staging_height != desc.Height) {
			hw->staging_nv12.Reset();
			hw->staging_width = 0;
			hw->staging_height = 0;
			D3D11_TEXTURE2D_DESC stage_desc = {};
			stage_desc.Width = desc.Width;
			stage_desc.Height = desc.Height;
			stage_desc.MipLevels = 1;
			stage_desc.ArraySize = 1;
			stage_desc.Format = DXGI_FORMAT_NV12;
			stage_desc.SampleDesc.Count = 1;
			stage_desc.Usage = D3D11_USAGE_STAGING;
			stage_desc.CPUAccessFlags = D3D11_CPU_ACCESS_READ;
			if (FAILED(hw->device->CreateTexture2D(&stage_desc, nullptr, &hw->staging_nv12))) {
				av_frame_unref(sw_frame);
				return -1;
			}
			hw->staging_width = desc.Width;
			hw->staging_height = desc.Height;
		}
		hw->context->CopySubresourceRegion(hw->staging_nv12.Get(), 0, 0, 0, 0,
			surface, static_cast<UINT>(slice_index), nullptr);
		D3D11_MAPPED_SUBRESOURCE mapped = {};
		if (FAILED(hw->context->Map(hw->staging_nv12.Get(), 0, D3D11_MAP_READ, 0, &mapped))) {
			av_frame_unref(sw_frame);
			return -1;
		}
		const auto *src_y = static_cast<const uint8_t *>(mapped.pData);
		const auto *src_uv = src_y + static_cast<size_t>(mapped.RowPitch) * desc.Height;
		const size_t copy_w = static_cast<size_t>(hw_frame->width);
		for (int row = 0; row < hw_frame->height; ++row) {
			std::memcpy(sw_frame->data[0] + static_cast<size_t>(row) * sw_frame->linesize[0],
				src_y + static_cast<size_t>(row) * mapped.RowPitch, copy_w);
		}
		const int chroma_h = (hw_frame->height + 1) / 2;
		const size_t chroma_w = static_cast<size_t>((hw_frame->width + 1) & ~1);
		for (int row = 0; row < chroma_h; ++row) {
			std::memcpy(sw_frame->data[1] + static_cast<size_t>(row) * sw_frame->linesize[1],
				src_uv + static_cast<size_t>(row) * mapped.RowPitch, chroma_w);
		}
		hw->context->Unmap(hw->staging_nv12.Get(), 0);
	}

	sw_frame->colorspace = hw_frame->colorspace;
	sw_frame->color_range = hw_frame->color_range;
	sw_frame->crop_top = hw_frame->crop_top;
	sw_frame->crop_bottom = hw_frame->crop_bottom;
	sw_frame->crop_left = hw_frame->crop_left;
	sw_frame->crop_right = hw_frame->crop_right;
	if (av_frame_apply_cropping(sw_frame, AV_FRAME_CROP_UNALIGNED) < 0) {
		av_frame_unref(sw_frame);
		return -1;
	}
	return 0;
}

extern "C" void kiki_video_media_d3d11_release_texture(void *texture)
{
	if (texture)
		static_cast<ID3D11Texture2D *>(texture)->Release();
}
