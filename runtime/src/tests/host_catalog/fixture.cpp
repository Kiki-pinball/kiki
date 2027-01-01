// This test links the host core by itself. No runtime, data files or DLL loader.
#include "host_api/provider.hpp"
#include <atomic>
#include <chrono>
#include <cstdio>
#include <cstring>
#include <cstdlib>
#include <thread>

#ifdef KIKI_HOST_SPIKE_ROM
int32_t KIKI_HOST_CALL kiki_host_spike_resolve_rom(const char *, const char *, kiki_host_profile *)
{
    // Every fixture session supplies a valid explicit profile.
    std::abort();
}
#endif

#define CHECK(expr) do { if (!(expr)) { std::fprintf(stderr, "%d: %s\n", __LINE__, #expr); std::abort(); } } while (0)
#define INIT(type) { sizeof(type), KIKI_HOST_ABI }

namespace {
using namespace std::chrono_literals;
std::atomic<bool> reading{false}, finish{false};
int opened, stopped, destroyed, disabled, switches, cpu_reads;
uint32_t released;
bool fail_create, fail_start, guest_failure;
std::atomic<bool> hold_start{false}, starting{false};

struct Fixture final : kiki::host::Machine {
    int values[2]{};
    int written = 0, consumed = 0;
    ~Fixture() override { ++destroyed; }
    int32_t start() noexcept override
    {
        if (hold_start) {
            starting = true;
            auto deadline = std::chrono::steady_clock::now() + 5s;
            while (hold_start && std::chrono::steady_clock::now() < deadline) std::this_thread::yield();
            CHECK(!hold_start);
            starting = false;
        }
        return fail_start ? KIKI_HOST_FAILED : KIKI_HOST_OK;
    }
    int32_t state() const noexcept override { return guest_failure ? KIKI_HOST_FAULTED : KIKI_HOST_RUNNING; }
    int32_t native_code() const noexcept override { return -75; }
    const char *error() const noexcept override { return "fixture failed"; }
    void stop() noexcept override { CHECK(!reading && !starting); ++stopped; }
    int32_t set_switch(uint32_t number, bool closed) noexcept override
    {
        CHECK(number == 9 && written < 2);
        ++switches;
        values[written++] = closed;
        return KIKI_HOST_OK;
    }
    int32_t poll(kiki_host_signal &out) noexcept override
    {
        if (consumed == written) return KIKI_HOST_END;
        out.kind = KIKI_HOST_COIL;
        out.number = 17;
        out.value = values[consumed++];
        out.sequence = consumed;
        return KIKI_HOST_OK;
    }
    int32_t audio(void *dst, uint32_t bytes, kiki_host_audio &out) noexcept override
    {
        if (bytes < 4) return KIKI_HOST_BUFFER_TOO_SMALL;
        reading = true;
        auto deadline = std::chrono::steady_clock::now() + 5s;
        while (!finish && std::chrono::steady_clock::now() < deadline) std::this_thread::yield();
        CHECK(finish);
        auto *pcm = static_cast<int16_t *>(dst);
        pcm[0] = -32768;
        pcm[1] = 32767;
        out.frames = 1;
        out.format = KIKI_HOST_S16_LE;
        out.channels = 2;
        out.sample_rate = 48000;
        reading = false;
        return KIKI_HOST_OK;
    }
    uint32_t display_count() const noexcept override { return 1; }
    int32_t display(uint32_t index, kiki_host_frame &out) noexcept override
    {
        if (index) return KIKI_HOST_INVALID;
        out.role = KIKI_HOST_MAIN;
        out.origin = KIKI_HOST_BOTTOM_LEFT;
        out.pixel_format = KIKI_HOST_RGB24;
        out.width = out.height = 1;
        out.bytes = out.row_bytes = 4;
        return KIKI_HOST_OK;
    }
    int32_t frame(uint32_t index, uint64_t after, void *dst, uint32_t bytes,
                  kiki_host_frame &out) noexcept override
    {
        ++cpu_reads;
        if (after >= 15) return KIKI_HOST_END;
        if (bytes < 4) return KIKI_HOST_BUFFER_TOO_SMALL;
        CHECK(display(index, out) == KIKI_HOST_OK);
        out.sequence = 15;
        out.presented_us = 600;
        std::memcpy(dst, "rgb", 4);
        return KIKI_HOST_OK;
    }
    int32_t enable_gpu(uint32_t display, const kiki_host_gpu_request &request, uint32_t &count,
                       kiki_host_gpu_frame &out) noexcept override
    {
        if (display > 1) return KIKI_HOST_INVALID;
        if (request.kind != KIKI_HOST_GPU_D3D12_RESOURCE) return KIKI_HOST_UNSUPPORTED;
        out.display = display;
        out.kind = request.kind;
        count = 3;
        out.resource = display == 0 ? 0x1234 : 0x2234;
        out.generation = 8 + display;
        return KIKI_HOST_OK;
    }
    int32_t acquire_gpu(uint32_t display, uint64_t after, uint32_t mask, uint32_t &slot,
                        kiki_host_gpu_frame &out) noexcept override
    {
        if (display > 1) return KIKI_HOST_INVALID;
        released = mask;
        if (after >= 21) return KIKI_HOST_END;
        slot = 1;
        out.display = display;
        out.kind = KIKI_HOST_GPU_D3D12_RESOURCE;
        out.sequence = 21;
        out.resource = display == 0 ? 0x1235 : 0x2235;
        out.generation = 8 + display;
        return KIKI_HOST_OK;
    }
    int32_t disable_gpu(uint32_t display) noexcept override
    {
        if (display > 1) return KIKI_HOST_INVALID;
        ++disabled;
        return KIKI_HOST_OK;
    }
};
} // namespace

int32_t KIKI_HOST_CALL kiki_host_profile_at(uint32_t index, kiki_host_profile *out)
{
    if (index) return KIKI_HOST_END;
    out->capabilities = KIKI_HOST_CAP_SWITCH | KIKI_HOST_CAP_SIGNALS | KIKI_HOST_CAP_AUDIO_S16 |
                        KIKI_HOST_CAP_CPU_FRAME | KIKI_HOST_CAP_GPU_NEGOTIATION;
    out->profile_id = "FIXTURE/1";
    return KIKI_HOST_OK;
}

int32_t KIKI_HOST_CALL kiki_host_find_profile(const char *system, const char *id, kiki_host_profile *out)
{
    if (system || !id || std::strcmp(id, "FIXTURE/1")) return KIKI_HOST_NOT_FOUND;
    return kiki_host_profile_at(0, out);
}

int32_t kiki::host::open_machine(const kiki_host_profile &, const kiki_host_options &,
                                 std::unique_ptr<Machine> &out) noexcept
{
    ++opened;
    out = std::make_unique<Fixture>();
    return fail_create ? KIKI_HOST_FAILED : KIKI_HOST_OK;
}

int main()
{
    kiki_host_options options = INIT(kiki_host_options);
    options.profile_id = "FIXTURE/1";
    options.game_path = "fixture";
    kiki_host_session *s = nullptr;
    fail_create = true;
    CHECK(kiki_host_open(&options, &s) == KIKI_HOST_FAILED && !s && destroyed == 1);
    fail_create = false;
    fail_start = true;
    CHECK(kiki_host_open(&options, &s) == KIKI_HOST_OK);
    CHECK(kiki_host_start(s) == KIKI_HOST_FAILED);
    CHECK(kiki_host_stop(s) == KIKI_HOST_OK && kiki_host_stop(s) == KIKI_HOST_OK);
    CHECK(kiki_host_destroy(s) == KIKI_HOST_OK && stopped == 1 && destroyed == 2);
    fail_start = false;
    s = nullptr;
    options.flags = KIKI_HOST_OPTION_SKIP_SECONDARY_DISPLAY;
    CHECK(kiki_host_open(&options, &s) == KIKI_HOST_OK && kiki_host_start(s) == KIKI_HOST_OK);
    options.flags = 0;
    CHECK(kiki_host_start(s) == KIKI_HOST_WRONG_STATE);
    kiki_host_status status = INIT(kiki_host_status);
    CHECK(kiki_host_get_status(s, &status) == KIKI_HOST_OK && status.state == KIKI_HOST_RUNNING);
    CHECK(status.display_count == 1 && !status.error);
    CHECK(kiki_host_set_paused(s, 1) == KIKI_HOST_UNSUPPORTED);
    int16_t samples[2]{};
    kiki_host_audio audio = INIT(kiki_host_audio);
    CHECK(kiki_host_read_audio(s, samples, 2, &audio) == KIKI_HOST_BUFFER_TOO_SMALL);
    std::thread callback([&] {
        CHECK(kiki_host_read_audio(s, samples, sizeof(samples), &audio) == KIKI_HOST_OK);
    });
    auto deadline = std::chrono::steady_clock::now() + 5s;
    while (!reading && std::chrono::steady_clock::now() < deadline) std::this_thread::yield();
    CHECK(reading);
    std::this_thread::sleep_for(105ms);
    kiki_host_audio competing = INIT(kiki_host_audio);
    CHECK(kiki_host_read_audio(s, samples, sizeof(samples), &competing) == KIKI_HOST_BUSY);
    CHECK(kiki_host_set_switch(s, 9, 2) == KIKI_HOST_INVALID && !switches);
    CHECK(kiki_host_set_switch(s, 9, 1) == KIKI_HOST_OK && kiki_host_set_switch(s, 9, 0) == KIKI_HOST_OK);
    kiki_host_signal signal = INIT(kiki_host_signal);
    CHECK(kiki_host_poll_signal(s, &signal) == KIKI_HOST_OK && signal.sequence == 1 && signal.value);
    CHECK(kiki_host_poll_signal(s, &signal) == KIKI_HOST_OK && signal.sequence == 2 && !signal.value);
    CHECK(kiki_host_poll_signal(s, &signal) == KIKI_HOST_END && signal.sequence == 2);
    kiki_host_frame frame = INIT(kiki_host_frame);
    char rgb[4]{};
    CHECK(kiki_host_get_display(s, 0, &frame) == KIKI_HOST_OK && frame.bytes == 4);
    CHECK(kiki_host_read_frame(s, 0, 0, rgb, 3, &frame) == KIKI_HOST_BUFFER_TOO_SMALL);
    CHECK(kiki_host_read_frame(s, 0, 0, rgb, 4, &frame) == KIKI_HOST_OK && frame.presented_us == 600);
    CHECK(!std::memcmp(rgb, "rgb", 4) && frame.origin == KIKI_HOST_BOTTOM_LEFT && frame.row_bytes == 4);
    CHECK(kiki_host_read_frame(s, 0, 15, rgb, 4, &frame) == KIKI_HOST_END && frame.sequence == 15);
    CHECK(kiki_host_stop(s) == KIKI_HOST_BUSY && reading && stopped == 1);
    CHECK(kiki_host_set_switch(s, 9, 1) == KIKI_HOST_WRONG_STATE && switches == 2);
    CHECK(kiki_host_get_status(s, &status) == KIKI_HOST_OK && status.state == KIKI_HOST_DRAINING);
    finish = true;
    callback.join();
    CHECK(audio.frames == 1 && samples[0] == -32768 && samples[1] == 32767);
    CHECK(kiki_host_stop(s) == KIKI_HOST_OK && kiki_host_destroy(s) == KIKI_HOST_OK);

    s = nullptr;
    options.flags = KIKI_HOST_OPTION_SKIP_SECONDARY_DISPLAY;
    CHECK(kiki_host_open(&options, &s) == KIKI_HOST_OK && kiki_host_start(s) == KIKI_HOST_OK);
    options.flags = 0;
    kiki_host_gpu_request gpu = INIT(kiki_host_gpu_request);
    kiki_host_gpu_frame initial = INIT(kiki_host_gpu_frame);
    kiki_host_gpu_frame initial1 = INIT(kiki_host_gpu_frame);
    kiki_host_gpu_frame live = INIT(kiki_host_gpu_frame);
    CHECK(kiki_host_enable_gpu(s, 0, &gpu, &initial) == KIKI_HOST_UNSUPPORTED);
    gpu.kind = KIKI_HOST_GPU_D3D12_RESOURCE;
    CHECK(kiki_host_enable_gpu(s, 0, &gpu, &initial) == KIKI_HOST_OK && initial.resource == 0x1234 && initial.display == 0);
    CHECK(kiki_host_enable_gpu(s, 0, &gpu, &initial) == KIKI_HOST_WRONG_STATE);
    CHECK(kiki_host_enable_gpu(s, 1, &gpu, &initial1) == KIKI_HOST_OK && initial1.resource == 0x2234 && initial1.display == 1);
    CHECK(kiki_host_read_frame(s, 0, 0, rgb, 4, &frame) == KIKI_HOST_WRONG_STATE && cpu_reads == 3);
    CHECK(kiki_host_read_frame(s, 1, 0, rgb, 4, &frame) == KIKI_HOST_WRONG_STATE && cpu_reads == 3);
    CHECK(kiki_host_acquire_gpu(s, 0, 0, &live) == KIKI_HOST_OK && live.resource == 0x1235 && !released);
    CHECK(live.lease && initial.lease && live.lease != initial.lease && initial1.lease != initial.lease);
    CHECK(kiki_host_acquire_gpu(s, 0, 0, &live) == KIKI_HOST_END && live.sequence == 21);
    CHECK(kiki_host_disable_gpu(s, 0) == KIKI_HOST_BUSY && disabled == 0);
    CHECK(kiki_host_release_gpu(s, initial1.lease) == KIKI_HOST_OK);
    CHECK(kiki_host_disable_gpu(s, 1) == KIKI_HOST_OK && disabled == 1);
    CHECK(kiki_host_release_gpu(s, initial.lease) == KIKI_HOST_OK);
    CHECK(kiki_host_release_gpu(s, initial.lease) == KIKI_HOST_INVALID);
    CHECK(kiki_host_acquire_gpu(s, 0, 21, &live) == KIKI_HOST_END && released == 1 && live.resource == 0x1235);
    CHECK(kiki_host_acquire_gpu(s, 0, 21, &live) == KIKI_HOST_END && released == 0);
    CHECK(kiki_host_release_gpu(s, live.lease) == KIKI_HOST_OK);
    CHECK(kiki_host_disable_gpu(s, 0) == KIKI_HOST_OK && disabled == 2);
    auto stale = initial.lease;
    CHECK(kiki_host_enable_gpu(s, 0, &gpu, &initial) == KIKI_HOST_OK && initial.lease != stale);
    CHECK(kiki_host_release_gpu(s, stale) == KIKI_HOST_INVALID);
    guest_failure = true;
    CHECK(kiki_host_get_status(s, &status) == KIKI_HOST_OK && status.state == KIKI_HOST_FAULTED);
    CHECK(kiki_host_stop(s) == KIKI_HOST_BUSY && disabled == 2 && stopped == 2);
    CHECK(kiki_host_destroy(s) == KIKI_HOST_WRONG_STATE);
    CHECK(kiki_host_release_gpu(s, initial.lease) == KIKI_HOST_OK);
    CHECK(kiki_host_stop(s) == KIKI_HOST_OK && disabled == 3);
    CHECK(kiki_host_get_status(s, &status) == KIKI_HOST_OK && status.native_code == -75);
    CHECK(status.error && !std::strcmp(status.error, "fixture failed"));
    CHECK(kiki_host_destroy(s) == KIKI_HOST_OK && opened == 4 && stopped == 3 && destroyed == 4);
    s = nullptr;
    guest_failure = false;
    hold_start = true;
    CHECK(kiki_host_open(&options, &s) == KIKI_HOST_OK);
    std::thread starter([&] { CHECK(kiki_host_start(s) == KIKI_HOST_OK); });
    deadline = std::chrono::steady_clock::now() + 5s;
    while (!starting && std::chrono::steady_clock::now() < deadline) std::this_thread::yield();
    CHECK(starting && kiki_host_get_status(s, &status) == KIKI_HOST_OK);
    CHECK(status.state == KIKI_HOST_STARTING && kiki_host_stop(s) == KIKI_HOST_BUSY);
    CHECK(kiki_host_get_status(s, &status) == KIKI_HOST_OK && status.state == KIKI_HOST_DRAINING);
    hold_start = false;
    starter.join();
    CHECK(kiki_host_set_switch(s, 9, 1) == KIKI_HOST_WRONG_STATE);
    CHECK(kiki_host_stop(s) == KIKI_HOST_OK && kiki_host_destroy(s) == KIKI_HOST_OK);
    CHECK(opened == 5 && stopped == 4 && destroyed == 5);
    return 0;
}
