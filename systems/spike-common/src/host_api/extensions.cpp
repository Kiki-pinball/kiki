// Session-bound Spike operations. No pointer to the emulated device leaves this library.
#include "session.hpp"
#include "api/kiki_runtime_profile.h"
#include "kiki_host_linked.hpp"

using namespace kiki::host;
using namespace kiki::host::detail;

namespace {
template<class F> int32_t invoke(kiki_host_session *session, Lane lane, F call) {
    Claim claim(session, lane);
    if (claim.result) return claim.result;
    auto machine = dynamic_cast<Linked *>(session->machine.get());
    if (!machine) return KIKI_HOST_UNSUPPORTED;
    if (session->phase != KIKI_HOST_RUNNING) return KIKI_HOST_WRONG_STATE;
    return translate(call(machine->device()));
}

template<class T, class F> int32_t output(void *dst, uint32_t bytes, F call) {
    if (!dst || bytes != sizeof(T)) return KIKI_HOST_INVALID;
    T record{};
    record.struct_size = sizeof(record);
    int32_t rc = call(&record);
    if (rc == KIKI_HOST_OK) std::memcpy(dst, &record, sizeof(record));
    return rc;
}
}

int32_t KIKI_HOST_CALL kiki_host_spike_resolve_rom(
    const char *path, const char *hint, kiki_host_profile *out)
{
    if (!path || !*path || !out) return KIKI_HOST_INVALID;
    const auto *p = kiki_spike2_rom_profile(path, hint);
    return p ? kiki_host_find_profile("spike2", p->profile_id, out) : KIKI_HOST_NOT_FOUND;
}

int32_t KIKI_HOST_CALL kiki_host_spike_set_log(uint32_t enabled) {
    if (enabled > 1) return KIKI_HOST_INVALID;
    kiki_runtime_set_console_log(enabled);
    return KIKI_HOST_OK;
}

int32_t KIKI_HOST_CALL kiki_host_spike_switch_role(const char *id, uint32_t role, void *dst, uint32_t bytes) {
    if (!id || !*id) return KIKI_HOST_INVALID;
    return output<kiki_machine_switch_info_t>(dst, bytes, [&](auto *out) {
        return translate(kiki_machine_profile_find_switch_role(id, role, out));
    });
}

int32_t KIKI_HOST_CALL kiki_host_spike_queue_qr(kiki_host_session *s, const char *payload) {
    return invoke(s, Input, [&](auto *r) { return kiki_runtime_queue_qr_scan(r, payload); });
}

int32_t KIKI_HOST_CALL kiki_host_spike_switch_diagnostics(kiki_host_session *s, const char *id, void *dst, uint32_t bytes) {
    return output<kiki_switch_diagnostics_t>(dst, bytes, [&](auto *out) {
        return invoke(s, Status, [&](auto *r) { return kiki_runtime_get_switch_diagnostics_id(r, id, out); });
    });
}

#define SPIKE_READ(name, type, lane) \
int32_t KIKI_HOST_CALL kiki_host_spike_##name(kiki_host_session *s, void *dst, uint32_t bytes) { \
    return output<type>(dst, bytes, [&](auto *out) { \
        return invoke(s, lane, [&](auto *r) { return kiki_runtime_get_##name(r, out); }); \
    }); \
}
SPIKE_READ(start_diagnostics, kiki_runtime_start_diagnostics_t, Status)
SPIKE_READ(event_queue_diagnostics, kiki_runtime_event_queue_diagnostics_t, Status)
SPIKE_READ(profile_probes, kiki_runtime_profile_probe_diagnostics_t, Status)
SPIKE_READ(startup_status, kiki_runtime_startup_status_t, Status)
SPIKE_READ(audio_stats, kiki_audio_stats_t, Audio)
#undef SPIKE_READ

int32_t KIKI_HOST_CALL kiki_host_spike_coils(kiki_host_session *s, void *events, uint32_t count, uint32_t stride, uint32_t *used) {
    if (!events || !count || !used || stride != sizeof(kiki_coil_event_t) ||
        reinterpret_cast<uintptr_t>(events) % alignof(kiki_coil_event_t)) return KIKI_HOST_INVALID;
    return invoke(s, Signals, [&](auto *r) {
        *used = static_cast<uint32_t>(kiki_runtime_poll_coils(r, static_cast<kiki_coil_event_t *>(events), count));
        return KIKI_STATUS_OK;
    });
}

int32_t KIKI_HOST_CALL kiki_host_spike_levels(kiki_host_session *s, uint64_t seq, void *lamps, uint32_t n,
                                              void *gi, uint32_t m, void *dst, uint32_t bytes) {
    return output<kiki_output_levels_t>(dst, bytes, [&](auto *out) {
        return invoke(s, Signals, [&](auto *r) {
            return kiki_runtime_read_output_levels(r, seq, static_cast<uint8_t *>(lamps), n,
                                                   static_cast<uint8_t *>(gi), m, out);
        });
    });
}

int32_t KIKI_HOST_CALL kiki_host_spike_reload(kiki_host_session *s) {
    Claim claim(s, Lifecycle);
    if (claim.result) return claim.result;
    if (!dynamic_cast<Linked *>(s->machine.get())) return KIKI_HOST_UNSUPPORTED;
    if (s->phase != KIKI_HOST_RUNNING || s->machine->state() != KIKI_HOST_STOPPED)
        return KIKI_HOST_WRONG_STATE;
    if (s->borrowed()) return KIKI_HOST_BUSY;
    auto rc = s->disable_all();
    if (rc) return rc;
    s->phase = KIKI_HOST_STARTING;
    rc = s->machine->start();
    if (rc) s->fault();
    else s->phase = KIKI_HOST_RUNNING;
    return rc;
}

#include "tools.hpp"
#include <cstddef>

namespace {
template<auto function, Lane lane> struct Call;
template<class R, class Device, class... Args, R (KIKI_CALL *fn)(Device*, Args...), Lane lane>
struct Call<fn, lane> {
    static R KIKI_CALL run(kiki_host_session *s, Args... args) {
        Claim claim(s, lane);
        auto reject = [](int32_t status) -> R {
            if constexpr (std::is_same_v<R, int32_t>) return status;
            else if constexpr (!std::is_void_v<R>) return R{};
        };
        if (claim.result) return reject(KIKI_STATUS_INVALID_STATE);
        auto *linked = dynamic_cast<Linked*>(s->machine.get());
        if (!linked) return reject(KIKI_STATUS_NOT_IMPLEMENTED);
        return fn(linked->device(), args...);
    }
};
}

int32_t KIKI_HOST_CALL kiki_host_spike_tools(void *out, uint32_t bytes) {
    using kiki::spike::Tools;
    // The strip reader extends the table. Keep the original revision-1 prefix
    // available to hosts compiled before it was added.
    if (!out || (bytes != sizeof(Tools) && bytes != offsetof(Tools, readBridgeStrip)))
        return KIKI_HOST_INCOMPATIBLE;
    static const Tools tools{
        sizeof(Tools), 1,
#define QUERY(name, function, lane) &Call<function, lane>::run,
#define STATIC_QUERY(name, function) &function,
#include "tools.inc"
#undef STATIC_QUERY
#undef QUERY
    };
    std::memcpy(out, &tools, bytes);
    std::memcpy(out, &bytes, sizeof(bytes));
    return KIKI_HOST_OK;
}

int32_t KIKI_HOST_CALL kiki_host_spike_load(kiki_host_session *s) {
    Claim claim(s, Lifecycle);
    if (claim.result) return claim.result;
    if (s->phase != KIKI_HOST_OPENED) return KIKI_HOST_WRONG_STATE;
    auto *device = dynamic_cast<Linked *>(s->machine.get());
    if (!device) return KIKI_HOST_UNSUPPORTED;
    const auto rc = device->load_image();
    if (rc && rc != KIKI_HOST_WRONG_STATE) s->fault();
    return rc;
}
