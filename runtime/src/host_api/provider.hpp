// Internal link interface between the core and linked adapters. The core has
// no dependency on a guest ABI or loader.
#pragma once

#include "kiki_host_catalog.h"
#include <memory>

namespace kiki::host {

struct Machine {
    virtual ~Machine() = default;
    virtual int32_t prepare(char *, uint32_t) noexcept { return KIKI_HOST_UNSUPPORTED; }
    virtual int32_t start() noexcept = 0;
    virtual int32_t state() const noexcept = 0;
    virtual int32_t native_code() const noexcept = 0;
    virtual const char *error() const noexcept = 0;
    virtual uint32_t display_count() const noexcept { return 0; }
    virtual void stop() noexcept = 0;
    virtual int32_t set_switch(uint32_t, bool) noexcept { return KIKI_HOST_UNSUPPORTED; }
    virtual int32_t metadata(void *, uint32_t, kiki_host_metadata &) noexcept { return KIKI_HOST_UNSUPPORTED; }
    virtual int32_t observe(kiki_host_status &out) noexcept { if (out.state == KIKI_HOST_RUNNING) out.state = state(); return KIKI_HOST_OK; }
    virtual int32_t batch(const void *, uint32_t) noexcept { return KIKI_HOST_UNSUPPORTED; }
    virtual int32_t named(const char *, bool) noexcept { return KIKI_HOST_UNSUPPORTED; }
    virtual int32_t control(const kiki_host_control &) noexcept { return KIKI_HOST_UNSUPPORTED; }
    virtual int32_t rule(uint32_t, uint32_t, uint32_t &) noexcept { return KIKI_HOST_UNSUPPORTED; }
    virtual int32_t format(kiki_host_audio &) noexcept { return KIKI_HOST_UNSUPPORTED; }
    virtual int32_t pause(bool) noexcept { return KIKI_HOST_UNSUPPORTED; }
    virtual int32_t poll(kiki_host_signal &) noexcept { return KIKI_HOST_UNSUPPORTED; }
    virtual int32_t signals(kiki_host_signal *items, uint32_t capacity, uint32_t &count) noexcept {
        while (count < capacity) {
            kiki_host_signal value{};
            value.size = sizeof(value); value.abi = KIKI_HOST_ABI;
            int32_t rc = poll(value);
            if (rc != KIKI_HOST_OK) return count ? KIKI_HOST_OK : rc;
            items[count++] = value;
        }
        return KIKI_HOST_OK;
    }
    virtual int32_t audio(void *, uint32_t, kiki_host_audio &) noexcept { return KIKI_HOST_UNSUPPORTED; }
    virtual int32_t display(uint32_t, kiki_host_frame &) noexcept { return KIKI_HOST_UNSUPPORTED; }
    virtual int32_t frame(uint32_t, uint64_t, void *, uint32_t, kiki_host_frame &) noexcept {
        return KIKI_HOST_UNSUPPORTED;
    }

    // Slots belong to the provider. The core only lends opaque leases to the caller.
    virtual int32_t enable_gpu(uint32_t, const kiki_host_gpu_request &, uint32_t &, kiki_host_gpu_frame &) noexcept {
        return KIKI_HOST_UNSUPPORTED;
    }
    virtual int32_t acquire_gpu(uint32_t, uint64_t, uint32_t, uint32_t &, kiki_host_gpu_frame &) noexcept {
        return KIKI_HOST_UNSUPPORTED;
    }
    virtual int32_t disable_gpu(uint32_t) noexcept { return KIKI_HOST_UNSUPPORTED; }
};

int32_t open_machine(const kiki_host_profile &, const kiki_host_options &,
                     std::unique_ptr<Machine> &) noexcept;

} // namespace kiki::host
