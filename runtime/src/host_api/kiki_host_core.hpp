#pragma once
#include "session.hpp"
#include <cstring>

#ifndef KIKI_HOST_EMBEDDED
int32_t KIKI_HOST_CALL kiki_host_open(const kiki_host_options *options, kiki_host_session **result)
{
    using namespace kiki::host::detail;
    if (!result || *result) return KIKI_HOST_INVALID;
    int32_t rc = check(options);
    if (rc != KIKI_HOST_OK) return rc;
    if (options->reserved || !options->game_path || !*options->game_path) return KIKI_HOST_INVALID;
    if (options->flags & ~(KIKI_HOST_OPTION_VIDEO_DECODE | KIKI_HOST_OPTION_RGBA_BOTTOM_LEFT |
                           KIKI_HOST_OPTION_RECORD_SCORES | KIKI_HOST_OPTION_ONLINE |
                           KIKI_HOST_OPTION_SKIP_SECONDARY_DISPLAY | KIKI_HOST_OPTION_IC_TESTING))
        return KIKI_HOST_UNSUPPORTED;
    if ((options->flags & KIKI_HOST_OPTION_IC_TESTING) && (options->flags & KIKI_HOST_OPTION_RECORD_SCORES))
        return KIKI_HOST_INVALID;
    kiki_host_profile profile{};
    profile.size = sizeof(profile);
    profile.abi = KIKI_HOST_ABI;
    const char *system = options->system_id && *options->system_id ? options->system_id : nullptr;
    rc = kiki_host_find_profile(system, options->profile_id, &profile);
#ifdef KIKI_HOST_SPIKE_ROM
    // Existing exact IDs (including VPE callers and other systems) stay authoritative.
    if ((rc == KIKI_HOST_NOT_FOUND || !options->profile_id || !*options->profile_id) &&
        (!system || !std::strcmp(system, "spike2")))
        rc = kiki_host_spike_resolve_rom(options->game_path, options->profile_id, &profile);
#endif
    if (rc != KIKI_HOST_OK) return rc;
    if (options->required_capabilities & ~profile.capabilities) return KIKI_HOST_UNSUPPORTED;
    std::unique_ptr<kiki_host_session> s(new (std::nothrow) kiki_host_session);
    if (!s) return KIKI_HOST_INTERNAL;
    rc = kiki::host::open_machine(profile, *options, s->machine);
    if (rc != KIKI_HOST_OK) return rc;
    if (!s->machine) return KIKI_HOST_INTERNAL;
    s->capabilities = profile.capabilities;
    *result = s.release();
    return KIKI_HOST_OK;
}

#endif

// The adapter validates an opened session's inputs and writes a report without
// starting the game or initializing state. Allowed only before start. Adapters
// without prepared games keep the default and return KIKI_HOST_UNSUPPORTED.
int32_t KIKI_HOST_CALL kiki_host_prepare(kiki_host_session *s, void *message, uint32_t bytes)
{
    using namespace kiki::host::detail;
    if (!message || !bytes) return KIKI_HOST_INVALID;
    Claim claim(s, Lifecycle);
    if (claim.result) return claim.result;
    if (s->phase != KIKI_HOST_OPENED) return KIKI_HOST_WRONG_STATE;
    auto text = static_cast<char *>(message);
    *text = 0;
    return s->machine->prepare(text, bytes);
}

int32_t KIKI_HOST_CALL kiki_host_start(kiki_host_session *s)
{
    using namespace kiki::host::detail;
    Claim claim(s, Lifecycle);
    if (claim.result != KIKI_HOST_OK) return claim.result;
    if (s->phase.load() != KIKI_HOST_OPENED) return KIKI_HOST_WRONG_STATE;
    s->phase.store(KIKI_HOST_STARTING);
    int32_t rc = s->machine->start();
    if (rc == KIKI_HOST_OK) s->phase.store(KIKI_HOST_RUNNING);
    else s->fault();
    return rc;
}

int32_t KIKI_HOST_CALL kiki_host_get_status(kiki_host_session *s, kiki_host_status *out)
{
    using namespace kiki::host::detail;
    int32_t rc = check(out);
    if (rc != KIKI_HOST_OK) return rc;
    Claim claim(s, Status, true);
    // An adapter's start can take a long time. Only read immutable data
    // and atomic state until the creator publishes the completed attempt.
    if (claim.result == KIKI_HOST_BUSY && s->phase.load() == KIKI_HOST_STARTING) {
        auto value = empty(out);
        value.state = s->lanes.load() & Closing ? KIKI_HOST_DRAINING : KIKI_HOST_STARTING;
        value.capabilities = s->capabilities;
        *out = value;
        return KIKI_HOST_OK;
    }
    if (claim.result != KIKI_HOST_OK) return claim.result;
    auto value = empty(out);
    const auto phase = s->phase.load();
    value.state = phase;
    if (phase == KIKI_HOST_RUNNING || phase == KIKI_HOST_STOPPED || phase == KIKI_HOST_FAULTED) {
        rc = s->machine->observe(value);
        if (rc != KIKI_HOST_OK) return rc;
        if (phase == KIKI_HOST_RUNNING && value.state == KIKI_HOST_FAULTED) s->fault();
        if (phase != KIKI_HOST_RUNNING) value.state = phase;
    }
    if (value.state != KIKI_HOST_STOPPED && (s->lanes.load() & Closing))
        value.state = KIKI_HOST_DRAINING;
    value.capabilities = s->capabilities;
    if (value.state == KIKI_HOST_RUNNING && !value.display_count) value.display_count = s->machine->display_count();
    value.native_code = s->native_code;
    value.error = s->error[0] ? s->error : nullptr;
    *out = value;
    return KIKI_HOST_OK;
}

int32_t KIKI_HOST_CALL kiki_host_read_metadata(kiki_host_session *s, void *buffer, uint32_t bytes,
                                              kiki_host_metadata *out)
{
    using namespace kiki::host::detail;
    int32_t rc = check(out);
    if (rc) return rc;
    if (!buffer && bytes) return KIKI_HOST_INVALID;
    Claim claim(s, Status);
    if (claim.result) return claim.result;
    if (!(s->capabilities & KIKI_HOST_CAP_METADATA)) return KIKI_HOST_UNSUPPORTED;
    auto value = empty(out);
    rc = s->machine->metadata(buffer, bytes, value);
    if (!rc) *out = value;
    return rc;
}

int32_t KIKI_HOST_CALL kiki_host_set_switch(kiki_host_session *s, uint32_t number, uint32_t closed)
{
    using namespace kiki::host::detail;
    if (closed > 1) return KIKI_HOST_INVALID;
    Claim claim(s, Input);
    int32_t rc = claim.running(KIKI_HOST_CAP_SWITCH);
    return rc == KIKI_HOST_OK ? s->machine->set_switch(number, closed != 0) : rc;
}

int32_t KIKI_HOST_CALL kiki_host_set_paused(kiki_host_session *s, uint32_t paused)
{
    using namespace kiki::host::detail;
    if (paused > 1) return KIKI_HOST_INVALID;
    Claim claim(s, Input);
    int32_t rc = claim.running(KIKI_HOST_CAP_PAUSE);
    return rc == KIKI_HOST_OK ? s->machine->pause(paused != 0) : rc;
}

int32_t KIKI_HOST_CALL kiki_host_poll_signal(kiki_host_session *s, kiki_host_signal *out)
{
    using namespace kiki::host::detail;
    return read_result(s, Signals, KIKI_HOST_CAP_SIGNALS, out,
                       [&](auto &value) { return s->machine->poll(value); });
}

int32_t KIKI_HOST_CALL kiki_host_read_audio(kiki_host_session *s, void *buffer,
                                           uint32_t capacity, kiki_host_audio *out)
{
    using namespace kiki::host::detail;
    if (!buffer || !capacity) return KIKI_HOST_INVALID;
    return read_result(s, Audio, KIKI_HOST_CAP_AUDIO_S16 | KIKI_HOST_CAP_AUDIO_F32, out,
                       [&](auto &value) { return s->machine->audio(buffer, capacity, value); });
}

int32_t KIKI_HOST_CALL kiki_host_get_display(kiki_host_session *s, uint32_t display, kiki_host_frame *out)
{
    using namespace kiki::host::detail;
    return read_result(s, Display, KIKI_HOST_CAP_CPU_FRAME, out,
                       [&](auto &value) { return s->machine->display(display, value); });
}

int32_t KIKI_HOST_CALL kiki_host_read_frame(kiki_host_session *s, uint32_t display, uint64_t after,
                                           void *buffer, uint32_t capacity, kiki_host_frame *out)
{
    using namespace kiki::host::detail;
    if (!buffer || !capacity) return KIKI_HOST_INVALID;
    return read_result(s, Display, KIKI_HOST_CAP_CPU_FRAME, out, [&](auto &value) {
        if (display < gpu_display_limit && s->gpu[display].slots) return KIKI_HOST_WRONG_STATE;
        return s->machine->frame(display, after, buffer, capacity, value);
    });
}

int32_t KIKI_HOST_CALL kiki_host_enable_gpu(kiki_host_session *s, uint32_t display,
                                           const kiki_host_gpu_request *request,
                                           kiki_host_gpu_frame *out)
{
    using namespace kiki::host::detail;
    if (display >= gpu_display_limit) return KIKI_HOST_INVALID;
    int32_t rc = check(request);
    if (rc != KIKI_HOST_OK) return rc;
    if (request->flags & ~(KIKI_HOST_GPU_SRGB | KIKI_HOST_GPU_DEVICE_CHILD | KIKI_HOST_GPU_BOTTOM_LEFT))
        return KIKI_HOST_UNSUPPORTED;
    return read_result(s, Display, KIKI_HOST_CAP_GPU_NEGOTIATION, out, [&](auto &value) {
        auto &ch = s->gpu[display];
        if (ch.slots) return KIKI_HOST_WRONG_STATE;
        uint32_t count = 0;
        int32_t result = s->machine->enable_gpu(display, *request, count, value);
        if (result != KIKI_HOST_OK) return result;
        if (!count || count > slot_limit || !value.resource) {
            s->machine->disable_gpu(display);
            return KIKI_HOST_INTERNAL;
        }
        ch.slots = count;
        return s->lend(display, 0, value);
    });
}

int32_t KIKI_HOST_CALL kiki_host_acquire_gpu(kiki_host_session *s, uint32_t display,
                                            uint64_t after, kiki_host_gpu_frame *out)
{
    using namespace kiki::host::detail;
    if (display >= gpu_display_limit) return KIKI_HOST_INVALID;
    return read_result(s, Display, KIKI_HOST_CAP_GPU_NEGOTIATION, out, [&](auto &value) {
        auto &ch = s->gpu[display];
        if (!ch.slots) return KIKI_HOST_WRONG_STATE;
        uint32_t slot = 0;
        // A stale caller cursor must never mint a second lease on a pinned
        // slot. The linked ring holds one pin bit per slot, not a refcount.
        if (after < ch.last_sequence) after = ch.last_sequence;
        int32_t rc = s->machine->acquire_gpu(display, after, ch.returned, slot, value);
        if (rc == KIKI_HOST_OK || rc == KIKI_HOST_END) ch.returned = 0;
        if (rc != KIKI_HOST_OK) return rc;
        if (value.sequence <= after) return KIKI_HOST_INTERNAL;
        rc = s->lend(display, slot, value);
        if (rc == KIKI_HOST_OK) ch.last_sequence = value.sequence;
        return rc;
    });
}

int32_t KIKI_HOST_CALL kiki_host_release_gpu(kiki_host_session *s, uint64_t lease)
{
    using namespace kiki::host::detail;
    if (!lease) return KIKI_HOST_INVALID;
    Claim claim(s, Display, true);
    if (claim.result != KIKI_HOST_OK) return claim.result;
    for (auto &ch : s->gpu) {
        for (uint32_t i = 0; i < ch.slots; ++i) {
            if (ch.leases[i] != lease) continue;
            ch.leases[i] = 0;
            ch.returned |= uint32_t{1} << i;
            return KIKI_HOST_OK;
        }
    }
    return KIKI_HOST_INVALID;
}

int32_t KIKI_HOST_CALL kiki_host_disable_gpu(kiki_host_session *s, uint32_t display)
{
    using namespace kiki::host::detail;
    if (display >= gpu_display_limit) return KIKI_HOST_INVALID;
    Claim claim(s, Display);
    int32_t rc = claim.running(KIKI_HOST_CAP_GPU_NEGOTIATION);
    return rc == KIKI_HOST_OK ? s->disable(display) : rc;
}

int32_t KIKI_HOST_CALL kiki_host_stop(kiki_host_session *s)
{
    using namespace kiki::host::detail;
    if (!s) return KIKI_HOST_INVALID;
    s->lanes.fetch_or(Closing);
    Claim claim(s, Lifecycle, true);
    if (claim.result != KIKI_HOST_OK) return claim.result;
    if (s->phase.load() == KIKI_HOST_STOPPED) return KIKI_HOST_OK;
    int32_t rc = s->disable_all();
    if (rc != KIKI_HOST_OK) return rc;
    if (s->phase.load() == KIKI_HOST_RUNNING && s->machine->state() == KIKI_HOST_FAULTED)
        s->fault();
    s->machine->stop();
    if (s->machine->state() == KIKI_HOST_FAULTED) s->fault();
    s->phase.store(KIKI_HOST_STOPPED);
    return KIKI_HOST_OK;
}

// Only the owning thread may destroy, after joining all callers. A successful
// destroy invalidates the handle and every borrowed diagnostic string.
int32_t KIKI_HOST_CALL kiki_host_destroy(kiki_host_session *s)
{
    using namespace kiki::host::detail;
    if (!s) return KIKI_HOST_INVALID;
    if (s->phase.load() != KIKI_HOST_STOPPED) return KIKI_HOST_WRONG_STATE;
    uint32_t expected = Closing;
    if (!s->lanes.compare_exchange_strong(expected, Closing | Lifecycle)) return KIKI_HOST_BUSY;
    delete s;
    return KIKI_HOST_OK;
}

int32_t KIKI_HOST_CALL kiki_host_send_control(kiki_host_session *s, const kiki_host_control *control)
{
    using namespace kiki::host::detail;
    int32_t rc = check(control);
    if (rc != KIKI_HOST_OK) return rc;
    if (control->kind < KIKI_HOST_PHYSICAL || control->kind > KIKI_HOST_MOTION) return KIKI_HOST_INVALID;
    Claim claim(s, Input);
    rc = claim.running(control->kind == KIKI_HOST_MOTION ? KIKI_HOST_CAP_MOTION : KIKI_HOST_CAP_SWITCH);
    return rc == KIKI_HOST_OK ? s->machine->control(*control) : rc;
}

int32_t KIKI_HOST_CALL kiki_host_set_switch_id(kiki_host_session *s, const char *id, uint32_t closed)
{
    using namespace kiki::host::detail;
    if (!id || !*id || closed > 1) return KIKI_HOST_INVALID;
    Claim claim(s, Input);
    int32_t rc = claim.running(KIKI_HOST_CAP_SWITCH);
    return rc == KIKI_HOST_OK ? s->machine->named(id, closed != 0) : rc;
}

int32_t KIKI_HOST_CALL kiki_host_switch_rule(kiki_host_session *s, uint32_t number, uint32_t driver,
                                             uint32_t *permission)
{
    using namespace kiki::host::detail;
    if (!permission) return KIKI_HOST_INVALID;
    Claim claim(s, Rules);
    int32_t rc = claim.running(KIKI_HOST_CAP_SWITCH_RULES);
    if (rc != KIKI_HOST_OK) return rc;
    uint32_t value = 0;
    rc = s->machine->rule(number, driver, value);
    if (rc == KIKI_HOST_OK) *permission = value;
    return rc;
}

int32_t KIKI_HOST_CALL kiki_host_get_audio_format(kiki_host_session *s, kiki_host_audio *out)
{
    using namespace kiki::host::detail;
    return read_result(s, Audio, KIKI_HOST_CAP_AUDIO_S16 | KIKI_HOST_CAP_AUDIO_F32, out,
                       [&](auto &value) { return s->machine->format(value); });
}

int32_t KIKI_HOST_CALL kiki_host_read_signals(kiki_host_session *s, void *records, uint32_t capacity,
                                             uint32_t stride, uint32_t *count)
{
    using namespace kiki::host::detail;
    if (!records || !count || !capacity || reinterpret_cast<uintptr_t>(records) % alignof(kiki_host_signal))
        return KIKI_HOST_INVALID;
    if (stride != sizeof(kiki_host_signal)) return KIKI_HOST_INCOMPATIBLE;
    Claim claim(s, Signals);
    int32_t rc = claim.running(KIKI_HOST_CAP_SIGNALS);
    if (rc != KIKI_HOST_OK) return rc;
    uint32_t used = 0;
    rc = s->machine->signals(static_cast<kiki_host_signal *>(records), capacity, used);
    if (rc == KIKI_HOST_OK) *count = used;
    return rc;
}

int32_t KIKI_HOST_CALL kiki_host_set_switch_batch(kiki_host_session *s, const void *pairs, uint32_t count)
{
    using namespace kiki::host::detail;
    if (!pairs || !count) return KIKI_HOST_INVALID;
    Claim claim(s, Input);
    int32_t rc = claim.running(KIKI_HOST_CAP_SWITCH);
    return rc == KIKI_HOST_OK ? s->machine->batch(pairs, count) : rc;
}
