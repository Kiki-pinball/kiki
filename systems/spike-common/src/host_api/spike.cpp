#include "kiki_host_linked.hpp"
#include "adapter.hpp"
#include "include/kiki/kiki_save_paths.h"
#include "ic/cabinet.hpp"
#include <cstring>

extern "C" int kiki_spike_offer_guest(kiki_runtime_t *, const char *, const char *, const char *);

namespace kiki::host {
namespace {
static_assert(KIKI_HOST_RGB24 == KIKI_DISPLAY_RGB24 && KIKI_HOST_RGBA32 == KIKI_DISPLAY_RGBA32 &&
              KIKI_HOST_DMD_LEVEL4 == KIKI_DISPLAY_DMD_LEVEL4);
static_assert(KIKI_HOST_TOP_LEFT == KIKI_DISPLAY_ORIGIN_TOP_LEFT &&
              KIKI_HOST_BOTTOM_LEFT == KIKI_DISPLAY_ORIGIN_BOTTOM_LEFT);
static_assert(KIKI_HOST_GPU_D3D11_HANDLE == KIKI_DISPLAY_SHARE_D3D11_SHARED_HANDLE &&
              KIKI_HOST_GPU_D3D11_SRV == KIKI_DISPLAY_SHARE_D3D11_SRV &&
              KIKI_HOST_GPU_D3D12_RESOURCE == KIKI_DISPLAY_SHARE_D3D12_RESOURCE);
static_assert(KIKI_HOST_GPU_SRGB == KIKI_DISPLAY_SHARE_FLAG_SRGB &&
              KIKI_HOST_GPU_DEVICE_CHILD == KIKI_DISPLAY_SHARE_FLAG_HOST_HANDLE_IS_DEVICE_CHILD &&
              KIKI_HOST_GPU_BOTTOM_LEFT == KIKI_DISPLAY_SHARE_FLAG_BOTTOM_LEFT_ORIGIN);

class GraphicsLinked final : public Linked {
    uint32_t gpu_origin[4]{};
public:
    ic::Connection connection;
    bool enableIC = false, testing = true;
    const char* gameId = nullptr;
    std::filesystem::path sharedState, tableFolder;
    using Linked::Linked;

    int32_t start() noexcept override {
        if (!sharedState.empty()) {
            try {
                saves::importTable(tableFolder, sharedState);
                saves::carryForward(sharedState);
                std::filesystem::create_directories(sharedState.parent_path());
                if (std::filesystem::create_directory(sharedState)) {
                    std::ofstream marker(sharedState / ".kiki-state-v1", std::ios::binary);
                    marker << "format=1\ninstallation_id=" << sharedState.filename().string() << "\n";
                    marker.close();
                    if (!marker) return KIKI_HOST_INTERNAL;
                } else saves::detail::checkMarker(sharedState);
            } catch (...) { return KIKI_HOST_INTERNAL; }
        }
        auto rc = Linked::start();
        if (rc == KIKI_HOST_OK && enableIC) {
            connection.start(testing, [this](const char* uuid) {
                return kiki_runtime_queue_qr_scan(device(), uuid) == KIKI_STATUS_OK;
            }, [this](const char* owner, const char* data, const char* grant) {
                return kiki_spike_offer_guest(device(), owner, data, grant) != 0;
            }, gameId);
        }
        return rc;
    }
    void stop() noexcept override {
        connection.stop();
        Linked::stop();
    }
    int32_t enable_gpu(uint32_t display, const kiki_host_gpu_request &request, uint32_t &slots,
                       kiki_host_gpu_frame &out) noexcept override
    {
        if (display >= 4) return KIKI_HOST_INVALID;
        kiki_display_shared_info_t info{};
        info.struct_size = sizeof(info);
        int32_t rc = kiki_runtime_enable_display_sharing(
            runtime, display, request.kind, request.flags, request.device, &info);
        if (rc != KIKI_STATUS_OK) return translate(rc);
        slots = info.slot_count;
        out.display = display;
        out.origin = gpu_origin[display] = info.origin;
        out.kind = info.share_kind;
        out.width = info.width;
        out.height = info.height;
        out.generation = info.generation;
        out.resource = info.initial_resource;
        return KIKI_HOST_OK;
    }

    int32_t acquire_gpu(uint32_t display, uint64_t after, uint32_t returned, uint32_t &slot,
                        kiki_host_gpu_frame &out) noexcept override
    {
        if (display >= 4) return KIKI_HOST_INVALID;
        kiki_display_shared_frame_t frame{};
        frame.struct_size = sizeof(frame);
        int32_t rc = kiki_runtime_acquire_shared_display_frame(
            runtime, display, after, returned, &frame);
        if (rc != KIKI_STATUS_OK) return translate(rc);
        if (!frame.resource) return KIKI_HOST_END;
        slot = frame.slot_index;
        out.display = display;
        out.origin = gpu_origin[display];
        out.kind = frame.share_kind;
        out.width = frame.width;
        out.height = frame.height;
        out.generation = frame.generation;
        out.sequence = frame.sequence;
        out.presented_us = frame.presented_us;
        out.resource = frame.resource;
        return KIKI_HOST_OK;
    }

    int32_t disable_gpu(uint32_t display) noexcept override
    {
        return translate(kiki_runtime_disable_display_sharing(runtime, display));
    }
};

} // namespace

int32_t open_spike(const kiki_host_profile &profile, const kiki_host_options &options,
                     std::unique_ptr<Machine> &machine) noexcept
{
    kiki_runtime_config_t config{};
    config.struct_size = sizeof(config);
    config.abi_magic = KIKI_RUNTIME_ABI_MAGIC;
    config.abi_version = KIKI_RUNTIME_ABI_VERSION;
    config.profile_id_utf8 = profile.profile_id;
    config.game_path_utf8 = options.game_path;
    config.sysroot_path_utf8 = options.sysroot_path;
    std::string defaultState;
    std::filesystem::path tableFolder, sharedState;
    config.state_path_utf8 = options.state_path;
    if (!config.state_path_utf8 || !*config.state_path_utf8) {
        try {
            const auto path = saves::forProfile(profile.profile_id);
            const auto folder = std::filesystem::u8path(options.game_path).parent_path();
            if ((folder.filename() == "roms" && folder.parent_path().filename() == "pinmame") ||
                (folder.filename() == "images" && folder.parent_path().filename() == "kiki"))
                tableFolder = std::filesystem::absolute(folder.parent_path().parent_path());
            sharedState = path;
            const auto bytes = path.u8string();
            defaultState.assign(bytes.begin(), bytes.end());
            config.state_path_utf8 = defaultState.c_str();
        } catch (...) { return KIKI_HOST_INVALID; }
    }
    config.run_dir_utf8 = options.run_dir;
    config.game_sha256_utf8 = options.game_sha256;
    if (options.control_port > 65535 || options.topper > 2) return KIKI_HOST_INVALID;
    config.control_port = static_cast<uint16_t>(options.control_port);
    config.control_bind_address_utf8 = options.control_bind_address;
    config.player1_uuid_utf8 = options.player_uuid;
    // 0 inherits the machine default, 1 forces off and 2 forces on.
    if (options.topper) config.optional_node_feature_overrides = KIKI_RUNTIME_OPTIONAL_FEATURE_TOPPER;
    if (options.topper == 2) config.optional_node_features = KIKI_RUNTIME_OPTIONAL_FEATURE_TOPPER;
    if (options.flags & KIKI_HOST_OPTION_RECORD_SCORES) config.flags |= KIKI_RUNTIME_FLAG_RECORD_SCORES;
    if (options.flags & KIKI_HOST_OPTION_ONLINE) config.flags |= KIKI_RUNTIME_FLAG_IC_ONLINE;
    if (options.flags & KIKI_HOST_OPTION_VIDEO_DECODE) config.flags |= KIKI_RUNTIME_FLAG_VIDEO_DECODE;
    if (options.flags & KIKI_HOST_OPTION_RGBA_BOTTOM_LEFT)
        config.flags |= KIKI_RUNTIME_FLAG_DISPLAY_RGBA32_BOTTOM_LEFT;
    if (options.flags & KIKI_HOST_OPTION_SKIP_SECONDARY_DISPLAY)
        config.flags |= KIKI_RUNTIME_FLAG_SKIP_SECONDARY_DISPLAY;

    kiki_runtime_t *runtime = nullptr;
    int32_t rc = kiki_spike_create(&config, &runtime);
    if (rc != KIKI_STATUS_OK) return translate(rc);
    if (!runtime) return KIKI_HOST_INTERNAL;
    kiki_runtime_descriptor_t desc{};
    desc.struct_size = sizeof(desc);
    if (kiki_runtime_get_descriptor(runtime, &desc) != KIKI_STATUS_OK ||
        desc.abi_magic != KIKI_RUNTIME_ABI_MAGIC || desc.abi_version != KIKI_RUNTIME_ABI_VERSION ||
        desc.descriptor_version != KIKI_RUNTIME_DESCRIPTOR_VERSION ||
        desc.profile_selection != KIKI_RUNTIME_PROFILE_SELECTION_EXPLICIT ||
        !kiki_spike_matches(profile.system_id, desc.platform) ||
        !std::memchr(desc.profile_id_utf8, 0, sizeof(desc.profile_id_utf8)) ||
        std::strcmp(desc.profile_id_utf8, profile.profile_id) != 0) {
        kiki_runtime_destroy(runtime);
        return KIKI_HOST_INCOMPATIBLE;
    }
    if (options.node_lcd_bank && *options.node_lcd_bank) {
        rc = kiki_runtime_set_node_lcd_bank_path(runtime, options.node_lcd_bank);
        if (rc) {
            kiki_runtime_destroy(runtime);
            return translate(rc);
        }
    }
    LinkedApi api{};
    api.destroy = &kiki_runtime_destroy;
    api.load = &kiki_runtime_load;
    api.start = &kiki_runtime_start;
    api.state = &kiki_runtime_state;
    api.last_error = &kiki_runtime_last_error;
    api.stop = &kiki_runtime_stop;
    api.set_switch = &kiki_runtime_set_switch;
    api.poll_outputs = &kiki_runtime_poll_outputs;
    api.get_audio_info = &kiki_runtime_get_audio_info;
    api.read_audio_s16 = &kiki_runtime_read_audio_s16;
    api.get_audio_stats = &kiki_runtime_get_audio_stats;
    api.get_display_count = &kiki_runtime_get_display_count;
    api.get_display_info = &kiki_runtime_get_display_info;
    api.read_display_frame = &kiki_runtime_read_display_frame;
    api.set_switch_id = &kiki_runtime_set_switch_id;
    api.set_switch_batch = &kiki_runtime_set_switch_batch;
    api.set_paused = &kiki_runtime_set_paused;
    api.read_rule = &kiki_runtime_read_switch_rule;
    auto* linked = new (std::nothrow) GraphicsLinked(runtime, api, false);
    if (linked) {
        linked->gameId = profile.game_id;
        linked->tableFolder = std::move(tableFolder);
        linked->sharedState = std::move(sharedState);
        linked->testing = !(options.flags & KIKI_HOST_OPTION_RECORD_SCORES);
        // A paired Run ROM can identify itself as a test even with the
        // simulated card reader off. Local mode still does no networking.
        linked->enableIC = (options.flags & (KIKI_HOST_OPTION_ONLINE | KIKI_HOST_OPTION_IC_TESTING)) &&
            (profile.capabilities & KIKI_HOST_CAP_CONNECTED_PLAYERS);
    }
    machine.reset(linked);
    if (!machine) {
        kiki_runtime_destroy(runtime);
        return KIKI_HOST_INTERNAL;
    }
    return KIKI_HOST_OK;
}

} // namespace kiki::host
