#include "control/kiki_control_nodes.h"

#include "control/kiki_control_json.h"

#include <algorithm>
#include <cstdio>
#include <cstring>

namespace kiki {
namespace control {

namespace {

/* Wire vocabulary for the control link, kept here for the same reason
 * appendOutputEvent keeps its LAMP/GI/COIL mapping local: these are the names
 * the protocol publishes, not a profile-domain API. A role the profile does not
 * classify is reported as UNKNOWN rather than omitted, because "declared but
 * unclassified" is itself worth seeing. */
const char *slotRoleName(machine_nodebus_slot_role_t role) {
	switch (role) {
	case NODEBUS_SLOT_ROLE_CPU_BRIDGE: return "CPU_BRIDGE";
	case NODEBUS_SLOT_ROLE_PINNODE: return "PINNODE";
	case NODEBUS_SLOT_ROLE_WS2812NODE: return "WS2812NODE";
	case NODEBUS_SLOT_ROLE_QR_READER: return "QR_READER";
	case NODEBUS_SLOT_ROLE_SPI_SERVO: return "SPI_SERVO";
	case NODEBUS_SLOT_ROLE_TOPPER_SERVO: return "TOPPER_SERVO";
	case NODEBUS_SLOT_ROLE_UNKNOWN: break;
	}
	return "UNKNOWN";
}

const machine_nodebus_profile_t *nodebusOf(const machine_profile_t *profile) {
	return profile ? profile->nodebus : nullptr;
}

/* The wire selector this logical slot is addressed by. Equal to the slot on
 * every game but the sparse few whose UART wire uses a different selector. */
uint8_t wireSlotFor(const machine_profile_t *profile, uint8_t slot) {
	const machine_nodebus_profile_t *nodebus = nodebusOf(profile);
	if (!nodebus || !nodebus->slot_aliases) return slot;
	for (size_t i = 0; i < nodebus->slot_alias_count; ++i)
		if (nodebus->slot_aliases[i].logical_slot == slot)
			return nodebus->slot_aliases[i].wire_slot;
	return slot;
}

/* The physical switch selector this node's switches are scanned on. Logical
 * slots, wire selectors and guest switch-map channels are distinct namespaces on
 * some ARM32 titles, so this walks both alias tables rather than assuming the
 * three agree. */
uint8_t switchChannelFor(const machine_profile_t *profile, uint8_t slot) {
	const machine_nodebus_profile_t *nodebus = nodebusOf(profile);
	const uint8_t wire = wireSlotFor(profile, slot);
	if (!nodebus || !nodebus->switch_channel_aliases) return wire;
	for (size_t i = 0; i < nodebus->switch_channel_alias_count; ++i)
		if (nodebus->switch_channel_aliases[i].wire_slot == wire)
			return nodebus->switch_channel_aliases[i].switch_channel;
	return wire;
}

uint32_t serialFor(const machine_profile_t *profile, uint8_t slot) {
	const machine_nodebus_profile_t *nodebus = nodebusOf(profile);
	if (!nodebus || !nodebus->slot_serials) return 0;
	for (size_t i = 0; i < nodebus->slot_serial_count; ++i)
		if (nodebus->slot_serials[i].slot == slot)
			return nodebus->slot_serials[i].synthetic_serial;
	return 0;
}

/* Profile firmware for a slot: the per-slot override when the game records one,
 * otherwise the title's global fallback. This is what the node responder itself
 * loads (spike2_uart.c firmware_version_for_slot), minus the live guest-image
 * probe, which the caller supplies as runtime detail when it is available. */
bool profileFirmwareFor(const machine_profile_t *profile, uint8_t slot,
	uint8_t version[4]) {
	const machine_nodebus_profile_t *nodebus = nodebusOf(profile);
	if (!nodebus) return false;
	version[0] = nodebus->firmware_v1;
	version[1] = nodebus->firmware_v2;
	version[2] = nodebus->firmware_v3;
	version[3] = nodebus->firmware_v0;
	if (nodebus->slot_versions) {
		for (size_t i = 0; i < nodebus->slot_version_count; ++i) {
			const machine_nodebus_slot_version_t &entry =
				nodebus->slot_versions[i];
			if (entry.slot != slot) continue;
			version[0] = entry.firmware_v1;
			version[1] = entry.firmware_v2;
			version[2] = entry.firmware_v3;
			version[3] = entry.firmware_v0;
			break;
		}
	}
	return version[0] || version[1] || version[2] || version[3];
}

/* "V1.V2.V3" -- the .hex suffix family the node reports. V0 is a separate
 * board-specific byte and is published on its own field rather than glued on as
 * a fourth component it is not. */
void appendVersionString(std::string &out, bool &first, const char *key,
	uint8_t v1, uint8_t v2, uint8_t v3) {
	char text[16];
	snprintf(text, sizeof(text), "%u.%u.%u", static_cast<unsigned>(v1),
		static_cast<unsigned>(v2), static_cast<unsigned>(v3));
	jsonStr(out, first, key, text);
}

const machine_nodebus_optional_slot_t *optionalSlotFor(
	const machine_profile_t *profile, uint8_t slot) {
	const machine_nodebus_profile_t *nodebus = nodebusOf(profile);
	if (!nodebus || !nodebus->optional_slots) return nullptr;
	for (size_t i = 0; i < nodebus->optional_slot_count; ++i)
		if (nodebus->optional_slots[i].slot.slot == slot)
			return &nodebus->optional_slots[i];
	return nullptr;
}

/* Kinds a node board drives. KIKI_DEVBUS_SWITCH is deliberately absent: the
 * devbus carries switches too, but a switch is an input the board reports, not
 * an output it drives, and counting them was what made a CPU bridge look like it
 * held seventeen outputs. */
bool isOutputKind(uint32_t kind) {
	return kind == KIKI_DEVBUS_DRIVER || kind == KIKI_DEVBUS_LAMP ||
		kind == KIKI_DEVBUS_SERVO || kind == KIKI_DEVBUS_TOPPER;
}

/* One output address within a node: its kind and index folded into a key. */
uint32_t outputAddress(const kiki_devbus_event_t &event) {
	return (event.kind << 24) | (event.index & 0x00ffffffu);
}

/* Bound on distinct addresses tracked per board. Far above any real board's
 * output count, and there only so that undecodable traffic cannot grow the set
 * without limit. */
constexpr size_t kOutputAddressCap = 4096;

}  // namespace

void NodeTracker::reset(const machine_profile_t *profile) {
	profile_ = profile;
	declared_.clear();
	for (uint32_t node = 0; node < kNodeAddressCapacity; ++node)
		counters_[node] = Counters();
	if (!profile) return;

	const machine_nodebus_profile_t *nodebus = profile->nodebus;
	if (nodebus && nodebus->populated_slots)
		for (size_t i = 0; i < nodebus->populated_slot_count; ++i)
			declared_.push_back(nodebus->populated_slots[i].slot);
	if (nodebus && nodebus->optional_slots)
		for (size_t i = 0; i < nodebus->optional_slot_count; ++i)
			declared_.push_back(nodebus->optional_slots[i].slot.slot);

	std::sort(declared_.begin(), declared_.end());
	declared_.erase(std::unique(declared_.begin(), declared_.end()),
		declared_.end());
	/* An address the counters cannot hold could never be reported against, so
	 * declaring it would promise a liveness row that never arrives. */
	declared_.erase(
		std::remove_if(declared_.begin(), declared_.end(),
			[](uint32_t node) { return node >= kNodeAddressCapacity; }),
		declared_.end());
}

void NodeTracker::note(const kiki_devbus_event_t &event, uint64_t now_ms) {
	if (event.slot >= kNodeAddressCapacity) return;
	Counters &counters = counters_[event.slot];
	counters.seen = true;
	++counters.events;
	counters.last_sequence = event.sequence;
	counters.last_event_ms = now_ms;
	if (isOutputKind(event.kind) &&
	    counters.output_addresses.size() < kOutputAddressCap)
		counters.output_addresses.insert(outputAddress(event));
	switch (event.kind) {
	case KIKI_DEVBUS_SWITCH: ++counters.switches; break;
	case KIKI_DEVBUS_DRIVER: ++counters.drivers; break;
	case KIKI_DEVBUS_LAMP: ++counters.lamps; break;
	case KIKI_DEVBUS_SERVO: ++counters.servos; break;
	default: ++counters.other; break;
	}
}

void NodeTracker::noteSnapshot(const kiki_devbus_event_t *entries,
	size_t count) {
	if (!entries) return;
	for (size_t i = 0; i < count; ++i) {
		const kiki_devbus_event_t &entry = entries[i];
		if (entry.slot >= kNodeAddressCapacity || !isOutputKind(entry.kind))
			continue;
		std::set<uint32_t> &addresses = counters_[entry.slot].output_addresses;
		if (addresses.size() < kOutputAddressCap)
			addresses.insert(outputAddress(entry));
	}
}

void NodeTracker::appendInventory(std::string &out) const {
	bool first_row = true;
	for (const uint32_t node : declared_) {
		const uint8_t slot = static_cast<uint8_t>(node);
		if (!first_row) out.push_back(',');
		first_row = false;
		out.push_back('{');
		bool first = true;
		jsonUint(out, first, "slot", node);

		const machine_nodebus_profile_t *nodebus = nodebusOf(profile_);
		const machine_nodebus_slot_t *populated = nullptr;
		if (nodebus && nodebus->populated_slots)
			for (size_t i = 0; i < nodebus->populated_slot_count; ++i)
				if (nodebus->populated_slots[i].slot == slot) {
					populated = &nodebus->populated_slots[i];
					break;
				}
		const machine_nodebus_optional_slot_t *optional =
			optionalSlotFor(profile_, slot);
		const machine_nodebus_slot_t *identity =
			populated ? populated : (optional ? &optional->slot : nullptr);

		/* Only declared identities supply board-role metadata. */
		if (identity) {
			jsonStr(out, first, "role", slotRoleName(identity->role));
			if (identity->chip_id)
				jsonUint(out, first, "chip_id", identity->chip_id);
		}

		uint8_t version[4] = {0, 0, 0, 0};
		if (profileFirmwareFor(profile_, slot, version)) {
			appendVersionString(out, first, "firmware", version[0], version[1],
				version[2]);
			jsonUint(out, first, "firmware_v0", version[3]);
		}

		const uint32_t serial = optional && optional->synthetic_serial
			? optional->synthetic_serial : serialFor(profile_, slot);
		if (serial) jsonUint(out, first, "serial", serial);

		const uint8_t wire = wireSlotFor(profile_, slot);
		if (wire != slot) jsonUint(out, first, "wire_slot", wire);
		const uint8_t channel = switchChannelFor(profile_, slot);
		if (channel != slot) jsonUint(out, first, "switch_channel", channel);

		if (optional) {
			/* An optional board is config-gated hardware, not a board the machine
			 * requires; a reader chasing a silent node needs to know which. */
			jsonBool(out, first, "optional", true);
			jsonBool(out, first, "enabled_by_default",
				optional->enabled_by_default != 0);
			if (optional->label && optional->label[0])
				jsonStr(out, first, "label", optional->label);
			if (optional->package_id && optional->package_id[0])
				jsonStr(out, first, "package_id", optional->package_id);
			if (optional->enable_config_key && optional->enable_config_key[0])
				jsonStr(out, first, "enable_config_key",
					optional->enable_config_key);
		}

		/* What the profile wires to this board. These are the counts the other
		 * tables' rows roll up to, so a board with 55 profiled lamps and no lamp
		 * traffic is immediately readable as a fault rather than as an empty
		 * board. */
		size_t lamps = 0;
		size_t drivers = 0;
		size_t switches = 0;
		if (profile_) {
			for (size_t i = 0; i < profile_->lamp_count; ++i)
				if (profile_->lamps && profile_->lamps[i].slot == slot) ++lamps;
			for (size_t i = 0; i < profile_->driver_count; ++i)
				if (profile_->drivers && profile_->drivers[i].slot == slot)
					++drivers;
			for (size_t i = 0; i < profile_->switch_count; ++i)
				if (profile_->switches &&
				    profile_->switches[i].channel == channel)
					++switches;
		}
		jsonUint(out, first, "profiled_lamps", lamps);
		jsonUint(out, first, "profiled_drivers", drivers);
		jsonUint(out, first, "profiled_switches", switches);
		out.push_back('}');
	}
}

void NodeTracker::appendLivenessRow(std::string &out, bool &first_row,
	uint32_t node, bool declared, uint64_t now_ms,
	const NodeRuntimeDetailMap &detail) const {
	const Counters &counters = counters_[node];
	if (!first_row) out.push_back(',');
	first_row = false;
	out.push_back('{');
	bool first = true;
	jsonUint(out, first, "slot", node);
	/* False means the board is talking without being declared -- a profile gap or
	 * a decode landing on the wrong address, either of which is a finding. */
	jsonBool(out, first, "declared", declared);
	jsonBool(out, first, "seen", counters.seen);
	jsonUint(out, first, "events", counters.events);
	jsonUint(out, first, "lamps", counters.lamps);
	jsonUint(out, first, "drivers", counters.drivers);
	jsonUint(out, first, "servos", counters.servos);
	jsonUint(out, first, "switches", counters.switches);
	if (counters.other) jsonUint(out, first, "other", counters.other);
	/* Distinct output addresses this board has ever driven, counting the
	 * connect-time snapshot as well as everything since. Non-zero with no events
	 * means the board was written before the client attached and has been static
	 * since; zero means the decoder has never produced an output for it at all,
	 * which is the reading worth chasing. */
	jsonUint(out, first, "outputs", counters.output_addresses.size());
	if (counters.seen) {
		jsonUint(out, first, "last_sequence", counters.last_sequence);
		/* Only meaningful once something has arrived; a node that has never
		 * spoken reports no age rather than an age equal to the session. */
		jsonUint(out, first, "idle_ms",
			now_ms >= counters.last_event_ms
				? now_ms - counters.last_event_ms : 0);
	}

	const auto found = detail.find(node);
	if (found == detail.end()) {
		out.push_back('}');
		return;
	}
	const NodeRuntimeDetail &runtime = found->second;
	if (runtime.firmware_valid) {
		/* reader_stage says how far the firmware-record walk got: 0 is "no usable
		 * record path on this node", 7 a fully decoded version. A node stuck
		 * mid-walk is the difference between a missing board and a mismatched
		 * one. */
		jsonUint(out, first, "firmware_stage", runtime.reader_stage);
		jsonUint(out, first, "classifier_status", runtime.classifier_status);
		if (runtime.chip_id)
			jsonUint(out, first, "runtime_chip_id", runtime.chip_id);
		appendVersionString(out, first, "runtime_firmware", runtime.firmware_v1,
			runtime.firmware_v2, runtime.firmware_v3);
		jsonUint(out, first, "runtime_firmware_v0", runtime.firmware_v0);
	}
	out.push_back('}');
}

void NodeTracker::appendLiveness(std::string &out, uint64_t now_ms,
	const NodeRuntimeDetailMap &detail) const {
	bool first_row = true;
	size_t next_declared = 0;
	for (uint32_t node = 0; node < kNodeAddressCapacity; ++node) {
		const bool declared = next_declared < declared_.size() &&
			declared_[next_declared] == node;
		if (declared) ++next_declared;
		if (!declared && !counters_[node].seen) continue;
		appendLivenessRow(out, first_row, node, declared, now_ms, detail);
	}
}

}  // namespace control
}  // namespace kiki
