#pragma once
#include "provider.hpp"

namespace kiki::host {
using OpenMachine = decltype(&open_machine);
struct Adapter {
    const char *system;
    int32_t (*describe)(uint32_t, kiki_host_profile *, kiki_host_inventory *);
    OpenMachine open;
};
using Factory = const Adapter *(*)();
struct Entry {
    const char *system;
    Factory factory;
    uint32_t count;
};
}
