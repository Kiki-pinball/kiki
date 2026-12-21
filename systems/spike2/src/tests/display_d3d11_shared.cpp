#include "graphics/kiki_display_d3d11.h"
#include "graphics/kiki_gl_renderer.h"
#include "graphics/guest/gl_proto.h"

#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#if defined(_WIN32)
#include <windows.h>
#include <d3d11.h>
#include <d3d11_4.h>
#include <d3d12.h>
#include <dxgi.h>

static int g_d3d12_debug_layer_enabled = 0;

static int create_d3d12_device_for_angle(
	void *angle_dev_ptr, ID3D12Device **out_dev)
{
	if (!angle_dev_ptr || !out_dev)
		return 1;
	*out_dev = nullptr;
	auto *angle_dev = static_cast<ID3D11Device *>(angle_dev_ptr);
	IDXGIDevice *dxgi_dev = nullptr;
	if (FAILED(angle_dev->QueryInterface(__uuidof(IDXGIDevice), (void **)&dxgi_dev)) || !dxgi_dev)
		return 1;
	IDXGIAdapter *adapter = nullptr;
	HRESULT hr = dxgi_dev->GetAdapter(&adapter);
	dxgi_dev->Release();
	if (FAILED(hr) || !adapter)
		return 1;
	hr = D3D12CreateDevice(
		adapter, D3D_FEATURE_LEVEL_11_0,
		__uuidof(ID3D12Device), (void **)out_dev);
	adapter->Release();
	return (SUCCEEDED(hr) && *out_dev) ? 0 : 1;
}

static void append_cmd(
	uint8_t *buf, size_t *offset, uint16_t op, uint16_t flags,
	const void *payload, uint32_t size)
{
	struct gl_msg_header hdr;
	hdr.op = op;
	hdr.flags = flags;
	hdr.payload_len = size;
	memcpy(buf + *offset, &hdr, sizeof(hdr));
	*offset += sizeof(hdr);
	if (payload && size) {
		memcpy(buf + *offset, payload, size);
		*offset += size;
	}
}

static int read_srv_top_bottom(
	ID3D11Device *consumer_dev, ID3D11DeviceContext *consumer_ctx,
	ID3D11ShaderResourceView *srv, uint32_t W, uint32_t H,
	uint8_t top_px[4], uint8_t bot_px[4])
{
	ID3D11Resource *res = nullptr;
	srv->GetResource(&res);
	D3D11_TEXTURE2D_DESC stDesc = {};
	stDesc.Width = W;
	stDesc.Height = H;
	stDesc.MipLevels = 1;
	stDesc.ArraySize = 1;
	stDesc.Format = DXGI_FORMAT_R8G8B8A8_UNORM;
	stDesc.SampleDesc.Count = 1;
	stDesc.Usage = D3D11_USAGE_STAGING;
	stDesc.CPUAccessFlags = D3D11_CPU_ACCESS_READ;
	ID3D11Texture2D *staging = nullptr;
	if (!res || FAILED(consumer_dev->CreateTexture2D(&stDesc, nullptr, &staging))) {
		if (res) res->Release();
		return -1;
	}
	consumer_ctx->CopyResource(staging, res);
	D3D11_MAPPED_SUBRESOURCE map = {};
	int rc = -1;
	if (SUCCEEDED(consumer_ctx->Map(staging, 0, D3D11_MAP_READ, 0, &map))) {
		memcpy(top_px, (const uint8_t *)map.pData, 4);
		memcpy(bot_px, (const uint8_t *)map.pData + (H - 1u) * map.RowPitch, 4);
		consumer_ctx->Unmap(staging, 0);
		rc = 0;
	}
	staging->Release();
	res->Release();
	return rc;
}

static int verify_case(
	const char *label, int source_top_down, int rotate_180,
	int want_srgb, int bottom_left_origin,
	uint8_t expect_row0_r, uint8_t expect_rowH_r)
{
	const uint32_t W = 32u, H = 32u;
	kiki_gl_renderer_config_t cfg;
	memset(&cfg, 0, sizeof(cfg));
	cfg.width = W;
	cfg.height = H;
	cfg.capture_every_n_presents = 1u;
	cfg.present_source_top_down = (uint32_t)source_top_down;
	cfg.present_rotate_180 = (uint32_t)rotate_180;
	cfg.capture_rgba32_bottom_left = 1u;

	kiki_gl_renderer_t *renderer = NULL;
	if (kiki_gl_renderer_create(&cfg, &renderer) != 0 ||
	    kiki_gl_renderer_start(renderer) != 0) {
		fprintf(stderr, "[%s] renderer start failed: %s\n",
		        label, renderer ? kiki_gl_renderer_last_error(renderer) : "oom");
		kiki_gl_renderer_destroy(renderer);
		return 1;
	}

	void *angle_dev = kiki_gl_renderer_get_d3d11_device(renderer);
	if (!angle_dev) {
		printf("[%s] SKIP: ANGLE D3D11 device unavailable\n", label);
		kiki_gl_renderer_destroy(renderer);
		return 0;
	}

	ID3D11Device *consumer_dev = nullptr;
	ID3D11DeviceContext *consumer_ctx = nullptr;
	D3D_FEATURE_LEVEL fl;
	HRESULT hr = D3D11CreateDevice(
		nullptr, D3D_DRIVER_TYPE_HARDWARE, nullptr, 0, nullptr, 0,
		D3D11_SDK_VERSION, &consumer_dev, &fl, &consumer_ctx);
	if (FAILED(hr) || !consumer_dev || !consumer_ctx) {
		fprintf(stderr, "[%s] D3D11CreateDevice failed: 0x%08lx\n", label, hr);
		kiki_display_d3d11_release_device(angle_dev);
		kiki_gl_renderer_destroy(renderer);
		return 1;
	}

	/* Create a 1x1 probe SRV to test deriving ID3D11Device via ID3D11DeviceChild
	 * (the native-texture-pointer path a managed host uses). */
	D3D11_TEXTURE2D_DESC pdesc = {};
	pdesc.Width = 1;
	pdesc.Height = 1;
	pdesc.MipLevels = 1;
	pdesc.ArraySize = 1;
	pdesc.Format = DXGI_FORMAT_R8G8B8A8_UNORM;
	pdesc.SampleDesc.Count = 1;
	pdesc.Usage = D3D11_USAGE_DEFAULT;
	pdesc.BindFlags = D3D11_BIND_SHADER_RESOURCE;
	ID3D11Texture2D *probe_tex = nullptr;
	ID3D11ShaderResourceView *probe_srv = nullptr;
	if (FAILED(consumer_dev->CreateTexture2D(&pdesc, nullptr, &probe_tex)) ||
	    FAILED(consumer_dev->CreateShaderResourceView(probe_tex, nullptr, &probe_srv))) {
		fprintf(stderr, "[%s] probe SRV creation failed\n", label);
		if (probe_tex) probe_tex->Release();
		kiki_display_d3d11_release_device(angle_dev);
		consumer_ctx->Release();
		consumer_dev->Release();
		kiki_gl_renderer_destroy(renderer);
		return 1;
	}

	uint32_t flags = (1u << 1) /* HOST_HANDLE_IS_DEVICE_CHILD */ |
		(want_srgb ? (1u << 0) : 0u) |
		(bottom_left_origin ? (1u << 2) : 0u);
	kiki_display_d3d11_t *shared = kiki_display_d3d11_create(
		angle_dev, W, H, 2u /* D3D11_SRV */, flags,
		reinterpret_cast<uintptr_t>(probe_srv), 1u);
	kiki_display_d3d11_release_device(angle_dev);
	probe_srv->Release();
	probe_tex->Release();
	if (!shared) {
		fprintf(stderr, "[%s] kiki_display_d3d11_create failed\n", label);
		consumer_ctx->Release();
		consumer_dev->Release();
		kiki_gl_renderer_destroy(renderer);
		return 1;
	}

	/* Verify initial SRV format matches sRGB request. */
	auto *init_srv = reinterpret_cast<ID3D11ShaderResourceView *>(
		kiki_display_d3d11_initial_resource(shared));
	if (!init_srv) {
		fprintf(stderr, "[%s] missing initial SRV\n", label);
		kiki_display_d3d11_release(shared);
		consumer_ctx->Release();
		consumer_dev->Release();
		kiki_gl_renderer_destroy(renderer);
		return 1;
	}
	D3D11_SHADER_RESOURCE_VIEW_DESC srv_desc = {};
	init_srv->GetDesc(&srv_desc);
	DXGI_FORMAT expected_srv_fmt = want_srgb
		? DXGI_FORMAT_R8G8B8A8_UNORM_SRGB
		: DXGI_FORMAT_R8G8B8A8_UNORM;
	if (srv_desc.Format != expected_srv_fmt) {
		fprintf(stderr, "[%s] wrong SRV format: got=%u expected=%u\n",
		        label, (unsigned)srv_desc.Format, (unsigned)expected_srv_fmt);
		kiki_display_d3d11_release(shared);
		consumer_ctx->Release();
		consumer_dev->Release();
		kiki_gl_renderer_destroy(renderer);
		return 1;
	}

	if (kiki_gl_renderer_set_display_shared(renderer, shared) != 0) {
		fprintf(stderr, "[%s] kiki_gl_renderer_set_display_shared failed\n", label);
		kiki_display_d3d11_release(shared);
		consumer_ctx->Release();
		consumer_dev->Release();
		kiki_gl_renderer_destroy(renderer);
		return 1;
	}

	/* Verify slot 0 (initial_resource) was cleared to opaque black on GL thread. */
	{
		uint8_t init_top[4] = {1, 1, 1, 0}, init_bot[4] = {1, 1, 1, 0};
		if (read_srv_top_bottom(
		        consumer_dev, consumer_ctx, init_srv, W, H, init_top, init_bot) != 0 ||
		    init_top[0] != 0u || init_top[1] != 0u || init_top[2] != 0u || init_top[3] != 255u ||
		    init_bot[0] != 0u || init_bot[1] != 0u || init_bot[2] != 0u || init_bot[3] != 255u) {
			fprintf(stderr, "[%s] initial slot 0 not opaque black: top=(%u,%u,%u,%u)\n",
			        label, init_top[0], init_top[1], init_top[2], init_top[3]);
			goto fail;
		}
	}

	/* Submit 8 frames so we wrap around all 6 slots cleanly. Keep slot 0
	 * (initial_resource) pinned across frame 0, then release it, and hold
	 * pinned_slot across several subsequent frames to prove producer never
	 * overwrites a consumer-pinned slot. */
	{
		uint8_t cmd_buf[1024];
		uint64_t last_seq = 0;
		uintptr_t last_res = 0;
		uint32_t pinned_slot = UINT32_MAX;
		uintptr_t pinned_res = 0;
		uint32_t pending_release_mask = 1u << 0; /* release initial slot 0 after frame 0 */
		for (int f = 0; f < 8; ++f) {
			size_t off = 0;
			struct gl_payload_enable cap = { 0x0C11u /* GL_SCISSOR_TEST */ };
			append_cmd(cmd_buf, &off, GL_OP_GL_ENABLE, 0, &cap, sizeof(cap));
			struct gl_payload_viewport sc0 = { 0, 0, (int32_t)W, (int32_t)(H / 2u) };
			append_cmd(cmd_buf, &off, GL_OP_GL_SCISSOR, 0, &sc0, sizeof(sc0));
			float bot_r = (f == 1) ? (55.0f / 255.0f) : (100.0f / 255.0f);
			struct gl_payload_clear_color cc0 = { bot_r, 20.0f / 255.0f, 30.0f / 255.0f, 0.0f };
			append_cmd(cmd_buf, &off, GL_OP_GL_CLEAR_COLOR, 0, &cc0, sizeof(cc0));
			struct gl_payload_clear clr = { 0x00004000u /* GL_COLOR_BUFFER_BIT */ };
			append_cmd(cmd_buf, &off, GL_OP_GL_CLEAR, 0, &clr, sizeof(clr));
			struct gl_payload_viewport sc1 = { 0, (int32_t)(H / 2u), (int32_t)W, (int32_t)(H / 2u) };
			append_cmd(cmd_buf, &off, GL_OP_GL_SCISSOR, 0, &sc1, sizeof(sc1));
			float top_r = (f == 1) ? (155.0f / 255.0f) : (210.0f / 255.0f);
			struct gl_payload_clear_color cc1 = { top_r, 120.0f / 255.0f, 40.0f / 255.0f, 0.0f };
			append_cmd(cmd_buf, &off, GL_OP_GL_CLEAR_COLOR, 0, &cc1, sizeof(cc1));
			append_cmd(cmd_buf, &off, GL_OP_GL_CLEAR, 0, &clr, sizeof(clr));
			append_cmd(cmd_buf, &off, GL_OP_GL_DISABLE, 0, &cap, sizeof(cap));
			struct gl_payload_present pres = {};
			pres.width = (int32_t)W;
			pres.height = (int32_t)H;
			pres.flags = GL_PRESENT_FLAG_NO_YFLIP;
			pres.read_fbo = 0;
			append_cmd(cmd_buf, &off, GL_OP_GL_PRESENT, 0, &pres, sizeof(pres));

			uint8_t *reply = NULL;
			size_t reply_bytes = 0;
			if (kiki_gl_renderer_submit(renderer, cmd_buf, off, &reply, &reply_bytes) != 0) {
				fprintf(stderr, "[%s] submit frame %d failed\n", label, f);
				free(reply);
				goto fail;
			}
			free(reply);
			reply = NULL;
			reply_bytes = 0;
			struct gl_msg_header fin = { GL_OP_GL_FINISH, GL_FLAG_SYNC, 0 };
			if (kiki_gl_renderer_submit(renderer, &fin, sizeof(fin), &reply, &reply_bytes) != 0) {
				fprintf(stderr, "[%s] sync finish frame %d failed\n", label, f);
				free(reply);
				goto fail;
			}
			free(reply);

			uint32_t slot = 0;
			uint64_t seq = 0, pres_us = 0, gen = 0;
			uintptr_t res = 0;
			uint32_t rel_mask = pending_release_mask;
			pending_release_mask = 0u;
			int acquired = 0;
			for (int attempt = 0; attempt < 400; ++attempt) {
				if (kiki_display_d3d11_acquire_frame(
				        shared, last_seq, rel_mask, &slot, &seq, &pres_us, &res, &gen)) {
					acquired = 1;
					break;
				}
				rel_mask = 0u;
				Sleep(2);
			}
			if (!acquired || seq <= last_seq || res == 0u || gen != 1u) {
				fprintf(stderr, "[%s] acquire frame %d failed\n", label, f);
				goto fail;
			}
			if (f == 1) {
				/* Pin frame 1 (distinct colors 55/155) without releasing it until after frame 6. */
				pinned_slot = slot;
				pinned_res = res;
			} else {
				if (pinned_slot != UINT32_MAX && slot == pinned_slot) {
					fprintf(stderr, "[%s] producer overwrote consumer-pinned slot %u on frame %d!\n",
					        label, pinned_slot, f);
					goto fail;
				}
				pending_release_mask |= (1u << slot);
			}
			if (f == 6 && pinned_slot != UINT32_MAX) {
				/* Verify pinned frame 1 pixels were untouched across 5 subsequent presents! */
				uint8_t ptop[4] = {}, pbot[4] = {};
				if (read_srv_top_bottom(
				        consumer_dev, consumer_ctx,
				        reinterpret_cast<ID3D11ShaderResourceView *>(pinned_res),
				        W, H, ptop, pbot) != 0 ||
				    (ptop[0] != 55u && ptop[0] != 155u) ||
				    (pbot[0] != 55u && pbot[0] != 155u) ||
				    ptop[0] == pbot[0]) {
					fprintf(stderr, "[%s] pinned slot %u pixels corrupted: top_r=%u bot_r=%u\n",
					        label, pinned_slot, ptop[0], pbot[0]);
					goto fail;
				}
				pending_release_mask |= (1u << pinned_slot);
				pinned_slot = UINT32_MAX;
			}
			last_seq = seq;
			last_res = res;
		}

		/* Read back the final consumer SRV via staging texture on consumer_dev. */
		uint8_t top_px[4] = {}, bot_px[4] = {};
		if (read_srv_top_bottom(
		        consumer_dev, consumer_ctx,
		        reinterpret_cast<ID3D11ShaderResourceView *>(last_res),
		        W, H, top_px, bot_px) != 0) {
			fprintf(stderr, "[%s] staging texture failed\n", label);
			goto fail;
		}

		kiki_gl_renderer_stats_t rstats = {};
		kiki_gl_renderer_get_stats(renderer, &rstats);
		if (rstats.shared_gpu_presents != 8u) {
			fprintf(stderr, "[%s] expected 8 shared_gpu_presents, got %llu\n",
			        label, (unsigned long long)rstats.shared_gpu_presents);
			goto fail;
		}
		if (top_px[0] != expect_row0_r || top_px[3] != 255u ||
		    bot_px[0] != expect_rowH_r || bot_px[3] != 255u) {
			fprintf(stderr,
			        "[%s] pixel mismatch: row0=(%u,%u,%u,%u) expect_r=%u "
			        "rowH=(%u,%u,%u,%u) expect_r=%u\n",
			        label,
			        top_px[0], top_px[1], top_px[2], top_px[3], expect_row0_r,
			        bot_px[0], bot_px[1], bot_px[2], bot_px[3], expect_rowH_r);
			goto fail;
		}
		printf("[%s] PASS (shared_gpu_presents=%llu row0=(%u,%u,%u,%u) rowH=(%u,%u,%u,%u))\n",
		       label, (unsigned long long)rstats.shared_gpu_presents,
		       top_px[0], top_px[1], top_px[2], top_px[3],
		       bot_px[0], bot_px[1], bot_px[2], bot_px[3]);

		/* Verify UINT32_MAX release-all unpins stale slots even when ALL slots
		 * are pinned and no newer frame exists (prevents stall on a full ring). */
		for (uint32_t p = 0; p < KIKI_DISPLAY_D3D11_SLOT_COUNT; ++p) {
			uint32_t ws = 0;
			uint64_t wg = 0;
			if (!kiki_display_d3d11_begin_write(shared, &ws, &wg))
				break;
			(void)kiki_display_d3d11_commit_write(shared, ws, wg, 1000u + p);
			uint32_t aslot = 0;
			uint64_t aseq = 0, aus = 0, agen = 0;
			uintptr_t ares = 0;
			if (kiki_display_d3d11_acquire_frame(
			        shared, last_seq, 0u, &aslot, &aseq, &aus, &ares, &agen))
				last_seq = aseq;
		}
		uint32_t write_slot = 0;
		uint64_t write_gen = 0;
		if (kiki_display_d3d11_begin_write(shared, &write_slot, &write_gen)) {
			fprintf(stderr, "[%s] expected ring to be fully pinned before UINT32_MAX check\n", label);
			goto fail;
		}
		uint32_t dummy_slot = 0;
		uint64_t dummy_seq = 0, dummy_us = 0, dummy_gen = 0;
		uintptr_t dummy_res = 0;
		if (kiki_display_d3d11_acquire_frame(
		        shared, last_seq, UINT32_MAX, &dummy_slot, &dummy_seq,
		        &dummy_us, &dummy_res, &dummy_gen) != 0) {
			fprintf(stderr, "[%s] unexpected newer frame during idle UINT32_MAX check\n", label);
			goto fail;
		}
		if (!kiki_display_d3d11_begin_write(shared, &write_slot, &write_gen)) {
			fprintf(stderr, "[%s] UINT32_MAX failed to unpin fully pinned ring when idle\n", label);
			goto fail;
		}
	}

	if (kiki_gl_renderer_set_display_shared(renderer, NULL) != 0) {
		fprintf(stderr, "[%s] detach failed\n", label);
		goto fail;
	}
	kiki_display_d3d11_release(shared);
	consumer_ctx->Release();
	consumer_dev->Release();
	kiki_gl_renderer_destroy(renderer);
	return 0;

fail:
	(void)kiki_gl_renderer_set_display_shared(renderer, NULL);
	kiki_display_d3d11_release(shared);
	consumer_ctx->Release();
	consumer_dev->Release();
	kiki_gl_renderer_destroy(renderer);
	return 1;
}

static int read_d3d12_top_bottom(
	ID3D12Device *dev, ID3D12CommandQueue *queue,
	ID3D12Resource *res, uint32_t W, uint32_t H,
	uint8_t top_px[4], uint8_t bot_px[4])
{
	const uint32_t pitch = ((W * 4u) + 255u) & ~255u;
	ID3D12CommandAllocator *alloc = nullptr;
	ID3D12GraphicsCommandList *cmd = nullptr;
	ID3D12Resource *rb = nullptr;
	ID3D12Fence *fence = nullptr;
	HANDLE ev = nullptr;
	int rc = -1;
	D3D12_HEAP_PROPERTIES hp = {};
	D3D12_RESOURCE_DESC rbd = {};
	D3D12_TEXTURE_COPY_LOCATION src = {}, dst = {};
	ID3D12CommandList *lists[1];
	uint8_t *mapped = nullptr;
	int submitted = 0;
	int gpu_done = 0;

	if (FAILED(dev->CreateFence(0, D3D12_FENCE_FLAG_NONE, __uuidof(ID3D12Fence), (void **)&fence)) || !fence)
		goto done;
	ev = CreateEventW(nullptr, FALSE, FALSE, nullptr);
	if (!ev)
		goto done;
	if (FAILED(dev->CreateCommandAllocator(
	        D3D12_COMMAND_LIST_TYPE_DIRECT, __uuidof(ID3D12CommandAllocator), (void **)&alloc)) ||
	    FAILED(dev->CreateCommandList(
	        0, D3D12_COMMAND_LIST_TYPE_DIRECT, alloc, nullptr,
	        __uuidof(ID3D12GraphicsCommandList), (void **)&cmd)))
		goto done;

	hp.Type = D3D12_HEAP_TYPE_READBACK;
	rbd.Dimension = D3D12_RESOURCE_DIMENSION_BUFFER;
	rbd.Width = (UINT64)pitch * H;
	rbd.Height = 1;
	rbd.DepthOrArraySize = 1;
	rbd.MipLevels = 1;
	rbd.SampleDesc.Count = 1;
	rbd.Layout = D3D12_TEXTURE_LAYOUT_ROW_MAJOR;
	if (FAILED(dev->CreateCommittedResource(
	        &hp, D3D12_HEAP_FLAG_NONE, &rbd, D3D12_RESOURCE_STATE_COPY_DEST,
	        nullptr, __uuidof(ID3D12Resource), (void **)&rb)))
		goto done;

	src.pResource = res;
	src.Type = D3D12_TEXTURE_COPY_TYPE_SUBRESOURCE_INDEX;
	src.SubresourceIndex = 0;
	dst.pResource = rb;
	dst.Type = D3D12_TEXTURE_COPY_TYPE_PLACED_FOOTPRINT;
	dst.PlacedFootprint.Offset = 0;
	dst.PlacedFootprint.Footprint.Format = DXGI_FORMAT_R8G8B8A8_UNORM;
	dst.PlacedFootprint.Footprint.Width = W;
	dst.PlacedFootprint.Footprint.Height = H;
	dst.PlacedFootprint.Footprint.Depth = 1;
	dst.PlacedFootprint.Footprint.RowPitch = pitch;
	cmd->CopyTextureRegion(&dst, 0, 0, 0, &src, nullptr);
	if (FAILED(cmd->Close()))
		goto done;
	lists[0] = cmd;
	queue->ExecuteCommandLists(1, lists);
	submitted = 1;

	if (FAILED(queue->Signal(fence, 1)) || FAILED(fence->SetEventOnCompletion(1, ev)))
		goto done;
	if (WaitForSingleObject(ev, 5000) != WAIT_OBJECT_0 ||
	    fence->GetCompletedValue() == UINT64_MAX)
		goto done;
	gpu_done = 1;
	if (SUCCEEDED(rb->Map(0, nullptr, (void **)&mapped)) && mapped) {
		memcpy(top_px, mapped, 4);
		memcpy(bot_px, mapped + (size_t)(H - 1u) * pitch, 4);
		rb->Unmap(0, nullptr);
		rc = 0;
	}

done:
	if (submitted && !gpu_done && dev->GetDeviceRemovedReason() == S_OK) {
		/* Keep submitted GPU objects alive if completion could not be confirmed
		 * while the device is still active, avoiding D3D12 GPU use-after-free.
		 * Return -2 so the caller also keeps the borrowed source texture alive. */
		if (ev) CloseHandle(ev);
		return -2;
	}
	if (ev) CloseHandle(ev);
	if (fence) fence->Release();
	if (rb) rb->Release();
	if (cmd) cmd->Release();
	if (alloc) alloc->Release();
	return rc;
}

static int verify_d3d12_case(
	const char *label, int source_top_down, int rotate_180,
	int want_srgb, int bottom_left_origin, int use_device_child,
	uint8_t expect_row0_r, uint8_t expect_rowH_r)
{
	const uint32_t W = 32u, H = 32u;
	kiki_gl_renderer_config_t cfg;
	memset(&cfg, 0, sizeof(cfg));
	cfg.width = W;
	cfg.height = H;
	cfg.capture_every_n_presents = 1u;
	cfg.present_source_top_down = (uint32_t)source_top_down;
	cfg.present_rotate_180 = (uint32_t)rotate_180;
	cfg.capture_rgba32_bottom_left = 1u;

	kiki_gl_renderer_t *renderer = NULL;
	if (kiki_gl_renderer_create(&cfg, &renderer) != 0 ||
	    kiki_gl_renderer_start(renderer) != 0) {
		fprintf(stderr, "[%s] renderer start failed\n", label);
		kiki_gl_renderer_destroy(renderer);
		return 1;
	}

	void *angle_dev = kiki_gl_renderer_get_d3d11_device(renderer);
	if (!angle_dev) {
		printf("[%s] SKIP: ANGLE D3D11 device unavailable\n", label);
		kiki_gl_renderer_destroy(renderer);
		return 0;
	}

	ID3D12Device *dev12 = nullptr;
	ID3D12CommandQueue *queue12 = nullptr;
	if (create_d3d12_device_for_angle(angle_dev, &dev12) != 0 || !dev12) {
		printf("[%s] SKIP: D3D12 device unavailable on ANGLE adapter\n", label);
		kiki_display_d3d11_release_device(angle_dev);
		kiki_gl_renderer_destroy(renderer);
		return 0;
	}
	D3D12_COMMAND_QUEUE_DESC qd = {};
	qd.Type = D3D12_COMMAND_LIST_TYPE_DIRECT;
	if (FAILED(dev12->CreateCommandQueue(&qd, __uuidof(ID3D12CommandQueue), (void **)&queue12)) || !queue12) {
		dev12->Release();
		kiki_display_d3d11_release_device(angle_dev);
		kiki_gl_renderer_destroy(renderer);
		return 1;
	}

	/* Null host handle must be rejected cleanly for D3D12 share kind. */
	if (kiki_display_d3d11_create(angle_dev, W, H, 3u, 0u, 0u, 1u) != NULL) {
		fprintf(stderr, "[%s] expected NULL for zero D3D12 host handle\n", label);
		queue12->Release(); dev12->Release();
		kiki_display_d3d11_release_device(angle_dev);
		kiki_gl_renderer_destroy(renderer);
		return 1;
	}

	ID3D12Resource *probe_res = nullptr;
	uintptr_t host_handle = reinterpret_cast<uintptr_t>(dev12);
	uint32_t flags = (want_srgb ? 1u : 0u) | (bottom_left_origin ? 4u : 0u);
	if (use_device_child) {
		D3D12_HEAP_PROPERTIES hp = {};
		hp.Type = D3D12_HEAP_TYPE_DEFAULT;
		D3D12_RESOURCE_DESC pd = {};
		pd.Dimension = D3D12_RESOURCE_DIMENSION_TEXTURE2D;
		pd.Width = 1; pd.Height = 1; pd.DepthOrArraySize = 1; pd.MipLevels = 1;
		pd.Format = DXGI_FORMAT_R8G8B8A8_UNORM; pd.SampleDesc.Count = 1;
		if (FAILED(dev12->CreateCommittedResource(
		        &hp, D3D12_HEAP_FLAG_NONE, &pd, D3D12_RESOURCE_STATE_COMMON,
		        nullptr, __uuidof(ID3D12Resource), (void **)&probe_res)) || !probe_res) {
			queue12->Release(); dev12->Release();
			kiki_display_d3d11_release_device(angle_dev);
			kiki_gl_renderer_destroy(renderer);
			return 1;
		}
		host_handle = reinterpret_cast<uintptr_t>(probe_res);
		flags |= 2u; /* HOST_HANDLE_IS_DEVICE_CHILD */
	}

	kiki_display_d3d11_t *shared = kiki_display_d3d11_create(
		angle_dev, W, H, 3u, flags, host_handle, 77u);
	if (probe_res) probe_res->Release();
	kiki_display_d3d11_release_device(angle_dev);
	if (!shared) {
		fprintf(stderr, "[%s] kiki_display_d3d11_create(D3D12) failed\n", label);
		queue12->Release(); dev12->Release();
		kiki_gl_renderer_destroy(renderer);
		return 1;
	}

	uint32_t slot = 0;
	uint64_t seq = 0, pres_us = 0, gen = 0;
	uintptr_t res_ptr = 0;
	int acquired = 0;

	/* Verify initial_resource is a valid ID3D12Resource* backed by
	 * DXGI_FORMAT_R8G8B8A8_TYPELESS in both sRGB and Gamma color modes. */
	auto *init_res = reinterpret_cast<ID3D12Resource *>(kiki_display_d3d11_initial_resource(shared));
	if (!init_res) {
		fprintf(stderr, "[%s] missing initial D3D12 resource\n", label);
		goto fail12;
	}
	if (init_res->GetDesc().Format != DXGI_FORMAT_R8G8B8A8_TYPELESS) {
		fprintf(stderr, "[%s] expected TYPELESS backing format, got %u\n",
		        label, (unsigned)init_res->GetDesc().Format);
		goto fail12;
	}
	{
		D3D12_DESCRIPTOR_HEAP_DESC hd = {};
		hd.NumDescriptors = 1;
		hd.Type = D3D12_DESCRIPTOR_HEAP_TYPE_CBV_SRV_UAV;
		ID3D12DescriptorHeap *heap = nullptr;
		if (FAILED(dev12->CreateDescriptorHeap(&hd, __uuidof(ID3D12DescriptorHeap), (void **)&heap))) {
			fprintf(stderr, "[%s] CreateDescriptorHeap failed\n", label);
			goto fail12;
		}
		D3D12_SHADER_RESOURCE_VIEW_DESC sd = {};
		sd.Format = want_srgb ? DXGI_FORMAT_R8G8B8A8_UNORM_SRGB : DXGI_FORMAT_R8G8B8A8_UNORM;
		sd.ViewDimension = D3D12_SRV_DIMENSION_TEXTURE2D;
		sd.Shader4ComponentMapping = D3D12_DEFAULT_SHADER_4_COMPONENT_MAPPING;
		sd.Texture2D.MipLevels = 1;
		dev12->CreateShaderResourceView(init_res, &sd, heap->GetCPUDescriptorHandleForHeapStart());
		heap->Release();
	}

	if (kiki_gl_renderer_set_display_shared(renderer, shared) != 0) {
		fprintf(stderr, "[%s] set_display_shared failed\n", label);
		goto fail12;
	}

	/* Initial slot 0 must already be GPU-completed opaque black (0,0,0,255). */
	{
		uint8_t top_px[4] = {}, bot_px[4] = {};
		int rrc = read_d3d12_top_bottom(dev12, queue12, init_res, W, H, top_px, bot_px);
		if (rrc == -2) {
			fprintf(stderr, "[%s] initial slot 0 readback timed out while GPU active\n", label);
			return 1;
		}
		if (rrc != 0 ||
		    top_px[0] != 0u || top_px[3] != 255u || bot_px[0] != 0u || bot_px[3] != 255u) {
			fprintf(stderr, "[%s] initial slot 0 not opaque black: (%u,%u,%u,%u)\n",
			        label, top_px[0], top_px[1], top_px[2], top_px[3]);
			goto fail12;
		}
	}

	/* Submit a two-half split frame (bottom R=100, top R=210) and present
	 * asynchronously (no GL_FINISH) so acquisition exercises ID3D11Fence gating. */
	{
		uint8_t cmds[1024];
		size_t off = 0;
		struct gl_payload_enable cap = { 0x0C11u /* GL_SCISSOR_TEST */ };
		append_cmd(cmds, &off, GL_OP_GL_ENABLE, 0, &cap, sizeof(cap));
		struct gl_payload_viewport sc_bot = { 0, 0, (int32_t)W, (int32_t)(H / 2u) };
		append_cmd(cmds, &off, GL_OP_GL_SCISSOR, 0, &sc_bot, sizeof(sc_bot));
		struct gl_payload_clear_color c_bot = { 100.0f / 255.0f, 40.0f / 255.0f, 10.0f / 255.0f, 0.0f };
		append_cmd(cmds, &off, GL_OP_GL_CLEAR_COLOR, 0, &c_bot, sizeof(c_bot));
		struct gl_payload_clear cm = { 0x00004000u };
		append_cmd(cmds, &off, GL_OP_GL_CLEAR, 0, &cm, sizeof(cm));
		struct gl_payload_viewport sc_top = { 0, (int32_t)(H / 2u), (int32_t)W, (int32_t)(H / 2u) };
		append_cmd(cmds, &off, GL_OP_GL_SCISSOR, 0, &sc_top, sizeof(sc_top));
		struct gl_payload_clear_color c_top = { 210.0f / 255.0f, 80.0f / 255.0f, 20.0f / 255.0f, 0.0f };
		append_cmd(cmds, &off, GL_OP_GL_CLEAR_COLOR, 0, &c_top, sizeof(c_top));
		append_cmd(cmds, &off, GL_OP_GL_CLEAR, 0, &cm, sizeof(cm));
		append_cmd(cmds, &off, GL_OP_GL_DISABLE, 0, &cap, sizeof(cap));
		struct gl_payload_present pres = {};
		pres.width = (int32_t)W;
		pres.height = (int32_t)H;
		pres.flags = GL_PRESENT_FLAG_NO_YFLIP;
		pres.read_fbo = 0;
		append_cmd(cmds, &off, GL_OP_GL_PRESENT, 0, &pres, sizeof(pres));
		uint8_t *reply = NULL;
		size_t reply_bytes = 0;
		if (kiki_gl_renderer_submit(renderer, cmds, off, &reply, &reply_bytes) != 0) {
			fprintf(stderr, "[%s] submit failed\n", label);
			free(reply);
			goto fail12;
		}
		free(reply);
	}

	for (int attempt = 0; attempt < 400; ++attempt) {
		if (kiki_display_d3d11_acquire_frame(
		        shared, 0u, 1u << 0, &slot, &seq, &pres_us, &res_ptr, &gen)) {
			acquired = 1;
			break;
		}
		Sleep(5);
	}
	if (!acquired || !res_ptr || gen != 77u || seq == 0u) {
		fprintf(stderr, "[%s] D3D12 acquire failed (acq=%d res=%p gen=%llu)\n",
		        label, acquired, (void *)res_ptr, (unsigned long long)gen);
		goto fail12;
	}
	{
		uint8_t top_px[4] = {}, bot_px[4] = {};
		int rrc = read_d3d12_top_bottom(dev12, queue12, reinterpret_cast<ID3D12Resource *>(res_ptr),
		        W, H, top_px, bot_px);
		if (rrc == -2) {
			fprintf(stderr, "[%s] D3D12 readback timed out while GPU active\n", label);
			return 1;
		}
		if (rrc != 0) {
			fprintf(stderr, "[%s] D3D12 readback failed\n", label);
			goto fail12;
		}
		if (abs((int)top_px[0] - (int)expect_row0_r) > 2 ||
		    abs((int)bot_px[0] - (int)expect_rowH_r) > 2 ||
		    top_px[3] != 255u || bot_px[3] != 255u) {
			fprintf(stderr, "[%s] D3D12 pixel mismatch: row0=(%u,%u,%u,%u) expR=%u, rowH=(%u,%u,%u,%u) expR=%u\n",
			        label, top_px[0], top_px[1], top_px[2], top_px[3], expect_row0_r,
			        bot_px[0], bot_px[1], bot_px[2], bot_px[3], expect_rowH_r);
			goto fail12;
		}
		printf("[%s] PASS (D3D12 slot=%u seq=%llu row0.R=%u rowH.R=%u dbg=%s)\n",
		       label, slot, (unsigned long long)seq, top_px[0], bot_px[0],
		       g_d3d12_debug_layer_enabled ? "on" : "unavailable");
	}

	/* Verify D3D12 Debug Layer reported 0 warnings/errors when active. */
	{
		ID3D12InfoQueue *iq = nullptr;
		HRESULT iqhr = dev12->QueryInterface(__uuidof(ID3D12InfoQueue), (void **)&iq);
		if (g_d3d12_debug_layer_enabled && (FAILED(iqhr) || !iq)) {
			fprintf(stderr, "[%s] D3D12 Debug Layer enabled but ID3D12InfoQueue unavailable\n", label);
			goto fail12;
		}
		if (iq) {
			UINT64 msgs = iq->GetNumStoredMessages();
			for (UINT64 i = 0; i < msgs; ++i) {
				SIZE_T len = 0;
				iq->GetMessage(i, nullptr, &len);
				auto *m = (D3D12_MESSAGE *)malloc(len);
				if (m) {
					iq->GetMessage(i, m, &len);
					fprintf(stderr, "[%s] D3D12_DBG[%d]: %s\n", label, (int)m->Severity, m->pDescription);
					free(m);
				}
			}
			iq->Release();
			if (msgs != 0) {
				fprintf(stderr, "[%s] expected 0 D3D12 debug messages, got %llu\n",
				        label, (unsigned long long)msgs);
				goto fail12;
			}
		}
	}

	if (kiki_gl_renderer_set_display_shared(renderer, NULL) != 0)
		goto fail12;
	kiki_display_d3d11_release(shared);
	queue12->Release();
	dev12->Release();
	kiki_gl_renderer_destroy(renderer);
	return 0;

fail12:
	(void)kiki_gl_renderer_set_display_shared(renderer, NULL);
	kiki_display_d3d11_release(shared);
	queue12->Release();
	dev12->Release();
	kiki_gl_renderer_destroy(renderer);
	return 1;
}

/* Deterministically tests D3D12 producer-fence gating, in-flight slot
 * exclusion, newest-ready selection, reset fence preservation, stale
 * generation rejection, and idle UINT32_MAX unpinning using a shared
 * GPU blocker fence on the D3D11 immediate context. */
static int verify_d3d12_sync_semantics(void)
{
	const uint32_t W = 32u, H = 32u;
	kiki_gl_renderer_config_t cfg;
	memset(&cfg, 0, sizeof(cfg));
	cfg.width = W;
	cfg.height = H;
	cfg.capture_every_n_presents = 1u;

	kiki_gl_renderer_t *renderer = NULL;
	if (kiki_gl_renderer_create(&cfg, &renderer) != 0 ||
	    kiki_gl_renderer_start(renderer) != 0) {
		fprintf(stderr, "[d3d12_sync] renderer start failed\n");
		kiki_gl_renderer_destroy(renderer);
		return 1;
	}
	void *angle_dev_ptr = kiki_gl_renderer_get_d3d11_device(renderer);
	if (!angle_dev_ptr) {
		printf("[d3d12_sync] SKIP: ANGLE D3D11 device unavailable\n");
		kiki_gl_renderer_destroy(renderer);
		return 0;
	}
	ID3D12Device *dev12 = nullptr;
	if (create_d3d12_device_for_angle(angle_dev_ptr, &dev12) != 0 || !dev12) {
		printf("[d3d12_sync] SKIP: D3D12 device unavailable\n");
		kiki_display_d3d11_release_device(angle_dev_ptr);
		kiki_gl_renderer_destroy(renderer);
		return 0;
	}

	auto *dev11 = static_cast<ID3D11Device *>(angle_dev_ptr);
	ID3D11Device5 *dev11_5 = nullptr;
	ID3D11DeviceContext *ctx11 = nullptr;
	ID3D11DeviceContext4 *ctx11_4 = nullptr;
	ID3D11Multithread *mt11 = nullptr;
	ID3D12Fence *blocker12 = nullptr;
	ID3D11Fence *blocker11 = nullptr;
	HANDLE blocker_handle = nullptr;
	kiki_display_d3d11_t *shared = nullptr;
	int rc = 1;
	uint32_t s1 = 0, s2 = 0, s3 = 0, s4 = 0, acq_slot = 0;
	uint64_t g1 = 0, g2 = 0, g3 = 0, g4 = 0;
	uint64_t seq1 = 0, seq2 = 0, acq_seq = 0, acq_us = 0, acq_gen = 0;
	uintptr_t acq_res = 0;
	uint32_t pinned_mask = 0u;
	uint64_t last_seq = 0u;

	if (FAILED(dev11->QueryInterface(__uuidof(ID3D11Device5), (void **)&dev11_5)) || !dev11_5)
		goto cleanup;
	dev11->GetImmediateContext(&ctx11);
	if (!ctx11 ||
	    FAILED(ctx11->QueryInterface(__uuidof(ID3D11DeviceContext4), (void **)&ctx11_4)) ||
	    !ctx11_4)
		goto cleanup;
	(void)dev11->QueryInterface(__uuidof(ID3D11Multithread), (void **)&mt11);
	if (mt11) mt11->SetMultithreadProtected(TRUE);

	if (FAILED(dev12->CreateFence(0, D3D12_FENCE_FLAG_SHARED,
	        __uuidof(ID3D12Fence), (void **)&blocker12)) || !blocker12)
		goto cleanup;
	if (FAILED(dev12->CreateSharedHandle(blocker12, nullptr, GENERIC_ALL, nullptr, &blocker_handle)) ||
	    !blocker_handle)
		goto cleanup;
	if (FAILED(dev11_5->OpenSharedFence(blocker_handle, __uuidof(ID3D11Fence), (void **)&blocker11)) ||
	    !blocker11) {
		CloseHandle(blocker_handle);
		blocker_handle = nullptr;
		goto cleanup;
	}
	CloseHandle(blocker_handle);
	blocker_handle = nullptr;

	shared = kiki_display_d3d11_create(
		angle_dev_ptr, W, H, 3u, 1u | 4u, reinterpret_cast<uintptr_t>(dev12), 10u);
	if (!shared) {
		fprintf(stderr, "[d3d12_sync] create failed\n");
		goto cleanup;
	}

	/* 1. Hold ANGLE GPU queue pending behind blocker11 >= 1. */
	if (mt11) mt11->Enter();
	ctx11_4->Wait(blocker11, 1);
	ctx11->Flush();
	if (mt11) mt11->Leave();

	/* Commit slots 1..4 while GPU is blocked; acquire MUST return 0. */
	if (!kiki_display_d3d11_begin_write(shared, &s1, &g1) || g1 != 10u || s1 == 0u) {
		fprintf(stderr, "[d3d12_sync] begin_write s1 failed\n");
		goto cleanup;
	}
	seq1 = kiki_display_d3d11_commit_write(shared, s1, g1, 100u);
	if (seq1 == 0u) {
		fprintf(stderr, "[d3d12_sync] commit_write s1 failed\n");
		goto cleanup;
	}
	if (kiki_display_d3d11_acquire_frame(shared, 0u, 0u, &acq_slot, &acq_seq, &acq_us, &acq_res, &acq_gen)) {
		fprintf(stderr, "[d3d12_sync] acquire returned incomplete GPU slot %u\n", acq_slot);
		goto cleanup;
	}

	/* Fill 3 more pending slots so 4 of 5 non-pinned slots are in flight. */
	for (int k = 0; k < 3; ++k) {
		if (!kiki_display_d3d11_begin_write(shared, &s2, &g2) || s2 == 0u || s2 == s1) {
			fprintf(stderr, "[d3d12_sync] begin_write pending[%d] failed\n", k);
			goto cleanup;
		}
		seq2 = kiki_display_d3d11_commit_write(shared, s2, g2, 200u + (uint64_t)k);
		if (seq2 <= seq1) {
			fprintf(stderr, "[d3d12_sync] commit_write pending[%d] failed\n", k);
			goto cleanup;
		}
	}

	/* 2. Reset generation while those 4 slots are STILL pending on GPU.
	 * Only the 1 remaining untouched slot (s3) may be allocated; stale-gen
	 * commit still fences s3 without publishing, after which ALL 5 non-pinned
	 * slots are fenced pending and begin_write() MUST return 0 (proving reset
	 * preserved every pending slot's fence value). */
	kiki_display_d3d11_reset(shared, 20u);
	if (!kiki_display_d3d11_begin_write(shared, &s3, &g3) ||
	    g3 != 20u || s3 == 0u || s3 == s1 || s3 == s2) {
		fprintf(stderr, "[d3d12_sync] reset lost fence protection (s1=%u s2=%u s3=%u g3=%llu)\n",
		        s1, s2, s3, (unsigned long long)g3);
		goto cleanup;
	}
	/* Stale generation commit must NOT publish, but must fence s3 and release reservation. */
	if (kiki_display_d3d11_commit_write(shared, s3, 10u, 300u) != 0u) {
		fprintf(stderr, "[d3d12_sync] stale generation commit unexpectedly published\n");
		goto cleanup;
	}
	/* Every non-pinned slot (1..5) is now pending behind blocker11; begin_write MUST fail. */
	if (kiki_display_d3d11_begin_write(shared, &s4, &g4)) {
		fprintf(stderr, "[d3d12_sync] reset failed to preserve pending slot fences (reused slot %u)\n", s4);
		goto cleanup;
	}

	/* 3. Unblock GPU (blocker=1) and wait for completion. Pre-reset frames must stay hidden. */
	blocker12->Signal(1);
	if (!kiki_display_d3d11_flush_producer_wait(shared)) {
		fprintf(stderr, "[d3d12_sync] flush_producer_wait after unblock failed\n");
		goto cleanup;
	}
	if (kiki_display_d3d11_acquire_frame(shared, 0u, 0u, &acq_slot, &acq_seq, &acq_us, &acq_res, &acq_gen)) {
		fprintf(stderr, "[d3d12_sync] acquired pre-reset/stale frame unexpectedly\n");
		goto cleanup;
	}

	/* 4. Newest-ready selection: commit completed frame A (s3), then block GPU
	 * (blocker=2) and commit pending frame B (s4). Acquire MUST return A, then B
	 * once blocker=2 is signaled. */
	if (!kiki_display_d3d11_begin_write(shared, &s3, &g3) || g3 != 20u) {
		fprintf(stderr, "[d3d12_sync] begin_write A failed\n");
		goto cleanup;
	}
	seq1 = kiki_display_d3d11_commit_write(shared, s3, g3, 400u);
	if (seq1 == 0u || !kiki_display_d3d11_flush_producer_wait(shared)) {
		fprintf(stderr, "[d3d12_sync] commit/wait A failed\n");
		goto cleanup;
	}
	if (mt11) mt11->Enter();
	ctx11_4->Wait(blocker11, 2);
	ctx11->Flush();
	if (mt11) mt11->Leave();

	if (!kiki_display_d3d11_begin_write(shared, &s4, &g4) || s4 == s3) {
		fprintf(stderr, "[d3d12_sync] begin_write B failed\n");
		goto cleanup;
	}
	seq2 = kiki_display_d3d11_commit_write(shared, s4, g4, 500u);
	if (seq2 <= seq1) {
		fprintf(stderr, "[d3d12_sync] commit B failed\n");
		goto cleanup;
	}
	if (!kiki_display_d3d11_acquire_frame(shared, 0u, 1u << 0, &acq_slot, &acq_seq, &acq_us, &acq_res, &acq_gen) ||
	    acq_slot != s3 || acq_seq != seq1 || acq_gen != 20u) {
		fprintf(stderr, "[d3d12_sync] newest-ready expected slot=%u seq=%llu, got slot=%u seq=%llu\n",
		        s3, (unsigned long long)seq1, acq_slot, (unsigned long long)acq_seq);
		goto cleanup;
	}
	blocker12->Signal(2);
	if (!kiki_display_d3d11_flush_producer_wait(shared)) {
		fprintf(stderr, "[d3d12_sync] wait after blocker=2 failed\n");
		goto cleanup;
	}
	if (!kiki_display_d3d11_acquire_frame(shared, seq1, 0u, &acq_slot, &acq_seq, &acq_us, &acq_res, &acq_gen) ||
	    acq_slot != s4 || acq_seq != seq2) {
		fprintf(stderr, "[d3d12_sync] expected slot B=%u after unblock, got %u\n", s4, acq_slot);
		goto cleanup;
	}
	last_seq = acq_seq;
	pinned_mask = (1u << s3) | (1u << s4);

	/* 5. Pin ALL remaining 4 slots (total 6/6 pinned) so the ring is
	 * completely exhausted and begin_write() MUST return 0, then verify
	 * idle UINT32_MAX unpins all prior slots except last_acquired_slot so
	 * 8 consecutive writes succeed immediately. */
	for (int k = 0; k < 4; ++k) {
		uint32_t ws = 0; uint64_t wg = 0;
		if (!kiki_display_d3d11_begin_write(shared, &ws, &wg)) {
			fprintf(stderr, "[d3d12_sync] pin-fill write %d failed\n", k);
			goto cleanup;
		}
		uint64_t wseq = kiki_display_d3d11_commit_write(shared, ws, wg, 600u + (uint64_t)k);
		if (!wseq || !kiki_display_d3d11_flush_producer_wait(shared)) {
			fprintf(stderr, "[d3d12_sync] pin-fill commit %d failed\n", k);
			goto cleanup;
		}
		if (!kiki_display_d3d11_acquire_frame(shared, last_seq, 0u, &acq_slot, &acq_seq, &acq_us, &acq_res, &acq_gen)) {
			fprintf(stderr, "[d3d12_sync] pin-fill acquire %d failed\n", k);
			goto cleanup;
		}
		last_seq = acq_seq;
		pinned_mask |= (1u << acq_slot);
	}
	(void)pinned_mask;
	{
		uint32_t starved_slot = 0; uint64_t starved_gen = 0;
		if (kiki_display_d3d11_begin_write(shared, &starved_slot, &starved_gen)) {
			fprintf(stderr, "[d3d12_sync] expected full ring starvation before UINT32_MAX unpin (got slot %u)\n", starved_slot);
			goto cleanup;
		}
	}
	/* Idle acquire with UINT32_MAX must return 0 and unpin prior slots. */
	if (kiki_display_d3d11_acquire_frame(shared, last_seq, UINT32_MAX, &acq_slot, &acq_seq, &acq_us, &acq_res, &acq_gen)) {
		fprintf(stderr, "[d3d12_sync] idle UINT32_MAX acquire unexpectedly returned frame\n");
		goto cleanup;
	}
	for (int k = 0; k < 8; ++k) {
		uint32_t ws = 0; uint64_t wg = 0;
		if (!kiki_display_d3d11_begin_write(shared, &ws, &wg)) {
			fprintf(stderr, "[d3d12_sync] post-idle-unpin write %d starved\n", k);
			goto cleanup;
		}
		if (ws == acq_slot) {
			fprintf(stderr, "[d3d12_sync] post-idle-unpin overwrote active slot %u\n", acq_slot);
			goto cleanup;
		}
		if (!kiki_display_d3d11_commit_write(shared, ws, wg, 700u + (uint64_t)k) ||
		    !kiki_display_d3d11_flush_producer_wait(shared)) {
			fprintf(stderr, "[d3d12_sync] post-idle-unpin commit %d failed\n", k);
			goto cleanup;
		}
	}

	printf("[d3d12_sync] PASS (fence gating, reset preservation, newest-ready, idle UINT32_MAX unpin)\n");
	rc = 0;

cleanup:
	if (blocker12) {
		blocker12->Signal(100);
		if (shared)
			(void)kiki_display_d3d11_flush_producer_wait(shared);
	}
	if (shared) kiki_display_d3d11_release(shared);
	if (blocker_handle) CloseHandle(blocker_handle);
	if (blocker11) blocker11->Release();
	if (blocker12) blocker12->Release();
	if (mt11) mt11->Release();
	if (ctx11_4) ctx11_4->Release();
	if (ctx11) ctx11->Release();
	if (dev11_5) dev11_5->Release();
	dev12->Release();
	kiki_display_d3d11_release_device(angle_dev_ptr);
	kiki_gl_renderer_destroy(renderer);
	return rc;
}

static int g_secondary_cpu_frames = 0;
static uint8_t g_secondary_last_r = 0;

static void secondary_cpu_publish_cb(
	void *user, const uint8_t *pixels, uint32_t width, uint32_t height,
	size_t byte_count, uint64_t presented_us)
{
	(void)user;
	(void)presented_us;
	if (width == 16u && height == 16u && byte_count == 16u * 16u * 4u) {
		g_secondary_cpu_frames++;
		g_secondary_last_r = pixels[0];
	}
}

static int verify_dual_display_d3d11_and_fallback(void)
{
	const uint32_t W0 = 32u, H0 = 32u;
	const uint32_t W1 = 16u, H1 = 16u;
	kiki_gl_renderer_config_t cfg;
	memset(&cfg, 0, sizeof(cfg));
	cfg.width = W0;
	cfg.height = H0;
	cfg.secondary_width = W1;
	cfg.secondary_height = H1;
	cfg.capture_every_n_presents = 1u;
	cfg.present_rotate_180 = 1u; /* Primary rotates 180; secondary must NOT rotate. */
	cfg.capture_rgba32_bottom_left = 1u;
	cfg.publish_secondary_rgb24 = secondary_cpu_publish_cb;

	kiki_gl_renderer_t *renderer = NULL;
	if (kiki_gl_renderer_create(&cfg, &renderer) != 0 ||
	    kiki_gl_renderer_start(renderer) != 0) {
		fprintf(stderr, "[dual_display] renderer start failed\n");
		kiki_gl_renderer_destroy(renderer);
		return 1;
	}

	void *angle_dev = kiki_gl_renderer_get_d3d11_device(renderer);
	if (!angle_dev) {
		printf("[dual_display] SKIP: ANGLE D3D11 device unavailable\n");
		kiki_gl_renderer_destroy(renderer);
		return 0;
	}

	ID3D11Device *consumer_dev = nullptr;
	ID3D11DeviceContext *consumer_ctx = nullptr;
	D3D_FEATURE_LEVEL fl;
	if (FAILED(D3D11CreateDevice(
	        nullptr, D3D_DRIVER_TYPE_HARDWARE, nullptr, 0, nullptr, 0,
	        D3D11_SDK_VERSION, &consumer_dev, &fl, &consumer_ctx)) ||
	    !consumer_dev || !consumer_ctx) {
		kiki_display_d3d11_release_device(angle_dev);
		kiki_gl_renderer_destroy(renderer);
		return 1;
	}

	int rc = 1;
	kiki_display_d3d11_t *shared0 = kiki_display_d3d11_create(
		angle_dev, W0, H0, 2u /* D3D11_SRV */, 0u,
		reinterpret_cast<uintptr_t>(consumer_dev), 1u);
	kiki_display_d3d11_t *shared1 = kiki_display_d3d11_create(
		angle_dev, W1, H1, 2u /* D3D11_SRV */, 0u,
		reinterpret_cast<uintptr_t>(consumer_dev), 2u);
	kiki_display_d3d11_release_device(angle_dev);
	if (!shared0 || !shared1) {
		fprintf(stderr, "[dual_display] create failed\n");
		goto cleanup;
	}
	if (kiki_gl_renderer_set_display_shared_for_index(renderer, 0u, shared0) != 0 ||
	    kiki_gl_renderer_set_display_shared_for_index(renderer, 1u, shared1) != 0) {
		fprintf(stderr, "[dual_display] attach failed\n");
		goto cleanup;
	}

	/* Submit a secondary (16x16 projector) present and a primary (32x32) present.
	 * Secondary top (y=8..15) is R=220, bottom (y=0..7) is R=40. With top-left
	 * origin and NO rot180, Display 1 row0 must be 220 and rowH-1 must be 40.
	 * Primary top (y=16..31) is R=210, bottom (y=0..15) is R=100. With top-left
	 * origin AND rot180, Display 0 row0 must be 100 and rowH-1 must be 210. */
	{
		uint8_t cmd_buf[1024];
		size_t off = 0;
		struct gl_payload_enable cap = { 0x0C11u /* GL_SCISSOR_TEST */ };
		struct gl_payload_clear clr = { 0x00004000u };
		append_cmd(cmd_buf, &off, GL_OP_GL_ENABLE, 0, &cap, sizeof(cap));
		struct gl_payload_viewport s1b = { 0, 0, (int32_t)W1, (int32_t)(H1 / 2u) };
		struct gl_payload_clear_color c1b = { 40.0f / 255.0f, 10.0f / 255.0f, 10.0f / 255.0f, 0.0f };
		append_cmd(cmd_buf, &off, GL_OP_GL_SCISSOR, 0, &s1b, sizeof(s1b));
		append_cmd(cmd_buf, &off, GL_OP_GL_CLEAR_COLOR, 0, &c1b, sizeof(c1b));
		append_cmd(cmd_buf, &off, GL_OP_GL_CLEAR, 0, &clr, sizeof(clr));
		struct gl_payload_viewport s1t = { 0, (int32_t)(H1 / 2u), (int32_t)W1, (int32_t)(H1 / 2u) };
		struct gl_payload_clear_color c1t = { 220.0f / 255.0f, 10.0f / 255.0f, 10.0f / 255.0f, 0.0f };
		append_cmd(cmd_buf, &off, GL_OP_GL_SCISSOR, 0, &s1t, sizeof(s1t));
		append_cmd(cmd_buf, &off, GL_OP_GL_CLEAR_COLOR, 0, &c1t, sizeof(c1t));
		append_cmd(cmd_buf, &off, GL_OP_GL_CLEAR, 0, &clr, sizeof(clr));
		append_cmd(cmd_buf, &off, GL_OP_GL_DISABLE, 0, &cap, sizeof(cap));
		struct gl_payload_present p1 = {};
		p1.width = (int32_t)W1;
		p1.height = (int32_t)H1;
		p1.flags = GL_PRESENT_FLAG_NO_YFLIP | GL_PRESENT_FLAG_PROJECTOR;
		append_cmd(cmd_buf, &off, GL_OP_GL_PRESENT, 0, &p1, sizeof(p1));

		append_cmd(cmd_buf, &off, GL_OP_GL_ENABLE, 0, &cap, sizeof(cap));
		struct gl_payload_viewport s0b = { 0, 0, (int32_t)W0, (int32_t)(H0 / 2u) };
		struct gl_payload_clear_color c0b = { 100.0f / 255.0f, 20.0f / 255.0f, 30.0f / 255.0f, 0.0f };
		append_cmd(cmd_buf, &off, GL_OP_GL_SCISSOR, 0, &s0b, sizeof(s0b));
		append_cmd(cmd_buf, &off, GL_OP_GL_CLEAR_COLOR, 0, &c0b, sizeof(c0b));
		append_cmd(cmd_buf, &off, GL_OP_GL_CLEAR, 0, &clr, sizeof(clr));
		struct gl_payload_viewport s0t = { 0, (int32_t)(H0 / 2u), (int32_t)W0, (int32_t)(H0 / 2u) };
		struct gl_payload_clear_color c0t = { 210.0f / 255.0f, 20.0f / 255.0f, 30.0f / 255.0f, 0.0f };
		append_cmd(cmd_buf, &off, GL_OP_GL_SCISSOR, 0, &s0t, sizeof(s0t));
		append_cmd(cmd_buf, &off, GL_OP_GL_CLEAR_COLOR, 0, &c0t, sizeof(c0t));
		append_cmd(cmd_buf, &off, GL_OP_GL_CLEAR, 0, &clr, sizeof(clr));
		append_cmd(cmd_buf, &off, GL_OP_GL_DISABLE, 0, &cap, sizeof(cap));
		struct gl_payload_present p0 = {};
		p0.width = (int32_t)W0;
		p0.height = (int32_t)H0;
		p0.flags = GL_PRESENT_FLAG_NO_YFLIP;
		append_cmd(cmd_buf, &off, GL_OP_GL_PRESENT, 0, &p0, sizeof(p0));

		uint8_t *reply = NULL;
		size_t reply_bytes = 0;
		if (kiki_gl_renderer_submit(renderer, cmd_buf, off, &reply, &reply_bytes) != 0) {
			free(reply);
			goto cleanup;
		}
		free(reply);

		uint32_t slot0 = 0, slot1 = 0;
		uint64_t seq0 = 0, seq1 = 0, us0 = 0, us1 = 0, gen0 = 0, gen1 = 0;
		uintptr_t res0 = 0, res1 = 0;
		int acq0 = 0, acq1 = 0;
		uint32_t rel0 = 1u << 0, rel1 = 1u << 0;
		for (int attempt = 0; attempt < 400 && (!acq0 || !acq1); ++attempt) {
			if (!acq0 && kiki_display_d3d11_acquire_frame(
			        shared0, 0, rel0, &slot0, &seq0, &us0, &res0, &gen0))
				acq0 = 1;
			rel0 = 0u;
			if (!acq1 && kiki_display_d3d11_acquire_frame(
			        shared1, 0, rel1, &slot1, &seq1, &us1, &res1, &gen1))
				acq1 = 1;
			rel1 = 0u;
			if (!acq0 || !acq1)
				Sleep(2);
		}
		if (!acq0 || !acq1) {
			fprintf(stderr, "[dual_display] acquire failed (acq0=%d acq1=%d)\n", acq0, acq1);
			goto cleanup;
		}
		uint8_t top0[4] = {}, bot0[4] = {}, top1[4] = {}, bot1[4] = {};
		if (read_srv_top_bottom(consumer_dev, consumer_ctx,
		        reinterpret_cast<ID3D11ShaderResourceView *>(res0), W0, H0, top0, bot0) != 0 ||
		    read_srv_top_bottom(consumer_dev, consumer_ctx,
		        reinterpret_cast<ID3D11ShaderResourceView *>(res1), W1, H1, top1, bot1) != 0) {
			fprintf(stderr, "[dual_display] readback failed\n");
			goto cleanup;
		}
		if (top0[0] != 100u || bot0[0] != 210u || top0[3] != 255u ||
		    top1[0] != 220u || bot1[0] != 40u || top1[3] != 255u) {
			fprintf(stderr, "[dual_display] pixel mismatch d0=(%u,%u) d1=(%u,%u)\n",
			        top0[0], bot0[0], top1[0], bot1[0]);
			goto cleanup;
		}

		/* Detach Display 1 ONLY and verify Display 0 keeps working while
		 * Display 1 falls back cleanly to async 3-slot PBO CPU capture. */
		if (kiki_gl_renderer_set_display_shared_for_index(renderer, 1u, NULL) != 0) {
			fprintf(stderr, "[dual_display] detach display 1 failed\n");
			goto cleanup;
		}
		g_secondary_cpu_frames = 0;
		for (int i = 0; i < 6; ++i) {
			reply = NULL;
			if (kiki_gl_renderer_submit(renderer, cmd_buf, off, &reply, &reply_bytes) != 0) {
				free(reply);
				goto cleanup;
			}
			free(reply);
		}
		kiki_gl_renderer_drain(renderer);
		uint32_t next_slot0 = 0;
		uint64_t next_seq0 = 0, next_us0 = 0, next_gen0 = 0;
		uintptr_t next_res0 = 0;
		int next_acq0 = 0;
		uint32_t next_rel0 = 1u << slot0;
		for (int attempt = 0; attempt < 400; ++attempt) {
			if (kiki_display_d3d11_acquire_frame(
			        shared0, seq0, next_rel0, &next_slot0, &next_seq0,
			        &next_us0, &next_res0, &next_gen0)) {
				next_acq0 = 1;
				break;
			}
			next_rel0 = 0u;
			Sleep(2);
		}
		if (!next_acq0 || next_seq0 <= seq0) {
			fprintf(stderr, "[dual_display] display 0 disturbed by display 1 detach\n");
			goto cleanup;
		}
		/* With explicit drain completing pending async PBO captures, ALL 6
		 * secondary submissions must publish cleanly! */
		if (g_secondary_cpu_frames != 6) {
			fprintf(stderr, "[dual_display] secondary async PBO fallback published %d/6 frames after drain\n",
			        g_secondary_cpu_frames);
			goto cleanup;
		}

		/* Isolated secondary update with ZERO subsequent secondary presents
		 * must still publish promptly via worker idle polling (no drain needed). */
		{
			uint8_t iso_buf[256];
			size_t ioff = 0;
			struct gl_payload_clear_color ic = { 177.0f / 255.0f, 10.0f / 255.0f, 10.0f / 255.0f, 1.0f };
			append_cmd(iso_buf, &ioff, GL_OP_GL_CLEAR_COLOR, 0, &ic, sizeof(ic));
			append_cmd(iso_buf, &ioff, GL_OP_GL_CLEAR, 0, &clr, sizeof(clr));
			append_cmd(iso_buf, &ioff, GL_OP_GL_PRESENT, 0, &p1, sizeof(p1));
			g_secondary_last_r = 0;
			reply = NULL;
			if (kiki_gl_renderer_submit(renderer, iso_buf, ioff, &reply, &reply_bytes) != 0) {
				free(reply);
				goto cleanup;
			}
			free(reply);
			for (int wait = 0; wait < 200 && g_secondary_cpu_frames < 7; ++wait)
				Sleep(5);
			if (g_secondary_cpu_frames != 7 || g_secondary_last_r != 177u) {
				fprintf(stderr, "[dual_display] isolated secondary update stuck: count=%d last_r=%u\n",
				        g_secondary_cpu_frames, g_secondary_last_r);
				goto cleanup;
			}

			/* Discard captures (checkpoint rewind) must drop a held pending PBO
			 * with zero stale publications. */
			struct gl_payload_clear_color dc = { 99.0f / 255.0f, 10.0f / 255.0f, 10.0f / 255.0f, 1.0f };
			ioff = 0;
			append_cmd(iso_buf, &ioff, GL_OP_GL_CLEAR_COLOR, 0, &dc, sizeof(dc));
			append_cmd(iso_buf, &ioff, GL_OP_GL_CLEAR, 0, &clr, sizeof(clr));
			append_cmd(iso_buf, &ioff, GL_OP_GL_PRESENT, 0, &p1, sizeof(p1));
			int before_discard = g_secondary_cpu_frames;
			(void)kiki_gl_renderer_test_delay_capture_polls(renderer, 50u);
			reply = NULL;
			if (kiki_gl_renderer_submit(renderer, iso_buf, ioff, &reply, &reply_bytes) != 0) {
				free(reply);
				goto cleanup;
			}
			free(reply);
			kiki_gl_renderer_discard_captures(renderer);
			(void)kiki_gl_renderer_test_delay_capture_polls(renderer, 0u);
			if (g_secondary_cpu_frames != before_discard || g_secondary_last_r == 99u) {
				fprintf(stderr, "[dual_display] stale pre-rewind frame published after discard (before=%d after=%d last_r=%u)\n",
				        before_discard, g_secondary_cpu_frames, g_secondary_last_r);
				goto cleanup;
			}
		}
	}

	printf("[dual_display] PASS (d0+d1 concurrent D3D11 SRV + independent detach + async PBO 6/6 + isolated poll + discard)\n");
	rc = 0;

cleanup:
	(void)kiki_gl_renderer_set_display_shared_for_index(renderer, 0u, NULL);
	(void)kiki_gl_renderer_set_display_shared_for_index(renderer, 1u, NULL);
	if (shared0) kiki_display_d3d11_release(shared0);
	if (shared1) kiki_display_d3d11_release(shared1);
	consumer_ctx->Release();
	consumer_dev->Release();
	kiki_gl_renderer_destroy(renderer);
	return rc;
}

int main(void)
{
	ID3D12Debug *dbg12 = nullptr;
	if (SUCCEEDED(D3D12GetDebugInterface(__uuidof(ID3D12Debug), (void **)&dbg12)) && dbg12) {
		dbg12->EnableDebugLayer();
		dbg12->Release();
		g_d3d12_debug_layer_enabled = 1;
		printf("[d3d12] Debug Layer ENABLED\n");
	} else {
		printf("[d3d12] WARNING: Debug Layer unavailable (Graphics Tools optional feature not installed)\n");
	}
	/* GL bottom (y=0..15) R=100, GL top (y=16..31) R=210.
	 * Top-left origin (bottom_left_origin=0):
	 *   Spike 2 (source_top_down=0): GL top (210) -> D3D11/D3D12 row 0.
	 *   Top-down (source_top_down=1): GL bottom (100) -> D3D11/D3D12 row 0.
	 * Bottom-left origin (bottom_left_origin=1, bottom-left texture UVs):
	 *   Spike 2 (source_top_down=0): GL bottom (100) -> D3D11/D3D12 row 0.
	 *   Top-down (source_top_down=1): GL top (210) -> D3D11/D3D12 row 0.
	 * Rotated 180 reverses row 0 / row H-1. */
	if (verify_case("spike2_topleft_srgb", 0, 0, 1, 0, 210u, 100u) != 0)
		return 1;
	if (verify_case("spike2_topleft_gamma_rot180", 0, 1, 0, 0, 100u, 210u) != 0)
		return 1;
	if (verify_case("topleft_srgb", 1, 0, 1, 0, 100u, 210u) != 0)
		return 1;
	if (verify_case("topleft_srgb_rot180", 1, 1, 1, 0, 210u, 100u) != 0)
		return 1;
	if (verify_case("spike2_botleft_srgb", 0, 0, 1, 1, 100u, 210u) != 0)
		return 1;
	if (verify_case("spike2_botleft_gamma_rot180", 0, 1, 0, 1, 210u, 100u) != 0)
		return 1;
	if (verify_case("botleft_srgb", 1, 0, 1, 1, 210u, 100u) != 0)
		return 1;
	if (verify_case("botleft_srgb_rot180", 1, 1, 1, 1, 100u, 210u) != 0)
		return 1;

	/* D3D12 zero-copy cases (device-child ID3D12Resource* + raw ID3D12Device*,
	 * sRGB & Gamma SRVs, top-left & bottom-left, rot0 & rot180). */
	if (verify_d3d12_case("d3d12_spike2_botleft_srgb_child", 0, 0, 1, 1, 1, 100u, 210u) != 0)
		return 1;
	if (verify_d3d12_case("d3d12_spike2_botleft_gamma_rot180_dev", 0, 1, 0, 1, 0, 210u, 100u) != 0)
		return 1;
	if (verify_d3d12_case("d3d12_botleft_srgb_child", 1, 0, 1, 1, 1, 210u, 100u) != 0)
		return 1;
	if (verify_d3d12_case("d3d12_topleft_srgb_rot180_child", 1, 1, 1, 0, 1, 210u, 100u) != 0)
		return 1;
	if (verify_d3d12_sync_semantics() != 0)
		return 1;
	if (verify_dual_display_d3d11_and_fallback() != 0)
		return 1;
	return 0;
}
#else
int main(void)
{
	/* Non-Windows: verify stub fails closed cleanly. */
	if (kiki_display_d3d11_create((void *)1, 32u, 32u, 2u, 0u, 1u, 1u) != NULL)
		return 1;
	if (kiki_display_d3d11_create((void *)1, 32u, 32u, 3u, 0u, 1u, 1u) != NULL)
		return 1;
	printf("display_d3d11_shared non-Windows fallback OK\n");
	return 0;
}
#endif
