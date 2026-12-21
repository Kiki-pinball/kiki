#include "host_api/adapter.hpp"
using namespace kiki::host;

static int32_t describe(uint32_t local, kiki_host_profile *profile, kiki_host_inventory *inventory) {
    return kiki_spike_describe(KIKI_CATALOG_OFFSET + local, profile, inventory);
}

extern "C" const Adapter *kiki_spike2_factory() {
    static const Adapter adapter{"spike2", describe, open_spike};
    return &adapter;
}
