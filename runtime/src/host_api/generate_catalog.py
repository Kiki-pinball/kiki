"""Generate the native host API header from one schema.

Usage: generate_catalog.py OUT LIBRARY [--spike]
  --spike    declare the Spike device tools extension

Every edition exports the same kiki_host_ functions. The library name is
checked but not written to the header, so every edition with Spike systems
generates the same header.
"""
from pathlib import Path
import sys

constants = {
    "ABI": 4, "EXTRACTED": 1, "ROM_SET": 2,
    "OK": 0, "END": 1, "BUSY": 2, "INVALID": -1, "INCOMPATIBLE": -2,
    "NOT_FOUND": -3, "INTERNAL": -4, "UNSUPPORTED": -5, "WRONG_STATE": -6,
    "IO_ERROR": -7, "BUFFER_TOO_SMALL": -8, "FAILED": -9,
    "OPENED": 1, "STARTING": 2, "RUNNING": 3, "DRAINING": 4, "STOPPED": 5, "FAULTED": 6,
    "CAP_SWITCH": 1, "CAP_SIGNALS": 2, "CAP_AUDIO_S16": 4, "CAP_CPU_FRAME": 8,
    "CAP_PAUSE": 16, "CAP_GPU_NEGOTIATION": 32, "CAP_REALTIME_SWITCH": 64,
    "CAP_MOTION": 128, "CAP_AUDIO_F32": 256, "CAP_SWITCH_RULES": 512,
    "CAP_MULTI_DISPLAY": 1024, "CAP_CHECKPOINTS": 2048,
    "CAP_METADATA": 4096, "CAP_LOW_LATENCY_AUDIO": 8192,
    # Launch requires a validated installation and fresh run directory.
    "CAP_PREPARED_GAME": 16384,
    "CAP_CONNECTED_PLAYERS": 32768,
    "OPTION_VIDEO_DECODE": 1, "OPTION_RGBA_BOTTOM_LEFT": 2, "OPTION_RECORD_SCORES": 4, "OPTION_ONLINE": 8,
    "OPTION_SKIP_SECONDARY_DISPLAY": 16, "OPTION_IC_TESTING": 32,
    "LAMP": 1, "GI": 2, "COIL": 3, "MOTOR": 4,
    "SIGNAL_LINKED": 0, "SIGNAL_V1": 1, "SIGNAL_V2": 2,
    "PHYSICAL": 1, "LOGICAL": 2, "MOTION": 3,
    "S16_LE": 1, "F32": 2,
    "RGB24": 1, "DMD_LEVEL4": 2, "RGBA32": 3,
    "TOP_LEFT": 1, "BOTTOM_LEFT": 2, "MAIN": 1, "PLAYFIELD": 2, "AUXILIARY": 3,
    "GPU_D3D11_HANDLE": 1, "GPU_D3D11_SRV": 2, "GPU_D3D12_RESOURCE": 3,
    "GPU_SRGB": 1, "GPU_DEVICE_CHILD": 2, "GPU_BOTTOM_LEFT": 4,
}

# Pointers in records are blittable. Input text is caller-owned UTF-8.
def fields(kind, names):
    return [(kind, name) for name in names.split()]


def u32(names):
    return fields("uint32_t", names)


def u64(names):
    return fields("uint64_t", names)


def strings(names):
    return fields("const char *", names)


records = {
    "profile": u32("formats index") + strings("system_id profile_id game_id game_version title")
               + u64("capabilities"),
    "identity": strings("library build") + u32("profiles"),
    "metadata": strings("schema profile_id sha256") + u32("bytes"),
    "inventory": strings("directory") + u32("switches drivers lamps nodes"),
    "options": u64("required_capabilities") + u32("flags reserved")
               + strings("system_id profile_id game_path sysroot_path state_path run_dir game_sha256")
               + strings("player_uuid control_bind_address node_lcd_bank") + u32("control_port topper"),
    "control": u32("kind number flags") + fields("double", "position"),
    "status": u32("state") + fields("int32_t", "native_code") + u64("capabilities") + strings("error") + u32("display_count child_exit_code forced_shutdown")
              + u64("audio_dropped_frames frame_sequence") + fields("int32_t", "stop_result"),
    "signal": u32("kind number value fade fade_time fade_ms") + u64("sequence timestamp_us")
              + u32("source controller flags duration_ms") + fields("double", "level speed acceleration deceleration"),
    "audio": u32("format sample_rate channels frames") + u64("dropped_frames first_sample timestamp_us"),
    "frame": u32("display role pixel_format origin width height row_bytes bytes") +
             u64("generation sequence presented_us") + u32("flags"),
    "gpu_request": u32("kind flags") + fields("uintptr_t", "device"),
    "gpu_frame": u32("display kind origin width height") + u64("lease generation sequence presented_us")
                 + fields("uintptr_t", "resource") + u32("slot slot_count"),
}

session = fields("kiki_host_session *", "session")
buffer = fields("void *", "destination") + u32("capacity_bytes")
functions = {
    "ic_pair": u32("action") + strings("ticket") + fields("kiki_host_ic_pair_state *", "result"),
    "get_identity": fields("kiki_host_identity *", "result"),
    "get_inventory": u32("index") + fields("kiki_host_inventory *", "result"),
    "profile_at": u32("index") + fields("kiki_host_profile *", "result"),
    "find_profile": strings("system_id profile_id") + fields("kiki_host_profile *", "result"),
    "open": fields("const kiki_host_options *", "options") + fields("kiki_host_session **", "result"),
    "start": session,
    "send_control": session + fields("const kiki_host_control *", "control"),
    "set_switch_batch": session + fields("const void *", "pairs") + u32("count"),
    "set_switch_id": session + strings("id") + u32("closed"),
    "switch_rule": session + u32("number driver") + fields("uint32_t *", "permission"),
    "get_audio_format": session + fields("kiki_host_audio *", "result"),
    "get_status": session + fields("kiki_host_status *", "result"),
    "read_metadata": session + buffer + fields("kiki_host_metadata *", "result"),
    "set_switch": session + u32("number closed"),
    "set_paused": session + u32("paused"),
    "read_signals": session + fields("void *", "records") + u32("capacity stride") + fields("uint32_t *", "count"),
    "poll_signal": session + fields("kiki_host_signal *", "result"),
    "read_audio": session + buffer + fields("kiki_host_audio *", "result"),
    "get_display": session + u32("display") + fields("kiki_host_frame *", "result"),
    "read_frame": session + u32("display") + u64("after_sequence") + buffer
                  + fields("kiki_host_frame *", "result"),
    "enable_gpu": session + u32("display") + fields("const kiki_host_gpu_request *", "request")
                  + fields("kiki_host_gpu_frame *", "result"),
    "acquire_gpu": session + u32("display") + u64("after_sequence")
                   + fields("kiki_host_gpu_frame *", "result"),
    "release_gpu": session + u64("lease"),
    "disable_gpu": session + u32("display"),
    "stop": session,
    "destroy": session,
    # Validates an opened session before start (see KIKI_HOST_CAP_PREPARED_GAME).
    # Adapters without prepared games return KIKI_HOST_UNSUPPORTED.
    "prepare": session + buffer,
}

out = Path(sys.argv[1])
library = sys.argv[2]
options = sys.argv[3:]
if not set(options) <= {"--spike"}:
    raise ValueError("Unknown option " + " ".join(sorted(set(options) - {"--spike"})))
if "--spike" in options:
    functions.update({
        "spike_tools": buffer,
        "spike_load": session,
        "spike_resolve_rom": strings("path hint") + fields("kiki_host_profile *", "result"),
        "spike_set_log": u32("enabled"),
        "spike_switch_role": strings("profile_id") + u32("role") + buffer,
        "spike_queue_qr": session + strings("payload"),
        "spike_switch_diagnostics": session + strings("manual_id") + buffer,
        "spike_coils": session + fields("void *", "events") + u32("count stride") + fields("uint32_t *", "used"),
        "spike_levels": session + u64("after_sequence") + fields("void *", "lamps") + u32("lamp_count")
                        + fields("void *", "gi") + u32("gi_count") + buffer,
        "spike_reload": session,
    })
    for query in ("start_diagnostics", "event_queue_diagnostics", "profile_probes", "startup_status", "audio_stats"):
        functions["spike_" + query] = session + buffer

if not library.isidentifier():
    raise ValueError("Invalid link identity")
out.mkdir(exist_ok=True, parents=True)
header = """/* Generated by generate_catalog.py.
 * Initialize size and abi before each call. On failure the record is untouched.
 * Open expects a null handle. Stop can return BUSY until active calls and
 * borrowed frames drain. Destroy only after successful stop and joining callers.
 * Profile strings live until unload. Error strings live until session destroy.
 * Session strings are borrowed until destruction. Catalog strings live until unload. */
#pragma once
#include <stdint.h>
#ifdef _WIN32
#define KIKI_HOST_CALL __cdecl
#if defined(KIKI_HOST_EMBEDDED)
#define KIKI_HOST_API inline
#elif defined(KIKI_HOST_BUILD)
#define KIKI_HOST_API __declspec(dllexport)
#else
#define KIKI_HOST_API __declspec(dllimport)
#endif
#else
#define KIKI_HOST_CALL
#ifdef KIKI_HOST_EMBEDDED
#define KIKI_HOST_API inline
#else
#define KIKI_HOST_API __attribute__((visibility("default")))
#endif
#endif
#ifdef __cplusplus
extern "C" {
#endif
"""
if "--spike" in options:
    header += "#define KIKI_HOST_SPIKE_ROM 1\n"
for key, value in constants.items():
    header += f"#define KIKI_HOST_{key} ({value})\n"
header += "typedef struct kiki_host_session kiki_host_session;\n"
header += """/* Cabinet operations are blocking. Call on a host worker without a game session.
 * Check and cancel use the returned ticket. Only a pending confirmation can be accepted. */
enum { KIKI_IC_BEGIN=1, KIKI_IC_CHECK, KIKI_IC_ACCEPT, KIKI_IC_CANCEL, KIKI_IC_PROFILE };
/* CONNECT issues a direct code. BEGIN requires approval. DISCONNECT takes
 * the displayed player UUID and only removes that player's connection. */
#define KIKI_IC_CONNECT 6u
#define KIKI_IC_DISCONNECT 7u
/* Optional IC commands use the existing size-checked record. MODE returns
 * seconds=1 for Kiki IC, 0 for local. RESULTS takes "paired" or a local
 * UUID for a local read. "synced" requests the connected owner's private
 * reports and (game, score/award, value) records, falling back to cabinet
 * reports when offline. The avatar buffer contains UTF-8 report rows
 * (game, status, score, session, player, ball, UTC seconds; tab-separated).
 * No device key, grant or other player's reports are returned. */
#define KIKI_IC_MODE 8u
#define KIKI_IC_USE_LOCAL 9u
#define KIKI_IC_USE_ONLINE 10u
#define KIKI_IC_RESULTS 11u
#define KIKI_IC_INVITE 12u
#define KIKI_IC_GUESTS 13u
#define KIKI_IC_CLOSE_INVITE 14u
#define KIKI_IC_REMOVE_GUEST 15u
#define KIKI_IC_SAVE_GUEST 16u
/* PLAYERS takes the current game state directory, or "" for the shared
 * default. ADD / EDIT / DELETE / DEFAULT take state, UUID (empty for ADD)
 * and, for ADD / EDIT, display name and optional initials, tab-separated.
 * Returns active UUID and avatar rows (UUID, display name, initials).
 * On a standalone installation PLAYERS may return an active UUID with
 * no editable rows. Guest rows contain guest ID, username and saved flag. */
#define KIKI_IC_PLAYERS 17u
#define KIKI_IC_ADD_PLAYER 18u
#define KIKI_IC_EDIT_PLAYER 19u
#define KIKI_IC_DELETE_PLAYER 20u
#define KIKI_IC_DEFAULT_PLAYER 21u
enum { KIKI_IC_CODE=1, KIKI_IC_PENDING, KIKI_IC_LINKED, KIKI_IC_CLOSED };
typedef struct {
    uint32_t size, abi, state, seconds;
    char ticket[37], code[5], uuid[37], name[97], initials[4], username[21], avatar[49153], message[320];
} kiki_host_ic_pair_state;
"""
for record, layout in records.items():
    header += "typedef struct {\n"
    for kind, name in u32("size abi") + layout:
        header += f"    {kind} {name};\n"
    header += f"}} kiki_host_{record};\n"
for name, args in functions.items():
    native_args = [f"{kind} {arg}" for kind, arg in args]
    header += f"KIKI_HOST_API int32_t KIKI_HOST_CALL kiki_host_{name}({', '.join(native_args)});\n"
header += "#ifdef __cplusplus\n}\n#endif\n"
(out / "kiki_host_catalog.h").write_bytes(header.encode("utf-8"))
