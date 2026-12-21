#pragma once
// Host ABI. One caller per real-time channel. Lifecycle calls never
// wait behind an input, audio callback, or render thread.
#include "provider.hpp"
#include <array>
#include <atomic>
#include <cstdio>
#include <new>


namespace kiki::host::detail {

enum Lane : uint32_t {
    Input = 1, Signals = 2, Audio = 4, Display = 8, Status = 16,
    Lifecycle = 32, Closing = 64, Rules = 128
};
// The all-ones mask has a distinct "keep latest" meaning in the linked ABI.
constexpr uint32_t slot_limit = 31;
constexpr uint32_t gpu_display_limit = 4;
inline std::atomic<uint64_t> next_lease{1};

template<class T> int32_t check(const T *record)
{
    if (!record) return KIKI_HOST_INVALID;
    if (record->size < sizeof(T) || record->abi != KIKI_HOST_ABI) return KIKI_HOST_INCOMPATIBLE;
    return KIKI_HOST_OK;
}

template<class T> T empty(const T *record)
{
    T value{};
    value.size = record->size;
    value.abi = KIKI_HOST_ABI;
    return value;
}

} // namespace

struct kiki_host_session {
    std::unique_ptr<kiki::host::Machine> machine;
    uint64_t capabilities = 0;
    std::atomic<uint32_t> lanes{0};
    std::atomic<uint32_t> phase{KIKI_HOST_OPENED};
    // Written only by lifecycle or status. The first diagnostic survives stop.
    char error[1024]{};
    int32_t native_code = 0;
    struct GpuChannel {
        uint32_t slots = 0;
        uint32_t returned = 0;
        uint64_t last_sequence = 0;
        std::array<uint64_t, kiki::host::detail::slot_limit> leases{};

        bool borrowed() const noexcept
        {
            for (auto lease : leases) if (lease) return true;
            return false;
        }
    };
    std::array<GpuChannel, kiki::host::detail::gpu_display_limit> gpu{};

    void fault() noexcept
    {
        if (!error[0]) {
            native_code = machine->native_code();
            const char *message = machine->error();
            std::snprintf(error, sizeof(error), "%s", message && *message ? message : "Machine failed");
        }
        phase.store(KIKI_HOST_FAULTED);
    }

    int32_t lend(uint32_t display, uint32_t slot, kiki_host_gpu_frame &frame) noexcept
    {
        if (display >= gpu.size()) return KIKI_HOST_INVALID;
        auto &ch = gpu[display];
        if (slot >= ch.slots || ch.leases[slot] || !frame.resource) return KIKI_HOST_INTERNAL;
        frame.display = display;
        frame.slot = slot;
        frame.slot_count = ch.slots;
        frame.lease = ch.leases[slot] = kiki::host::detail::next_lease.fetch_add(1, std::memory_order_relaxed);
        return KIKI_HOST_OK;
    }

    int32_t disable(uint32_t display) noexcept
    {
        if (display >= gpu.size()) return KIKI_HOST_INVALID;
        auto &ch = gpu[display];
        if (!ch.slots) return KIKI_HOST_OK;
        if (ch.borrowed()) return KIKI_HOST_BUSY;
        int32_t rc = machine->disable_gpu(display);
        if (rc == KIKI_HOST_OK) {
            ch.slots = ch.returned = 0;
            ch.last_sequence = 0;
        }
        return rc;
    }

    bool borrowed() const noexcept
    {
        for (const auto &ch : gpu) {
            if (ch.slots && ch.borrowed()) return true;
        }
        return false;
    }

    int32_t disable_all() noexcept
    {
        if (borrowed()) return KIKI_HOST_BUSY;
        for (uint32_t d = 0; d < gpu.size(); ++d) {
            int32_t rc = disable(d);
            if (rc != KIKI_HOST_OK) return rc;
        }
        return KIKI_HOST_OK;
    }
};

namespace kiki::host::detail {

// A failed claim never releases another caller's bit. Closing rejects new
// work even if the first stop sees an active reader and returns BUSY.
class Claim {
    kiki_host_session *owner = nullptr;
    uint32_t bit;
public:
    int32_t result = KIKI_HOST_INVALID;
    Claim(kiki_host_session *s, Lane lane, bool allow_drain = false)
        : bit(lane)
    {
        if (!s) return;
        uint32_t prior = s->lanes.fetch_or(bit);
        result = KIKI_HOST_BUSY;
        if (prior & bit) return;
        owner = s;
        if ((prior & Lifecycle) || (lane == Lifecycle && (prior & ~Closing))) return;
        if (prior & Closing && !allow_drain) {
            result = KIKI_HOST_WRONG_STATE;
            return;
        }
        result = KIKI_HOST_OK;
    }
    ~Claim() { if (owner) owner->lanes.fetch_and(~bit); }
    Claim(const Claim &) = delete;
    Claim &operator=(const Claim &) = delete;

    int32_t running(uint64_t capability) const
    {
        if (result != KIKI_HOST_OK) return result;
        if (owner->phase.load() != KIKI_HOST_RUNNING) return KIKI_HOST_WRONG_STATE;
        return owner->capabilities & capability ? KIKI_HOST_OK : KIKI_HOST_UNSUPPORTED;
    }
};

template<class T, class F>
int32_t read_result(kiki_host_session *s, Lane lane, uint64_t cap, T *out, F call)
{
    int32_t rc = check(out);
    if (rc != KIKI_HOST_OK) return rc;
    Claim claim(s, lane);
    rc = claim.running(cap);
    if (rc != KIKI_HOST_OK) return rc;
    T value = empty(out);
    rc = call(value);
    if (rc == KIKI_HOST_OK) *out = value;
    return rc;
}

} // namespace

