// Transitional adapter for the existing linked runtime. No runtime ABI types
// or pointers cross the host boundary.
#pragma once
#include "provider.hpp"
#include "kiki/kiki_runtime.h"
#include <cstring>
#include <new>

namespace kiki::host {

inline int32_t translate(int32_t rc) noexcept
{
    switch (rc) {
    case KIKI_STATUS_OK: return KIKI_HOST_OK;
    case KIKI_STATUS_INVALID_ARGUMENT:
    case KIKI_STATUS_INVALID_UTF8: return KIKI_HOST_INVALID;
    case KIKI_STATUS_INVALID_STATE: return KIKI_HOST_WRONG_STATE;
    case KIKI_STATUS_IO_ERROR: return KIKI_HOST_IO_ERROR;
    case KIKI_STATUS_BUFFER_TOO_SMALL: return KIKI_HOST_BUFFER_TOO_SMALL;
    case KIKI_STATUS_ABI_MISMATCH: return KIKI_HOST_INCOMPATIBLE;
    case KIKI_STATUS_UNSUPPORTED_GUEST:
    case KIKI_STATUS_MISSING_RUNTIME:
    case KIKI_STATUS_NOT_IMPLEMENTED: return KIKI_HOST_UNSUPPORTED;
    default: return KIKI_HOST_INTERNAL;
    }
}

static_assert(KIKI_HOST_LAMP == KIKI_OUTPUT_LAMP && KIKI_HOST_GI == KIKI_OUTPUT_GI &&
              KIKI_HOST_COIL == KIKI_OUTPUT_COIL && KIKI_HOST_MOTOR == KIKI_OUTPUT_MOTOR);
template<class T> void geometry(const T &src, kiki_host_frame &out) noexcept
{
    out.display = src.display_index;
    out.role = src.display_index ? KIKI_HOST_AUXILIARY : KIKI_HOST_MAIN;
    out.pixel_format = src.pixel_format;
    out.origin = src.origin;
    out.width = src.width;
    out.height = src.height;
    out.row_bytes = src.row_bytes;
    out.generation = src.generation;
}

struct LinkedApi {
    decltype(&kiki_runtime_destroy) destroy = nullptr;
    decltype(&kiki_runtime_load) load = nullptr;
    decltype(&kiki_runtime_start) start = nullptr;
    decltype(&kiki_runtime_state) state = nullptr;
    decltype(&kiki_runtime_last_error) last_error = nullptr;
    decltype(&kiki_runtime_stop) stop = nullptr;
    decltype(&kiki_runtime_set_switch) set_switch = nullptr;
    decltype(&kiki_runtime_poll_outputs) poll_outputs = nullptr;
    decltype(&kiki_runtime_get_audio_info) get_audio_info = nullptr;
    decltype(&kiki_runtime_read_audio_s16) read_audio_s16 = nullptr;
    decltype(&kiki_runtime_get_audio_stats) get_audio_stats = nullptr;
    decltype(&kiki_runtime_get_display_count) get_display_count = nullptr;
    decltype(&kiki_runtime_get_display_info) get_display_info = nullptr;
    decltype(&kiki_runtime_read_display_frame) read_display_frame = nullptr;
    decltype(&kiki_runtime_set_switch_id) set_switch_id = nullptr;
    decltype(&kiki_runtime_set_switch_batch) set_switch_batch = nullptr;
    int32_t (KIKI_CALL *set_paused)(kiki_runtime_t *, uint32_t) = nullptr;
    int32_t (KIKI_CALL *read_rule)(kiki_runtime_t *, uint32_t, uint32_t, uint32_t *) = nullptr;
};

class Linked : public Machine {
protected:
    LinkedApi api;
    bool loaded;
    kiki_runtime_t *runtime;
    int32_t startup = KIKI_STATUS_OK;
    // Amortize the device tick and ring lock over a batch without coalescing
    // switch-driven output edges. The signal lane has a single consumer.
    kiki_output_event_t pending[64]{};
    size_t cursor = 0, available = 0;

public:
    Linked(kiki_runtime_t *handle, const LinkedApi &functions, bool ready)
        : api(functions), loaded(ready), runtime(handle) {}
    kiki_runtime_t *device() const noexcept { return runtime; }
    ~Linked() override { api.destroy(runtime); }

    int32_t load_image() noexcept {
        if (loaded) return KIKI_HOST_WRONG_STATE;
        startup = api.load(runtime);
        loaded = startup == KIKI_STATUS_OK;
        return translate(startup);
    }
    int32_t start() noexcept override
    {
        cursor = available = 0;
        startup = loaded ? KIKI_STATUS_OK : api.load(runtime);
        loaded = false;
        if (startup == KIKI_STATUS_OK) startup = api.start(runtime);
        return translate(startup);
    }

    int32_t state() const noexcept override
    {
        const auto value = api.state(runtime);
        return value == KIKI_RUNTIME_RUNNING ? KIKI_HOST_RUNNING :
               value == KIKI_RUNTIME_STOPPED ? KIKI_HOST_STOPPED : KIKI_HOST_FAULTED;
    }
    int32_t native_code() const noexcept override { return startup; }
    const char *error() const noexcept override { return api.last_error(runtime); }
    void stop() noexcept override { api.stop(runtime); }
    int32_t observe(kiki_host_status &out) noexcept override {
        if (out.state == KIKI_HOST_STOPPED && api.state(runtime) == KIKI_RUNTIME_FAILED)
            out.stop_result = KIKI_HOST_FAILED;
        return Machine::observe(out);
    }

    int32_t set_switch(uint32_t number, bool closed) noexcept override
    {
        return api.set_switch ? translate(api.set_switch(runtime, number, closed)) : KIKI_HOST_UNSUPPORTED;
    }
    int32_t pause(bool paused) noexcept override
    {
        return api.set_paused ? translate(api.set_paused(runtime, paused)) : KIKI_HOST_UNSUPPORTED;
    }

    int32_t named(const char *id, bool closed) noexcept override {
        return translate(api.set_switch_id(runtime, id, closed));
    }
    int32_t rule(uint32_t number, uint32_t driver, uint32_t &value) noexcept override {
        return api.read_rule ? translate(api.read_rule(runtime, number, driver, &value)) : KIKI_HOST_UNSUPPORTED;
    }
    int32_t batch(const void *pairs, uint32_t count) noexcept override {
        static_assert(sizeof(kiki_switch_state_t) == 8);
        if (count > KIKI_SWITCH_BATCH_MAX) return KIKI_HOST_INVALID;
        kiki_switch_state_t states[KIKI_SWITCH_BATCH_MAX];
        std::memcpy(states, pairs, count * sizeof(*states));
        return translate(api.set_switch_batch(runtime, states, count));
    }
    int32_t poll(kiki_host_signal &out) noexcept override
    {
        if (cursor == available) {
            cursor = 0;
            for (auto &item : pending) item.struct_size = sizeof(item);
            available = api.poll_outputs(runtime, pending, sizeof(pending) / sizeof(*pending));
            if (!available) return KIKI_HOST_END;
        }
        const auto &event = pending[cursor++];
        out.kind = event.kind;
        out.number = event.manual_id;
        out.value = event.value;
        out.fade = event.fade;
        out.fade_time = event.fade_time;
        out.fade_ms = event.fade_ms;
        out.sequence = event.sequence;
        return KIKI_HOST_OK;
    }

    int32_t format(kiki_host_audio &out) noexcept override
    {
        kiki_audio_info_t info{};
        info.struct_size = sizeof(info);
        int32_t rc = api.get_audio_info(runtime, &info);
        if (rc != KIKI_STATUS_OK) return translate(rc);
        if (info.format != KIKI_AUDIO_S16_LE || !info.frame_bytes ||
            info.frame_bytes != sizeof(int16_t) * info.channels) return KIKI_HOST_INCOMPATIBLE;
        out.format = KIKI_HOST_S16_LE;
        out.sample_rate = info.sample_rate;
        out.channels = info.channels;
        return KIKI_HOST_OK;
    }
    int32_t audio(void *buffer, uint32_t capacity, kiki_host_audio &out) noexcept override
    {
        auto result = format(out);
        if (result) return result;
        const auto stride = sizeof(int16_t) * out.channels;
        if (!stride || capacity < stride) return KIKI_HOST_BUFFER_TOO_SMALL;
        if (reinterpret_cast<uintptr_t>(buffer) % alignof(int16_t)) return KIKI_HOST_INVALID;
        out.frames = static_cast<uint32_t>(api.read_audio_s16(
            runtime, static_cast<int16_t *>(buffer), capacity / stride));
        kiki_audio_stats_t stats{};
        stats.struct_size = sizeof(stats);
        if (api.get_audio_stats && api.get_audio_stats(runtime, &stats) == KIKI_STATUS_OK)
            out.dropped_frames = stats.overrun_frames;
        return KIKI_HOST_OK;
    }

    uint32_t display_count() const noexcept override
    {
        uint32_t count = 0;
        return api.get_display_count(runtime, &count) == KIKI_STATUS_OK ? count : 0;
    }
    int32_t display(uint32_t index, kiki_host_frame &out) noexcept override
    {
        kiki_display_info_t info{};
        info.struct_size = sizeof(info);
        int32_t rc = api.get_display_info(runtime, index, &info);
        if (rc != KIKI_STATUS_OK) return translate(rc);
        geometry(info, out);
        out.bytes = info.frame_bytes;
        return KIKI_HOST_OK;
    }
    int32_t frame(uint32_t index, uint64_t after, void *buffer, uint32_t capacity,
                  kiki_host_frame &out) noexcept override
    {
        kiki_display_frame_t frame{};
        frame.struct_size = sizeof(frame);
        int32_t rc = api.read_display_frame(runtime, index, after, buffer, capacity, &frame);
        if (rc != KIKI_STATUS_OK) return translate(rc);
        if (!frame.bytes_written) return KIKI_HOST_END;
        geometry(frame, out);
        out.bytes = frame.bytes_written;
        out.sequence = frame.sequence;
        out.presented_us = frame.presented_us;
        return KIKI_HOST_OK;
    }
};

} // namespace kiki::host
