#define WIN32_LEAN_AND_MEAN
#include <windows.h>
#include "host/diagnostic_env.h"

#include "host/host_thread.h"
#include "host/run_log.h"
#include "video/kiki_video_decoder.h"
#include "video/kiki_video_mf.h"
#include "video/kiki_video_d3d11.h"
#include "video/kiki_video_protocol.h"

#include <codecapi.h>
#include <d3d10_1.h>
#include <d3d11.h>
#include <dxgi1_2.h>
#include <mfapi.h>
#include <mferror.h>
#include <mfidl.h>
#include <mftransform.h>
#include <wmcodecdsp.h>
#include <wrl/client.h>

#include <cstdarg>
#include <cstdlib>
#include <cstdio>
#include <cstring>
#include <new>
#include <vector>

#if defined(__MINGW32__)
__CRT_UUID_DECL(ICodecAPI, 0x901db4c7, 0x31ce, 0x41a2,
	0x85, 0xdc, 0x8f, 0xa0, 0xbf, 0x41, 0xb8, 0xda)
#endif

static const GUID kiki_clsid_msh265_decoder_mft = {
	0x420a51a3, 0xd605, 0x430c,
	{0xb4, 0xfc, 0x45, 0x27, 0x4f, 0xa6, 0xc5, 0x62}};

static const GUID kiki_codecapi_avdec_video_accel_h264 = {
	0xf7db8a2f, 0x4f48, 0x4ee8,
	{0xae, 0x31, 0x8b, 0x6e, 0xbe, 0x55, 0x8a, 0xe2}};

using Microsoft::WRL::ComPtr;

static bool video_timing_enabled()
{
	const char *value = kiki_diagnostic_getenv("KIKI_VIDEO_TIMING");
	return value && value[0] == '1' && value[1] == '\0';
}

struct kiki_video_mf_context {
	ComPtr<ID3D11Device> device;
	ComPtr<ID3D11DeviceContext> device_context;
	ComPtr<ID3D11VideoDevice> video_device;
	ComPtr<ID3D11VideoContext> video_context;
	ComPtr<IMFDXGIDeviceManager> device_manager;
	UINT device_reset_token = 0;
	bool mf_started = false;
};

struct kiki_video_mf_session {
	kiki_video_mf_context_t *context = nullptr;
	ComPtr<IMFTransform> decoder;
	ComPtr<IMFMediaType> output_type;
	kiki_video_d3d11_converter_t *converter = nullptr;
	std::vector<uint8_t> config_annexb;
	uint32_t codec_id = KIKI_VIDEO_CODEC_H264;
	const char *output_selection_operation =
		"enumerating Windows decoder output types";
	bool prepend_config = true;
	bool streaming = false;
	bool report_color_on_next_frame = false;
	~kiki_video_mf_session() { kiki_video_d3d11_converter_destroy(converter); }
};

static void set_error(char *error, size_t error_bytes,
	const char *format, ...)
{
	if (!error || error_bytes == 0 || !format) {
		return;
	}
	va_list arguments;
	va_start(arguments, format);
	(void)vsnprintf(error, error_bytes, format, arguments);
	va_end(arguments);
	error[error_bytes - 1] = '\0';
}

static void set_hresult_error(char *error, size_t error_bytes,
	const char *operation, HRESULT result)
{
	set_error(error, error_bytes, "%s failed (0x%08lx)", operation,
		static_cast<unsigned long>(result));
}

extern "C" void kiki_video_mf_device_retain(void *d3d11_device)
{
	if (d3d11_device) {
		static_cast<ID3D11Device *>(d3d11_device)->AddRef();
	}
}

extern "C" void kiki_video_mf_device_release(void *d3d11_device)
{
	if (d3d11_device) {
		static_cast<ID3D11Device *>(d3d11_device)->Release();
	}
}

static HRESULT select_nv12_output(kiki_video_mf_session_t *session)
{
	HRESULT last_type_error = MF_E_INVALIDMEDIATYPE;
	for (DWORD index = 0;; ++index) {
		ComPtr<IMFMediaType> media_type;
		session->output_selection_operation =
			"enumerating Windows decoder output types";
		HRESULT result = session->decoder->GetOutputAvailableType(
			0, index, &media_type);
		if (result == MF_E_NO_MORE_TYPES) {
			return last_type_error;
		}
		if (FAILED(result)) {
			return result;
		}
		GUID subtype = GUID_NULL;
		if (FAILED(media_type->GetGUID(MF_MT_SUBTYPE, &subtype)) ||
			subtype != MFVideoFormat_NV12) {
			continue;
		}
		session->output_selection_operation =
			"selecting the Windows decoder NV12 output type";
		result = session->decoder->SetOutputType(0, media_type.Get(), 0);
		if (SUCCEEDED(result)) {
			session->output_type = media_type;
			kiki_video_d3d11_converter_destroy(session->converter);
			session->converter = nullptr;
			return S_OK;
		}
		last_type_error = result;
	}
}

static HRESULT set_hevc_stream_description(IMFMediaType *input_type,
	uint32_t profile_idc, uint32_t frame_width, uint32_t frame_height)
{
	if (!input_type) {
		return E_INVALIDARG;
	}
	if (frame_width != 0 || frame_height != 0) {
		if (frame_width < 48 || frame_height < 48 ||
			frame_width > 4096 || frame_height > 2304) {
			return MF_E_INVALIDMEDIATYPE;
		}
		HRESULT result = MFSetAttributeSize(input_type, MF_MT_FRAME_SIZE,
			frame_width, frame_height);
		if (FAILED(result)) {
			return result;
		}
	}
	if (profile_idc == 0) {
		return S_OK;
	}
	/* The current native path selects and converts NV12 only. Main10 needs a
	 * separate P010 path; other HEVC profiles are not qualified. */
	if (profile_idc != 1) {
		return MF_E_INVALIDMEDIATYPE;
	}
	return input_type->SetUINT32(MF_MT_MPEG2_PROFILE,
		eAVEncH265VProfile_Main_420_8);
}

static HRESULT create_input_sample(const uint8_t *annexb,
	size_t annexb_bytes, uint64_t timestamp_ns, IMFSample **out_sample)
{
	if (!annexb || annexb_bytes == 0 || annexb_bytes > UINT32_MAX ||
		!out_sample) {
		return E_INVALIDARG;
	}
	*out_sample = nullptr;
	ComPtr<IMFMediaBuffer> buffer;
	ComPtr<IMFSample> sample;
	HRESULT result = MFCreateMemoryBuffer(
		static_cast<DWORD>(annexb_bytes), &buffer);
	if (FAILED(result)) {
		return result;
	}
	BYTE *destination = nullptr;
	DWORD capacity = 0;
	result = buffer->Lock(&destination, &capacity, nullptr);
	if (FAILED(result)) {
		return result;
	}
	if (capacity < annexb_bytes) {
		(void)buffer->Unlock();
		return E_UNEXPECTED;
	}
	memcpy(destination, annexb, annexb_bytes);
	result = buffer->Unlock();
	if (FAILED(result)) {
		return result;
	}
	result = buffer->SetCurrentLength(static_cast<DWORD>(annexb_bytes));
	if (FAILED(result)) {
		return result;
	}
	result = MFCreateSample(&sample);
	if (FAILED(result)) {
		return result;
	}
	result = sample->AddBuffer(buffer.Get());
	if (FAILED(result)) {
		return result;
	}
	(void)sample->SetSampleTime(static_cast<LONGLONG>(timestamp_ns / 100u));
	*out_sample = sample.Detach();
	return S_OK;
}

static void report_first_frame_color(kiki_video_mf_session_t *session)
{
	if (!session->report_color_on_next_frame)
		return;
	session->report_color_on_next_frame = false;
	UINT32 cached_matrix = MFVideoTransferMatrix_Unknown;
	UINT32 cached_range = MFNominalRange_Unknown;
	HRESULT cached_matrix_result = E_POINTER;
	HRESULT cached_range_result = E_POINTER;
	if (session->output_type) {
		cached_matrix_result = session->output_type->GetUINT32(MF_MT_YUV_MATRIX, &cached_matrix);
		cached_range_result = session->output_type->GetUINT32(MF_MT_VIDEO_NOMINAL_RANGE, &cached_range);
	}
	ComPtr<IMFMediaType> current_type;
	HRESULT current_type_result = session->decoder->GetOutputCurrentType(0, &current_type);
	UINT32 current_matrix = MFVideoTransferMatrix_Unknown;
	UINT32 current_range = MFNominalRange_Unknown;
	HRESULT current_matrix_result = current_type_result;
	HRESULT current_range_result = current_type_result;
	if (SUCCEEDED(current_type_result)) {
		current_matrix_result = current_type->GetUINT32(MF_MT_YUV_MATRIX, &current_matrix);
		current_range_result = current_type->GetUINT32(MF_MT_VIDEO_NOMINAL_RANGE, &current_range);
	}
	kiki_run_log_fprintf(stderr, "decode_daemon.log",
		"[video-timing] Media Foundation first-frame color codec=%u "
		"cached_matrix=%u cached_matrix_hr=0x%08lx cached_range=%u cached_range_hr=0x%08lx "
		"current_type_hr=0x%08lx current_matrix=%u current_matrix_hr=0x%08lx "
		"current_range=%u current_range_hr=0x%08lx\n",
		session->codec_id, cached_matrix, static_cast<unsigned long>(cached_matrix_result),
		cached_range, static_cast<unsigned long>(cached_range_result),
		static_cast<unsigned long>(current_type_result), current_matrix,
		static_cast<unsigned long>(current_matrix_result), current_range,
		static_cast<unsigned long>(current_range_result));
}

static HRESULT create_video_processor_frame(kiki_video_mf_session_t *session,
	IMFSample *sample, kiki_video_mf_frame_t *out_frame)
{
	if (!session || !sample || !out_frame) {
		return E_INVALIDARG;
	}
	memset(out_frame, 0, sizeof(*out_frame));
	ComPtr<IMFMediaBuffer> media_buffer;
	HRESULT result = sample->GetBufferByIndex(0, &media_buffer);
	if (FAILED(result)) {
		return result;
	}
	ComPtr<IMFDXGIBuffer> dxgi_buffer;
	result = media_buffer.As(&dxgi_buffer);
	if (FAILED(result)) {
		return MF_E_UNSUPPORTED_D3D_TYPE;
	}
	ComPtr<ID3D11Texture2D> input_texture;
	result = dxgi_buffer->GetResource(IID_PPV_ARGS(&input_texture));
	if (FAILED(result)) {
		return result;
	}
	UINT input_subresource = 0;
	result = dxgi_buffer->GetSubresourceIndex(&input_subresource);
	if (FAILED(result)) {
		return result;
	}
	D3D11_TEXTURE2D_DESC input_description = {};
	input_texture->GetDesc(&input_description);
	UINT width = input_description.Width;
	UINT height = input_description.Height;
	if (session->output_type) {
		UINT32 media_width = 0;
		UINT32 media_height = 0;
		if (SUCCEEDED(MFGetAttributeSize(session->output_type.Get(),
			MF_MT_FRAME_SIZE, &media_width, &media_height)) &&
			media_width != 0 && media_height != 0 &&
			media_width <= input_description.Width &&
			media_height <= input_description.Height) {
			width = media_width;
			height = media_height;
		}
	}
	if (width == 0 || height == 0 || width > 4096 || height > 2304 ||
		input_description.Format != DXGI_FORMAT_NV12) {
		return MF_E_INVALIDMEDIATYPE;
	}
	report_first_frame_color(session);
	if (!session->converter) {
		result = static_cast<HRESULT>(kiki_video_d3d11_converter_create(
			session->context->device.Get(), &session->converter, nullptr, 0));
		if (FAILED(result))
			return result;
	}
	UINT32 transfer_matrix = MFVideoTransferMatrix_Unknown;
	UINT32 nominal_range = MFNominalRange_Unknown;
	if (session->output_type) {
		(void)session->output_type->GetUINT32(MF_MT_YUV_MATRIX, &transfer_matrix);
		(void)session->output_type->GetUINT32(MF_MT_VIDEO_NOMINAL_RANGE, &nominal_range);
	}
	/* Preserve native presentation, including its existing unknown-metadata
	 * defaults. Both decoder paths now use the same GPU conversion mechanics. */
	uint32_t color_matrix = transfer_matrix == MFVideoTransferMatrix_BT709
		? KIKI_VIDEO_D3D11_MATRIX_BT709 : KIKI_VIDEO_D3D11_MATRIX_BT601;
	uint32_t sample_range = nominal_range == MFNominalRange_0_255
		? KIKI_VIDEO_D3D11_RANGE_FULL : KIKI_VIDEO_D3D11_RANGE_LIMITED;
	kiki_video_d3d11_surface_t *surface = nullptr;
	result = static_cast<HRESULT>(kiki_video_d3d11_convert_nv12_pooled(
		session->converter, input_texture.Get(), input_subresource, width,
		height, color_matrix, sample_range, &surface, nullptr, 0));
	if (FAILED(result))
		return result;
	out_frame->texture = kiki_video_d3d11_surface_texture(surface);
	out_frame->pooled_surface = surface;
	out_frame->retain_surface = kiki_video_d3d11_surface_retain;
	out_frame->release_surface = kiki_video_d3d11_surface_release;
	out_frame->discard_surface = kiki_video_d3d11_surface_discard;
	out_frame->surface_id = kiki_video_d3d11_surface_id(surface);
	out_frame->width = width;
	out_frame->height = height;
	uint64_t storage_bytes = static_cast<uint64_t>(width) * height * 4u;
	out_frame->storage_bytes = storage_bytes <= UINT32_MAX
		? static_cast<uint32_t>(storage_bytes) : UINT32_MAX;
	LONGLONG sample_time = 0;
	if (SUCCEEDED(sample->GetSampleTime(&sample_time)) && sample_time >= 0 &&
		static_cast<uint64_t>(sample_time) <= UINT64_MAX / 100u) {
		out_frame->timestamp_ns = static_cast<uint64_t>(sample_time) * 100u;
	}
	return S_OK;
}

static HRESULT collect_output(kiki_video_mf_session_t *session,
	kiki_video_mf_frame_t *frames, uint32_t frame_capacity,
	uint32_t *frame_count)
{
	for (;;) {
		MFT_OUTPUT_DATA_BUFFER output = {};
		DWORD status = 0;
		HRESULT result = session->decoder->ProcessOutput(
			0, 1, &output, &status);
		if (output.pEvents) {
			output.pEvents->Release();
			output.pEvents = nullptr;
		}
		if (result == MF_E_TRANSFORM_STREAM_CHANGE) {
			result = select_nv12_output(session);
			if (FAILED(result)) {
				if (output.pSample) {
					output.pSample->Release();
				}
				return result;
			}
			if (output.pSample) {
				output.pSample->Release();
			}
			continue;
		}
		if (result == MF_E_TRANSFORM_NEED_MORE_INPUT) {
			if (output.pSample) {
				output.pSample->Release();
			}
			return S_OK;
		}
		if (FAILED(result)) {
			if (output.pSample) {
				output.pSample->Release();
			}
			return result;
		}
		if (!output.pSample) {
			return E_UNEXPECTED;
		}
		kiki_video_mf_frame_t frame = {};
		result = create_video_processor_frame(session, output.pSample, &frame);
		output.pSample->Release();
		if (FAILED(result)) {
			return result;
		}
		if (*frame_count < frame_capacity) {
			frames[(*frame_count)++] = frame;
		} else {
			kiki_video_mf_frame_release(&frame);
		}
	}
}

extern "C" int kiki_video_mf_context_create(void *d3d11_device,
	kiki_video_mf_context_t **out_context, char *error, size_t error_bytes)
{
	if (!d3d11_device || !out_context) {
		set_error(error, error_bytes, "Media Foundation needs a D3D11 device");
		return -1;
	}
	*out_context = nullptr;
	auto *context = new (std::nothrow) kiki_video_mf_context_t();
	if (!context) {
		set_error(error, error_bytes, "could not allocate Media Foundation context");
		return -1;
	}
	context->device = static_cast<ID3D11Device *>(d3d11_device);
	context->device->GetImmediateContext(&context->device_context);
	HRESULT result = context->device.As(&context->video_device);
	if (SUCCEEDED(result)) {
		result = context->device_context.As(&context->video_context);
	}
	if (FAILED(result)) {
		set_hresult_error(error, error_bytes,
			"querying D3D11 video interfaces", result);
		delete context;
		return -1;
	}
	ComPtr<ID3D10Multithread> multithread;
	if (SUCCEEDED(context->device.As(&multithread))) {
		(void)multithread->SetMultithreadProtected(TRUE);
	}
	result = MFStartup(MF_VERSION, MFSTARTUP_FULL);
	if (FAILED(result)) {
		set_hresult_error(error, error_bytes, "MFStartup", result);
		delete context;
		return -1;
	}
	context->mf_started = true;
	result = MFCreateDXGIDeviceManager(&context->device_reset_token,
		&context->device_manager);
	if (SUCCEEDED(result)) {
		result = context->device_manager->ResetDevice(
			context->device.Get(), context->device_reset_token);
	}
	if (FAILED(result)) {
		set_hresult_error(error, error_bytes,
			"creating the Media Foundation D3D11 device manager", result);
		kiki_video_mf_context_destroy(context);
		return -1;
	}
	if (error && error_bytes) {
		error[0] = '\0';
	}
	*out_context = context;
	return 0;
}

extern "C" void kiki_video_mf_context_destroy(
	kiki_video_mf_context_t *context)
{
	if (!context) {
		return;
	}
	context->device_manager.Reset();
	context->video_context.Reset();
	context->video_device.Reset();
	context->device_context.Reset();
	context->device.Reset();
	if (context->mf_started) {
		(void)MFShutdown();
	}
	delete context;
}

extern "C" int kiki_video_mf_worker_enter(void)
{
	HRESULT result = CoInitializeEx(nullptr, COINIT_MULTITHREADED);
	return result == S_OK || result == S_FALSE ? 0 : -1;
}

extern "C" void kiki_video_mf_worker_leave(void)
{
	CoUninitialize();
}

extern "C" int kiki_video_mf_session_create(
	kiki_video_mf_context_t *context, uint32_t codec_id,
	uint32_t hevc_profile_idc, uint32_t frame_width, uint32_t frame_height,
	const uint8_t *config_annexb,
	size_t config_annexb_bytes, kiki_video_mf_session_t **out_session,
	char *error, size_t error_bytes)
{
	const bool timing = video_timing_enabled();
	const uint64_t create_started_ns = timing ? host_now_ns() : 0;
	if (!context || !config_annexb || config_annexb_bytes == 0 ||
		!out_session || (codec_id != KIKI_VIDEO_CODEC_H264 &&
			codec_id != KIKI_VIDEO_CODEC_HEVC)) {
		set_error(error, error_bytes, "invalid Media Foundation stream config");
		return -1;
	}
	*out_session = nullptr;
	auto *session = new (std::nothrow) kiki_video_mf_session_t();
	if (!session) {
		set_error(error, error_bytes, "could not allocate Media Foundation session");
		return -1;
	}
	session->context = context;
	session->codec_id = codec_id;
	session->report_color_on_next_frame = timing;
	const char *codec_name = codec_id == KIKI_VIDEO_CODEC_HEVC
		? "HEVC" : "H.264";
	try {
		session->config_annexb.assign(
			config_annexb, config_annexb + config_annexb_bytes);
	} catch (...) {
		set_error(error, error_bytes, "could not copy %s stream config",
			codec_name);
		delete session;
		return -1;
	}
	const CLSID &decoder_class = codec_id == KIKI_VIDEO_CODEC_HEVC
		? kiki_clsid_msh265_decoder_mft : CLSID_CMSH264DecoderMFT;
	HRESULT result = CoCreateInstance(decoder_class, nullptr,
		CLSCTX_INPROC_SERVER, IID_PPV_ARGS(&session->decoder));
	if (FAILED(result)) {
		/* Store-packaged decoders (Microsoft.HEVCVideoExtension) register
		 * for MFTEnumEx activation only, not classic COM, so
		 * CoCreateInstance answers REGDB_E_CLASSNOTREG on machines
		 * without an inbox HEVC decoder. Enumerate and activate the
		 * first matching decoder MFT instead. */
		MFT_REGISTER_TYPE_INFO input_type = { MFMediaType_Video,
			codec_id == KIKI_VIDEO_CODEC_HEVC
				? MFVideoFormat_HEVC : MFVideoFormat_H264 };
		IMFActivate **activates = nullptr;
		UINT32 activate_count = 0;
		HRESULT enum_result = MFTEnumEx(MFT_CATEGORY_VIDEO_DECODER,
			MFT_ENUM_FLAG_SYNCMFT | MFT_ENUM_FLAG_SORTANDFILTER,
			&input_type, nullptr, &activates, &activate_count);
		if (SUCCEEDED(enum_result) && activate_count > 0) {
			result = activates[0]->ActivateObject(
				IID_PPV_ARGS(&session->decoder));
		}
		if (activates) {
			for (UINT32 index = 0; index < activate_count; index++)
				activates[index]->Release();
			CoTaskMemFree(activates);
		}
	}
	if (FAILED(result)) {
		char operation[96];
		(void)snprintf(operation, sizeof(operation),
			"creating the Windows %s decoder", codec_name);
		set_hresult_error(error, error_bytes, operation, result);
		delete session;
		return -1;
	}
	const uint64_t decoder_activated_ns = timing ? host_now_ns() : 0;
	ComPtr<IMFAttributes> attributes;
	result = session->decoder->GetAttributes(&attributes);
	UINT32 d3d11_aware = FALSE;
	if (SUCCEEDED(result)) {
		result = attributes->GetUINT32(MF_SA_D3D11_AWARE, &d3d11_aware);
	}
	if (FAILED(result) || !d3d11_aware) {
		set_error(error, error_bytes,
			"the Windows %s decoder is not D3D11-aware", codec_name);
		delete session;
		return -1;
	}
	(void)attributes->SetUINT32(MF_LOW_LATENCY, TRUE);
	result = session->decoder->ProcessMessage(MFT_MESSAGE_SET_D3D_MANAGER,
		reinterpret_cast<ULONG_PTR>(context->device_manager.Get()));
	if (FAILED(result)) {
		char operation[112];
		(void)snprintf(operation, sizeof(operation),
			"attaching the D3D11 device to the %s decoder", codec_name);
		set_hresult_error(error, error_bytes, operation, result);
		delete session;
		return -1;
	}
	const uint64_t device_attached_ns = timing ? host_now_ns() : 0;
	ComPtr<ICodecAPI> codec_api;
	if (codec_id == KIKI_VIDEO_CODEC_H264 &&
		SUCCEEDED(session->decoder.As(&codec_api))) {
		VARIANT enabled;
		VariantInit(&enabled);
		enabled.vt = VT_BOOL;
		enabled.boolVal = VARIANT_TRUE;
		(void)codec_api->SetValue(
			&kiki_codecapi_avdec_video_accel_h264, &enabled);
		VariantClear(&enabled);
	}
	std::vector<uint8_t> hevc_sequence_header;
	if (codec_id == KIKI_VIDEO_CODEC_HEVC) {
		uint8_t *sequence_header = nullptr;
		size_t sequence_header_bytes = 0;
		kiki_video_status_t sequence_status =
			kiki_video_hevc_sequence_header_from_annexb(
				config_annexb, config_annexb_bytes,
				&sequence_header, &sequence_header_bytes);
		if (sequence_status != KIKI_VIDEO_STATUS_OK) {
			set_hresult_error(error, error_bytes,
				"validating the HEVC VPS/SPS/PPS sequence header",
				MF_E_INVALIDMEDIATYPE);
			delete session;
			return -1;
		}
		try {
			hevc_sequence_header.assign(sequence_header,
				sequence_header + sequence_header_bytes);
		} catch (...) {
			kiki_video_free(sequence_header);
			set_hresult_error(error, error_bytes,
				"copying the HEVC VPS/SPS/PPS sequence header",
				E_OUTOFMEMORY);
			delete session;
			return -1;
		}
		kiki_video_free(sequence_header);
	}
	const uint64_t sequence_ready_ns = timing ? host_now_ns() : 0;
	ComPtr<IMFMediaType> input_type;
	result = MFCreateMediaType(&input_type);
	if (SUCCEEDED(result)) {
		result = input_type->SetGUID(MF_MT_MAJOR_TYPE, MFMediaType_Video);
	}
	if (SUCCEEDED(result)) {
		result = input_type->SetGUID(MF_MT_SUBTYPE,
			codec_id == KIKI_VIDEO_CODEC_HEVC
				? MFVideoFormat_HEVC_ES : MFVideoFormat_H264_ES);
	}
	if (SUCCEEDED(result)) {
		result = input_type->SetUINT32(MF_MT_INTERLACE_MODE,
			MFVideoInterlace_MixedInterlaceOrProgressive);
	}
	if (SUCCEEDED(result) && codec_id == KIKI_VIDEO_CODEC_HEVC) {
		result = set_hevc_stream_description(
			input_type.Get(), hevc_profile_idc,
			frame_width, frame_height);
	}
	if (SUCCEEDED(result) && codec_id == KIKI_VIDEO_CODEC_HEVC) {
		result = input_type->SetBlob(MF_MT_MPEG_SEQUENCE_HEADER,
			hevc_sequence_header.data(),
			static_cast<UINT32>(hevc_sequence_header.size()));
	}
	if (SUCCEEDED(result)) {
		result = session->decoder->SetInputType(0, input_type.Get(), 0);
	}
	if (FAILED(result)) {
		char operation[112];
		(void)snprintf(operation, sizeof(operation),
			"configuring the Windows %s decoder input", codec_name);
		set_hresult_error(error, error_bytes, operation, result);
		delete session;
		return -1;
	}
	const uint64_t input_configured_ns = timing ? host_now_ns() : 0;
	/* The Store HEVC MFT faults inside BEGIN_STREAMING when no output type
	 * was negotiated; fail the session cleanly instead of streaming with no
	 * output type. Decoders that only expose types after the first input
	 * still work: the drain loop re-selects on TRANSFORM_STREAM_CHANGE. */
	HRESULT output_type_result = select_nv12_output(session);
	if (FAILED(output_type_result) && codec_id == KIKI_VIDEO_CODEC_HEVC) {
		set_hresult_error(error, error_bytes,
			session->output_selection_operation,
			output_type_result);
		delete session;
		return -1;
	}
	const uint64_t output_selected_ns = timing ? host_now_ns() : 0;
	result = session->decoder->ProcessMessage(
		MFT_MESSAGE_NOTIFY_BEGIN_STREAMING, 0);
	if (SUCCEEDED(result)) {
		result = session->decoder->ProcessMessage(
			MFT_MESSAGE_NOTIFY_START_OF_STREAM, 0);
	}
	if (FAILED(result)) {
		char operation[96];
		(void)snprintf(operation, sizeof(operation),
			"starting the Windows %s decoder", codec_name);
		set_hresult_error(error, error_bytes, operation, result);
		delete session;
		return -1;
	}
	session->streaming = true;
	const uint64_t stream_started_ns = timing ? host_now_ns() : 0;
	if (timing && codec_id == KIKI_VIDEO_CODEC_HEVC) {
		kiki_run_log_fprintf(stderr, "decode_daemon.log",
			"[video-timing] Media Foundation HEVC create "
			"frame=%ux%u activate_us=%llu device_us=%llu "
			"sequence_us=%llu input_us=%llu output_us=%llu "
			"start_us=%llu total_us=%llu\n",
			frame_width, frame_height,
			static_cast<unsigned long long>(
				(decoder_activated_ns - create_started_ns) / 1000u),
			static_cast<unsigned long long>(
				(device_attached_ns - decoder_activated_ns) / 1000u),
			static_cast<unsigned long long>(
				(sequence_ready_ns - device_attached_ns) / 1000u),
			static_cast<unsigned long long>(
				(input_configured_ns - sequence_ready_ns) / 1000u),
			static_cast<unsigned long long>(
				(output_selected_ns - input_configured_ns) / 1000u),
			static_cast<unsigned long long>(
				(stream_started_ns - output_selected_ns) / 1000u),
			static_cast<unsigned long long>(
				(stream_started_ns - create_started_ns) / 1000u));
	}
	if (error && error_bytes) {
		error[0] = '\0';
	}
	*out_session = session;
	return 0;
}

extern "C" void kiki_video_mf_session_destroy(
	kiki_video_mf_session_t *session)
{
	if (!session) {
		return;
	}
	if (session->decoder && session->streaming) {
		(void)session->decoder->ProcessMessage(
			MFT_MESSAGE_NOTIFY_END_OF_STREAM, 0);
		(void)session->decoder->ProcessMessage(
			MFT_MESSAGE_NOTIFY_END_STREAMING, 0);
	}
	delete session;
}

extern "C" int kiki_video_mf_session_flush(
	kiki_video_mf_session_t *session, char *error, size_t error_bytes)
{
	if (!session || !session->decoder || !session->streaming) {
		set_error(error, error_bytes,
			"invalid Media Foundation flush request");
		return -1;
	}
	const bool timing = video_timing_enabled();
	const uint64_t started_ns = timing ? host_now_ns() : 0;
	kiki_video_d3d11_converter_reset_input_cache(session->converter);
	HRESULT result = session->decoder->ProcessMessage(
		MFT_MESSAGE_COMMAND_FLUSH, 0);
	if (SUCCEEDED(result)) {
		result = session->decoder->ProcessMessage(
			MFT_MESSAGE_NOTIFY_START_OF_STREAM, 0);
	}
	if (FAILED(result)) {
		set_hresult_error(error, error_bytes,
			"flushing the Media Foundation decoder", result);
		return -1;
	}
	/* The decoder keeps its negotiated input/output types and D3D11 device,
	 * but its reference pictures are gone. Prefix the next keyframe with the
	 * stream parameters just as a newly created session does. */
	session->prepend_config = true;
	if (timing) {
		const uint64_t finished_ns = host_now_ns();
		kiki_run_log_fprintf(stderr, "decode_daemon.log",
			"[video-timing] Media Foundation %s flush total_us=%llu\n",
			session->codec_id == KIKI_VIDEO_CODEC_HEVC ? "HEVC" : "H.264",
			static_cast<unsigned long long>(
				(finished_ns - started_ns) / 1000u));
	}
	if (error && error_bytes) {
		error[0] = '\0';
	}
	return 0;
}

extern "C" int kiki_video_mf_session_decode(
	kiki_video_mf_session_t *session, const uint8_t *annexb,
	size_t annexb_bytes, uint64_t timestamp_ns,
	kiki_video_mf_frame_t *frames, uint32_t frame_capacity,
	uint32_t *out_frame_count, char *error, size_t error_bytes)
{
	if (!session || !annexb || annexb_bytes == 0 || !frames ||
		frame_capacity == 0 || !out_frame_count) {
		set_error(error, error_bytes, "invalid Media Foundation decode packet");
		return -1;
	}
	*out_frame_count = 0;
	for (uint32_t index = 0; index < frame_capacity; ++index) {
		memset(&frames[index], 0, sizeof(frames[index]));
	}
	std::vector<uint8_t> input;
	const uint8_t *input_bytes = annexb;
	size_t input_size = annexb_bytes;
	if (session->prepend_config) {
		if (session->config_annexb.size() > SIZE_MAX - annexb_bytes) {
			set_error(error, error_bytes, "video packet size overflow");
			return -1;
		}
		try {
			input.reserve(session->config_annexb.size() + annexb_bytes);
			input.insert(input.end(), session->config_annexb.begin(),
				session->config_annexb.end());
			input.insert(input.end(), annexb, annexb + annexb_bytes);
		} catch (...) {
			set_error(error, error_bytes, "could not allocate video input sample");
			return -1;
		}
		input_bytes = input.data();
		input_size = input.size();
	}
	ComPtr<IMFSample> sample;
	HRESULT result = create_input_sample(input_bytes, input_size,
		timestamp_ns, &sample);
	if (FAILED(result)) {
		set_hresult_error(error, error_bytes,
			"creating a Media Foundation input sample", result);
		return -1;
	}
	result = session->decoder->ProcessInput(0, sample.Get(), 0);
	if (result == MF_E_NOTACCEPTING) {
		result = collect_output(session, frames, frame_capacity,
			out_frame_count);
		if (SUCCEEDED(result)) {
			result = session->decoder->ProcessInput(0, sample.Get(), 0);
		}
	}
	if (FAILED(result)) {
		for (uint32_t index = 0; index < *out_frame_count; ++index) {
			kiki_video_mf_frame_release(&frames[index]);
		}
		*out_frame_count = 0;
		set_hresult_error(error, error_bytes,
			"submitting video data to Media Foundation", result);
		return -1;
	}
	session->prepend_config = false;
	result = collect_output(session, frames, frame_capacity, out_frame_count);
	if (FAILED(result)) {
		for (uint32_t index = 0; index < *out_frame_count; ++index) {
			kiki_video_mf_frame_release(&frames[index]);
		}
		*out_frame_count = 0;
		set_hresult_error(error, error_bytes,
			"reading a D3D11 video frame", result);
		return -1;
	}
	if (error && error_bytes) {
		error[0] = '\0';
	}
	return 0;
}

extern "C" int kiki_video_mf_session_drain(
	kiki_video_mf_session_t *session, kiki_video_mf_frame_t *frames,
	uint32_t frame_capacity, uint32_t *out_frame_count,
	char *error, size_t error_bytes)
{
	if (!session || !frames || frame_capacity == 0 || !out_frame_count) {
		set_error(error, error_bytes, "invalid Media Foundation drain request");
		return -1;
	}
	*out_frame_count = 0;
	for (uint32_t index = 0; index < frame_capacity; ++index) {
		memset(&frames[index], 0, sizeof(frames[index]));
	}
	HRESULT result = session->decoder->ProcessMessage(
		MFT_MESSAGE_NOTIFY_END_OF_STREAM, 0);
	if (SUCCEEDED(result)) {
		result = session->decoder->ProcessMessage(
			MFT_MESSAGE_COMMAND_DRAIN, 0);
	}
	if (SUCCEEDED(result)) {
		result = collect_output(
			session, frames, frame_capacity, out_frame_count);
	}
	if (FAILED(result)) {
		for (uint32_t index = 0; index < *out_frame_count; ++index) {
			kiki_video_mf_frame_release(&frames[index]);
		}
		*out_frame_count = 0;
		set_hresult_error(error, error_bytes,
			"draining Media Foundation video", result);
		return -1;
	}
	if (error && error_bytes) {
		error[0] = '\0';
	}
	return 0;
}

extern "C" void kiki_video_mf_frame_release(kiki_video_mf_frame_t *frame)
{
	if (!frame) {
		return;
	}
	if (frame->pooled_surface) {
		kiki_video_d3d11_surface_release(frame->pooled_surface);
	} else if (frame->texture) {
		static_cast<ID3D11Texture2D *>(frame->texture)->Release();
	}
	memset(frame, 0, sizeof(*frame));
}

extern "C" int kiki_video_mf_fit_bgra_texture(void *d3d11_device,
	void *source_texture, uint32_t source_width, uint32_t source_height,
	uint32_t target_width, uint32_t target_height,
	kiki_video_mf_frame_t *out_frame)
{
	if (!out_frame) {
		return -1;
	}
	memset(out_frame, 0, sizeof(*out_frame));
	void *target_texture = nullptr;
	if (kiki_video_d3d11_fit_bgra(d3d11_device, source_texture,
		source_width, source_height, target_width, target_height,
		&target_texture) < 0) {
		return -1;
	}
	out_frame->texture = target_texture;
	out_frame->width = target_width;
	out_frame->height = target_height;
	uint64_t storage_bytes =
		static_cast<uint64_t>(target_width) * target_height * 4u;
	out_frame->storage_bytes = storage_bytes <= UINT32_MAX
		? static_cast<uint32_t>(storage_bytes) : UINT32_MAX;
	return 0;
}

extern "C" int kiki_video_mf_create_bgra_texture(void *d3d11_device,
	uint32_t width, uint32_t height, const uint8_t *bgra,
	size_t bgra_bytes, kiki_video_mf_frame_t *out_frame)
{
	if (!d3d11_device || !width || !height || !bgra || !out_frame ||
		width > 4096 || height > 2304 ||
		(uint64_t)width * height * 4u != bgra_bytes ||
		width > UINT32_MAX / 4u) {
		return -1;
	}
	memset(out_frame, 0, sizeof(*out_frame));
	D3D11_TEXTURE2D_DESC description = {};
	description.Width = width;
	description.Height = height;
	description.MipLevels = 1;
	description.ArraySize = 1;
	description.Format = DXGI_FORMAT_B8G8R8A8_UNORM;
	description.SampleDesc.Count = 1;
	description.Usage = D3D11_USAGE_DEFAULT;
	description.BindFlags =
		D3D11_BIND_RENDER_TARGET | D3D11_BIND_SHADER_RESOURCE;
	D3D11_SUBRESOURCE_DATA data = {};
	data.pSysMem = bgra;
	data.SysMemPitch = width * 4u;
	data.SysMemSlicePitch = static_cast<UINT>(bgra_bytes);
	ComPtr<ID3D11Texture2D> texture;
	HRESULT result = static_cast<ID3D11Device *>(d3d11_device)->CreateTexture2D(
		&description, &data, &texture);
	if (FAILED(result)) {
		return -1;
	}
	out_frame->texture = texture.Detach();
	out_frame->width = width;
	out_frame->height = height;
	out_frame->storage_bytes = static_cast<uint32_t>(bgra_bytes);
	return 0;
}
