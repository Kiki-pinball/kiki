#pragma once

// Single source of truth for the split control link's wire constants (host
// ControlServer <-> remote RemoteRuntimeClient). Transport is TCP; framing is
// one compact JSON object per newline. Versioned by kVersion independently of
// KIKI_RUNTIME_ABI_VERSION: the runtime ABI only matters on the host, while both
// ends must agree on kVersion.
//
// Header-only and dependency-free so the engine host, the control GUI, and the
// runtime server can all share it without pulling in one another's
// dependencies.

namespace kiki {
namespace proto {

// Bump on any incompatible change to the messages below. The handshake rejects a
// peer whose kVersion differs.
constexpr int kVersion = 4;
// Snapshot frames can contain the runtime's full 1024-entry output cache.
// Keep the transport bounded without rejecting that verified debug payload.
constexpr int kMaxLineBytes = 1024 * 1024;

// Envelope discriminators.
constexpr auto kType = "type";  // server -> client
constexpr auto kCmd = "cmd";     // client -> server

// server -> client message types
constexpr auto kHello = "hello";        // handshake, first line on connect
constexpr auto kEvent = "event";        // wraps a verbatim runtime event object
constexpr auto kSnapshot = "snapshot";  // full current state for (re)sync
constexpr auto kStatus = "status";      // status-bar text
constexpr auto kFailed = "failed";      // guest fatal halt (one-shot)
constexpr auto kFps = "fps";            // display FPS metric (optional)
constexpr auto kNodes = "nodes";        // node-bus liveness + transport stats
constexpr auto kBye = "bye";            // graceful close / rejection reason
constexpr auto kInputOwnership = "input_ownership";  // session switch owner

// client -> server command types
constexpr auto kSwitch = "switch";             // guest switch input
constexpr auto kSwitchBatch = "switch_batch";  // guest switch group; native
                                                 // batches remain atomic
constexpr auto kStart = "start";                // lifecycle
constexpr auto kStop = "stop";                  // lifecycle
constexpr auto kRelay = "relay";                // verbatim legacy CommandWriter string
constexpr auto kQr = "qr";                      // QR-scan payload
constexpr auto kPing = "ping";                  // heartbeat
constexpr auto kRuntimeRequest = "runtime_request";   // loopback advanced RPC
constexpr auto kRuntimeResponse = "runtime_response"; // advanced RPC result
// kInputOwnership is also a client command: explicitly acquire/release switch
// authority. Connections begin with the embedder as owner and therefore
// observe without mutating the machine; the server returns the same
// discriminator after each handoff.

// Field keys.
constexpr auto kProto = "proto";            // hello: int kVersion
constexpr auto kRuntimeAbi = "runtime_abi";  // hello: host runtime ABI (informational)
constexpr auto kProfile = "profile";         // hello: active profile id (must match)
constexpr auto kState = "state";             // hello: "created"|"loaded"|"running"|"stopped"|"failed"
constexpr auto kPayload = "payload";         // event/snapshot: the wrapped object
constexpr auto kText = "text";               // status
constexpr auto kError = "error";             // failed
/* Legacy FPS value. Existing producers did not share one stage definition;
 * new consumers use the named fields below. */
constexpr auto kValue = "value";
constexpr auto kSourceFps = "src";            // fps: runtime-published frames/s
constexpr auto kHostFps = "host";             // fps: host-acquired frames/s
constexpr auto kRenderFps = "render";          // fps: runtime renderer presents/s
constexpr auto kDrawFps = "draw";              // fps: completed host draw calls/s, when known
constexpr auto kReason = "reason";           // bye
constexpr auto kAction = "action";           // switch: "tap"|"down"|"up"
constexpr auto kManualId = "manual_id";      // switch: canonical switch id (string)
constexpr auto kHoldMs = "hold_ms";          // switch: tap hold duration
constexpr auto kStates = "states";            // switch_batch: state objects
constexpr auto kClosed = "closed";            // switch_batch state: strict boolean
constexpr auto kCommand = "command";         // relay: encoded CommandWriter line
constexpr auto kLabel = "label";             // relay/qr: human label for status
constexpr auto kQrPayload = "payload";       // qr: scanned payload
constexpr auto kOwner = "owner";             // input_ownership: owner value
constexpr auto kRequestId = "request_id";     // advanced request correlation id
constexpr auto kOperation = "operation";      // advanced runtime operation
constexpr auto kParameters = "parameters";    // advanced operation object
constexpr auto kResult = "result";            // advanced response value
constexpr auto kOk = "ok";                    // advanced response success

// Input-ownership values and actions.
constexpr auto kEmbedder = "embedder";
constexpr auto kAttachment = "attachment";
constexpr auto kAcquire = "acquire";
constexpr auto kRelease = "release";

// Node-bus reporting. The snapshot gains a static inventory of the machine's
// declared node boards; the periodic "nodes" frame carries per-node liveness and
// the transport's own I/O counters. Both are additive: a client that ignores
// them is unaffected, which is why they need no kVersion bump.
constexpr auto kNodeList = "nodes";      // snapshot/nodes payload: node array
constexpr auto kNodeIo = "io";           // nodes payload: transport I/O stats
constexpr auto kPlatform = "platform";   // linked platform name

}  // namespace proto
}  // namespace kiki
