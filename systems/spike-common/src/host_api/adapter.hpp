#pragma once
#include <host_api/contract.hpp>
extern "C" int kiki_spike_matches(const char *name, uint32_t platform);
extern "C" int32_t kiki_spike_describe(uint32_t index, kiki_host_profile *, kiki_host_inventory *);
namespace kiki::host {
int32_t open_spike(const kiki_host_profile &, const kiki_host_options &,
                   std::unique_ptr<Machine> &) noexcept;
}
