#include "graphics/kiki_display_d3d11.h"

#if defined(_WIN32)

#include <windows.h>
#include <d3d11.h>
#include <d3d11_4.h>
#include <d3d12.h>
#include <dxgi1_4.h>

#include <atomic>
#include <cstdlib>
#include <cstring>

namespace {

constexpr uint32_t kShareKindSharedHandle = 1u;
constexpr uint32_t kShareKindSrv = 2u;
constexpr uint32_t kShareKindD3d12Resource = 3u;
constexpr uint32_t kFlagSrgb = 1u << 0;
constexpr uint32_t kFlagHostIsDeviceChild = 1u << 1;
constexpr uint32_t kFlagBottomLeftOrigin = 1u << 2;
constexpr uint32_t kAllValidFlags = kFlagSrgb | kFlagHostIsDeviceChild | kFlagBottomLeftOrigin;
constexpr uint32_t kAllSlotsMask = (1u << KIKI_DISPLAY_D3D11_SLOT_COUNT) - 1u;

bool query_device_adapter_luid(ID3D11Device *device, LUID *out_luid)
{
	if (!device || !out_luid)
		return false;
	IDXGIDevice *dxgi_device = nullptr;
	if (FAILED(device->QueryInterface(__uuidof(IDXGIDevice), (void **)&dxgi_device)) ||
	    !dxgi_device)
		return false;
	IDXGIAdapter *adapter = nullptr;
	HRESULT hr = dxgi_device->GetAdapter(&adapter);
	dxgi_device->Release();
	if (FAILED(hr) || !adapter)
		return false;
	DXGI_ADAPTER_DESC desc;
	hr = adapter->GetDesc(&desc);
	adapter->Release();
	if (FAILED(hr))
		return false;
	*out_luid = desc.AdapterLuid;
	return true;
}

bool luids_match(const LUID &a, const LUID &b)
{
	return a.LowPart == b.LowPart && a.HighPart == b.HighPart;
}

} // namespace

struct kiki_display_d3d11 {
	std::atomic<uint32_t> refcount{1u};
	SRWLOCK lock = SRWLOCK_INIT;

	uint32_t width = 0;
	uint32_t height = 0;
	uint32_t share_kind = 0;
	uint32_t flags = 0;
	std::atomic<uint64_t> generation{0u};

	ID3D11Device *angle_device = nullptr;
	ID3D11DeviceContext *angle_context = nullptr;
	ID3D11DeviceContext4 *angle_context4 = nullptr;
	ID3D11Multithread *angle_multithread = nullptr;
	ID3D11Fence *producer_fence = nullptr;
	ID3D11Texture2D *angle_textures[KIKI_DISPLAY_D3D11_SLOT_COUNT] = {};
	HANDLE shared_handles[KIKI_DISPLAY_D3D11_SLOT_COUNT] = {};

	ID3D11Device *consumer_device = nullptr;
	ID3D11Texture2D *consumer_textures[KIKI_DISPLAY_D3D11_SLOT_COUNT] = {};
	ID3D11ShaderResourceView *consumer_srvs[KIKI_DISPLAY_D3D11_SLOT_COUNT] = {};

	ID3D12Device *consumer_d3d12_device = nullptr;
	ID3D12Resource *consumer_d3d12_resources[KIKI_DISPLAY_D3D11_SLOT_COUNT] = {};

	/* Bit i is set while slot i is pinned by the consumer (until released via
	 * acquire_frame's release_slot_mask after consumer GPU completion). Slot 0
	 * starts pinned because initial_resource exposes slot 0 to the host. */
	uint32_t consumer_pinned_mask = 1u << 0;
	/* Bit i is set between begin_write() and commit_write()/abort_write() so
	 * acquire_frame() can never race with a slot the producer has reserved. */
	uint32_t producer_writing_mask = 0u;
	int last_acquired_slot = 0;
	int latest_slot = -1;
	uint32_t next_write_hint = 1u;

	uint64_t next_fence_value = 0u;
	uint64_t slot_fence_value[KIKI_DISPLAY_D3D11_SLOT_COUNT] = {};
	uint64_t slot_sequence[KIKI_DISPLAY_D3D11_SLOT_COUNT] = {};
	uint64_t slot_presented_us[KIKI_DISPLAY_D3D11_SLOT_COUNT] = {};

	std::atomic<uint64_t> latest_sequence{0u};
	uint64_t next_sequence = 0u;
	std::atomic<uint64_t> published_frames{0u};
	std::atomic<uint64_t> read_frames{0u};
};

static void destroy_display_d3d11(kiki_display_d3d11_t *d)
{
	if (!d)
		return;
	for (uint32_t i = 0; i < KIKI_DISPLAY_D3D11_SLOT_COUNT; ++i) {
		if (d->consumer_d3d12_resources[i]) {
			d->consumer_d3d12_resources[i]->Release();
			d->consumer_d3d12_resources[i] = nullptr;
		}
		if (d->consumer_srvs[i]) {
			d->consumer_srvs[i]->Release();
			d->consumer_srvs[i] = nullptr;
		}
		if (d->consumer_textures[i]) {
			d->consumer_textures[i]->Release();
			d->consumer_textures[i] = nullptr;
		}
		if (d->angle_textures[i]) {
			d->angle_textures[i]->Release();
			d->angle_textures[i] = nullptr;
		}
		/* Legacy DXGI shared handles from IDXGIResource::GetSharedHandle are
		 * owned by the underlying resource and must NOT be CloseHandle'd. */
		d->shared_handles[i] = nullptr;
	}
	if (d->consumer_d3d12_device) {
		d->consumer_d3d12_device->Release();
		d->consumer_d3d12_device = nullptr;
	}
	if (d->consumer_device) {
		d->consumer_device->Release();
		d->consumer_device = nullptr;
	}
	if (d->producer_fence) {
		d->producer_fence->Release();
		d->producer_fence = nullptr;
	}
	if (d->angle_multithread) {
		d->angle_multithread->Release();
		d->angle_multithread = nullptr;
	}
	if (d->angle_context4) {
		d->angle_context4->Release();
		d->angle_context4 = nullptr;
	}
	if (d->angle_context) {
		d->angle_context->Release();
		d->angle_context = nullptr;
	}
	if (d->angle_device) {
		d->angle_device->Release();
		d->angle_device = nullptr;
	}
	delete d;
}

extern "C" {

void kiki_display_d3d11_retain_device(void *d3d11_device)
{
	if (d3d11_device)
		static_cast<ID3D11Device *>(d3d11_device)->AddRef();
}

void kiki_display_d3d11_release_device(void *d3d11_device)
{
	if (d3d11_device)
		static_cast<ID3D11Device *>(d3d11_device)->Release();
}

kiki_display_d3d11_t *kiki_display_d3d11_create(
	void *angle_d3d11_device, uint32_t width, uint32_t height,
	uint32_t share_kind, uint32_t flags, uintptr_t host_graphics_handle,
	uint64_t generation)
{
	if (!angle_d3d11_device || width == 0u || height == 0u || generation == 0u)
		return nullptr;
	if (share_kind != kShareKindSharedHandle &&
	    share_kind != kShareKindSrv &&
	    share_kind != kShareKindD3d12Resource)
		return nullptr;
	if ((flags & ~kAllValidFlags) != 0u)
		return nullptr;
	if ((share_kind == kShareKindSrv || share_kind == kShareKindD3d12Resource) &&
	    host_graphics_handle == 0u)
		return nullptr;

	auto *angle_dev = static_cast<ID3D11Device *>(angle_d3d11_device);
	ID3D11Device *consumer_dev = nullptr;
	ID3D12Device *consumer_d3d12_dev = nullptr;
	if (share_kind == kShareKindSrv) {
		if ((flags & kFlagHostIsDeviceChild) != 0u) {
			auto *child = reinterpret_cast<ID3D11DeviceChild *>(host_graphics_handle);
			child->GetDevice(&consumer_dev);
			if (!consumer_dev)
				return nullptr;
		} else {
			consumer_dev = reinterpret_cast<ID3D11Device *>(host_graphics_handle);
			consumer_dev->AddRef();
		}
		LUID angle_luid = {}, consumer_luid = {};
		if (!query_device_adapter_luid(angle_dev, &angle_luid) ||
		    !query_device_adapter_luid(consumer_dev, &consumer_luid) ||
		    !luids_match(angle_luid, consumer_luid)) {
			consumer_dev->Release();
			return nullptr;
		}
	} else if (share_kind == kShareKindD3d12Resource) {
		if ((flags & kFlagHostIsDeviceChild) != 0u) {
			auto *child = reinterpret_cast<ID3D12DeviceChild *>(host_graphics_handle);
			if (FAILED(child->GetDevice(__uuidof(ID3D12Device), (void **)&consumer_d3d12_dev)) ||
			    !consumer_d3d12_dev)
				return nullptr;
		} else {
			consumer_d3d12_dev = reinterpret_cast<ID3D12Device *>(host_graphics_handle);
			consumer_d3d12_dev->AddRef();
		}
		LUID angle_luid = {};
		LUID consumer_luid = consumer_d3d12_dev->GetAdapterLuid();
		if (!query_device_adapter_luid(angle_dev, &angle_luid) ||
		    !luids_match(angle_luid, consumer_luid)) {
			consumer_d3d12_dev->Release();
			return nullptr;
		}
	}

	auto *d = new (std::nothrow) kiki_display_d3d11_t();
	if (!d) {
		if (consumer_dev)
			consumer_dev->Release();
		if (consumer_d3d12_dev)
			consumer_d3d12_dev->Release();
		return nullptr;
	}

	d->width = width;
	d->height = height;
	d->share_kind = share_kind;
	d->flags = flags;
	d->generation.store(generation, std::memory_order_release);
	d->angle_device = angle_dev;
	d->angle_device->AddRef();
	d->consumer_device = consumer_dev;
	d->consumer_d3d12_device = consumer_d3d12_dev;
	d->angle_device->GetImmediateContext(&d->angle_context);
	if (!d->angle_context) {
		destroy_display_d3d11(d);
		return nullptr;
	}
	if (SUCCEEDED(d->angle_context->QueryInterface(
	        __uuidof(ID3D11Multithread), (void **)&d->angle_multithread)) &&
	    d->angle_multithread) {
		d->angle_multithread->SetMultithreadProtected(TRUE);
	}

	/* Create a producer-side ID3D11Fence for completion-gated slot acquisition
	 * and reuse. Required for D3D12 cross-API sharing and enabled whenever
	 * ID3D11Device5 + ID3D11DeviceContext4 are supported for D3D11 sharing so
	 * consumer acquire never returns a frame whose producer blit is in flight. */
	{
		ID3D11Device5 *angle_dev5 = nullptr;
		if (SUCCEEDED(d->angle_device->QueryInterface(
		        __uuidof(ID3D11Device5), (void **)&angle_dev5)) &&
		    angle_dev5) {
			ID3D11Fence *fence = nullptr;
			ID3D11DeviceContext4 *ctx4 = nullptr;
			if (SUCCEEDED(angle_dev5->CreateFence(
			        0u, D3D11_FENCE_FLAG_NONE, __uuidof(ID3D11Fence),
			        (void **)&fence)) && fence &&
			    SUCCEEDED(d->angle_context->QueryInterface(
			        __uuidof(ID3D11DeviceContext4), (void **)&ctx4)) && ctx4) {
				d->producer_fence = fence;
				d->angle_context4 = ctx4;
			} else {
				if (ctx4) ctx4->Release();
				if (fence) fence->Release();
			}
			angle_dev5->Release();
		}
		if (!d->producer_fence || !d->angle_context4) {
			destroy_display_d3d11(d);
			return nullptr;
		}
	}

	/* Create DXGI_FORMAT_R8G8B8A8_TYPELESS textures so ANGLE binds raw RGBA8
	 * without gamma re-encoding while the consumer can view them as either
	 * R8G8B8A8_UNORM_SRGB (Linear color space) or R8G8B8A8_UNORM (Gamma). */
	const bool want_srgb = (flags & kFlagSrgb) != 0u;
	D3D11_TEXTURE2D_DESC desc = {};
	desc.Width = width;
	desc.Height = height;
	desc.MipLevels = 1;
	desc.ArraySize = 1;
	desc.Format = DXGI_FORMAT_R8G8B8A8_TYPELESS;
	desc.SampleDesc.Count = 1;
	desc.Usage = D3D11_USAGE_DEFAULT;
	desc.BindFlags = D3D11_BIND_RENDER_TARGET | D3D11_BIND_SHADER_RESOURCE;
	desc.MiscFlags = (share_kind == kShareKindD3d12Resource)
		? (D3D11_RESOURCE_MISC_SHARED | D3D11_RESOURCE_MISC_SHARED_NTHANDLE)
		: D3D11_RESOURCE_MISC_SHARED;

	for (uint32_t i = 0; i < KIKI_DISPLAY_D3D11_SLOT_COUNT; ++i) {
		HRESULT hr = d->angle_device->CreateTexture2D(
			&desc, nullptr, &d->angle_textures[i]);
		if (FAILED(hr) && i == 0u && !want_srgb &&
		    share_kind != kShareKindD3d12Resource) {
			desc.Format = DXGI_FORMAT_R8G8B8A8_UNORM;
			hr = d->angle_device->CreateTexture2D(
				&desc, nullptr, &d->angle_textures[i]);
		}
		if (FAILED(hr) || !d->angle_textures[i]) {
			destroy_display_d3d11(d);
			return nullptr;
		}
		if (share_kind == kShareKindD3d12Resource) {
			IDXGIResource1 *dxgi_res1 = nullptr;
			hr = d->angle_textures[i]->QueryInterface(
				__uuidof(IDXGIResource1), (void **)&dxgi_res1);
			if (FAILED(hr) || !dxgi_res1) {
				destroy_display_d3d11(d);
				return nullptr;
			}
			HANDLE nt_handle = nullptr;
			hr = dxgi_res1->CreateSharedHandle(
				nullptr, GENERIC_ALL, nullptr, &nt_handle);
			dxgi_res1->Release();
			if (FAILED(hr) || !nt_handle) {
				destroy_display_d3d11(d);
				return nullptr;
			}
			hr = d->consumer_d3d12_device->OpenSharedHandle(
				nt_handle, __uuidof(ID3D12Resource),
				(void **)&d->consumer_d3d12_resources[i]);
			CloseHandle(nt_handle);
			if (FAILED(hr) || !d->consumer_d3d12_resources[i]) {
				destroy_display_d3d11(d);
				return nullptr;
			}
		} else {
			IDXGIResource *dxgi_res = nullptr;
			hr = d->angle_textures[i]->QueryInterface(
				__uuidof(IDXGIResource), (void **)&dxgi_res);
			if (FAILED(hr) || !dxgi_res) {
				destroy_display_d3d11(d);
				return nullptr;
			}
			hr = dxgi_res->GetSharedHandle(&d->shared_handles[i]);
			dxgi_res->Release();
			if (FAILED(hr) || !d->shared_handles[i]) {
				destroy_display_d3d11(d);
				return nullptr;
			}
		}
	}

	if (share_kind == kShareKindSrv) {
		D3D11_SHADER_RESOURCE_VIEW_DESC srv_desc = {};
		srv_desc.Format = want_srgb
			? DXGI_FORMAT_R8G8B8A8_UNORM_SRGB
			: DXGI_FORMAT_R8G8B8A8_UNORM;
		srv_desc.ViewDimension = D3D11_SRV_DIMENSION_TEXTURE2D;
		srv_desc.Texture2D.MostDetailedMip = 0;
		srv_desc.Texture2D.MipLevels = 1;
		for (uint32_t i = 0; i < KIKI_DISPLAY_D3D11_SLOT_COUNT; ++i) {
			HRESULT hr = d->consumer_device->OpenSharedResource(
				d->shared_handles[i], __uuidof(ID3D11Texture2D),
				(void **)&d->consumer_textures[i]);
			if (FAILED(hr) || !d->consumer_textures[i]) {
				destroy_display_d3d11(d);
				return nullptr;
			}
			hr = d->consumer_device->CreateShaderResourceView(
				d->consumer_textures[i], &srv_desc, &d->consumer_srvs[i]);
			if (FAILED(hr) || !d->consumer_srvs[i]) {
				destroy_display_d3d11(d);
				return nullptr;
			}
		}
	}

	return d;
}

void kiki_display_d3d11_retain(kiki_display_d3d11_t *shared)
{
	if (!shared)
		return;
	shared->refcount.fetch_add(1u, std::memory_order_relaxed);
}

void kiki_display_d3d11_release(kiki_display_d3d11_t *shared)
{
	if (!shared)
		return;
	if (shared->refcount.fetch_sub(1u, std::memory_order_acq_rel) == 1u)
		destroy_display_d3d11(shared);
}

void kiki_display_d3d11_reset(kiki_display_d3d11_t *shared, uint64_t new_generation)
{
	if (!shared)
		return;
	AcquireSRWLockExclusive(&shared->lock);
	shared->latest_slot = -1;
	shared->next_sequence = 0u;
	shared->latest_sequence.store(0u, std::memory_order_release);
	memset(shared->slot_sequence, 0, sizeof(shared->slot_sequence));
	memset(shared->slot_presented_us, 0, sizeof(shared->slot_presented_us));
	if (new_generation != 0u)
		shared->generation.store(new_generation, std::memory_order_release);
	ReleaseSRWLockExclusive(&shared->lock);
}

void *kiki_display_d3d11_get_angle_texture(
	const kiki_display_d3d11_t *shared, uint32_t slot)
{
	if (!shared || slot >= KIKI_DISPLAY_D3D11_SLOT_COUNT)
		return nullptr;
	return shared->angle_textures[slot];
}

int kiki_display_d3d11_begin_write(
	kiki_display_d3d11_t *shared, uint32_t *out_slot,
	uint64_t *out_generation)
{
	if (!shared || !out_slot)
		return 0;
	AcquireSRWLockExclusive(&shared->lock);
	const uint64_t completed = shared->producer_fence
		? shared->producer_fence->GetCompletedValue()
		: UINT64_MAX;
	if (shared->producer_fence && completed == UINT64_MAX) {
		ReleaseSRWLockExclusive(&shared->lock);
		return 0;
	}
	uint64_t gen = shared->generation.load(std::memory_order_acquire);
	int latest_ready = -1;
	if (shared->producer_fence) {
		uint64_t best_seq = 0u;
		for (uint32_t i = 0; i < KIKI_DISPLAY_D3D11_SLOT_COUNT; ++i) {
			if ((shared->producer_writing_mask & (1u << i)) == 0u &&
			    shared->slot_sequence[i] > best_seq &&
			    shared->slot_fence_value[i] <= completed) {
				best_seq = shared->slot_sequence[i];
				latest_ready = (int)i;
			}
		}
	}
	int chosen = -1;
	for (uint32_t step = 0; step < KIKI_DISPLAY_D3D11_SLOT_COUNT; ++step) {
		uint32_t candidate = (shared->next_write_hint + step) %
			KIKI_DISPLAY_D3D11_SLOT_COUNT;
		if ((shared->producer_writing_mask & (1u << candidate)) == 0u &&
		    (shared->consumer_pinned_mask & (1u << candidate)) == 0u &&
		    (int)candidate != shared->latest_slot &&
		    (int)candidate != latest_ready &&
		    (!shared->producer_fence ||
		     shared->slot_fence_value[candidate] <= completed)) {
			chosen = (int)candidate;
			break;
		}
	}
	if (chosen >= 0) {
		shared->producer_writing_mask |= (1u << (uint32_t)chosen);
		shared->slot_sequence[chosen] = 0u;
		shared->slot_presented_us[chosen] = 0u;
		shared->next_write_hint =
			((uint32_t)chosen + 1u) % KIKI_DISPLAY_D3D11_SLOT_COUNT;
	}
	ReleaseSRWLockExclusive(&shared->lock);
	if (chosen < 0)
		return 0;
	*out_slot = (uint32_t)chosen;
	if (out_generation)
		*out_generation = gen;
	return 1;
}

void kiki_display_d3d11_flush_producer(kiki_display_d3d11_t *shared)
{
	if (!shared || !shared->angle_context)
		return;
	if (shared->angle_multithread)
		shared->angle_multithread->Enter();
	shared->angle_context->Flush();
	if (shared->angle_multithread)
		shared->angle_multithread->Leave();
}

int kiki_display_d3d11_flush_producer_wait(kiki_display_d3d11_t *shared)
{
	if (!shared || !shared->angle_context)
		return 0;
	if (!shared->producer_fence || !shared->angle_context4) {
		kiki_display_d3d11_flush_producer(shared);
		return 1;
	}
	uint64_t val = ++shared->next_fence_value;
	if (shared->angle_multithread)
		shared->angle_multithread->Enter();
	HRESULT hr = shared->angle_context4->Signal(shared->producer_fence, val);
	shared->angle_context->Flush();
	if (shared->angle_multithread)
		shared->angle_multithread->Leave();
	if (FAILED(hr))
		return 0;
	uint64_t done = shared->producer_fence->GetCompletedValue();
	if (done == UINT64_MAX)
		return 0;
	if (done >= val)
		return 1;
	HANDLE ev = CreateEventW(nullptr, FALSE, FALSE, nullptr);
	if (!ev)
		return 0;
	hr = shared->producer_fence->SetEventOnCompletion(val, ev);
	if (FAILED(hr)) {
		CloseHandle(ev);
		return 0;
	}
	DWORD wr = WaitForSingleObject(ev, 2000);
	CloseHandle(ev);
	if (wr != WAIT_OBJECT_0)
		return 0;
	done = shared->producer_fence->GetCompletedValue();
	return (done != UINT64_MAX && done >= val) ? 1 : 0;
}

void kiki_display_d3d11_abort_write(
	kiki_display_d3d11_t *shared, uint32_t slot, int gpu_work_issued)
{
	if (!shared || slot >= KIKI_DISPLAY_D3D11_SLOT_COUNT)
		return;
	uint64_t fence_val = 0u;
	bool signal_failed = false;
	if (gpu_work_issued && shared->producer_fence && shared->angle_context4) {
		fence_val = ++shared->next_fence_value;
		if (shared->angle_multithread)
			shared->angle_multithread->Enter();
		HRESULT hr = shared->angle_context4->Signal(shared->producer_fence, fence_val);
		shared->angle_context->Flush();
		if (shared->angle_multithread)
			shared->angle_multithread->Leave();
		if (FAILED(hr))
			signal_failed = true;
	}
	AcquireSRWLockExclusive(&shared->lock);
	if (gpu_work_issued && shared->producer_fence) {
		shared->slot_fence_value[slot] = signal_failed ? UINT64_MAX : fence_val;
	}
	shared->producer_writing_mask &= ~(1u << slot);
	ReleaseSRWLockExclusive(&shared->lock);
}

uint64_t kiki_display_d3d11_commit_write(
	kiki_display_d3d11_t *shared, uint32_t slot,
	uint64_t expected_generation, uint64_t presented_us)
{
	if (!shared || slot >= KIKI_DISPLAY_D3D11_SLOT_COUNT)
		return 0u;
	uint64_t fence_val = 0u;
	bool signal_failed = false;
	if (shared->producer_fence && shared->angle_context4) {
		fence_val = ++shared->next_fence_value;
		if (shared->angle_multithread)
			shared->angle_multithread->Enter();
		HRESULT hr = shared->angle_context4->Signal(shared->producer_fence, fence_val);
		shared->angle_context->Flush();
		if (shared->angle_multithread)
			shared->angle_multithread->Leave();
		if (FAILED(hr))
			signal_failed = true;
	}
	AcquireSRWLockExclusive(&shared->lock);
	shared->producer_writing_mask &= ~(1u << slot);
	if (shared->producer_fence) {
		if (signal_failed) {
			/* Quarantine the slot permanently so untracked GPU writes
			 * can never be overwritten or exposed to the consumer. */
			shared->slot_fence_value[slot] = UINT64_MAX;
			ReleaseSRWLockExclusive(&shared->lock);
			return 0u;
		}
		shared->slot_fence_value[slot] = fence_val;
	}
	if (expected_generation != 0u &&
	    shared->generation.load(std::memory_order_acquire) != expected_generation) {
		ReleaseSRWLockExclusive(&shared->lock);
		return 0u;
	}
	uint64_t seq = ++shared->next_sequence;
	shared->slot_sequence[slot] = seq;
	shared->slot_presented_us[slot] = presented_us;
	shared->latest_slot = (int)slot;
	shared->latest_sequence.store(seq, std::memory_order_release);
	shared->published_frames.fetch_add(1u, std::memory_order_relaxed);
	ReleaseSRWLockExclusive(&shared->lock);
	return seq;
}

uint32_t kiki_display_d3d11_width(const kiki_display_d3d11_t *shared)
{
	return shared ? shared->width : 0u;
}

uint32_t kiki_display_d3d11_height(const kiki_display_d3d11_t *shared)
{
	return shared ? shared->height : 0u;
}

uint32_t kiki_display_d3d11_share_kind(const kiki_display_d3d11_t *shared)
{
	return shared ? shared->share_kind : 0u;
}

int kiki_display_d3d11_has_producer_fence(const kiki_display_d3d11_t *shared)
{
	return (shared && shared->producer_fence && shared->angle_context4) ? 1 : 0;
}

uint32_t kiki_display_d3d11_flags(const kiki_display_d3d11_t *shared)
{
	return shared ? shared->flags : 0u;
}

uint64_t kiki_display_d3d11_generation(const kiki_display_d3d11_t *shared)
{
	return shared ? shared->generation.load(std::memory_order_acquire) : 0u;
}

uintptr_t kiki_display_d3d11_initial_resource(const kiki_display_d3d11_t *shared)
{
	if (!shared)
		return 0u;
	if (shared->share_kind == kShareKindSrv)
		return reinterpret_cast<uintptr_t>(shared->consumer_srvs[0]);
	if (shared->share_kind == kShareKindD3d12Resource)
		return reinterpret_cast<uintptr_t>(shared->consumer_d3d12_resources[0]);
	return reinterpret_cast<uintptr_t>(shared->shared_handles[0]);
}

int kiki_display_d3d11_acquire_frame(
	kiki_display_d3d11_t *shared, uint64_t after_sequence,
	uint32_t release_slot_mask, uint32_t *out_slot, uint64_t *out_sequence,
	uint64_t *out_presented_us, uintptr_t *out_resource,
	uint64_t *out_generation)
{
	if (!shared)
		return 0;
	const bool release_all_prior = (release_slot_mask == UINT32_MAX);
	const uint32_t explicit_release = release_all_prior ? 0u : (release_slot_mask & kAllSlotsMask);
	if (!release_all_prior && !explicit_release &&
	    shared->latest_sequence.load(std::memory_order_acquire) <= after_sequence) {
		if (out_generation)
			*out_generation = shared->generation.load(std::memory_order_acquire);
		return 0;
	}
	AcquireSRWLockExclusive(&shared->lock);
	if (explicit_release)
		shared->consumer_pinned_mask &= ~explicit_release;
	const uint64_t completed = shared->producer_fence
		? shared->producer_fence->GetCompletedValue()
		: UINT64_MAX;
	uint64_t gen = shared->generation.load(std::memory_order_acquire);
	int slot = -1;
	if (shared->producer_fence) {
		if (completed != UINT64_MAX) {
			uint64_t best_seq = after_sequence;
			for (uint32_t i = 0; i < KIKI_DISPLAY_D3D11_SLOT_COUNT; ++i) {
				if ((shared->producer_writing_mask & (1u << i)) == 0u &&
				    shared->slot_sequence[i] > best_seq &&
				    shared->slot_fence_value[i] <= completed) {
					best_seq = shared->slot_sequence[i];
					slot = (int)i;
				}
			}
		}
	} else if (shared->latest_slot >= 0 &&
	           (shared->producer_writing_mask & (1u << (uint32_t)shared->latest_slot)) == 0u &&
	           shared->slot_sequence[shared->latest_slot] > after_sequence) {
		slot = shared->latest_slot;
	}
	if (slot < 0) {
		if (release_all_prior) {
			/* Unpin all prior slots except the consumer's currently active slot
			 * so a UINT32_MAX caller can never stall a fully pinned ring. */
			shared->consumer_pinned_mask = (shared->last_acquired_slot >= 0)
				? (1u << (uint32_t)shared->last_acquired_slot)
				: 0u;
		}
		ReleaseSRWLockExclusive(&shared->lock);
		if (out_generation) *out_generation = gen;
		return 0;
	}
	uint64_t seq = shared->slot_sequence[slot];
	uint64_t presented_us = shared->slot_presented_us[slot];
	shared->last_acquired_slot = slot;
	if (release_all_prior)
		shared->consumer_pinned_mask = (1u << (uint32_t)slot);
	else
		shared->consumer_pinned_mask |= (1u << (uint32_t)slot);
	shared->read_frames.fetch_add(1u, std::memory_order_relaxed);
	uintptr_t resource = 0u;
	if (shared->share_kind == kShareKindSrv)
		resource = reinterpret_cast<uintptr_t>(shared->consumer_srvs[slot]);
	else if (shared->share_kind == kShareKindD3d12Resource)
		resource = reinterpret_cast<uintptr_t>(shared->consumer_d3d12_resources[slot]);
	else
		resource = reinterpret_cast<uintptr_t>(shared->shared_handles[slot]);
	ReleaseSRWLockExclusive(&shared->lock);
	if (out_slot) *out_slot = (uint32_t)slot;
	if (out_sequence) *out_sequence = seq;
	if (out_presented_us) *out_presented_us = presented_us;
	if (out_resource) *out_resource = resource;
	if (out_generation) *out_generation = gen;
	return 1;
}

void kiki_display_d3d11_get_stats(
	const kiki_display_d3d11_t *shared,
	uint64_t *out_published_frames, uint64_t *out_read_frames,
	uint64_t *out_latest_sequence)
{
	if (!shared) {
		if (out_published_frames) *out_published_frames = 0u;
		if (out_read_frames) *out_read_frames = 0u;
		if (out_latest_sequence) *out_latest_sequence = 0u;
		return;
	}
	if (out_published_frames)
		*out_published_frames = shared->published_frames.load(std::memory_order_relaxed);
	if (out_read_frames)
		*out_read_frames = shared->read_frames.load(std::memory_order_relaxed);
	if (out_latest_sequence)
		*out_latest_sequence = shared->latest_sequence.load(std::memory_order_acquire);
}

} // extern "C"

#else

extern "C" {

void kiki_display_d3d11_retain_device(void *d3d11_device) { (void)d3d11_device; }
void kiki_display_d3d11_release_device(void *d3d11_device) { (void)d3d11_device; }

kiki_display_d3d11_t *kiki_display_d3d11_create(
	void *angle_d3d11_device, uint32_t width, uint32_t height,
	uint32_t share_kind, uint32_t flags, uintptr_t host_graphics_handle,
	uint64_t generation)
{
	(void)angle_d3d11_device; (void)width; (void)height;
	(void)share_kind; (void)flags; (void)host_graphics_handle;
	(void)generation;
	return nullptr;
}

void kiki_display_d3d11_retain(kiki_display_d3d11_t *shared) { (void)shared; }
void kiki_display_d3d11_release(kiki_display_d3d11_t *shared) { (void)shared; }
void kiki_display_d3d11_reset(kiki_display_d3d11_t *shared, uint64_t new_generation) { (void)shared; (void)new_generation; }
void *kiki_display_d3d11_get_angle_texture(const kiki_display_d3d11_t *shared, uint32_t slot) { (void)shared; (void)slot; return nullptr; }
int kiki_display_d3d11_begin_write(kiki_display_d3d11_t *shared, uint32_t *out_slot, uint64_t *out_generation) { (void)shared; (void)out_slot; if (out_generation) *out_generation = 0u; return 0; }
void kiki_display_d3d11_flush_producer(kiki_display_d3d11_t *shared) { (void)shared; }
int kiki_display_d3d11_flush_producer_wait(kiki_display_d3d11_t *shared) { (void)shared; return 0; }
void kiki_display_d3d11_abort_write(kiki_display_d3d11_t *shared, uint32_t slot, int gpu_work_issued) { (void)shared; (void)slot; (void)gpu_work_issued; }
uint64_t kiki_display_d3d11_commit_write(kiki_display_d3d11_t *shared, uint32_t slot, uint64_t expected_generation, uint64_t presented_us) { (void)shared; (void)slot; (void)expected_generation; (void)presented_us; return 0u; }
uint32_t kiki_display_d3d11_width(const kiki_display_d3d11_t *shared) { (void)shared; return 0u; }
uint32_t kiki_display_d3d11_height(const kiki_display_d3d11_t *shared) { (void)shared; return 0u; }
uint32_t kiki_display_d3d11_share_kind(const kiki_display_d3d11_t *shared) { (void)shared; return 0u; }
int kiki_display_d3d11_has_producer_fence(const kiki_display_d3d11_t *shared) { (void)shared; return 0; }
uint32_t kiki_display_d3d11_flags(const kiki_display_d3d11_t *shared) { (void)shared; return 0u; }
uint64_t kiki_display_d3d11_generation(const kiki_display_d3d11_t *shared) { (void)shared; return 0u; }
uintptr_t kiki_display_d3d11_initial_resource(const kiki_display_d3d11_t *shared) { (void)shared; return 0u; }
int kiki_display_d3d11_acquire_frame(kiki_display_d3d11_t *shared, uint64_t after_sequence, uint32_t release_slot_mask, uint32_t *out_slot, uint64_t *out_sequence, uint64_t *out_presented_us, uintptr_t *out_resource, uint64_t *out_generation) {
	(void)shared; (void)after_sequence; (void)release_slot_mask;
	(void)out_slot; (void)out_sequence; (void)out_presented_us;
	(void)out_resource;
	if (out_generation) *out_generation = 0u;
	return 0;
}
void kiki_display_d3d11_get_stats(const kiki_display_d3d11_t *shared, uint64_t *out_published_frames, uint64_t *out_read_frames, uint64_t *out_latest_sequence) {
	(void)shared;
	if (out_published_frames) *out_published_frames = 0u;
	if (out_read_frames) *out_read_frames = 0u;
	if (out_latest_sequence) *out_latest_sequence = 0u;
}

} // extern "C"

#endif
