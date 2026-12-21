#include "control/kiki_control_server.h"
#define KIKI_HOST_BUILD 1
#include <kiki_host_catalog.h>
#include <kiki/kiki_control_transport.h>

#include "api/kiki_runtime.h"
#include "api/kiki_runtime_control.h"
#include <kiki/kiki_control_protocol.h>
#include "control/kiki_control_json.h"
#include "control/kiki_control_output_metadata.h"
#include "control/kiki_control_nodes.h"
#include "games/game_profile.h"
#include "host/host_thread.h"
#include "host/run_log.h"

#include <atomic>
#include <cerrno>
#include <climits>
#include <cmath>
#include <cstdint>
#include <cstdlib>
#include <cstdio>
#include <cstring>
#include <map>
#include <string>
#include <thread>
#include <vector>

namespace {

using namespace kiki::proto;
using namespace kiki::control;

constexpr uint32_t kSnapshotOutputCapacity = 1024;
constexpr uint64_t kFpsIntervalMs = 500;
/* A busy game can refill the devbus ring as quickly as the debugger drains it.
 * Bound one pass so socket commands and the other periodic streams cannot be
 * starved behind a permanently non-empty output ring. */
constexpr size_t kMaxStreamOutputBatches = 4u;
/* Named checkpoints survive a debugger reconnect, but a bounded local tool
 * must explicitly drop one before retaining another. */
constexpr size_t kMaxRetainedCheckpoints = 4u;

/* Node liveness is a dozen-odd small rows, so it rides the same cadence as the
 * FPS metric: fast enough that a board falling silent is visible while a reader
 * is watching, and far below what the output stream already costs. */
constexpr uint64_t kNodeIntervalMs = 500;

struct JValue {
	enum Type { Null, Bool, Num, Str, Arr, Obj } type = Null;
	bool boolean = false;
	double number = 0;
	std::string str;
	std::vector<JValue> arr;
	std::map<std::string, JValue> obj;

	const JValue *find(const char *key) const {
		if (type != Obj) return nullptr;
		const auto it = obj.find(key);
		return it == obj.end() ? nullptr : &it->second;
	}
	std::string asStr() const { return type == Str ? str : std::string(); }
	long asInt() const {
		return type == Num ? static_cast<long>(number) : 0;
	}
};

/* Full-range 64-bit tokens (the guest memory topology generation is a hash)
 * cannot round-trip through JValue's double: values above 2^53 silently lose
 * bits and would never match the runtime's token again. Such tokens travel as
 * decimal strings on the wire; a plain number is accepted only while it is an
 * exactly representable non-negative integer. */
static bool parseUint64Token(const JValue *value, uint64_t *out)
{
	if (!value || !out) return false;
	if (value->type == JValue::Str) {
		if (value->str.empty()) return false;
		errno = 0;
		char *end = nullptr;
		unsigned long long parsed =
			std::strtoull(value->str.c_str(), &end, 10);
		if (errno != 0 || !end || *end != '\0' ||
		    value->str[0] == '-')
			return false;
		*out = static_cast<uint64_t>(parsed);
		return true;
	}
	if (value->type == JValue::Num) {
		if (value->number < 0 || value->number >= 9007199254740992.0 ||
		    value->number != std::floor(value->number))
			return false;
		*out = static_cast<uint64_t>(value->number);
		return true;
	}
	return false;
}

class JsonParser {
public:
	explicit JsonParser(const char *p) : p_(p) {}
	bool parse(JValue *out) {
		skip();
		return value(out) && (skip(), *p_ == '\0');
	}

private:
	void skip() {
		while (*p_ == ' ' || *p_ == '\t' || *p_ == '\r' || *p_ == '\n') ++p_;
	}
	bool value(JValue *out) {
		skip();
		switch (*p_) {
		case '{': return object(out);
		case '[': return array(out);
		case '"': {
			out->type = JValue::Str;
			return string(&out->str);
		}
		case 't':
			if (strncmp(p_, "true", 4) == 0) {
				p_ += 4;
				out->type = JValue::Bool;
				out->boolean = true;
				return true;
			}
			return false;
		case 'f':
			if (strncmp(p_, "false", 5) == 0) {
				p_ += 5;
				out->type = JValue::Bool;
				out->boolean = false;
				return true;
			}
			return false;
		case 'n':
			if (strncmp(p_, "null", 4) == 0) {
				p_ += 4;
				out->type = JValue::Null;
				return true;
			}
			return false;
		default:
			return number(out);
		}
	}
	bool object(JValue *out) {
		out->type = JValue::Obj;
		++p_;
		skip();
		if (*p_ == '}') {
			++p_;
			return true;
		}
		for (;;) {
			skip();
			if (*p_ != '"') return false;
			std::string key;
			if (!string(&key)) return false;
			skip();
			if (*p_ != ':') return false;
			++p_;
			JValue member;
			if (!value(&member)) return false;
			out->obj[key] = std::move(member);
			skip();
			if (*p_ == ',') {
				++p_;
				continue;
			}
			if (*p_ == '}') {
				++p_;
				return true;
			}
			return false;
		}
	}
	bool array(JValue *out) {
		out->type = JValue::Arr;
		++p_;
		skip();
		if (*p_ == ']') {
			++p_;
			return true;
		}
		for (;;) {
			JValue element;
			if (!value(&element)) return false;
			out->arr.push_back(std::move(element));
			skip();
			if (*p_ == ',') {
				++p_;
				continue;
			}
			if (*p_ == ']') {
				++p_;
				return true;
			}
			return false;
		}
	}
	bool string(std::string *out) {
		++p_;
		out->clear();
		while (*p_ && *p_ != '"') {
			if (*p_ == '\\') {
				++p_;
				switch (*p_) {
				case '"': out->push_back('"'); break;
				case '\\': out->push_back('\\'); break;
				case '/': out->push_back('/'); break;
				case 'n': out->push_back('\n'); break;
				case 'r': out->push_back('\r'); break;
				case 't': out->push_back('\t'); break;
				case 'b': out->push_back('\b'); break;
				case 'f': out->push_back('\f'); break;
				case 'u': {
					unsigned code = 0;
					for (int i = 0; i < 4; ++i) {
						++p_;
						code <<= 4;
						if (*p_ >= '0' && *p_ <= '9') code |= *p_ - '0';
						else if (*p_ >= 'a' && *p_ <= 'f') code |= *p_ - 'a' + 10;
						else if (*p_ >= 'A' && *p_ <= 'F') code |= *p_ - 'A' + 10;
						else return false;
					}
					if (code < 0x80) {
						out->push_back(static_cast<char>(code));
					} else if (code < 0x800) {
						out->push_back(static_cast<char>(0xC0 | (code >> 6)));
						out->push_back(static_cast<char>(0x80 | (code & 0x3F)));
					} else {
						out->push_back(static_cast<char>(0xE0 | (code >> 12)));
						out->push_back(
							static_cast<char>(0x80 | ((code >> 6) & 0x3F)));
						out->push_back(static_cast<char>(0x80 | (code & 0x3F)));
					}
					break;
				}
				default: return false;
				}
				++p_;
			} else {
				out->push_back(*p_++);
			}
		}
		if (*p_ != '"') return false;
		++p_;
		return true;
	}
	bool number(JValue *out) {
		const char *start = p_;
		if (*p_ == '-') ++p_;
		while ((*p_ >= '0' && *p_ <= '9') || *p_ == '.' || *p_ == 'e' ||
		       *p_ == 'E' || *p_ == '+' || *p_ == '-')
			++p_;
		if (p_ == start) return false;
		out->type = JValue::Num;
		out->number = strtod(std::string(start, p_).c_str(), nullptr);
		return true;
	}
	const char *p_;
};

}  // namespace

struct kiki_control_server : kiki::control::LineServer {
	struct TapRelease {
		uint64_t dueMs = 0;
		bool restoreClosed = false;
	};
	kiki_runtime_t *runtime = nullptr;
	const machine_profile_t *profile = nullptr;
	std::string profileId;
	uint32_t runtimeAbi = 0;
	uint16_t port = 0;
	std::string bindAddress;

	std::thread thread;
	std::atomic<bool> running{false};

	std::vector<int8_t> switchClosed;
	std::map<std::string, TapRelease> tapReleases;
	uint64_t lastSwitchScanMs = 0;
	uint64_t lastFpsSampleMs = 0;
	uint64_t lastFpsFrames = 0;
	uint64_t lastFpsReads = 0;
	uint64_t lastFpsDrawn = 0;
	uint64_t lastNodeSampleMs = 0;
	uint64_t lastDeviceHealthMs = 0;
	bool failedSent = false;
	bool memoryWritesEnabled = false;
	uint64_t lastDisplayTextSequence = 0;
	std::map<std::string, kiki_runtime_checkpoint_t *> checkpoints;

	kiki::control::NodeTracker nodes;

	void run();
	void onConnected() override;
	void onDisconnected() override;
	void onLine(const std::string& line) override;
	void onLog(const std::string& message) override { kiki_run_log_fprintf(stderr, "kiki_control.log", "%s", message.c_str()); }
	void periodic();

	void sendHello();
	void sendInputOwnership();
	void sendSnapshot();
	void sendFps(uint64_t deltaFrames, uint64_t deltaReads,
		uint64_t deltaDrawn, uint64_t elapsedMs);
	bool displayFrameCounts(
		uint64_t *published, uint64_t *read, uint64_t *drawn) const;
	void sendNodes();
	kiki::control::NodeRuntimeDetailMap collectNodeDetail() const;
	void streamOutputs();
	void streamDisplayText();
	void scanSwitches(bool snapshotOnly, std::string *switchesArray);
	void sendSwitchEdge(const kiki_devbus_event_t &event);
	void handleCommand(const JValue &command);
	void handleRuntimeRequest(const JValue &command);
	void sendRuntimeResponse(long requestId, bool ok,
		const std::string &result, const char *error = nullptr);
	void applySwitch(const std::string &action, const std::string &manualId,
		int holdMs);
	void releaseInputOwnership();
	void appendOutputEvent(std::string &out, bool &firstElement,
		const kiki_devbus_event_t &event);
	bool switchState(const machine_switch_t &sw, bool *closed) const;
	const char *stateString() const;
};

const char *kiki_control_server::stateString() const {
	switch (kiki_runtime_state(runtime)) {
	case KIKI_RUNTIME_CREATED: return "created";
	case KIKI_RUNTIME_LOADED: return "loaded";
	case KIKI_RUNTIME_RUNNING: return "running";
	case KIKI_RUNTIME_STOPPED: return "stopped";
	case KIKI_RUNTIME_FAILED: return "failed";
	default: return "unknown";
	}
}

bool kiki_control_server::switchState(const machine_switch_t &sw,
	bool *closed) const {
	kiki_switch_diagnostics_t diagnostics;
	memset(&diagnostics, 0, sizeof(diagnostics));
	diagnostics.struct_size = sizeof(diagnostics);
	if (kiki_runtime_get_switch_diagnostics_id(
		    runtime, sw.manual_id, &diagnostics) != KIKI_STATUS_OK)
		return false;
	*closed = diagnostics.visible_closed != 0;
	return true;
}

/* A lamp-kind event that is really a mech: the manual's Motor Reference gives
 * this mech an LP line as its address, so the node bus carries it as a lamp
 * while the machine treats it as a motor. Both the live stream and the snapshot
 * classify it the same way, so they cannot disagree about which table it is in. */
static bool isMotorOnLampLine(const kiki_devbus_event_t &event) {
	return event.kind == KIKI_DEVBUS_LAMP &&
		event.lamp_kind == MACHINE_LAMP_MOTOR;
}

void kiki_control_server::appendOutputEvent(std::string &out, bool &firstElement,
	const kiki_devbus_event_t &event) {
	if (!firstElement) out.push_back(',');
	firstElement = false;
	out.push_back('{');
	bool first = true;
	const char *eventName = "lamp_change";
	const char *kind = "LAMP";
	const bool motorOnLampLine = isMotorOnLampLine(event);
	if (event.kind == KIKI_DEVBUS_DRIVER) {
		eventName = "driver_change";
		kind = "COIL";
	} else if (event.kind == KIKI_DEVBUS_SERVO) {
		eventName = "servo_change";
		kind = "COIL";
	} else if (motorOnLampLine) {
		/* On the wire this is a lamp line, but it drives a mech. Report it as a
		 * mech so a consumer finds it where the machine's other motors are
		 * rather than buried among the lights. */
		eventName = "servo_change";
		kind = "COIL";
	} else if (event.kind == KIKI_DEVBUS_LAMP) {
		eventName = "lamp_change";
		kind = event.lamp_kind == MACHINE_LAMP_GI ? "GI" : "LAMP";
	}
	jsonStr(out, first, "event", eventName);
	appendOutputMetadata(out, first, event);
	if (event.manual_id[0])
		jsonStr(out, first, "manual_id", event.manual_id);
	jsonBool(out, first, "active", event.state != 0);
	jsonInt(out, first, "level", static_cast<long long>(event.level));
	jsonInt(out, first, "slot", static_cast<long long>(event.slot));
	jsonInt(out, first, "index", static_cast<long long>(event.index));
	jsonUint(out, first, "sequence",
		static_cast<unsigned long long>(event.sequence));
	jsonStr(out, first, "kind", kind);
	/* Whether the node board was told to ramp to this level or snap to it, and
	 * over how long. `level` is the target either way -- the ramp is generated on
	 * the board and no intermediate level exists on the bus -- so a consumer
	 * drawing a curve from this is inferring it. Emitted only when set, so an
	 * unfaded lamp costs nothing on the wire and an older Kiki's silence reads the
	 * same as "no fade". Populated on Spike PWM LED boards. */
	if (event.kind == KIKI_DEVBUS_LAMP && !motorOnLampLine && event.fade) {
		jsonBool(out, first, "fade", true);
		jsonInt(out, first, "fade_time",
			static_cast<long long>(event.fade_time));
		jsonInt(out, first, "fade_ms",
			static_cast<long long>(event.fade_ms));
	}
	/* An RGB insert is three lamp channels (R, G, B) on three -- not always
	 * consecutive or ascending -- LP indices; only the profile knows which leg a
	 * channel is. Publish that role so a consumer can composite the insert colour
	 * by role instead of guessing from address order. Emitted for RGB legs only;
	 * a plain lamp/GI carries nothing here. */
	if (event.kind == KIKI_DEVBUS_LAMP && !motorOnLampLine) {
		const char *rgb =
			event.lamp_kind == MACHINE_LAMP_RGB_R ? "R" :
			event.lamp_kind == MACHINE_LAMP_RGB_G ? "G" :
			event.lamp_kind == MACHINE_LAMP_RGB_B ? "B" : nullptr;
		if (rgb)
			jsonStr(out, first, "rgb", rgb);
	}
	/* Stable control-protocol source ID used by existing hosts. It does
	 * not describe the execution backend (see kiki_runtime_get_cpu_backend). */
	jsonStr(out, first, "source", "unicorn");
	/* What the frame meant, not just what it carried. A CoilConfig frame
	 * describes a driver -- it reports the coil's configured kick/hold PWM and
	 * energizes nothing -- and the game broadcasts one over every configured
	 * coil on a periodic refresh. A consumer that charts or animates coils has
	 * to be able to exclude those, or the refresh draws a phantom pulse train
	 * on every driver in the machine. Emitted for drivers only; lamps and
	 * servos have no such distinction. */
	if (event.kind == KIKI_DEVBUS_DRIVER && event.operation[0])
		jsonStr(out, first, "operation", event.operation);
	if (event.kind == KIKI_DEVBUS_DRIVER &&
	    event.driver_kind != KIKI_DEVBUS_DRIVER_KIND_UNKNOWN &&
	    event.driver_kind <= MACHINE_DRIVER_DIGITAL) {
		jsonStr(out, first, "driver_kind",
			machine_driver_kind_name(
				static_cast<machine_driver_kind_t>(event.driver_kind)));
	} else if (event.kind == KIKI_DEVBUS_SERVO) {
		jsonStr(out, first, "driver_kind", "SERVO");
		jsonInt(out, first, "position",
			static_cast<long long>(event.position));
	} else if (motorOnLampLine) {
		/* No position field: an LP-driven motor reports drive level only, and a
		 * consumer keys "does this mech report a position" off the field's
		 * presence. The level is already emitted above. */
		jsonStr(out, first, "driver_kind", "MOTOR");
	}
	out.push_back('}');
}

void kiki_control_server::sendHello() {
	std::string message;
	message.push_back('{');
	bool first = true;
	jsonStr(message, first, kType, kHello);
	jsonInt(message, first, kProto, kVersion);
	kiki_host_identity identity{};
	identity.size = sizeof(identity);
	identity.abi = KIKI_HOST_ABI;
	kiki_host_profile profile{};
	profile.size = sizeof(profile);
	profile.abi = KIKI_HOST_ABI;
	if (kiki_host_get_identity(&identity) != KIKI_HOST_OK ||
	    kiki_host_find_profile(nullptr, profileId.c_str(), &profile) != KIKI_HOST_OK)
		return;
	jsonInt(message, first, kRuntimeAbi, KIKI_HOST_ABI);
	jsonStr(message, first, "build_id", identity.build);
	jsonStr(message, first, "library", identity.library);
	jsonStr(message, first, "system", profile.system_id);
	jsonStr(message, first, kProfile, profileId.c_str());
	jsonStr(message, first, kState, stateString());
	jsonStr(message, first, kOwner,
		kiki_runtime_control_owns_switches(runtime)
			? kAttachment : kEmbedder);
	jsonKey(message, first, "capabilities");
	message += "[\"advanced_control\",\"guest_system\","
		"\"guest_memory_write\"";
	int32_t checkpointsSupported = 0;
	if (kiki_runtime_get_checkpoint_support(
	        runtime, &checkpointsSupported) == KIKI_STATUS_OK &&
	    checkpointsSupported)
		message += ",\"checkpoints\"";
	message += ",\"scenario_evidence\",\"insider_connected_events\",";
	message += "\"qr_scan_input\",\"device_activity\",\"switch_history\"]";
	message.push_back('}');
	sendLine(message);
}

void kiki_control_server::sendInputOwnership() {
	std::string message;
	message.push_back('{');
	bool first = true;
	jsonStr(message, first, kType, kInputOwnership);
	jsonStr(message, first, kOwner,
		kiki_runtime_control_owns_switches(runtime)
			? kAttachment : kEmbedder);
	message.push_back('}');
	sendLine(message);
}

void kiki_control_server::sendSnapshot() {
	std::string switches;
	scanSwitches(true, &switches);

	std::string drivers;
	std::string servos;
	std::string lamps;
	bool firstDriver = true;
	bool firstServo = true;
	bool firstLamp = true;
	std::vector<kiki_devbus_event_t> entries(kSnapshotOutputCapacity);
	kiki_devbus_snapshot_t snapshot;
	memset(&snapshot, 0, sizeof(snapshot));
	snapshot.struct_size = sizeof(snapshot);
	snapshot.entry_capacity = kSnapshotOutputCapacity;
	const int32_t status = kiki_runtime_get_devbus_snapshot(
		runtime, &snapshot, entries.data());
	if (status == KIKI_STATUS_OK || status == KIKI_STATUS_BUFFER_TOO_SMALL) {
		const uint32_t count = snapshot.entry_count < kSnapshotOutputCapacity
			? snapshot.entry_count : kSnapshotOutputCapacity;
		/* Before the per-kind split below, which drops the kinds the output
		 * tables do not carry: a board's output count has to reflect everything
		 * it drives, not just what this snapshot publishes. */
		nodes.noteSnapshot(entries.data(), count);
		for (uint32_t i = 0; i < count; ++i) {
			const kiki_devbus_event_t &event = entries[i];
			if (event.kind == KIKI_DEVBUS_DRIVER)
				appendOutputEvent(drivers, firstDriver, event);
			else if (event.kind == KIKI_DEVBUS_SERVO || isMotorOnLampLine(event))
				appendOutputEvent(servos, firstServo, event);
			else if (event.kind == KIKI_DEVBUS_LAMP)
				appendOutputEvent(lamps, firstLamp, event);
		}
	}

	/* The node inventory is static profile data, so it belongs with the rest of
	 * the (re)sync state rather than in the periodic liveness frame: it is sent
	 * once per connection and never repeated. */
	std::string nodeInventory;
	nodes.appendInventory(nodeInventory);

	std::string message = std::string("{\"") + kType + "\":\"" + kSnapshot +
		"\",\"" + kPayload + "\":{\"event\":\"snapshot\",\"switches\":[";
	message += switches;
	message += "],\"drivers\":[";
	message += drivers;
	message += "],\"servos\":[";
	message += servos;
	message += "],\"lamps\":[";
	message += lamps;
	message += std::string("],\"") + kNodeList + "\":[";
	message += nodeInventory;
	message += "]";
	if (profile && profile->platform && profile->platform[0]) {
		message += std::string(",\"") + kPlatform + "\":";
		jsonEscape(message, profile->platform);
	}
	if (status == KIKI_STATUS_OK || status == KIKI_STATUS_BUFFER_TOO_SMALL)
		message += ",\"dropped_events\":" + std::to_string(snapshot.dropped_events);
	message += "}}";
	sendLine(message);
}

/* Per-node firmware detail from the public runtime ABI. A platform without
 * this record path reports a zero reader stage. */
kiki::control::NodeRuntimeDetailMap
kiki_control_server::collectNodeDetail() const {
	kiki::control::NodeRuntimeDetailMap detail;
	for (const uint32_t node : nodes.declaredNodes()) {
		kiki::control::NodeRuntimeDetail entry;

		kiki_node_firmware_diagnostics_t firmware;
		memset(&firmware, 0, sizeof(firmware));
		firmware.struct_size = sizeof(firmware);
		if (kiki_runtime_get_node_firmware_diagnostics(
			    runtime, static_cast<uint8_t>(node), &firmware) ==
		    KIKI_STATUS_OK) {
			entry.firmware_valid = true;
			entry.reader_stage = firmware.reader_stage;
			entry.chip_id = firmware.chip_id;
			entry.classifier_status = firmware.classifier_status;
			entry.firmware_v1 = firmware.firmware_v1;
			entry.firmware_v2 = firmware.firmware_v2;
			entry.firmware_v3 = firmware.firmware_v3;
			entry.firmware_v0 = firmware.firmware_v0;
		}

		detail[node] = entry;
	}
	return detail;
}

void kiki_control_server::sendNodes() {
	std::string rows;
	nodes.appendLiveness(rows, host_now_ms(), collectNodeDetail());

	kiki_node_io_stats_t io;
	memset(&io, 0, sizeof(io));
	io.struct_size = sizeof(io);
	const bool haveIo =
		kiki_runtime_get_node_io_stats(runtime, &io) == KIKI_STATUS_OK;

	std::string message = std::string("{\"") + kType + "\":\"" + kNodes +
		"\",\"" + kPayload + "\":{\"event\":\"node_status\",\"" + kNodeList +
		"\":[";
	message += rows;
	message += "]";
	if (haveIo) {
		/* The transport's own health, beside the boards it carries: observation
		 * drops and blocked-writer time are what separate "the machine went
		 * quiet" from "this link stopped keeping up with it". */
		message += std::string(",\"") + kNodeIo + "\":{";
		bool first = true;
		jsonUint(message, first, "pending_external", io.pending_external_requests);
		jsonUint(message, first, "pending_observation",
			io.pending_observation_requests);
		jsonUint(message, first, "observation_drops", io.observation_drops);
		jsonUint(message, first, "blocked_writers", io.blocked_writer_count);
		jsonUint(message, first, "blocked_writer_ms",
			io.blocked_writer_time_ns / 1000000u);
		jsonUint(message, first, "transport_epoch", io.transport_epoch);
		jsonBool(message, first, "resync_required",
			io.observation_resynchronization_required != 0);
		message.push_back('}');
	}
	message += "}}";
	sendLine(message);
}

/* Frames published to display 0 are the runtime source rate. Successful
 * reads are the host acquisition rate, so a slow host can be distinguished
 * from a slow renderer. Renderer presents are the internal render rate:
 * every completed present counts here even when it does not publish a frame
 * to this store (a present flagged for the projector output bypasses the
 * store entirely, and an unconfigured publish path never reaches it), so
 * presents can run ahead of the source rate. */
bool kiki_control_server::displayFrameCounts(
	uint64_t *published, uint64_t *read, uint64_t *drawn) const {
	if (!published || !read || !drawn) return false;
	kiki_display_stats_t stats;
	memset(&stats, 0, sizeof(stats));
	stats.struct_size = sizeof(stats);
	if (kiki_runtime_get_display_stats(runtime, 0, &stats) != KIKI_STATUS_OK)
		return false;
	*published = stats.published_frames;
	*read = stats.read_frames;
	*drawn = stats.renderer_presents;
	return true;
}

void kiki_control_server::sendFps(uint64_t deltaFrames, uint64_t deltaReads,
	uint64_t deltaDrawn, uint64_t elapsedMs) {
	if (!elapsedMs) return;
	std::string message;
	message.push_back('{');
	bool first = true;
	jsonStr(message, first, kType, kFps);
	auto appendRate = [&](const char *key, uint64_t count) {
		/* One decimal, formatted from integer tenths so the hand-written JSON
		 * stays locale-independent. */
		const uint64_t tenths =
			(count * 10000u + elapsedMs / 2u) / elapsedMs;
		jsonKey(message, first, key);
		message += std::to_string(tenths / 10u);
		message.push_back('.');
		message += std::to_string(tenths % 10u);
	};
	appendRate(kValue, deltaFrames);
	appendRate(kSourceFps, deltaFrames);
	appendRate(kHostFps, deltaReads);
	appendRate(kRenderFps, deltaDrawn);
	message.push_back('}');
	sendLine(message);
}

void kiki_control_server::scanSwitches(bool snapshotOnly,
	std::string *switchesArray) {
	if (!profile || !profile->switches) return;
	bool firstSwitch = true;
	for (size_t i = 0; i < profile->switch_count; ++i) {
		const machine_switch_t &sw = profile->switches[i];
		if (!sw.manual_id || !sw.manual_id[0])
			continue;
		bool closed = false;
		if (!switchState(sw, &closed)) continue;
		if (!snapshotOnly && switchClosed[i] == (closed ? 1 : 0)) continue;
		switchClosed[i] = closed ? 1 : 0;
		if (snapshotOnly && switchesArray) {
			if (!firstSwitch) switchesArray->push_back(',');
			firstSwitch = false;
			std::string element = "{";
			bool first = true;
			jsonInt(element, first, "sw_id",
				static_cast<long long>(sw.sw_id_runtime));
			jsonInt(element, first, "channel",
				static_cast<long long>(sw.channel));
			jsonInt(element, first, "bit_idx",
				static_cast<long long>(sw.bit_idx));
			/* manual_id is the only id applySwitch accepts, so a client
			 * without a local copy of the profile cannot name the switch it
			 * wants to drive unless it is reported here. The rows reaching
			 * this point all have one (see the guard above). */
			jsonStr(element, first, "manual_id", sw.manual_id);
			if (sw.name && sw.name[0])
				jsonStr(element, first, "name", sw.name);
			jsonBool(element, first, "logical", closed);
			jsonStr(element, first, "source", "unicorn");
			element.push_back('}');
			*switchesArray += element;
		} else if (!snapshotOnly && connected()) {
			std::string payload = "{";
			bool first = true;
			jsonStr(payload, first, "event", "switch_change");
			jsonInt(payload, first, "sw_id",
				static_cast<long long>(sw.sw_id_runtime));
			jsonInt(payload, first, "channel",
				static_cast<long long>(sw.channel));
			jsonInt(payload, first, "bit_idx",
				static_cast<long long>(sw.bit_idx));
			jsonStr(payload, first, "manual_id", sw.manual_id);
			if (sw.name && sw.name[0])
				jsonStr(payload, first, "name", sw.name);
			jsonBool(payload, first, "logical", closed);
			jsonStr(payload, first, "source", "unicorn");
			payload.push_back('}');
			sendLine(std::string("{\"") + kType + "\":\"" + kEvent + "\",\"" +
				kPayload + "\":" + payload + "}");
		}
	}
}

/* Reports one switch edge exactly as the periodic scan would, and marks it as
 * already reported so the scan does not send it a second time.
 *
 * The devbus records every edge at the moment it happens, while scanSwitches
 * only compares one 100 ms sample against the last. A coin or target that closes
 * and reopens inside a single interval is therefore invisible to the scan --
 * both samples read "open" -- which is why a real tap could go uncounted. The
 * scan still runs, as the reconciler that repairs a dropped devbus record; this
 * is now the low-latency path. */
void kiki_control_server::sendSwitchEdge(const kiki_devbus_event_t &event) {
	if (!connected() || !profile || !profile->switches) return;
	const machine_switch_t *sw = nullptr;
	size_t ordinal = 0;
	for (size_t i = 0; i < profile->switch_count; ++i) {
		const machine_switch_t &candidate = profile->switches[i];
		if (candidate.channel != event.slot || candidate.bit_idx != event.index)
			continue;
		sw = &candidate;
		ordinal = i;
		break;
	}
	if (!sw || !sw->manual_id || !sw->manual_id[0]) return;

	const bool closed = event.state != 0;
	if (ordinal < switchClosed.size())
		switchClosed[ordinal] = closed ? 1 : 0;

	std::string payload = "{";
	bool first = true;
	jsonStr(payload, first, "event", "switch_change");
	appendSwitchTiming(payload, first, event);
	jsonInt(payload, first, "sw_id",
		static_cast<long long>(sw->sw_id_runtime));
	jsonInt(payload, first, "channel", static_cast<long long>(sw->channel));
	jsonInt(payload, first, "bit_idx", static_cast<long long>(sw->bit_idx));
	jsonStr(payload, first, "manual_id", sw->manual_id);
	if (sw->name && sw->name[0])
		jsonStr(payload, first, "name", sw->name);
	jsonBool(payload, first, "logical", closed);
	jsonStr(payload, first, "source", "unicorn");
	payload.push_back('}');
	sendLine(std::string("{\"") + kType + "\":\"" + kEvent + "\",\"" +
		kPayload + "\":" + payload + "}");
}

void kiki_control_server::streamOutputs() {
	kiki_devbus_event_t events[128];
	const uint64_t now = host_now_ms();
	if (connected() && now - lastDeviceHealthMs >= 1000) {
		lastDeviceHealthMs = now;
		kiki_devbus_snapshot_t health{};
		health.struct_size = sizeof(health);
		const auto status = kiki_runtime_get_devbus_snapshot(runtime, &health, nullptr);
		if (status == KIKI_STATUS_OK || status == KIKI_STATUS_BUFFER_TOO_SMALL)
			sendLine("{\"type\":\"device_health\",\"dropped_events\":" +
				std::to_string(health.dropped_events) + "}");
	}
	for (size_t batch = 0; batch < kMaxStreamOutputBatches; ++batch) {
		const size_t count =
			kiki_runtime_poll_devbus(runtime, events, 128);
		for (size_t i = 0; i < count; ++i) {
			const kiki_devbus_event_t &event = events[i];
			/* Counted before any kind filter: node liveness asks whether a board
			 * is saying anything at all, which includes the kinds the output
			 * tables below drop. */
			nodes.note(event, now);
			if (event.kind == KIKI_DEVBUS_SWITCH) {
				sendSwitchEdge(event);
				if (!connected()) return;
				continue;
			}
			if (event.kind != KIKI_DEVBUS_DRIVER &&
			    event.kind != KIKI_DEVBUS_SERVO &&
			    event.kind != KIKI_DEVBUS_LAMP)
				continue;
			if (!connected()) continue;
			std::string payload;
			bool firstElement = true;
			appendOutputEvent(payload, firstElement, event);
			sendLine(std::string("{\"") + kType + "\":\"" + kEvent + "\",\"" +
				kPayload + "\":" + payload + "}");
		}
		if (count < 128) break;
	}
}

void kiki_control_server::streamDisplayText() {
	kiki_display_text_frame_t frame;
	memset(&frame, 0, sizeof(frame));
	frame.struct_size = sizeof(frame);
	const int32_t status = kiki_runtime_read_display_text(
		runtime, 0, lastDisplayTextSequence, &frame);
	if (status != KIKI_STATUS_OK || frame.sequence <= lastDisplayTextSequence)
		return;
	lastDisplayTextSequence = frame.sequence;
	std::string payload = "{";
	bool first = true;
	jsonStr(payload, first, "event", "display_text");
	jsonUint(payload, first, "sequence", frame.sequence);
	jsonUint(payload, first, "generation", frame.generation);
	jsonUint(payload, first, "flags", frame.flags);
	jsonKey(payload, first, "items");
	payload.push_back('[');
	for (uint32_t index = 0;
	     index < frame.item_count && index < KIKI_DISPLAY_TEXT_ITEM_CAPACITY;
	     ++index) {
		if (index) payload.push_back(',');
		const kiki_display_text_item_t &item = frame.items[index];
		payload.push_back('{');
		bool itemFirst = true;
		jsonUint(payload, itemFirst, "element_id", item.element_id);
		jsonUint(payload, itemFirst, "source", item.source);
		jsonUint(payload, itemFirst, "flags", item.flags);
		jsonUint(payload, itemFirst, "draw_order", item.draw_order);
		jsonStr(payload, itemFirst, "name", item.name_utf8);
		jsonStr(payload, itemFirst, "text", item.text_utf8);
		payload.push_back('}');
	}
	payload += "]}";
	sendLine(std::string("{\"") + kType + "\":\"" + kEvent +
		"\",\"" + kPayload + "\":" + payload + "}");
}

void kiki_control_server::applySwitch(const std::string &action,
	const std::string &manualId, int holdMs) {
	if (manualId.empty() || !kiki_runtime_control_owns_switches(runtime))
		return;
	if (action == "tap") {
		auto pending = tapReleases.find(manualId);
		bool restoreClosed = false;
		const machine_switch_t *sw = machine_switch_lookup_by_manual_id(
			profile, manualId.c_str());
		if (pending != tapReleases.end())
			restoreClosed = pending->second.restoreClosed;
		else if (!sw || !switchState(*sw, &restoreClosed))
			return;
		if (kiki_runtime_control_set_switch_id(runtime, manualId.c_str(), 1) ==
		    KIKI_STATUS_OK) {
			const uint64_t release =
				host_now_ms() + static_cast<uint64_t>(holdMs > 1 ? holdMs : 1);
			tapReleases[manualId] = {release, restoreClosed};
		}
		return;
	}
	tapReleases.erase(manualId);
	kiki_runtime_control_set_switch_id(runtime, manualId.c_str(),
		action == "up" ? 0 : 1);
}

void kiki_control_server::releaseInputOwnership() {
	tapReleases.clear();
	(void)kiki_runtime_control_release_switches(runtime);
}

static bool decodeHex(const std::string &text, std::vector<uint8_t> *bytes) {
	if (!bytes || text.empty() || (text.size() & 1u) != 0 ||
	    text.size() / 2u > KIKI_GUEST_MEMORY_WRITE_MAX)
		return false;
	bytes->clear();
	bytes->reserve(text.size() / 2u);
	auto nibble = [](char value) -> int {
		if (value >= '0' && value <= '9') return value - '0';
		if (value >= 'a' && value <= 'f') return value - 'a' + 10;
		if (value >= 'A' && value <= 'F') return value - 'A' + 10;
		return -1;
	};
	for (size_t index = 0; index < text.size(); index += 2u) {
		int high = nibble(text[index]);
		int low = nibble(text[index + 1u]);
		if (high < 0 || low < 0) return false;
		bytes->push_back((uint8_t)((high << 4) | low));
	}
	return true;
}

static std::string encodeHex(const uint8_t *bytes, size_t length) {
	static const char digits[] = "0123456789abcdef";
	std::string result;
	result.reserve(length * 2u);
	for (size_t index = 0; index < length; ++index) {
		result.push_back(digits[bytes[index] >> 4u]);
		result.push_back(digits[bytes[index] & 0x0fu]);
	}
	return result;
}

static bool validCheckpointName(const std::string &name) {
	if (name.empty() || name.size() > 64u) return false;
	for (unsigned char character : name)
		if (!(character >= 'a' && character <= 'z') &&
		    !(character >= 'A' && character <= 'Z') &&
		    !(character >= '0' && character <= '9') &&
		    character != '-' && character != '_' && character != '.')
			return false;
	return true;
}

void kiki_control_server::sendRuntimeResponse(
	long requestId, bool ok, const std::string &result, const char *error) {
	std::string message;
	message.push_back('{');
	bool first = true;
	jsonStr(message, first, kType, kRuntimeResponse);
	jsonInt(message, first, kRequestId, requestId);
	jsonBool(message, first, kOk, ok);
	if (ok) {
		jsonKey(message, first, kResult);
		message += result.empty() ? "null" : result;
	} else {
		jsonStr(message, first, kError, error ? error : "advanced request failed");
	}
	message.push_back('}');
	sendLine(message);
}

void kiki_control_server::handleRuntimeRequest(const JValue &command) {
	const JValue *request = command.find(kRequestId);
	const JValue *operation = command.find(kOperation);
	const JValue *parameters = command.find(kParameters);
	const long requestId = request ? request->asInt() : 0;
	if (!requestId || !operation || operation->type != JValue::Str) {
		sendRuntimeResponse(requestId, false, {}, "invalid advanced request");
		return;
	}
	const std::string name = operation->asStr();
	if (name == "start_diagnostics") {
		kiki_runtime_start_diagnostics_t diagnostics;
		memset(&diagnostics, 0, sizeof(diagnostics));
		diagnostics.struct_size = sizeof(diagnostics);
		if (kiki_runtime_get_start_diagnostics(runtime, &diagnostics) !=
				KIKI_STATUS_OK ||
		    diagnostics.status != KIKI_START_DIAGNOSTICS_VALID) {
			sendRuntimeResponse(requestId, false, {},
				"start diagnostics are not conclusive yet");
			return;
		}
		std::string result = "{";
		bool first = true;
		jsonUint(result, first, "valid_fields", diagnostics.valid_fields);
		jsonUint(result, first, "phase_mask", diagnostics.phase_mask);
		jsonKey(result, first, "devices");
		result.push_back('[');
		for (uint32_t index = 0;
		     index < diagnostics.device_count &&
		     index < KIKI_START_DIAGNOSTIC_DEVICE_CAPACITY; ++index) {
			if (index) result.push_back(',');
			const kiki_start_diagnostic_device_t &device =
				diagnostics.devices[index];
			result.push_back('{');
			bool deviceFirst = true;
			jsonUint(result, deviceFirst, "index", device.device_index);
			jsonUint(result, deviceFirst, "count", device.ball_count);
			jsonStr(result, deviceFirst, "name", device.name);
			result.push_back('}');
		}
		result += "]}";
		sendRuntimeResponse(requestId, true, result);
		return;
	}
	if (name == "scenario_health") {
		kiki_io_stats_t io;
		kiki_audio_stats_t audio;
		kiki_display_stats_t display;
		kiki_video_stats_t video;
		kiki_node_io_stats_t node;
		memset(&io, 0, sizeof(io));
		memset(&audio, 0, sizeof(audio));
		memset(&display, 0, sizeof(display));
		memset(&video, 0, sizeof(video));
		memset(&node, 0, sizeof(node));
		io.struct_size = sizeof(io);
		audio.struct_size = sizeof(audio);
		display.struct_size = sizeof(display);
		video.struct_size = sizeof(video);
		node.struct_size = sizeof(node);
		if (kiki_runtime_get_io_stats(runtime, &io) != KIKI_STATUS_OK ||
		    kiki_runtime_get_audio_stats(runtime, &audio) != KIKI_STATUS_OK ||
		    kiki_runtime_get_display_stats(runtime, 0, &display) != KIKI_STATUS_OK ||
		    kiki_runtime_get_video_stats(runtime, &video) != KIKI_STATUS_OK ||
		    kiki_runtime_get_node_io_stats(runtime, &node) != KIKI_STATUS_OK) {
			sendRuntimeResponse(requestId, false, {},
				"runtime loss statistics are unavailable");
			return;
		}
		std::string result = "{";
		bool first = true;
		jsonUint(result, first, "dropped_input_transitions",
			io.dropped_input_transitions);
		jsonUint(result, first, "dropped_output_events",
			io.dropped_output_events);
		jsonUint(result, first, "dropped_coil_events",
			io.dropped_coil_events);
		jsonUint(result, first, "audio_overrun_frames", audio.overrun_frames);
		jsonUint(result, first, "display_dropped_frames", display.dropped_frames);
		jsonUint(result, first, "display_renderer_errors", display.renderer_errors);
		jsonUint(result, first, "video_dropped_queue", video.dropped_queue);
		jsonUint(result, first, "video_dropped_backend", video.dropped_backend);
		jsonUint(result, first, "video_dropped_tokens", video.dropped_tokens);
		jsonUint(result, first, "video_decode_errors", video.decode_errors);
		jsonUint(result, first, "node_observation_drops", node.observation_drops);
		jsonUint(result, first, "node_resynchronization_required",
			node.observation_resynchronization_required);
		result.push_back('}');
		sendRuntimeResponse(requestId, true, result);
		return;
	}
	if (name == "profile_probe") {
		const JValue *tagValue = parameters ? parameters->find("tag") : nullptr;
		const std::string tag = tagValue ? tagValue->asStr() : std::string();
		if (tag.empty()) {
			sendRuntimeResponse(requestId, false, {}, "profile probe tag is required");
			return;
		}
		kiki_runtime_profile_probe_diagnostics_t diagnostics;
		memset(&diagnostics, 0, sizeof(diagnostics));
		diagnostics.struct_size = sizeof(diagnostics);
		if (kiki_runtime_get_profile_probes(runtime, &diagnostics) !=
				KIKI_STATUS_OK || !diagnostics.profile_verified ||
		    (diagnostics.status != KIKI_PROFILE_PROBES_VALID &&
		     diagnostics.status != KIKI_PROFILE_PROBES_PARTIAL)) {
			sendRuntimeResponse(requestId, false, {},
				"profile probes are not conclusive yet");
			return;
		}
		for (uint32_t index = 0;
		     index < diagnostics.probe_count &&
		     index < KIKI_PROFILE_PROBE_CAPACITY; ++index) {
			const kiki_profile_probe_entry_t &probe = diagnostics.probes[index];
			if (tag != probe.tag_utf8) continue;
			std::string result = "{";
			bool first = true;
			jsonBool(result, first, "found", true);
			jsonBool(result, first, "valid",
				probe.status == KIKI_PROFILE_PROBE_VALID);
			jsonUint(result, first, "value", probe.value);
			jsonStr(result, first, "label", probe.label_utf8);
			result.push_back('}');
			sendRuntimeResponse(requestId, true, result);
			return;
		}
		sendRuntimeResponse(requestId, true,
			"{\"found\":false,\"valid\":false,\"value\":0,\"label\":\"\"}");
		return;
	}
	if (name == "switch_diagnostics") {
		const JValue *manualIdValue = parameters
			? parameters->find("manual_id") : nullptr;
		const std::string manualId = manualIdValue
			? manualIdValue->asStr() : std::string();
		kiki_switch_diagnostics_t diagnostics;
		memset(&diagnostics, 0, sizeof(diagnostics));
		diagnostics.struct_size = sizeof(diagnostics);
		if (manualId.empty() || kiki_runtime_get_switch_diagnostics_id(
				runtime, manualId.c_str(), &diagnostics) != KIKI_STATUS_OK) {
			sendRuntimeResponse(requestId, false, {},
				"switch diagnostics are unavailable");
			return;
		}
		std::string result = "{";
		bool first = true;
		jsonBool(result, first, "available", true);
		jsonUint(result, first, "setter_calls", diagnostics.setter_calls);
		jsonUint(result, first, "serialized_scans", diagnostics.serialized_scans);
		result.push_back('}');
		sendRuntimeResponse(requestId, true, result);
		return;
	}
	if (name == "guest_threads") {
		kiki_runtime_scheduler_diagnostics_t diagnostics;
		memset(&diagnostics, 0, sizeof(diagnostics));
		diagnostics.struct_size = sizeof(diagnostics);
		if (kiki_runtime_get_scheduler_diagnostics(runtime, &diagnostics) !=
		    KIKI_STATUS_OK) {
			sendRuntimeResponse(requestId, false, {}, "guest threads are unavailable");
			return;
		}
		std::string rows = "[";
		for (uint32_t index = 0; index < diagnostics.thread_count &&
		     index < KIKI_SCHEDULER_THREAD_CAPACITY; ++index) {
			if (index) rows.push_back(',');
			const kiki_runtime_thread_diagnostics_t &thread =
				diagnostics.threads[index];
			rows.push_back('{');
			bool first = true;
			jsonUint(rows, first, "tid", thread.tid);
			jsonStr(rows, first, "name", thread.name);
			jsonUint(rows, first, "state", thread.state);
			jsonUint(rows, first, "wait_reason", thread.wait_reason);
			jsonUint(rows, first, "program_counter",
				thread.current_pc ? thread.current_pc : thread.last_pc);
			jsonUint(rows, first, "syscall_count", thread.syscall_count);
			rows.push_back('}');
		}
		rows.push_back(']');
		sendRuntimeResponse(requestId, true, rows);
		return;
	}
	if (name == "guest_memory_regions") {
		size_t count = 0;
		uint64_t generation = 0;
		int32_t status = kiki_runtime_get_guest_memory_regions(
			runtime, NULL, 0, &count, &generation);
		if (status != KIKI_STATUS_OK && status != KIKI_STATUS_BUFFER_TOO_SMALL) {
			sendRuntimeResponse(requestId, false, {}, "guest memory map is unavailable");
			return;
		}
		std::vector<kiki_runtime_guest_memory_region_t> regions(count);
		status = kiki_runtime_get_guest_memory_regions(
			runtime, regions.data(), regions.size(), &count, &generation);
		if (status != KIKI_STATUS_OK) {
			sendRuntimeResponse(requestId, false, {}, "guest memory map changed");
			return;
		}
		/* String, not a JSON number: the token is a full-range 64-bit
		 * hash and must survive the client's JSON layer losslessly. */
		std::string result = "{\"topology_generation\":\"" +
			std::to_string(generation) + "\",\"regions\":[";
		for (size_t index = 0; index < count; ++index) {
			if (index) result.push_back(',');
			const kiki_runtime_guest_memory_region_t &region = regions[index];
			result.push_back('{');
			bool first = true;
			jsonUint(result, first, "base", region.base);
			jsonUint(result, first, "size", region.size);
			jsonUint(result, first, "present_bytes", region.present_bytes);
			jsonUint(result, first, "backing_offset", region.backing_offset);
			jsonUint(result, first, "protection", region.protection);
			jsonUint(result, first, "kind", region.kind);
			jsonUint(result, first, "flags", region.flags);
			jsonStr(result, first, "name", region.name);
			result.push_back('}');
		}
		result += "]}";
		sendRuntimeResponse(requestId, true, result);
		return;
	}
	if (name == "read_guest_memory") {
		const JValue *address = parameters ? parameters->find("address") : nullptr;
		const JValue *length = parameters ? parameters->find("length") : nullptr;
		long size = length ? length->asInt() : 0;
		if (!address || size <= 0 || size > (long)KIKI_GUEST_MEMORY_READ_MAX) {
			sendRuntimeResponse(requestId, false, {}, "invalid guest memory read");
			return;
		}
		std::vector<uint8_t> bytes((size_t)size);
		if (kiki_runtime_read_guest_memory(
				runtime, (uint64_t)address->number,
				bytes.data(), bytes.size()) != KIKI_STATUS_OK) {
			sendRuntimeResponse(requestId, false, {}, "guest memory read failed");
			return;
		}
		std::string result = "{\"bytes\":\"" +
			encodeHex(bytes.data(), bytes.size()) + "\"}";
		sendRuntimeResponse(requestId, true, result);
		return;
	}
	if (name == "enable_guest_memory_writes") {
		memoryWritesEnabled = true;
		sendRuntimeResponse(requestId, true, "{\"enabled\":true}");
		return;
	}
	if (name == "insider_connected_events") {
		const JValue *cursor = parameters
			? parameters->find("after_sequence") : nullptr;
		uint64_t after = cursor ? (uint64_t)cursor->number : 0u;
		kiki_ic_event_t events[32];
		memset(events, 0, sizeof(events));
		size_t count = 0;
		uint64_t latest = 0;
		uint64_t droppedBefore = 0;
		int32_t status = kiki_runtime_read_ic_events(
			runtime, after, events, 32u, &count, &latest,
			&droppedBefore);
		/* BUFFER_TOO_SMALL still fills the page: more events remain past
		 * the last returned one. Discarding it would strand the client's
		 * cursor, so return the partial page and say more is pending. */
		if (status != KIKI_STATUS_OK &&
		    status != KIKI_STATUS_BUFFER_TOO_SMALL) {
			sendRuntimeResponse(requestId, false, {},
				"Insider Connected events are unavailable");
			return;
		}
		std::string result = "{\"latest_sequence\":" +
			std::to_string(latest) + ",\"dropped_before_sequence\":" +
			std::to_string(droppedBefore) + ",\"more\":" +
			(status == KIKI_STATUS_BUFFER_TOO_SMALL ? "true" : "false") +
			",\"events\":[";
		for (size_t index = 0; index < count; ++index) {
			if (index) result.push_back(',');
			const kiki_ic_event_t &event = events[index];
			result.push_back('{');
			bool first = true;
			jsonUint(result, first, "sequence", event.sequence);
			jsonUint(result, first, "uptime_us", event.uptime_us);
			jsonStr(result, first, "direction",
				event.direction == KIKI_IC_EVENT_REQUEST ? "out" : "in");
			jsonStr(result, first, "transport", "http");
			jsonStr(result, first, "method", event.method);
			jsonStr(result, first, "url", event.url);
			jsonInt(result, first, "http_code", event.http_status);
			jsonUint(result, first, "bytes", event.body_bytes);
			jsonBool(result, first, "truncated",
				(event.flags & KIKI_IC_EVENT_BODY_TRUNCATED) != 0);
			jsonStr(result, first, "content_type", event.content_type);
			jsonStr(result, first,
				event.direction == KIKI_IC_EVENT_REQUEST
					? "req_body" : "resp_body",
				event.body);
			result.push_back('}');
		}
		result += "]}";
		sendRuntimeResponse(requestId, true, result);
		return;
	}
	if (name == "queue_qr_scan") {
		const JValue *payload = parameters
			? parameters->find("payload") : nullptr;
		if (!payload || payload->type != JValue::Str ||
		    payload->asStr().empty()) {
			sendRuntimeResponse(requestId, false, {},
				"QR scan payload is required");
			return;
		}
		const int32_t status = kiki_runtime_queue_qr_scan(
			runtime, payload->asStr().c_str());
		if (status != KIKI_STATUS_OK) {
			const char *detail = kiki_runtime_last_error(runtime);
			sendRuntimeResponse(
				requestId, false, {}, detail && detail[0]
					? detail : kiki_status_string(status));
			return;
		}
		sendRuntimeResponse(requestId, true, "{}");
		return;
	}
	if (name == "set_player_identity") {
		const JValue *playerUuid = parameters
			? parameters->find("player_uuid") : nullptr;
		const JValue *playerName = parameters
			? parameters->find("player_name") : nullptr;
		if (!playerUuid || playerUuid->type != JValue::Str ||
		    !playerName || playerName->type != JValue::Str) {
			sendRuntimeResponse(requestId, false, {},
				"player UUID and name are required");
			return;
		}
		const int32_t status = kiki_runtime_set_player_identity(
			runtime, playerUuid->asStr().c_str(),
			playerName->asStr().c_str());
		if (status != KIKI_STATUS_OK) {
			const char *detail = kiki_runtime_last_error(runtime);
			sendRuntimeResponse(
				requestId, false, {}, detail && detail[0]
					? detail : kiki_status_string(status));
			return;
		}
		sendRuntimeResponse(requestId, true, "{}");
		return;
	}
	if (name == "compare_and_write_guest_memory") {
		if (!memoryWritesEnabled) {
			sendRuntimeResponse(requestId, false, {},
				"guest memory writes require explicit session enablement");
			return;
		}
		const JValue *address = parameters ? parameters->find("address") : nullptr;
		const JValue *expected = parameters ? parameters->find("expected") : nullptr;
		const JValue *replacement = parameters ? parameters->find("replacement") : nullptr;
		const JValue *generation = parameters ? parameters->find("topology_generation") : nullptr;
		const JValue *overrideValue = parameters ? parameters->find("allow_protection_override") : nullptr;
		std::vector<uint8_t> expectedBytes, replacementBytes;
		if (!address || !generation || !expected || !replacement ||
		    !decodeHex(expected->asStr(), &expectedBytes) ||
		    !decodeHex(replacement->asStr(), &replacementBytes) ||
		    expectedBytes.size() != replacementBytes.size()) {
			sendRuntimeResponse(requestId, false, {}, "invalid guarded memory edit");
			return;
		}
		uint64_t generationToken = 0;
		if (!parseUint64Token(generation, &generationToken)) {
			sendRuntimeResponse(requestId, false, {}, "invalid guarded memory edit");
			return;
		}
		uint64_t observed = 0;
		uint32_t flags = overrideValue && overrideValue->type == JValue::Bool &&
			overrideValue->boolean
			? KIKI_GUEST_MEMORY_WRITE_ALLOW_PROTECTION_OVERRIDE : 0;
		int32_t status = kiki_runtime_compare_and_write_guest_memory(
			runtime, (uint64_t)address->number, expectedBytes.data(),
			replacementBytes.data(), expectedBytes.size(),
			generationToken, flags, &observed);
		if (status != KIKI_STATUS_OK) {
			sendRuntimeResponse(requestId, false, {}, "guarded memory edit was rejected");
			return;
		}
		sendRuntimeResponse(requestId, true,
			"{\"topology_generation\":\"" + std::to_string(observed) + "\"}");
		return;
	}
	if (name == "checkpoint_list") {
		std::string result = "[";
		bool first = true;
		for (const auto &entry : checkpoints) {
			if (!first) result.push_back(',');
			first = false;
			jsonEscape(result, entry.first.c_str());
		}
		result.push_back(']');
		sendRuntimeResponse(requestId, true, result);
		return;
	}
	const JValue *checkpointName = parameters ? parameters->find("name") : nullptr;
	const std::string checkpoint = checkpointName ? checkpointName->asStr() : "";
	if ((name == "checkpoint_save" || name == "checkpoint_load" ||
	     name == "checkpoint_drop") && !validCheckpointName(checkpoint)) {
		sendRuntimeResponse(requestId, false, {}, "checkpoint name is invalid");
		return;
	}
	if (name == "checkpoint_save") {
		if (checkpoints.count(checkpoint)) {
			sendRuntimeResponse(requestId, false, {}, "checkpoint already exists");
			return;
		}
		if (checkpoints.size() >= kMaxRetainedCheckpoints) {
			sendRuntimeResponse(
				requestId, false, {},
				"checkpoint limit reached; drop one before saving another");
			return;
		}
		kiki_runtime_checkpoint_t *saved = NULL;
		if (kiki_runtime_checkpoint_create(runtime, &saved) != KIKI_STATUS_OK ||
		    !saved) {
			sendRuntimeResponse(requestId, false, {}, "checkpoint save failed");
			return;
		}
		checkpoints[checkpoint] = saved;
		sendRuntimeResponse(requestId, true, "{}");
		return;
	}
	auto found = checkpoints.find(checkpoint);
	if ((name == "checkpoint_load" || name == "checkpoint_drop") &&
	    found == checkpoints.end()) {
		sendRuntimeResponse(requestId, false, {}, "unknown checkpoint");
		return;
	}
	if (name == "checkpoint_load") {
		int32_t status = kiki_runtime_checkpoint_restore(runtime, found->second);
		if (status != KIKI_STATUS_OK) {
			sendRuntimeResponse(requestId, false, {}, "checkpoint restore failed");
			return;
		}
		memoryWritesEnabled = false;
		sendRuntimeResponse(requestId, true, "{}");
		return;
	}
	if (name == "checkpoint_drop") {
		kiki_runtime_checkpoint_destroy(found->second);
		checkpoints.erase(found);
		sendRuntimeResponse(requestId, true, "{}");
		return;
	}
	sendRuntimeResponse(requestId, false, {}, "unsupported advanced operation");
}

void kiki_control_server::handleCommand(const JValue &command) {
	const JValue *cmd = command.find(kCmd);
	const std::string type = cmd ? cmd->asStr() : std::string();
	if (type == kRuntimeRequest) {
		handleRuntimeRequest(command);
	} else if (type == kSwitch) {
		if (!kiki_runtime_control_owns_switches(runtime)) {
			sendLine(std::string("{\"") + kType + "\":\"" + kStatus +
				"\",\"" + kText +
				"\":\"switch input is owned by the embedder; acquire it explicitly\"}");
			return;
		}
		const JValue *action = command.find(kAction);
		const JValue *manualId = command.find(kManualId);
		const JValue *holdMs = command.find(kHoldMs);
		applySwitch(action ? action->asStr() : std::string("down"),
			manualId ? manualId->asStr() : std::string(),
			holdMs ? static_cast<int>(holdMs->asInt()) : 120);
	} else if (type == kSwitchBatch) {
		if (!kiki_runtime_control_owns_switches(runtime)) {
			sendLine(std::string("{\"") + kType + "\":\"" + kStatus +
				"\",\"" + kText +
				"\":\"switch input is owned by the embedder; acquire it explicitly\"}");
			return;
		}
		const JValue *states = command.find(kStates);
		if (states && states->type == JValue::Arr) {
			std::vector<std::string> manualIds;
			std::vector<int32_t> closedStates;
			for (const JValue &state : states->arr) {
				const JValue *manualId = state.find(kManualId);
				const JValue *closed = state.find(kClosed);
				if (!manualId || !closed || closed->type != JValue::Bool) {
					manualIds.clear();
					break;
				}
				manualIds.push_back(manualId->asStr());
				closedStates.push_back(closed->boolean ? 1 : 0);
			}
			std::vector<const char *> encodedIds;
			encodedIds.reserve(manualIds.size());
			for (const std::string &manualId : manualIds)
				encodedIds.push_back(manualId.c_str());
			if (!encodedIds.empty()) {
				int32_t result = kiki_runtime_control_set_switch_batch(
				    runtime, encodedIds.data(), closedStates.data(),
				    encodedIds.size());
				if (result == KIKI_STATUS_OK) {
					for (const std::string &manualId : manualIds)
						tapReleases.erase(manualId);
				} else {
					sendLine(std::string("{\"") + kType + "\":\"" + kStatus +
					"\",\"" + kText + "\":\"invalid switch batch\"}");
				}
			}
		}
	} else if (type == kInputOwnership) {
		const JValue *action = command.find(kAction);
		const std::string requested = action ? action->asStr() : std::string();
		if (requested == kAcquire) {
			if (kiki_runtime_state(runtime) != KIKI_RUNTIME_RUNNING) {
				releaseInputOwnership();
				sendLine(std::string("{\"") + kType + "\":\"" + kStatus +
					"\",\"" + kText +
					"\":\"switch input cannot be acquired unless the runtime is running\"}");
				sendInputOwnership();
			} else if (kiki_runtime_control_acquire_switches(runtime) == KIKI_STATUS_OK) {
				sendSnapshot();
				sendInputOwnership();
			} else {
				sendLine(std::string("{\"") + kType + "\":\"" + kStatus +
					"\",\"" + kText +
					"\":\"switch input could not be acquired\"}");
				sendInputOwnership();
			}
		} else if (requested == kRelease) {
			releaseInputOwnership();
			sendInputOwnership();
			sendSnapshot();
		}
	} else if (type == kStart || type == kStop) {
		std::string message;
		message.push_back('{');
		bool first = true;
		jsonStr(message, first, kType, kStatus);
		jsonStr(message, first, kText,
			"lifecycle is owned by the embedder; ignored");
		message.push_back('}');
		sendLine(message);
	}
}

void kiki_control_server::onConnected() {
	releaseInputOwnership();
	failedSent = false;
	/* Before the snapshot, which carries the inventory this builds. Counters
	 * restart here because the devbus is only drained while a client is
	 * attached: totals carried across a disconnect would describe a window with
	 * a hole in it rather than "since you connected". */
	nodes.reset(profile);
	sendHello();
	sendSnapshot();
	lastSwitchScanMs = host_now_ms();
	lastFpsSampleMs = lastSwitchScanMs;
	lastNodeSampleMs = lastSwitchScanMs;
	if (!displayFrameCounts(&lastFpsFrames, &lastFpsReads, &lastFpsDrawn)) {
		lastFpsFrames = 0;
		lastFpsReads = 0;
		lastFpsDrawn = 0;
	}
}

void kiki_control_server::onLine(const std::string& line) {
    JValue command;
    if (JsonParser(line.c_str()).parse(&command) && command.type == JValue::Obj)
        handleCommand(command);
}
void kiki_control_server::onDisconnected() {
    releaseInputOwnership();
    memoryWritesEnabled = false;
    lastDisplayTextSequence = 0;
    tapReleases.clear();
}

void kiki_control_server::periodic() {
	if (!connected()) return;

	if (kiki_runtime_state(runtime) == KIKI_RUNTIME_FAILED) {
		if (!failedSent) {
			failedSent = true;
			releaseInputOwnership();
			sendInputOwnership();
			const char *detail = kiki_runtime_last_error(runtime);
			std::string message;
			message.push_back('{');
			bool first = true;
			jsonStr(message, first, kType, kFailed);
			jsonStr(message, first, kError,
				detail && detail[0] ? detail : "runtime failed");
			message.push_back('}');
			sendLine(message);
		}
		return;
	}

	streamOutputs();
	if (!connected()) return;
	streamDisplayText();
	if (!connected()) return;

	const uint64_t now = host_now_ms();
	for (auto it = tapReleases.begin(); it != tapReleases.end();) {
		if (now >= it->second.dueMs) {
			kiki_runtime_control_set_switch_id(
				runtime, it->first.c_str(), it->second.restoreClosed ? 1 : 0);
			it = tapReleases.erase(it);
		} else {
			++it;
		}
	}

	if (now - lastSwitchScanMs >= 100) {
		lastSwitchScanMs = now;
		scanSwitches(false, nullptr);
	}

	if (now - lastFpsSampleMs >= kFpsIntervalMs) {
		uint64_t frames = 0;
		uint64_t reads = 0;
		uint64_t drawn = 0;
		if (displayFrameCounts(&frames, &reads, &drawn)) {
			if (frames >= lastFpsFrames && reads >= lastFpsReads &&
				drawn >= lastFpsDrawn)
				sendFps(frames - lastFpsFrames, reads - lastFpsReads,
					drawn - lastFpsDrawn, now - lastFpsSampleMs);
			lastFpsSampleMs = now;
			lastFpsFrames = frames;
			lastFpsReads = reads;
			lastFpsDrawn = drawn;
		}
	}

	if (now - lastNodeSampleMs >= kNodeIntervalMs) {
		lastNodeSampleMs = now;
		sendNodes();
	}
}

void kiki_control_server::run() {
    if (!open(port, bindAddress)) return;
    while (running.load(std::memory_order_acquire)) {
        poll();
        if (!running.load(std::memory_order_acquire)) break;
        periodic();
    }
    close();
}

extern "C" kiki_control_server_t *kiki_control_server_start(
	kiki_runtime_t *runtime, const void *profile,
	uint16_t port, const char *bind_address,
	const char *profile_id, uint32_t runtime_abi) {
	const char *address = kiki_control_bind_address(bind_address);
	if (!runtime || port == 0 || !address) return nullptr;
	kiki_control_server_t *server = new (std::nothrow) kiki_control_server();
	if (!server) {
		return nullptr;
	}
	server->runtime = runtime;
	server->profile = static_cast<const machine_profile_t *>(profile);
	server->profileId = profile_id ? profile_id : "";
	server->runtimeAbi = runtime_abi;
	server->port = port;
	server->bindAddress = address;
	if (server->profile)
		server->switchClosed.assign(server->profile->switch_count, -1);
	server->running.store(true, std::memory_order_release);
	server->thread = std::thread([server]() { server->run(); });
	return server;
}

extern "C" void kiki_control_server_stop(kiki_control_server_t *server) {
	if (!server) return;
	server->running.store(false, std::memory_order_release);
	if (server->thread.joinable()) server->thread.join();
	for (auto &entry : server->checkpoints)
		kiki_runtime_checkpoint_destroy(entry.second);
	server->checkpoints.clear();
	delete server;
}
