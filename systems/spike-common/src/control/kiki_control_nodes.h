#ifndef KIKI_CONTROL_NODES_H
#define KIKI_CONTROL_NODES_H

/* Node-bus inventory and liveness for the control link.
 *
 * Every output event the control link already publishes carries a `slot`, and
 * every switch event a `channel`, and both of those are node-bus addresses. What
 * they do not carry is what that address IS -- which board sits there, what it
 * reports as its firmware, whether it is present at all -- so a client holding no
 * machine profile can show a lamp on node 9 without being able to say anything
 * about node 9. That gap is what this fills:
 *
 *   inventory  static, from the profile: the declared boards and their identity.
 *   liveness   accumulated from the devbus events the server already drains, so
 *              a board that has gone quiet is a visible fact rather than an
 *              absence the reader has to notice.
 *
 * Both halves are fail-closed. A profile that declares no node bus reports an
 * empty inventory, which is how a consumer distinguishes "this machine has no
 * inventory to show" from "these boards are all idle".
 *
 * Deliberately free of runtime handles: the caller reads whatever per-node
 * detail the public ABI offers and passes it in, which keeps the frame builders
 * testable against a plain profile with no runtime at all. */

#include "api/kiki_runtime.h"
#include "games/game_profile.h"

#include <cstdint>
#include <map>
#include <set>
#include <string>
#include <vector>

namespace kiki {
namespace control {

/* Node-bus wire addresses use seven bits. */
constexpr uint32_t kNodeAddressCapacity = 128;

/* Per-node firmware detail read through the public runtime ABI by the caller.
 * A platform that cannot answer leaves its flag clear and its fields out of
 * the frame, rather than reporting zeros that read as real measurements. */
struct NodeRuntimeDetail {
	bool firmware_valid = false;
	uint32_t reader_stage = 0;
	uint32_t chip_id = 0;
	uint32_t classifier_status = 0;
	uint8_t firmware_v1 = 0;
	uint8_t firmware_v2 = 0;
	uint8_t firmware_v3 = 0;
	uint8_t firmware_v0 = 0;
};

using NodeRuntimeDetailMap = std::map<uint32_t, NodeRuntimeDetail>;

class NodeTracker {
public:
	/* Rebinds to a profile and drops every counter. The server calls this when a
	 * client connects: the devbus is only drained while a client is attached, so
	 * counters carried across a disconnect would describe a window with a hole in
	 * it instead of "since you connected". */
	void reset(const machine_profile_t *profile);

	/* One devbus event, counted against the node that produced it. Every kind is
	 * counted, including the ones the output tables drop, because "is this board
	 * saying anything at all" is the question liveness answers. */
	void note(const kiki_devbus_event_t &event, uint64_t now_ms);

	/* The connect-time devbus snapshot. Only its output entries are counted: the
	 * snapshot leads with one entry per profile switch (kiki_runtime.c's
	 * get_devbus_snapshot writes those first, then appends the output shadows),
	 * and a switch is not an output this board drives.
	 *
	 * Together with note(), this is what makes `outputs` answer "has this board
	 * ever produced an output" rather than "has it changed since you attached".
	 * Event counters start at connect, so without it a board written once at boot
	 * and held constant -- cabinet lighting is the ordinary case -- reads exactly
	 * like a board the decoder never reaches. One is normal and the other is a
	 * fault, so they must not look alike. */
	void noteSnapshot(const kiki_devbus_event_t *entries, size_t count);

	/* Declared inventory rows, in ascending node order, as a bare JSON array
	 * body (no enclosing brackets). Empty when the profile declares no nodes. */
	void appendInventory(std::string &out) const;

	/* Liveness rows for every declared node, plus any undeclared node that has
	 * actually emitted -- an undeclared emitter is a finding, not noise. */
	void appendLiveness(std::string &out, uint64_t now_ms,
		const NodeRuntimeDetailMap &detail) const;

	/* Node addresses worth polling runtime detail for. */
	const std::vector<uint32_t> &declaredNodes() const { return declared_; }

private:
	struct Counters {
		uint64_t events = 0;
		uint64_t lamps = 0;
		uint64_t drivers = 0;
		uint64_t servos = 0;
		uint64_t switches = 0;
		uint64_t other = 0;
		uint64_t last_sequence = 0;
		uint64_t last_event_ms = 0;
		/* Distinct output addresses this board has ever reported, keyed by kind
		 * and index. A set rather than a counter because the same lamp reports
		 * thousands of times and must count once; bounded so that decoder noise
		 * on a board carrying no profiled outputs cannot grow it without end. */
		std::set<uint32_t> output_addresses;
		bool seen = false;
	};

	void appendLivenessRow(std::string &out, bool &first_row, uint32_t node,
		bool declared, uint64_t now_ms, const NodeRuntimeDetailMap &detail) const;

	const machine_profile_t *profile_ = nullptr;
	std::vector<uint32_t> declared_;
	Counters counters_[kNodeAddressCapacity];
};

}  // namespace control
}  // namespace kiki

#endif
