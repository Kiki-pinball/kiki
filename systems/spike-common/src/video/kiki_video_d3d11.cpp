#define WIN32_LEAN_AND_MEAN
#include <windows.h>

#include "video/kiki_video_d3d11.h"

#include <d3d11.h>
#include <mferror.h>
#include <wrl/client.h>

#include <atomic>
#include <cstdio>
#include <new>

using Microsoft::WRL::ComPtr;

namespace {

constexpr uint32_t kPoolMaxIdleSurfaces = 8u;
constexpr uint32_t kInputViewCacheCapacity = 32u;
constexpr uint32_t kFitterVpCacheCapacity = 4u;
constexpr uint32_t kFitterInputViewCacheCapacity = 8u;

std::atomic<uint64_t> g_next_surface_id{1u};

struct kiki_video_d3d11_pool {
	SRWLOCK lock = SRWLOCK_INIT;
	std::atomic<uint32_t> refs{1u};
	bool destroyed = false;
	uint32_t free_count = 0u;
	kiki_video_d3d11_surface *free_queue[kPoolMaxIdleSurfaces] = {};
};

} // namespace

struct kiki_video_d3d11_surface {
	kiki_video_d3d11_pool *pool = nullptr;
	ComPtr<ID3D11Texture2D> texture;
	ComPtr<ID3D11VideoProcessorOutputView> output_view;
	ComPtr<ID3D11VideoProcessorEnumerator> output_view_enumerator;
	ComPtr<ID3D11RenderTargetView> rtv;
	uint32_t width = 0u;
	uint32_t height = 0u;
	uint64_t surface_id = 0u;
	std::atomic<uint32_t> refs{1u};
	std::atomic<bool> discard_on_release{false};
};

struct kiki_video_d3d11_converter {
	ComPtr<ID3D11Device> device;
	ComPtr<ID3D11DeviceContext> device_context;
	ComPtr<ID3D11VideoDevice> video_device;
	ComPtr<ID3D11VideoContext> video_context;
	ComPtr<ID3D11VideoProcessorEnumerator> processor_enumerator;
	ComPtr<ID3D11VideoProcessor> processor;
	UINT processor_width = 0u;
	UINT processor_height = 0u;
	bool state_configured = false;
	bool supports_nominal_range = false;
	uint32_t state_width = 0u;
	uint32_t state_height = 0u;
	uint32_t state_matrix = 0u;
	uint32_t state_range = 0u;
	ComPtr<ID3D11Texture2D> cached_input_texture;
	ComPtr<ID3D11VideoProcessorInputView> cached_input_views[kInputViewCacheCapacity];
	kiki_video_d3d11_pool *pool = nullptr;
};

struct fitter_input_view_entry {
	ID3D11Texture2D *texture = nullptr;
	uint64_t surface_id = 0u;
	uint64_t last_used = 0u;
	ComPtr<ID3D11VideoProcessorInputView> view;
};

struct fitter_vp_entry {
	uint32_t source_width = 0u;
	uint32_t source_height = 0u;
	uint32_t target_width = 0u;
	uint32_t target_height = 0u;
	uint64_t last_used = 0u;
	ComPtr<ID3D11VideoProcessorEnumerator> enumerator;
	ComPtr<ID3D11VideoProcessor> processor;
	fitter_input_view_entry input_views[kFitterInputViewCacheCapacity];
	uint64_t input_view_clock = 0u;
};

struct kiki_video_d3d11_fitter {
	ComPtr<ID3D11Device> device;
	ComPtr<ID3D11DeviceContext> device_context;
	ComPtr<ID3D11VideoDevice> video_device;
	ComPtr<ID3D11VideoContext> video_context;
	kiki_video_d3d11_pool *pool = nullptr;
	fitter_vp_entry vp_cache[kFitterVpCacheCapacity];
	uint64_t vp_clock = 0u;
};

static void pool_release(kiki_video_d3d11_pool *pool)
{
	if (!pool)
		return;
	if (pool->refs.fetch_sub(1u, std::memory_order_acq_rel) == 1u)
		delete pool;
}

static void pool_destroy(kiki_video_d3d11_pool *pool)
{
	if (!pool)
		return;
	kiki_video_d3d11_surface *to_delete[kPoolMaxIdleSurfaces] = {};
	uint32_t delete_count = 0u;
	AcquireSRWLockExclusive(&pool->lock);
	pool->destroyed = true;
	delete_count = pool->free_count;
	for (uint32_t i = 0u; i < delete_count; ++i) {
		to_delete[i] = pool->free_queue[i];
		pool->free_queue[i] = nullptr;
	}
	pool->free_count = 0u;
	ReleaseSRWLockExclusive(&pool->lock);
	for (uint32_t i = 0u; i < delete_count; ++i) {
		delete to_delete[i];
		pool_release(pool);
	}
	pool_release(pool);
}

static HRESULT pool_acquire_bgra_surface(kiki_video_d3d11_pool *pool,
	ID3D11Device *device, uint32_t width, uint32_t height,
	kiki_video_d3d11_surface **out_surface)
{
	*out_surface = nullptr;
	AcquireSRWLockExclusive(&pool->lock);
	for (uint32_t i = 0u; i < pool->free_count; ++i) {
		kiki_video_d3d11_surface *candidate = pool->free_queue[i];
		if (candidate->width == width && candidate->height == height) {
			for (uint32_t j = i + 1u; j < pool->free_count; ++j)
				pool->free_queue[j - 1u] = pool->free_queue[j];
			pool->free_queue[--pool->free_count] = nullptr;
			ReleaseSRWLockExclusive(&pool->lock);
			candidate->discard_on_release.store(false, std::memory_order_relaxed);
			candidate->refs.store(1u, std::memory_order_relaxed);
			*out_surface = candidate;
			return S_OK;
		}
	}
	ReleaseSRWLockExclusive(&pool->lock);

	D3D11_TEXTURE2D_DESC output_description = {};
	output_description.Width = width;
	output_description.Height = height;
	output_description.MipLevels = 1;
	output_description.ArraySize = 1;
	output_description.Format = DXGI_FORMAT_B8G8R8A8_UNORM;
	output_description.SampleDesc.Count = 1;
	output_description.Usage = D3D11_USAGE_DEFAULT;
	output_description.BindFlags =
		D3D11_BIND_RENDER_TARGET | D3D11_BIND_SHADER_RESOURCE;
	ComPtr<ID3D11Texture2D> texture;
	HRESULT result = device->CreateTexture2D(&output_description, nullptr, &texture);
	if (FAILED(result))
		return result;

	auto *surface = new (std::nothrow) kiki_video_d3d11_surface();
	if (!surface)
		return E_OUTOFMEMORY;
	pool->refs.fetch_add(1u, std::memory_order_relaxed);
	surface->pool = pool;
	surface->texture = texture;
	surface->width = width;
	surface->height = height;
	surface->surface_id = g_next_surface_id.fetch_add(1u, std::memory_order_relaxed);
	if (surface->surface_id == 0u)
		surface->surface_id = g_next_surface_id.fetch_add(1u, std::memory_order_relaxed);
	surface->refs.store(1u, std::memory_order_relaxed);
	*out_surface = surface;
	return S_OK;
}

static HRESULT ensure_surface_output_view(kiki_video_d3d11_surface *surface,
	ID3D11VideoDevice *video_device,
	ID3D11VideoProcessorEnumerator *enumerator)
{
	if (surface->output_view && surface->output_view_enumerator.Get() == enumerator)
		return S_OK;
	surface->output_view.Reset();
	surface->output_view_enumerator.Reset();
	D3D11_VIDEO_PROCESSOR_OUTPUT_VIEW_DESC output_view_description = {};
	output_view_description.ViewDimension = D3D11_VPOV_DIMENSION_TEXTURE2D;
	output_view_description.Texture2D.MipSlice = 0;
	HRESULT result = video_device->CreateVideoProcessorOutputView(
		surface->texture.Get(), enumerator, &output_view_description,
		&surface->output_view);
	if (FAILED(result))
		return result;
	surface->output_view_enumerator = enumerator;
	return S_OK;
}

extern "C" void *kiki_video_d3d11_surface_texture(
	const kiki_video_d3d11_surface_t *surface)
{
	return surface ? surface->texture.Get() : nullptr;
}

extern "C" uint64_t kiki_video_d3d11_surface_id(
	const kiki_video_d3d11_surface_t *surface)
{
	return surface ? surface->surface_id : 0u;
}

extern "C" void kiki_video_d3d11_surface_retain(void *surface_ptr)
{
	auto *surface = static_cast<kiki_video_d3d11_surface *>(surface_ptr);
	if (!surface)
		return;
	surface->refs.fetch_add(1u, std::memory_order_relaxed);
}

extern "C" void kiki_video_d3d11_surface_release(void *surface_ptr)
{
	auto *surface = static_cast<kiki_video_d3d11_surface *>(surface_ptr);
	if (!surface)
		return;
	if (surface->refs.fetch_sub(1u, std::memory_order_acq_rel) != 1u)
		return;
	kiki_video_d3d11_pool *pool = surface->pool;
	kiki_video_d3d11_surface *to_delete = nullptr;
	AcquireSRWLockExclusive(&pool->lock);
	if (pool->destroyed ||
		surface->discard_on_release.load(std::memory_order_acquire)) {
		to_delete = surface;
	} else {
		if (pool->free_count >= kPoolMaxIdleSurfaces) {
			to_delete = pool->free_queue[0];
			for (uint32_t i = 1u; i < pool->free_count; ++i)
				pool->free_queue[i - 1u] = pool->free_queue[i];
			--pool->free_count;
		}
		pool->free_queue[pool->free_count++] = surface;
	}
	ReleaseSRWLockExclusive(&pool->lock);
	if (to_delete) {
		delete to_delete;
		pool_release(pool);
	}
}

extern "C" void kiki_video_d3d11_surface_discard(void *surface_ptr)
{
	auto *surface = static_cast<kiki_video_d3d11_surface *>(surface_ptr);
	if (!surface)
		return;
	surface->discard_on_release.store(true, std::memory_order_release);
	kiki_video_d3d11_surface_release(surface_ptr);
}

static int32_t conversion_result(HRESULT result, const char *operation,
	char *error, size_t error_bytes)
{
	if (error && error_bytes) {
		if (FAILED(result))
			(void)std::snprintf(error, error_bytes, "%s failed (0x%08lx)",
				operation, static_cast<unsigned long>(result));
		else
			error[0] = '\0';
		error[error_bytes - 1] = '\0';
	}
	return static_cast<int32_t>(result);
}

static void clear_converter_input_cache(kiki_video_d3d11_converter_t *converter)
{
	if (!converter)
		return;
	for (uint32_t i = 0u; i < kInputViewCacheCapacity; ++i)
		converter->cached_input_views[i].Reset();
	converter->cached_input_texture.Reset();
}

extern "C" void kiki_video_d3d11_converter_reset_input_cache(
	kiki_video_d3d11_converter_t *converter)
{
	clear_converter_input_cache(converter);
}

extern "C" int32_t kiki_video_d3d11_converter_create(void *device,
	kiki_video_d3d11_converter_t **out_converter, char *error, size_t error_bytes)
{
	if (out_converter)
		*out_converter = nullptr;
	if (!device || !out_converter)
		return conversion_result(E_INVALIDARG, "D3D11 converter arguments", error, error_bytes);
	auto *converter = new (std::nothrow) kiki_video_d3d11_converter_t();
	if (!converter)
		return conversion_result(E_OUTOFMEMORY, "allocating D3D11 converter", error, error_bytes);
	converter->pool = new (std::nothrow) kiki_video_d3d11_pool();
	if (!converter->pool) {
		delete converter;
		return conversion_result(E_OUTOFMEMORY, "allocating D3D11 surface pool", error, error_bytes);
	}
	converter->device = static_cast<ID3D11Device *>(device);
	converter->device->GetImmediateContext(&converter->device_context);
	HRESULT result = converter->device.As(&converter->video_device);
	if (SUCCEEDED(result))
		result = converter->device_context.As(&converter->video_context);
	if (FAILED(result)) {
		pool_destroy(converter->pool);
		delete converter;
		return conversion_result(result, "querying D3D11 video interfaces", error, error_bytes);
	}
	*out_converter = converter;
	return conversion_result(S_OK, "creating D3D11 converter", error, error_bytes);
}

extern "C" void kiki_video_d3d11_converter_destroy(kiki_video_d3d11_converter_t *converter)
{
	if (!converter)
		return;
	clear_converter_input_cache(converter);
	pool_destroy(converter->pool);
	converter->pool = nullptr;
	delete converter;
}

static HRESULT ensure_video_processor(kiki_video_d3d11_converter_t *converter,
	UINT width, UINT height)
{
	if (converter->processor && converter->processor_enumerator &&
		converter->processor_width == width && converter->processor_height == height)
		return S_OK;
	clear_converter_input_cache(converter);
	converter->processor.Reset();
	converter->processor_enumerator.Reset();
	converter->processor_width = 0u;
	converter->processor_height = 0u;
	converter->state_configured = false;
	converter->supports_nominal_range = false;
	D3D11_VIDEO_PROCESSOR_CONTENT_DESC content = {};
	content.InputFrameFormat = D3D11_VIDEO_FRAME_FORMAT_PROGRESSIVE;
	content.InputFrameRate.Numerator = 60;
	content.InputFrameRate.Denominator = 1;
	content.InputWidth = width;
	content.InputHeight = height;
	content.OutputFrameRate.Numerator = 60;
	content.OutputFrameRate.Denominator = 1;
	content.OutputWidth = width;
	content.OutputHeight = height;
	content.Usage = D3D11_VIDEO_USAGE_PLAYBACK_NORMAL;
	HRESULT result = converter->video_device->CreateVideoProcessorEnumerator(
		&content, &converter->processor_enumerator);
	if (FAILED(result))
		return result;
	UINT input_support = 0;
	UINT output_support = 0;
	result = converter->processor_enumerator->CheckVideoProcessorFormat(DXGI_FORMAT_NV12, &input_support);
	if (FAILED(result) || (input_support & D3D11_VIDEO_PROCESSOR_FORMAT_SUPPORT_INPUT) == 0)
		return FAILED(result) ? result : MF_E_UNSUPPORTED_D3D_TYPE;
	result = converter->processor_enumerator->CheckVideoProcessorFormat(DXGI_FORMAT_B8G8R8A8_UNORM, &output_support);
	if (FAILED(result) || (output_support & D3D11_VIDEO_PROCESSOR_FORMAT_SUPPORT_OUTPUT) == 0)
		return FAILED(result) ? result : MF_E_UNSUPPORTED_D3D_TYPE;
	D3D11_VIDEO_PROCESSOR_CAPS caps = {};
	result = converter->processor_enumerator->GetVideoProcessorCaps(&caps);
	if (FAILED(result))
		return result;
	result = converter->video_device->CreateVideoProcessor(
		converter->processor_enumerator.Get(), 0, &converter->processor);
	if (FAILED(result))
		return result;
	converter->processor_width = width;
	converter->processor_height = height;
	converter->supports_nominal_range =
		(caps.DeviceCaps & D3D11_VIDEO_PROCESSOR_DEVICE_CAPS_NOMINAL_RANGE) != 0;
	return S_OK;
}

static HRESULT acquire_input_view(kiki_video_d3d11_converter_t *converter,
	ID3D11Texture2D *texture, const D3D11_TEXTURE2D_DESC &input_description,
	uint32_t input_array_slice, ComPtr<ID3D11VideoProcessorInputView> *out_transient,
	ID3D11VideoProcessorInputView **out_view)
{
	*out_view = nullptr;
	if (input_description.ArraySize > 1u && input_array_slice < kInputViewCacheCapacity) {
		if (converter->cached_input_texture.Get() != texture) {
			clear_converter_input_cache(converter);
			converter->cached_input_texture = texture;
		}
		if (!converter->cached_input_views[input_array_slice]) {
			D3D11_VIDEO_PROCESSOR_INPUT_VIEW_DESC input_view_description = {};
			input_view_description.FourCC = 0;
			input_view_description.ViewDimension = D3D11_VPIV_DIMENSION_TEXTURE2D;
			input_view_description.Texture2D.MipSlice = 0;
			input_view_description.Texture2D.ArraySlice = input_array_slice;
			HRESULT result = converter->video_device->CreateVideoProcessorInputView(
				texture, converter->processor_enumerator.Get(),
				&input_view_description,
				&converter->cached_input_views[input_array_slice]);
			if (FAILED(result))
				return result;
		}
		*out_view = converter->cached_input_views[input_array_slice].Get();
		return S_OK;
	}
	D3D11_VIDEO_PROCESSOR_INPUT_VIEW_DESC input_view_description = {};
	input_view_description.FourCC = 0;
	input_view_description.ViewDimension = D3D11_VPIV_DIMENSION_TEXTURE2D;
	input_view_description.Texture2D.MipSlice = 0;
	input_view_description.Texture2D.ArraySlice = input_array_slice;
	HRESULT result = converter->video_device->CreateVideoProcessorInputView(
		texture, converter->processor_enumerator.Get(),
		&input_view_description, out_transient->GetAddressOf());
	if (FAILED(result))
		return result;
	*out_view = out_transient->Get();
	return S_OK;
}

static void configure_processor_state(kiki_video_d3d11_converter_t *converter,
	uint32_t display_width, uint32_t display_height,
	uint32_t color_matrix, uint32_t sample_range)
{
	if (converter->state_configured &&
		converter->state_width == display_width &&
		converter->state_height == display_height &&
		converter->state_matrix == color_matrix &&
		converter->state_range == sample_range)
		return;
	RECT rectangle = {0, 0, static_cast<LONG>(display_width), static_cast<LONG>(display_height)};
	converter->video_context->VideoProcessorSetOutputTargetRect(converter->processor.Get(), TRUE, &rectangle);
	converter->video_context->VideoProcessorSetStreamSourceRect(converter->processor.Get(), 0, TRUE, &rectangle);
	converter->video_context->VideoProcessorSetStreamDestRect(converter->processor.Get(), 0, TRUE, &rectangle);
	converter->video_context->VideoProcessorSetStreamFrameFormat(converter->processor.Get(), 0,
		D3D11_VIDEO_FRAME_FORMAT_PROGRESSIVE);
	converter->video_context->VideoProcessorSetStreamAutoProcessingMode(converter->processor.Get(), 0, FALSE);
	D3D11_VIDEO_PROCESSOR_COLOR_SPACE input_color = {};
	input_color.YCbCr_Matrix = color_matrix == KIKI_VIDEO_D3D11_MATRIX_BT709 ? 1u : 0u;
	input_color.Nominal_Range = sample_range == KIKI_VIDEO_D3D11_RANGE_FULL
		? D3D11_VIDEO_PROCESSOR_NOMINAL_RANGE_0_255 : D3D11_VIDEO_PROCESSOR_NOMINAL_RANGE_16_235;
	D3D11_VIDEO_PROCESSOR_COLOR_SPACE output_color = {};
	output_color.RGB_Range = 0;
	output_color.Nominal_Range = D3D11_VIDEO_PROCESSOR_NOMINAL_RANGE_0_255;
	converter->video_context->VideoProcessorSetStreamColorSpace(converter->processor.Get(), 0, &input_color);
	converter->video_context->VideoProcessorSetOutputColorSpace(converter->processor.Get(), &output_color);
	converter->state_configured = true;
	converter->state_width = display_width;
	converter->state_height = display_height;
	converter->state_matrix = color_matrix;
	converter->state_range = sample_range;
}

extern "C" int32_t kiki_video_d3d11_convert_nv12_pooled(
	kiki_video_d3d11_converter_t *converter,
	void *input_texture, uint32_t input_array_slice,
	uint32_t display_width, uint32_t display_height,
	uint32_t color_matrix, uint32_t sample_range,
	kiki_video_d3d11_surface_t **out_surface, char *error, size_t error_bytes)
{
	if (out_surface)
		*out_surface = nullptr;
	if (!converter || !input_texture || !out_surface ||
		!display_width || !display_height || display_width > 4096 || display_height > 2304 ||
		color_matrix > KIKI_VIDEO_D3D11_MATRIX_BT709 || sample_range > KIKI_VIDEO_D3D11_RANGE_FULL)
		return conversion_result(E_INVALIDARG, "D3D11 conversion arguments", error, error_bytes);
	auto *texture = static_cast<ID3D11Texture2D *>(input_texture);
	D3D11_TEXTURE2D_DESC input_description = {};
	texture->GetDesc(&input_description);
	if (input_description.Format != DXGI_FORMAT_NV12 ||
		display_width > input_description.Width || display_height > input_description.Height ||
		input_array_slice >= input_description.ArraySize)
		return conversion_result(MF_E_INVALIDMEDIATYPE, "D3D11 NV12 texture", error, error_bytes);
	HRESULT result = ensure_video_processor(converter, display_width, display_height);
	if (FAILED(result))
		return conversion_result(result, "creating D3D11 video processor", error, error_bytes);
	if (sample_range == KIKI_VIDEO_D3D11_RANGE_FULL && !converter->supports_nominal_range)
		return conversion_result(MF_E_UNSUPPORTED_D3D_TYPE,
			"D3D11 nominal range capability", error, error_bytes);

	kiki_video_d3d11_surface *surface = nullptr;
	result = pool_acquire_bgra_surface(converter->pool, converter->device.Get(),
		display_width, display_height, &surface);
	if (FAILED(result))
		return conversion_result(result, "acquiring D3D11 BGRA surface", error, error_bytes);

	ComPtr<ID3D11VideoProcessorInputView> transient_input_view;
	ID3D11VideoProcessorInputView *input_view = nullptr;
	result = acquire_input_view(converter, texture, input_description, input_array_slice,
		&transient_input_view, &input_view);
	if (FAILED(result)) {
		kiki_video_d3d11_surface_release(surface);
		return conversion_result(result, "creating D3D11 input view", error, error_bytes);
	}
	result = ensure_surface_output_view(surface, converter->video_device.Get(),
		converter->processor_enumerator.Get());
	if (FAILED(result)) {
		kiki_video_d3d11_surface_release(surface);
		return conversion_result(result, "creating D3D11 output view", error, error_bytes);
	}
	configure_processor_state(converter, display_width, display_height,
		color_matrix, sample_range);
	D3D11_VIDEO_PROCESSOR_STREAM stream = {};
	stream.Enable = TRUE;
	stream.pInputSurface = input_view;
	result = converter->video_context->VideoProcessorBlt(
		converter->processor.Get(), surface->output_view.Get(), 0, 1, &stream);
	if (FAILED(result)) {
		kiki_video_d3d11_surface_release(surface);
		return conversion_result(result, "converting D3D11 video frame", error, error_bytes);
	}
	*out_surface = surface;
	return conversion_result(S_OK, "converting D3D11 video frame", error, error_bytes);
}

extern "C" int32_t kiki_video_d3d11_convert_nv12(kiki_video_d3d11_converter_t *converter,
	void *input_texture, uint32_t input_array_slice,
	uint32_t display_width, uint32_t display_height,
	uint32_t color_matrix, uint32_t sample_range,
	void **out_bgra_texture, char *error, size_t error_bytes)
{
	if (out_bgra_texture)
		*out_bgra_texture = nullptr;
	if (!converter || !input_texture || !out_bgra_texture ||
		!display_width || !display_height || display_width > 4096 || display_height > 2304 ||
		color_matrix > KIKI_VIDEO_D3D11_MATRIX_BT709 || sample_range > KIKI_VIDEO_D3D11_RANGE_FULL)
		return conversion_result(E_INVALIDARG, "D3D11 conversion arguments", error, error_bytes);
	auto *texture = static_cast<ID3D11Texture2D *>(input_texture);
	D3D11_TEXTURE2D_DESC input_description = {};
	texture->GetDesc(&input_description);
	if (input_description.Format != DXGI_FORMAT_NV12 ||
		display_width > input_description.Width || display_height > input_description.Height ||
		input_array_slice >= input_description.ArraySize)
		return conversion_result(MF_E_INVALIDMEDIATYPE, "D3D11 NV12 texture", error, error_bytes);
	HRESULT result = ensure_video_processor(converter, display_width, display_height);
	if (FAILED(result))
		return conversion_result(result, "creating D3D11 video processor", error, error_bytes);
	if (sample_range == KIKI_VIDEO_D3D11_RANGE_FULL && !converter->supports_nominal_range)
		return conversion_result(MF_E_UNSUPPORTED_D3D_TYPE,
			"D3D11 nominal range capability", error, error_bytes);

	D3D11_TEXTURE2D_DESC output_description = {};
	output_description.Width = display_width;
	output_description.Height = display_height;
	output_description.MipLevels = 1;
	output_description.ArraySize = 1;
	output_description.Format = DXGI_FORMAT_B8G8R8A8_UNORM;
	output_description.SampleDesc.Count = 1;
	output_description.Usage = D3D11_USAGE_DEFAULT;
	output_description.BindFlags = D3D11_BIND_RENDER_TARGET | D3D11_BIND_SHADER_RESOURCE;
	ComPtr<ID3D11Texture2D> output_texture;
	result = converter->device->CreateTexture2D(&output_description, nullptr, &output_texture);
	if (FAILED(result))
		return conversion_result(result, "creating D3D11 BGRA texture", error, error_bytes);

	ComPtr<ID3D11VideoProcessorInputView> transient_input_view;
	ID3D11VideoProcessorInputView *input_view = nullptr;
	result = acquire_input_view(converter, texture, input_description, input_array_slice,
		&transient_input_view, &input_view);
	if (FAILED(result))
		return conversion_result(result, "creating D3D11 input view", error, error_bytes);

	D3D11_VIDEO_PROCESSOR_OUTPUT_VIEW_DESC output_view_description = {};
	output_view_description.ViewDimension = D3D11_VPOV_DIMENSION_TEXTURE2D;
	output_view_description.Texture2D.MipSlice = 0;
	ComPtr<ID3D11VideoProcessorOutputView> output_view;
	result = converter->video_device->CreateVideoProcessorOutputView(output_texture.Get(),
		converter->processor_enumerator.Get(), &output_view_description, &output_view);
	if (FAILED(result))
		return conversion_result(result, "creating D3D11 output view", error, error_bytes);

	configure_processor_state(converter, display_width, display_height,
		color_matrix, sample_range);
	D3D11_VIDEO_PROCESSOR_STREAM stream = {};
	stream.Enable = TRUE;
	stream.pInputSurface = input_view;
	result = converter->video_context->VideoProcessorBlt(converter->processor.Get(), output_view.Get(), 0, 1, &stream);
	if (FAILED(result))
		return conversion_result(result, "converting D3D11 video frame", error, error_bytes);
	*out_bgra_texture = output_texture.Detach();
	return conversion_result(S_OK, "converting D3D11 video frame", error, error_bytes);
}

extern "C" int32_t kiki_video_d3d11_fitter_create(void *device,
	kiki_video_d3d11_fitter_t **out_fitter)
{
	if (out_fitter)
		*out_fitter = nullptr;
	if (!device || !out_fitter)
		return static_cast<int32_t>(E_INVALIDARG);
	auto *fitter = new (std::nothrow) kiki_video_d3d11_fitter_t();
	if (!fitter)
		return static_cast<int32_t>(E_OUTOFMEMORY);
	fitter->pool = new (std::nothrow) kiki_video_d3d11_pool();
	if (!fitter->pool) {
		delete fitter;
		return static_cast<int32_t>(E_OUTOFMEMORY);
	}
	fitter->device = static_cast<ID3D11Device *>(device);
	fitter->device->GetImmediateContext(&fitter->device_context);
	HRESULT result = fitter->device.As(&fitter->video_device);
	if (SUCCEEDED(result))
		result = fitter->device_context.As(&fitter->video_context);
	if (FAILED(result)) {
		pool_destroy(fitter->pool);
		delete fitter;
		return static_cast<int32_t>(result);
	}
	*out_fitter = fitter;
	return static_cast<int32_t>(S_OK);
}

extern "C" void kiki_video_d3d11_fitter_destroy(kiki_video_d3d11_fitter_t *fitter)
{
	if (!fitter)
		return;
	pool_destroy(fitter->pool);
	fitter->pool = nullptr;
	delete fitter;
}

static HRESULT create_bgra_fit_processor(ID3D11VideoDevice *video_device,
	ID3D11VideoContext *video_context,
	uint32_t source_width, uint32_t source_height,
	uint32_t target_width, uint32_t target_height,
	ComPtr<ID3D11VideoProcessorEnumerator> *out_enumerator,
	ComPtr<ID3D11VideoProcessor> *out_processor)
{
	D3D11_VIDEO_PROCESSOR_CONTENT_DESC content = {};
	content.InputFrameFormat = D3D11_VIDEO_FRAME_FORMAT_PROGRESSIVE;
	content.InputFrameRate.Numerator = 60;
	content.InputFrameRate.Denominator = 1;
	content.InputWidth = source_width;
	content.InputHeight = source_height;
	content.OutputFrameRate.Numerator = 60;
	content.OutputFrameRate.Denominator = 1;
	content.OutputWidth = target_width;
	content.OutputHeight = target_height;
	content.Usage = D3D11_VIDEO_USAGE_PLAYBACK_NORMAL;

	ComPtr<ID3D11VideoProcessorEnumerator> enumerator;
	HRESULT result = video_device->CreateVideoProcessorEnumerator(
		&content, &enumerator);
	UINT input_support = 0u;
	UINT output_support = 0u;
	if (SUCCEEDED(result))
		result = enumerator->CheckVideoProcessorFormat(
			DXGI_FORMAT_B8G8R8A8_UNORM, &input_support);
	if (SUCCEEDED(result))
		result = enumerator->CheckVideoProcessorFormat(
			DXGI_FORMAT_B8G8R8A8_UNORM, &output_support);
	if (FAILED(result) ||
		(input_support & D3D11_VIDEO_PROCESSOR_FORMAT_SUPPORT_INPUT) == 0u ||
		(output_support & D3D11_VIDEO_PROCESSOR_FORMAT_SUPPORT_OUTPUT) == 0u)
		return FAILED(result) ? result : MF_E_UNSUPPORTED_D3D_TYPE;

	ComPtr<ID3D11VideoProcessor> processor;
	result = video_device->CreateVideoProcessor(
		enumerator.Get(), 0u, &processor);
	if (FAILED(result))
		return result;

	RECT source_rectangle = {0, 0, static_cast<LONG>(source_width),
		static_cast<LONG>(source_height)};
	RECT target_rectangle = {0, 0, static_cast<LONG>(target_width),
		static_cast<LONG>(target_height)};
	video_context->VideoProcessorSetOutputTargetRect(
		processor.Get(), TRUE, &target_rectangle);
	video_context->VideoProcessorSetStreamSourceRect(
		processor.Get(), 0u, TRUE, &source_rectangle);
	video_context->VideoProcessorSetStreamDestRect(
		processor.Get(), 0u, TRUE, &target_rectangle);
	video_context->VideoProcessorSetStreamFrameFormat(
		processor.Get(), 0u, D3D11_VIDEO_FRAME_FORMAT_PROGRESSIVE);
	video_context->VideoProcessorSetStreamAutoProcessingMode(
		processor.Get(), 0u, FALSE);
	D3D11_VIDEO_PROCESSOR_COLOR_SPACE color = {};
	color.Nominal_Range = D3D11_VIDEO_PROCESSOR_NOMINAL_RANGE_0_255;
	video_context->VideoProcessorSetStreamColorSpace(
		processor.Get(), 0u, &color);
	video_context->VideoProcessorSetOutputColorSpace(
		processor.Get(), &color);

	*out_enumerator = enumerator;
	*out_processor = processor;
	return S_OK;
}

static void pad_bgra_subresource(ID3D11DeviceContext *device_context,
	ID3D11Texture2D *source, ID3D11Texture2D *target,
	ID3D11RenderTargetView *target_rtv,
	uint32_t source_width, uint32_t source_height)
{
	const FLOAT clear_color[4] = {0.0f, 0.0f, 0.0f, 0.0f};
	device_context->ClearRenderTargetView(target_rtv, clear_color);
	D3D11_BOX source_box = {0u, 0u, 0u, source_width, source_height, 1u};
	device_context->CopySubresourceRegion(
		target, 0u, 0u, 0u, 0u, source, 0u, &source_box);
}

static HRESULT validate_bgra_fit_args(void *source_texture,
	uint32_t source_width, uint32_t source_height,
	uint32_t target_width, uint32_t target_height,
	ID3D11Texture2D **out_source)
{
	if (!source_texture || source_width == 0u || source_height == 0u ||
		target_width == 0u || target_height == 0u ||
		target_width > 4096u || target_height > 2304u)
		return E_INVALIDARG;
	auto *source = static_cast<ID3D11Texture2D *>(source_texture);
	D3D11_TEXTURE2D_DESC source_description = {};
	source->GetDesc(&source_description);
	if (source_description.Format != DXGI_FORMAT_B8G8R8A8_UNORM ||
		source_description.Width < source_width ||
		source_description.Height < source_height)
		return MF_E_INVALIDMEDIATYPE;
	*out_source = source;
	return S_OK;
}

static HRESULT ensure_fitter_vp(kiki_video_d3d11_fitter_t *fitter,
	uint32_t source_width, uint32_t source_height,
	uint32_t target_width, uint32_t target_height,
	fitter_vp_entry **out_entry)
{
	*out_entry = nullptr;
	uint32_t victim = 0u;
	uint64_t oldest_used = UINT64_MAX;
	for (uint32_t i = 0u; i < kFitterVpCacheCapacity; ++i) {
		fitter_vp_entry &e = fitter->vp_cache[i];
		if (e.processor && e.enumerator &&
			e.source_width == source_width && e.source_height == source_height &&
			e.target_width == target_width && e.target_height == target_height) {
			e.last_used = ++fitter->vp_clock;
			*out_entry = &e;
			return S_OK;
		}
		if (!e.processor) {
			victim = i;
			oldest_used = 0u;
		} else if (e.last_used < oldest_used) {
			oldest_used = e.last_used;
			victim = i;
		}
	}

	ComPtr<ID3D11VideoProcessorEnumerator> enumerator;
	ComPtr<ID3D11VideoProcessor> processor;
	HRESULT result = create_bgra_fit_processor(fitter->video_device.Get(),
		fitter->video_context.Get(), source_width, source_height,
		target_width, target_height, &enumerator, &processor);
	if (FAILED(result))
		return result;

	fitter_vp_entry &slot = fitter->vp_cache[victim];
	for (uint32_t i = 0u; i < kFitterInputViewCacheCapacity; ++i) {
		slot.input_views[i].view.Reset();
		slot.input_views[i].texture = nullptr;
		slot.input_views[i].surface_id = 0u;
		slot.input_views[i].last_used = 0u;
	}
	slot.input_view_clock = 0u;
	slot.source_width = source_width;
	slot.source_height = source_height;
	slot.target_width = target_width;
	slot.target_height = target_height;
	slot.last_used = ++fitter->vp_clock;
	slot.enumerator = enumerator;
	slot.processor = processor;
	*out_entry = &slot;
	return S_OK;
}

static HRESULT acquire_fitter_input_view(kiki_video_d3d11_fitter_t *fitter,
	fitter_vp_entry *vp, ID3D11Texture2D *source, uint64_t source_surface_id,
	ComPtr<ID3D11VideoProcessorInputView> *out_transient,
	ID3D11VideoProcessorInputView **out_view)
{
	*out_view = nullptr;
	if (source_surface_id != 0u) {
		uint32_t victim = 0u;
		uint64_t oldest_used = UINT64_MAX;
		for (uint32_t i = 0u; i < kFitterInputViewCacheCapacity; ++i) {
			fitter_input_view_entry &e = vp->input_views[i];
			if (e.view && e.surface_id == source_surface_id && e.texture == source) {
				e.last_used = ++vp->input_view_clock;
				*out_view = e.view.Get();
				return S_OK;
			}
			if (!e.view) {
				victim = i;
				oldest_used = 0u;
			} else if (e.last_used < oldest_used) {
				oldest_used = e.last_used;
				victim = i;
			}
		}
		D3D11_VIDEO_PROCESSOR_INPUT_VIEW_DESC input_description = {};
		input_description.ViewDimension = D3D11_VPIV_DIMENSION_TEXTURE2D;
		input_description.Texture2D.MipSlice = 0u;
		input_description.Texture2D.ArraySlice = 0u;
		ComPtr<ID3D11VideoProcessorInputView> view;
		HRESULT result = fitter->video_device->CreateVideoProcessorInputView(
			source, vp->enumerator.Get(), &input_description, &view);
		if (FAILED(result))
			return result;
		fitter_input_view_entry &slot = vp->input_views[victim];
		slot.view = view;
		slot.texture = source;
		slot.surface_id = source_surface_id;
		slot.last_used = ++vp->input_view_clock;
		*out_view = slot.view.Get();
		return S_OK;
	}
	D3D11_VIDEO_PROCESSOR_INPUT_VIEW_DESC input_description = {};
	input_description.ViewDimension = D3D11_VPIV_DIMENSION_TEXTURE2D;
	input_description.Texture2D.MipSlice = 0u;
	input_description.Texture2D.ArraySlice = 0u;
	HRESULT result = fitter->video_device->CreateVideoProcessorInputView(
		source, vp->enumerator.Get(), &input_description,
		out_transient->GetAddressOf());
	if (FAILED(result))
		return result;
	*out_view = out_transient->Get();
	return S_OK;
}

extern "C" int32_t kiki_video_d3d11_fitter_fit_bgra_pooled(
	kiki_video_d3d11_fitter_t *fitter,
	void *source_texture,
	uint64_t source_surface_id,
	uint32_t source_width, uint32_t source_height,
	uint32_t target_width, uint32_t target_height,
	kiki_video_d3d11_surface_t **out_surface)
{
	if (out_surface)
		*out_surface = nullptr;
	if (!fitter || !out_surface)
		return static_cast<int32_t>(E_INVALIDARG);

	ID3D11Texture2D *source = nullptr;
	HRESULT result = validate_bgra_fit_args(source_texture, source_width,
		source_height, target_width, target_height, &source);
	if (FAILED(result))
		return static_cast<int32_t>(result);

	kiki_video_d3d11_surface *surface = nullptr;
	result = pool_acquire_bgra_surface(fitter->pool, fitter->device.Get(),
		target_width, target_height, &surface);
	if (FAILED(result))
		return static_cast<int32_t>(result);

	if (source_width < target_width && source_height == target_height) {
		if (!surface->rtv) {
			result = fitter->device->CreateRenderTargetView(
				surface->texture.Get(), nullptr, &surface->rtv);
			if (FAILED(result)) {
				kiki_video_d3d11_surface_release(surface);
				return static_cast<int32_t>(result);
			}
		}
		pad_bgra_subresource(fitter->device_context.Get(), source,
			surface->texture.Get(), surface->rtv.Get(),
			source_width, source_height);
	} else {
		fitter_vp_entry *vp = nullptr;
		result = ensure_fitter_vp(fitter, source_width, source_height,
			target_width, target_height, &vp);
		if (FAILED(result)) {
			kiki_video_d3d11_surface_release(surface);
			return static_cast<int32_t>(result);
		}
		ComPtr<ID3D11VideoProcessorInputView> transient_input_view;
		ID3D11VideoProcessorInputView *input_view = nullptr;
		result = acquire_fitter_input_view(fitter, vp, source, source_surface_id,
			&transient_input_view, &input_view);
		if (FAILED(result)) {
			kiki_video_d3d11_surface_release(surface);
			return static_cast<int32_t>(result);
		}
		result = ensure_surface_output_view(surface, fitter->video_device.Get(),
			vp->enumerator.Get());
		if (FAILED(result)) {
			kiki_video_d3d11_surface_release(surface);
			return static_cast<int32_t>(result);
		}
		D3D11_VIDEO_PROCESSOR_STREAM stream = {};
		stream.Enable = TRUE;
		stream.pInputSurface = input_view;
		result = fitter->video_context->VideoProcessorBlt(
			vp->processor.Get(), surface->output_view.Get(), 0u, 1u, &stream);
		if (FAILED(result)) {
			kiki_video_d3d11_surface_release(surface);
			return static_cast<int32_t>(result);
		}
	}
	*out_surface = surface;
	return static_cast<int32_t>(S_OK);
}

extern "C" int32_t kiki_video_d3d11_fit_bgra(void *device_ptr,
	void *source_texture,
	uint32_t source_width, uint32_t source_height,
	uint32_t target_width, uint32_t target_height,
	void **out_bgra_texture)
{
	if (out_bgra_texture)
		*out_bgra_texture = nullptr;
	if (!device_ptr || !out_bgra_texture)
		return static_cast<int32_t>(E_INVALIDARG);

	ID3D11Texture2D *source = nullptr;
	HRESULT result = validate_bgra_fit_args(source_texture, source_width,
		source_height, target_width, target_height, &source);
	if (FAILED(result))
		return static_cast<int32_t>(result);

	auto *device = static_cast<ID3D11Device *>(device_ptr);
	D3D11_TEXTURE2D_DESC target_description = {};
	target_description.Width = target_width;
	target_description.Height = target_height;
	target_description.MipLevels = 1u;
	target_description.ArraySize = 1u;
	target_description.Format = DXGI_FORMAT_B8G8R8A8_UNORM;
	target_description.SampleDesc.Count = 1u;
	target_description.Usage = D3D11_USAGE_DEFAULT;
	target_description.BindFlags =
		D3D11_BIND_RENDER_TARGET | D3D11_BIND_SHADER_RESOURCE;
	ComPtr<ID3D11Texture2D> target;
	result = device->CreateTexture2D(&target_description, nullptr, &target);
	if (FAILED(result))
		return static_cast<int32_t>(result);

	ComPtr<ID3D11DeviceContext> device_context;
	device->GetImmediateContext(&device_context);
	if (source_width < target_width && source_height == target_height) {
		ComPtr<ID3D11RenderTargetView> target_rtv;
		result = device->CreateRenderTargetView(target.Get(), nullptr, &target_rtv);
		if (FAILED(result))
			return static_cast<int32_t>(result);
		pad_bgra_subresource(device_context.Get(), source, target.Get(),
			target_rtv.Get(), source_width, source_height);
	} else {
		ComPtr<ID3D11VideoDevice> video_device;
		ComPtr<ID3D11VideoContext> video_context;
		result = device->QueryInterface(IID_PPV_ARGS(&video_device));
		if (SUCCEEDED(result))
			result = device_context.As(&video_context);
		if (FAILED(result))
			return static_cast<int32_t>(result);
		ComPtr<ID3D11VideoProcessorEnumerator> enumerator;
		ComPtr<ID3D11VideoProcessor> processor;
		result = create_bgra_fit_processor(video_device.Get(),
			video_context.Get(), source_width, source_height,
			target_width, target_height, &enumerator, &processor);
		if (FAILED(result))
			return static_cast<int32_t>(result);
		D3D11_VIDEO_PROCESSOR_INPUT_VIEW_DESC input_description = {};
		input_description.ViewDimension = D3D11_VPIV_DIMENSION_TEXTURE2D;
		input_description.Texture2D.MipSlice = 0u;
		input_description.Texture2D.ArraySlice = 0u;
		ComPtr<ID3D11VideoProcessorInputView> input_view;
		result = video_device->CreateVideoProcessorInputView(
			source, enumerator.Get(), &input_description, &input_view);
		if (FAILED(result))
			return static_cast<int32_t>(result);
		D3D11_VIDEO_PROCESSOR_OUTPUT_VIEW_DESC output_description = {};
		output_description.ViewDimension = D3D11_VPOV_DIMENSION_TEXTURE2D;
		output_description.Texture2D.MipSlice = 0u;
		ComPtr<ID3D11VideoProcessorOutputView> output_view;
		result = video_device->CreateVideoProcessorOutputView(
			target.Get(), enumerator.Get(), &output_description, &output_view);
		if (FAILED(result))
			return static_cast<int32_t>(result);
		D3D11_VIDEO_PROCESSOR_STREAM stream = {};
		stream.Enable = TRUE;
		stream.pInputSurface = input_view.Get();
		result = video_context->VideoProcessorBlt(
			processor.Get(), output_view.Get(), 0u, 1u, &stream);
		if (FAILED(result))
			return static_cast<int32_t>(result);
	}
	*out_bgra_texture = target.Detach();
	return static_cast<int32_t>(S_OK);
}
