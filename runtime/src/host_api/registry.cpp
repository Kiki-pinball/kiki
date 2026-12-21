#include "contract.hpp"
#include <cstring>
#include "factories.inc"

namespace {
using namespace kiki::host;

template<class T> int32_t validate(const T *out) {
    if (!out) return KIKI_HOST_INVALID;
    if (out->size < sizeof(T) || out->abi != KIKI_HOST_ABI) return KIKI_HOST_INCOMPATIBLE;
    return KIKI_HOST_OK;
}

const Adapter *lookup(uint32_t index, uint32_t &local) {
    local = index;
    for (const auto &entry : registry) {
        if (local < entry.count) {
            auto p = entry.factory();
            return p && p->system && !std::strcmp(p->system, entry.system) && p->open && p->describe
                ? p : nullptr;
        }
        local -= entry.count;
    }
    return nullptr;
}
}

int32_t KIKI_HOST_CALL kiki_host_get_identity(kiki_host_identity *out) {
    int32_t rc = validate(out);
    if (rc) return rc;
    out->library = KIKI_LIBRARY;
    out->build = KIKI_IDENTITY;
    out->profiles = profile_count;
    return KIKI_HOST_OK;
}

int32_t KIKI_HOST_CALL kiki_host_profile_at(uint32_t index, kiki_host_profile *out) {
    int32_t rc = validate(out);
    if (rc) return rc;
    if (index >= profile_count) return KIKI_HOST_END;
    uint32_t local;
    const auto *adapter = lookup(index, local);
    if (!adapter) return KIKI_HOST_INTERNAL;
    kiki_host_profile p{};
    p.size = out->size;
    p.abi = KIKI_HOST_ABI;
    rc = adapter->describe(local, &p, nullptr);
    if (rc || !p.system_id || std::strcmp(p.system_id, adapter->system)) return KIKI_HOST_INTERNAL;
    p.index = index;
    *out = p;
    return KIKI_HOST_OK;
}

int32_t KIKI_HOST_CALL kiki_host_get_inventory(uint32_t index, kiki_host_inventory *out) {
    int32_t rc = validate(out);
    if (rc) return rc;
    if (index >= profile_count) return KIKI_HOST_END;
    uint32_t local;
    const auto *adapter = lookup(index, local);
    return adapter ? adapter->describe(local, nullptr, out) : KIKI_HOST_INTERNAL;
}

int32_t KIKI_HOST_CALL kiki_host_find_profile(const char *system, const char *id, kiki_host_profile *out) {
    int32_t rc = validate(out);
    if (rc) return rc;
    if (!id || !*id || (system && !*system)) return KIKI_HOST_INVALID;
    kiki_host_profile match{};
    for (uint32_t index = 0; index < profile_count; ++index) {
        kiki_host_profile p{};
        p.size = out->size;
        p.abi = KIKI_HOST_ABI;
        rc = kiki_host_profile_at(index, &p);
        if (rc) return rc;
        if ((system && std::strcmp(p.system_id, system)) || std::strcmp(p.profile_id, id)) continue;
        if (match.profile_id) return KIKI_HOST_INVALID;
        match = p;
    }
    if (!match.profile_id) return KIKI_HOST_NOT_FOUND;
    *out = match;
    return KIKI_HOST_OK;
}

namespace kiki::host {
int32_t open_machine(const kiki_host_profile &profile, const kiki_host_options &options,
                     std::unique_ptr<Machine> &machine) noexcept {
    uint32_t local;
    const auto *adapter = lookup(profile.index, local);
    return adapter ? adapter->open(profile, options, machine) : KIKI_HOST_INTERNAL;
}
}
