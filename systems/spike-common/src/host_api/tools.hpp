// Optional diagnostics and device operations. All instance calls take a guarded
// host session. No raw device or lifetime functions are available to clients.
#pragma once
#include "kiki_host_catalog.h"
#include <kiki/kiki_runtime.h>
#include <cstdint>
#include <type_traits>

namespace kiki::spike {
template<class T> struct Bound;
template<class R, class Device, class... Args>
struct Bound<R (KIKI_CALL *)(Device*, Args...)> {
    static_assert(std::is_same_v<std::remove_const_t<Device>, kiki_runtime_t>);
    using Function = R (KIKI_CALL *)(kiki_host_session*, Args...);
};
struct Tools {
    uint32_t size;
    uint32_t revision;
#define QUERY(name, function, lane) Bound<decltype(&function)>::Function name;
#define STATIC_QUERY(name, function) decltype(&function) name;
#include "tools.inc"
#undef STATIC_QUERY
#undef QUERY
};
}
