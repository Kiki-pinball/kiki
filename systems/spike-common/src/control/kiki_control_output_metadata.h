#ifndef KIKI_CONTROL_OUTPUT_METADATA_H
#define KIKI_CONTROL_OUTPUT_METADATA_H

#include "kiki_control_json.h"
#include <kiki/kiki_runtime.h>

namespace kiki::control {

// Runtime observation time and source order are distinct from socket arrival.
inline void appendSwitchTiming(std::string &out, bool &first,
                               const kiki_devbus_event_t &event) {
	jsonUint(out, first, "sequence", event.sequence);
	jsonUint(out, first, "timestamp_ns", event.timestamp_ns);
	jsonBool(out, first, "precise", true);
}

// Keep manual identity distinct from the compact bus label. Consumers use the
// canonical address to distinguish a motor from a driver sharing its index.
inline void appendOutputMetadata(std::string &out, bool &first,
                                const kiki_devbus_event_t &event) {
	if (event.address[0]) jsonStr(out, first, "address", event.address);
	if (event.wire_label[0]) jsonStr(out, first, "wire_label", event.wire_label);
	if (event.name[0]) jsonStr(out, first, "name", event.name);
	if (event.kind == KIKI_DEVBUS_DRIVER || event.kind == KIKI_DEVBUS_SERVO)
		jsonUint(out, first, "duration_ms", event.duration_ms);
}

}  // namespace kiki::control
#endif
