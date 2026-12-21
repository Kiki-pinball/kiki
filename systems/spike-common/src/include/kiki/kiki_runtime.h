#ifndef KIKI_RUNTIME_H
#define KIKI_RUNTIME_H

#include <stddef.h>
#include <stdint.h>

/* Internal Spike types only. Never expose these symbols at the DLL boundary. */
#define KIKI_API
#ifdef _WIN32
#  define KIKI_CALL __cdecl
#else
#  define KIKI_CALL
#endif

#ifdef __cplusplus
extern "C" {
#endif

#define KIKI_RUNTIME_ABI_VERSION 1u
/* Fixed identity word every v9 caller places at offset 4 of the create
 * configuration and the runtime writes at offset 4 of the descriptor. It
 * never equals any ABI number, so a library or host built against another
 * layout that reads this slot as a version fails closed instead of
 * decoding the wrong fields. */
#define KIKI_RUNTIME_ABI_MAGIC 0x53504B31u

#define KIKI_RUNTIME_FLAG_VIDEO_DECODE (1u << 0)
#define KIKI_RUNTIME_FLAG_UNKNOWN_SYSCALL_ENOSYS (1u << 1)
/* Diagnostic Spike machine state. Verified factory-config query call sites
 * report invalid for this runtime session; persistent EEPROM bytes are not
 * changed. Other profile patches remain active. */
#define KIKI_RUNTIME_FLAG_FACTORY_CONFIG_INVALID (1u << 2)
/* Diagnostic Spike physical state. The profile-declared QR reader is absent
 * from node-bus enumeration and receives the normal absent-node response. */
#define KIKI_RUNTIME_FLAG_QR_READER_DISCONNECTED (1u << 3)
/* Spike connectivity state. Set to let the in-process Insider Connected
 * service answer as the connected cloud; without it (the default) cloud
 * requests return service unavailable while the runtime-owned loopback
 * services remain available. This selects the in-process mock's response; it
 * is not a network-safety switch. The runtime never performs a real cloud
 * request in either state. Requesting it on a platform without the connected
 * service fails load. */
#define KIKI_RUNTIME_FLAG_IC_ONLINE (1u << 5)
/* Host attests this is an eligible gameplay session. Absent by default for
 * editor, diagnostic and unknown launches. Never enabled by environment. */
#define KIKI_RUNTIME_FLAG_RECORD_SCORES (1u << 6)
/* Experimental image-only Spike bootstrap. Requires an empty profile id
 * and a matching extracted sysroot. Never looks up registered profiles or
 * applies their patches/guest-memory hooks. Machine wiring and gameplay are
 * not yet qualified; hosts must opt in explicitly, never via environment. */
#define KIKI_RUNTIME_FLAG_PROFILE_FREE (1u << 7)
/* Publish GL LCD displays as bottom-left-origin opaque RGBA32 (4 bytes/pixel)
 * instead of top-left RGB24, matching GPU texture layouts without host Y-flip
 * or RGB24->RGBA32 CPU expansion. Read via kiki_runtime_read_display_frame(). */
#define KIKI_RUNTIME_FLAG_DISPLAY_RGBA32_BOTTOM_LEFT (1u << 8)
/* Explicit host opt-out for unconsumed secondary displays: skip CPU readback
 * and pixel conversion when display 1 is not GPU-shared. */
#define KIKI_RUNTIME_FLAG_SKIP_SECONDARY_DISPLAY (1u << 9)
/* Source-compatible names retained from the initial Spike 2 implementation. */
#define KIKI_RUNTIME_FLAG_SPIKE2_FACTORY_CONFIG_INVALID \
	KIKI_RUNTIME_FLAG_FACTORY_CONFIG_INVALID
#define KIKI_RUNTIME_FLAG_SPIKE2_QR_READER_DISCONNECTED \
	KIKI_RUNTIME_FLAG_QR_READER_DISCONNECTED
#define KIKI_RUNTIME_FLAG_SPIKE2_IC_ONLINE KIKI_RUNTIME_FLAG_IC_ONLINE
#define KIKI_RUNTIME_FLAGS_SUPPORTED \
	(KIKI_RUNTIME_FLAG_VIDEO_DECODE | \
	 KIKI_RUNTIME_FLAG_UNKNOWN_SYSCALL_ENOSYS | \
	 KIKI_RUNTIME_FLAG_FACTORY_CONFIG_INVALID | \
	 KIKI_RUNTIME_FLAG_QR_READER_DISCONNECTED | \
	 KIKI_RUNTIME_FLAG_IC_ONLINE | KIKI_RUNTIME_FLAG_RECORD_SCORES | \
	 KIKI_RUNTIME_FLAG_PROFILE_FREE | \
	 KIKI_RUNTIME_FLAG_DISPLAY_RGBA32_BOTTOM_LEFT | \
	 KIKI_RUNTIME_FLAG_SKIP_SECONDARY_DISPLAY)
#define KIKI_SWITCH_BATCH_MAX 128u
#define KIKI_RUNTIME_OPTIONAL_FEATURE_TOPPER (UINT64_C(1) << 0)
#define KIKI_QR_SCAN_PAYLOAD_CAPACITY 255u

typedef struct kiki_runtime kiki_runtime_t;
typedef struct kiki_runtime_checkpoint kiki_runtime_checkpoint_t;

typedef enum {
	KIKI_STATUS_OK = 0,
	KIKI_STATUS_INVALID_ARGUMENT = -1,
	KIKI_STATUS_INVALID_STATE = -2,
	KIKI_STATUS_IO_ERROR = -3,
	KIKI_STATUS_UNSUPPORTED_GUEST = -4,
	KIKI_STATUS_MISSING_RUNTIME = -5,
	KIKI_STATUS_NOT_IMPLEMENTED = -6,
	KIKI_STATUS_INTERNAL_ERROR = -7,
	KIKI_STATUS_BUFFER_TOO_SMALL = -8,
	KIKI_STATUS_INVALID_UTF8 = -9,
	/* The caller's create configuration or descriptor does not carry the
	 * exact size, magic, and version of this library's ABI. A host built
	 * against another kiki_runtime release is refused before any field is
	 * decoded; the two must be replaced together. */
	KIKI_STATUS_ABI_MISMATCH = -10,
} kiki_status_t;

typedef enum {
	KIKI_RUNTIME_CREATED = 0,
	KIKI_RUNTIME_LOADED = 1,
	KIKI_RUNTIME_RUNNING = 2,
	KIKI_RUNTIME_STOPPED = 3,
	KIKI_RUNTIME_FAILED = 4,
} kiki_runtime_state_t;

/* Stable public platform values. These are machine generations, not host
 * architectures; keep their numeric values aligned with checkpoint metadata. */
typedef enum {
	KIKI_RUNTIME_PLATFORM_UNKNOWN = 0,
	KIKI_RUNTIME_PLATFORM_SPIKE2_ARMHF = 1,
	KIKI_RUNTIME_PLATFORM_RESERVED_2 = 2, /* Reserved ABI value; not built here. */
	KIKI_RUNTIME_PLATFORM_SPIKE1_ARMEL = 3, /* Reserved ABI value; unsupported. */
} kiki_runtime_platform_t;

typedef enum {
	KIKI_RUNTIME_PROFILE_SELECTION_UNKNOWN = 0,
	KIKI_RUNTIME_PROFILE_SELECTION_EXPLICIT = 1,
	/* Retained as a stable historical value. ABI v9 create does not emit
	 * path-inferred profile selection. */
	KIKI_RUNTIME_PROFILE_SELECTION_INFERRED = 2,
	KIKI_RUNTIME_PROFILE_SELECTION_DISCOVERED = 3,
} kiki_runtime_profile_selection_t;

typedef struct {
	uint32_t manual_id;
	int32_t closed;
} kiki_switch_state_t;

#define KIKI_RUNTIME_PROFILE_ID_CAPACITY 128u
#define KIKI_CHECKPOINT_VERSION 1u
#define KIKI_CHECKPOINT_PROFILE_ID_CAPACITY KIKI_RUNTIME_PROFILE_ID_CAPACITY
#define KIKI_CHECKPOINT_CAP_SAME_RUNTIME (1u << 0)
#define KIKI_CHECKPOINT_CAP_MEDIA_RESET_ON_RESTORE (1u << 1)
#define KIKI_CHECKPOINT_CAP_GUEST_TOPOLOGY_RESTORED (1u << 2)
#define KIKI_CHECKPOINT_CAP_EXTERNAL_FILE_CONTENTS_NOT_REWOUND (1u << 3)

typedef struct {
	uint32_t struct_size;
	uint32_t checkpoint_version;
	uint32_t capability_flags;
	uint32_t platform;
	uint32_t thread_count;
	uint32_t captured_page_count;
	uint64_t payload_bytes;
	uint64_t runtime_instance_id;
	uint64_t session_generation;
	char profile_id_utf8[KIKI_CHECKPOINT_PROFILE_ID_CAPACITY];
} kiki_checkpoint_info_t;

#define KIKI_RUNTIME_DESCRIPTOR_VERSION 2u

/* Descriptor v2 (ABI v9) deliberately reorders the v1 header: a host built
 * against v1 reads KIKI_RUNTIME_ABI_MAGIC where it expects descriptor_version
 * and fails its own version check instead of trusting the identity fields. */
typedef struct {
	uint32_t struct_size;
	/* Always KIKI_RUNTIME_ABI_MAGIC. */
	uint32_t abi_magic;
	/* Opaque, nonzero identity unique only within this host process. */
	uint64_t runtime_instance_id;
	/* Zero before the first accepted start. It advances before platform startup,
	 * so it identifies attempts/sessions, including one that later fails. */
	uint64_t session_generation;
	uint32_t abi_version;
	uint32_t descriptor_version;
	uint32_t profile_selection;
	uint32_t platform;
	/* Caller-owned copy of the exact selected profile. Selection at create does
	 * not prove the executable matches it. Load verifies structural guest
	 * compatibility, not an independent game/version fingerprint. */
	char profile_id_utf8[KIKI_RUNTIME_PROFILE_ID_CAPACITY];
} kiki_runtime_descriptor_t;

#define KIKI_RUNTIME_DESCRIPTOR_V2_SIZE \
	(offsetof(kiki_runtime_descriptor_t, profile_id_utf8) + \
	 KIKI_RUNTIME_PROFILE_ID_CAPACITY)

#define KIKI_RUNTIME_CPU_BACKEND_INFO_VERSION 1u
#define KIKI_RUNTIME_CPU_BACKEND_NAME_CAPACITY 32u

/* CPU execution selection, independent of the machine/profile descriptor.
 * Names are caller-owned, NUL-terminated copies. Experimental identifies an
 * incomplete CPU implementation; it does not claim game or ISA coverage.
 * Native diagnostics availability describes the selected backend's private
 * instrumentation, not whether a particular diagnostic is currently enabled. */
typedef struct {
	uint32_t struct_size;
	uint32_t info_version;
	uint32_t experimental;
	uint32_t native_diagnostics_available;
	/* Empty when this build has no default and selection has not occurred. */
	char selected_name_utf8[KIKI_RUNTIME_CPU_BACKEND_NAME_CAPACITY];
	/* Empty until CPU creation succeeds, and after the CPU is destroyed. */
	char active_name_utf8[KIKI_RUNTIME_CPU_BACKEND_NAME_CAPACITY];
} kiki_runtime_cpu_backend_info_t;

#define KIKI_RUNTIME_CPU_BACKEND_INFO_V1_SIZE \
	(offsetof(kiki_runtime_cpu_backend_info_t, active_name_utf8) + \
	 KIKI_RUNTIME_CPU_BACKEND_NAME_CAPACITY)

/* Read-only host inventory for the machine profiles compiled into the runtime.
 * String pointers are borrowed from immutable process-lifetime profile data;
 * callers must copy them and must never free or modify them. This deliberately
 * exposes only table-authoring identity and hardware inventory, not guest
 * memory addresses, patches, diagnostics, or other runtime-internal data. */
#define KIKI_MACHINE_PROFILE_INFO_VERSION 1u
#define KIKI_MACHINE_SWITCH_INFO_VERSION 2u
#define KIKI_MACHINE_DRIVER_INFO_VERSION 1u
#define KIKI_MACHINE_LAMP_INFO_VERSION 1u
#define KIKI_MACHINE_NODE_INFO_VERSION 1u

typedef struct {
	uint32_t struct_size;
	uint32_t info_version;
	const char *profile_id_utf8;
	const char *game_id_utf8;
	const char *game_version_utf8;
	const char *game_dir_name_utf8;
	const char *display_title_utf8;
	uint32_t platform;
	uint32_t switch_count;
	uint32_t driver_count;
	uint32_t lamp_count;
	/* Required/base machine nodes only. Optional package nodes are excluded,
	 * including optional nodes that the runtime enables by default. */
	uint32_t node_count;
} kiki_machine_profile_info_t;

/* What a switch is on the cabinet, when the profile says so. A host asks for
 * a switch by role so it never has to carry a machine's manual numbers or
 * match the manual's wording; a switch the profile has not classified reports
 * KIKI_SWITCH_ROLE_NONE. */
typedef enum {
	KIKI_SWITCH_ROLE_NONE = 0,
	KIKI_SWITCH_ROLE_START = 1,
	KIKI_SWITCH_ROLE_TOURNAMENT = 2,
	KIKI_SWITCH_ROLE_TILT = 3,
	KIKI_SWITCH_ROLE_SLAM_TILT = 4,
	KIKI_SWITCH_ROLE_COIN_1 = 5,
	KIKI_SWITCH_ROLE_COIN_2 = 6,
	KIKI_SWITCH_ROLE_COIN_3 = 7,
	KIKI_SWITCH_ROLE_COIN_4 = 8,
	KIKI_SWITCH_ROLE_COIN_5 = 9,
	KIKI_SWITCH_ROLE_COIN_6 = 10,
	KIKI_SWITCH_ROLE_SERVICE_SELECT = 11,
	KIKI_SWITCH_ROLE_SERVICE_PLUS = 12,
	KIKI_SWITCH_ROLE_SERVICE_MINUS = 13,
	KIKI_SWITCH_ROLE_SERVICE_BACK = 14,
	KIKI_SWITCH_ROLE_FLIPPER_LOWER_LEFT = 15,
	KIKI_SWITCH_ROLE_FLIPPER_LOWER_RIGHT = 16,
	KIKI_SWITCH_ROLE_FLIPPER_UPPER_LEFT = 17,
	KIKI_SWITCH_ROLE_FLIPPER_UPPER_RIGHT = 18,
	KIKI_SWITCH_ROLE_LOCKBAR = 19,
} kiki_switch_role_t;

typedef struct {
	uint32_t struct_size;
	uint32_t info_version;
	const char *manual_id_utf8;
	const char *address_utf8;
	const char *name_utf8;
	uint32_t channel;
	uint32_t bit_index;
	uint32_t runtime_id;
	/* v2: kiki_switch_role_t */
	uint32_t role;
} kiki_machine_switch_info_t;

typedef enum {
	KIKI_MACHINE_DRIVER_COIL = 0,
	KIKI_MACHINE_DRIVER_MOTOR = 1,
	KIKI_MACHINE_DRIVER_SERVO = 2,
	KIKI_MACHINE_DRIVER_MAGNET = 3,
	KIKI_MACHINE_DRIVER_DIGITAL = 4,
} kiki_machine_driver_kind_t;

typedef struct {
	uint32_t struct_size;
	uint32_t info_version;
	const char *manual_id_utf8;
	const char *address_utf8;
	const char *name_utf8;
	uint32_t slot;
	uint32_t index;
	uint32_t kind;
} kiki_machine_driver_info_t;

typedef enum {
	KIKI_MACHINE_LAMP_GI = 0,
	KIKI_MACHINE_LAMP_FEATURE = 1,
	KIKI_MACHINE_LAMP_RGB_R = 2,
	KIKI_MACHINE_LAMP_RGB_G = 3,
	KIKI_MACHINE_LAMP_RGB_B = 4,
	KIKI_MACHINE_LAMP_FLASHER = 5,
	KIKI_MACHINE_LAMP_DIGITAL = 6,
} kiki_machine_lamp_kind_t;

typedef struct {
	uint32_t struct_size;
	uint32_t info_version;
	const char *manual_id_utf8;
	const char *address_utf8;
	const char *name_utf8;
	uint32_t slot;
	uint32_t index;
	uint32_t kind;
} kiki_machine_lamp_info_t;

typedef struct {
	uint32_t struct_size;
	uint32_t info_version;
	uint32_t node;
	uint32_t chip_id;
	uint32_t role;
} kiki_machine_node_info_t;

/* Stable V1 caller minima. Catalog getters accept these sizes, clear and write
 * only the caller-advertised prefix, and retain an oversized caller's unknown
 * tail. Future fields must be appended and size-gated before they are written. */
#define KIKI_MACHINE_PROFILE_INFO_V1_SIZE \
	(offsetof(kiki_machine_profile_info_t, node_count) + sizeof(uint32_t))
#define KIKI_MACHINE_SWITCH_INFO_V1_SIZE \
	(offsetof(kiki_machine_switch_info_t, runtime_id) + sizeof(uint32_t))
#define KIKI_MACHINE_SWITCH_INFO_V2_SIZE \
	(offsetof(kiki_machine_switch_info_t, role) + sizeof(uint32_t))
#define KIKI_MACHINE_DRIVER_INFO_V1_SIZE \
	(offsetof(kiki_machine_driver_info_t, kind) + sizeof(uint32_t))
#define KIKI_MACHINE_LAMP_INFO_V1_SIZE \
	(offsetof(kiki_machine_lamp_info_t, kind) + sizeof(uint32_t))
#define KIKI_MACHINE_NODE_INFO_V1_SIZE \
	(offsetof(kiki_machine_node_info_t, role) + sizeof(uint32_t))

/* Create configuration, ABI v9. Every field is part of the fixed v9 layout:
 * create() requires struct_size == sizeof(kiki_runtime_config_t), abi_magic ==
 * KIKI_RUNTIME_ABI_MAGIC, and abi_version == KIKI_RUNTIME_ABI_VERSION, and
 * returns KIKI_STATUS_ABI_MISMATCH otherwise. There is no legacy prefix and no
 * size-gated tail: a host built against any other kiki_runtime layout is
 * refused whole rather than decoded partially. The field order is chosen so a
 * v8 caller's values land in slots the v9 runtime rejects (its abi_version is
 * read as the magic word, its game path as the profile id). */
typedef struct {
	uint32_t struct_size;
	uint32_t abi_magic;
	/* Required exact machine-profile id (e.g. "GODZILLA_LE/1.14.0"). This is a
	 * literal, case-sensitive registered id; aliases and separator variants are
	 * rejected. It is authoritative and is never inferred from the game path.
	 * NULL, empty, and unknown ids fail create: per-version guest addresses
	 * cannot be selected safely from a directory name. The experimental
	 * PROFILE_FREE flag instead requires NULL/empty and bypasses the registry. */
	const char *profile_id_utf8;
	uint32_t flags;
	uint32_t abi_version;
	/* Borrowed UTF-8 strings, copied during create. Invalid UTF-8 is rejected
	 * with KIKI_STATUS_INVALID_UTF8 before a runtime is allocated.
	 *
	 * game_path_utf8 is the game executable below an extracted games/<dir>/
	 * tree, or a stored ROM-set ZIP (recognised by its leading ZIP
	 * local-header signature, never by name): uncompressed, ZIP64 when large,
	 * with the game directory's files at its top level, the Stern root
	 * partition below root/ and optional boot files below boot/. The guest sees
	 * the set's top level, without root/ and boot/, as the game directory
	 * named by the profile. A set requires an explicit compatible profile_id_utf8
	 * and is refused (KIKI_STATUS_UNSUPPORTED_GUEST) for profile-free runs.
	 * Members are read and mapped in place.
	 *
	 * sysroot_path_utf8 is the extracted Stern root directory, or a
	 * self-contained ROM set (the same file or another) whose root/ holds the
	 * complete root partition. A set is held open, and on Windows
	 * write-protected, for the runtime lifetime. */
	const char *game_path_utf8;
	const char *sysroot_path_utf8;
	/* Writable upper layer for mutable guest paths. The runtime resolves it over
	 * the selected game root and Stern sysroot, copies lower objects into state
	 * before mutation, merges directory entries, and persists private whiteout
	 * and file-backed-link proof metadata there. The host must keep this tree
	 * available, without concurrent mutation, for the runtime lifetime. The one
	 * sanctioned exception is the "local_ic" sub-directory: a cooperating host
	 * process that shares this directory exchanges small control files there
	 * (see api/kiki_scan_request.h), which the runtime reads and removes. */
	const char *state_path_utf8;
	/* Optional UTF-8 directory for this runtime's diagnostic files. The
	 * directory must already exist and is not created by the runtime. Ownership
	 * is released when this runtime is destroyed, so one host process cannot
	 * leak a table's log target into the next table. */
	const char *run_dir_utf8;
	/* Optional machine identity from local configuration. A guest may normalize
	 * this to the hardware launcher's [A-Za-z0-9._-] set and publishes it
	 * consistently through HOSTNAME, uname, and the synthetic hostname files.
	 * NULL or a value empty after normalization selects "000000". */
	const char *machine_hostname_utf8;
	/* Optional lowercase SHA-256 of the inspected game executable. When set,
	 * create pins the exact game_path_utf8 file through the final games path
	 * component while sysroot_path_utf8 remains the independent Stern OS/loader
	 * authority. load hashes and maps the same bytes, so path replacement cannot
	 * redirect execution and in-place changes to the pinned file fail closed. */
	const char *game_sha256_utf8;
	/* Reserved legacy decoder path. Ignored by the production runtime;
	 * retained at this offset for ABI 9 compatibility. */
	const char *openh264_path_utf8;
	/* Optional Insider Connected player UUID. The local IC service uses it as
	 * the player identity, and queued nine-digit Insider tokens use it for the
	 * same account expansion as the physical QR-reader path. */
	const char *player1_uuid_utf8;
	/* When control_port is nonzero, NULL or empty binds to 127.0.0.1.
	 * Use 0.0.0.0 only for deliberate access from a trusted network. */
	const char *control_bind_address_utf8;
	/* Effective optional machine features. Bits selected by
	 * optional_node_feature_overrides replace the profile defaults; all other
	 * feature defaults remain authoritative. Unknown bits are rejected. */
	uint64_t optional_node_features;
	uint64_t optional_node_feature_overrides;
	/* Optional debug ControlProtocol server. When control_port is nonzero the
	 * runtime binds a single-client TCP server on control_port and speaks the
	 * versioned control wire protocol used by Kiki's --connect mode. Left zero
	 * the server never starts. */
	uint16_t control_port;
	/* Must be zero. */
	uint16_t reserved16;
	uint32_t reserved32;
} kiki_runtime_config_t;

#define KIKI_SPIKE_CONFIG_SIZE \
	(sizeof(void *) == 8u ? 120u : 80u)

/*
 * Custom Spike-2 node-board transport introduced in ABI v6.
 *
 * A board claim is immutable after the runtime starts. Observation claims are
 * lossy and never change built-in behavior. External-owner claims are lossless;
 * their captured requests backpressure the guest UART writer until the host
 * drains them. Suppression transfers selected command effects to the host and
 * is valid only for an external-owner claim. Without a matching response rule,
 * replies retain their built-in format but preview state without committing
 * scans, status clears or mechanism changes. Input previews read retained
 * feedback; they do not service overdue mechanism updates. Accepted-request
 * accounting and reply/provenance queues still advance. Host snapshots remain
 * authoritative when a rule matches.
 */
#define KIKI_NODE_BOARD_CONFIG_VERSION 1u
#define KIKI_NODE_COMMAND_MASK_WORDS 8u
#define KIKI_NODE_BOARD_FLAG_OBSERVATION (1u << 0)
#define KIKI_NODE_BOARD_FLAG_EXTERNAL_OWNER (1u << 1)
/* Optional external-owner ordering. After a suppressed command, later captured
 * requests on that node wait until the host has handled the delivered batch.
 * The next successful poll acknowledges the preceding batch: the host must
 * finish its callbacks and publish their responses before polling again.
 * Request headers retain only the observation/external ownership flag. */
#define KIKI_NODE_BOARD_FLAG_WAIT_FOR_HOST (1u << 2)

typedef struct {
	uint32_t struct_size;
	uint32_t config_version;
	uint32_t node;
	uint32_t flags;
	uint32_t capture_commands[KIKI_NODE_COMMAND_MASK_WORDS];
	uint32_t suppress_commands[KIKI_NODE_COMMAND_MASK_WORDS];
} kiki_node_board_config_t;

#define KIKI_NODE_RESPONSE_RULE_VERSION 1u
#define KIKI_NODE_RESPONSE_SELECTOR_CAPACITY 32u

typedef struct {
	uint32_t struct_size;
	uint32_t rule_version;
	uint32_t node;
	uint32_t command;
	uint32_t selector_offset;
	uint32_t selector_length;
	uint8_t selector_mask[KIKI_NODE_RESPONSE_SELECTOR_CAPACITY];
	uint8_t selector_value[KIKI_NODE_RESPONSE_SELECTOR_CAPACITY];
} kiki_node_response_rule_t;

#define KIKI_NODE_RESPONSE_VERSION 1u
#define KIKI_NODE_RESPONSE_BODY_CAPACITY 62u

typedef struct {
	uint32_t struct_size;
	uint32_t response_version;
	uint32_t rule_id;
	uint32_t body_length;
	uint64_t generation;
	uint8_t body[KIKI_NODE_RESPONSE_BODY_CAPACITY];
	uint8_t reserved[2];
} kiki_node_response_t;

#define KIKI_NODE_REQUEST_VERSION 1u

typedef struct {
	uint32_t struct_size;
	uint32_t request_version;
	uint64_t sequence;
	uint64_t transport_epoch;
	uint32_t node;
	uint32_t role;
	uint32_t command;
	uint32_t response_size;
	uint32_t flags;
	uint32_t request_offset;
	uint32_t request_length;
	uint32_t response_rule_id;
	uint64_t response_generation;
} kiki_node_request_t;

#define KIKI_NODE_IO_STATS_VERSION 1u

typedef struct {
	uint32_t struct_size;
	uint32_t stats_version;
	uint32_t pending_external_requests;
	uint32_t pending_observation_requests;
	uint64_t observation_drops;
	uint64_t blocked_writer_count;
	uint64_t blocked_writer_time_ns;
	uint64_t transport_epoch;
	uint32_t observation_resynchronization_required;
	uint32_t reserved;
} kiki_node_io_stats_t;

/* Read-only profile-scoped Spike-2 firmware-record diagnostics. reader_stage
 * is 0 when the selected node has no usable record path, otherwise it advances
 * through profile (1), node record (2), LPC table (3), firmware list (4),
 * matching record (5), valid record (6), and decoded version (7). */
#define KIKI_NODE_FIRMWARE_DIAGNOSTICS_VERSION 1u

typedef struct {
	uint32_t struct_size;
	uint32_t diagnostics_version;
	uint32_t node;
	uint32_t reader_stage;
	uint8_t firmware_v1;
	uint8_t firmware_v2;
	uint8_t firmware_v3;
	uint8_t firmware_v0;
	uint32_t chip_id;
	uint32_t key1;
	uint32_t key2;
	uint32_t node_record_va;
	uint32_t firmware_list_head_va;
	uint32_t firmware_record_va;
	uint32_t classifier_status;
	uint32_t valid_gate;
	uint32_t simple_gate;
} kiki_node_firmware_diagnostics_t;

/* Guest addresses have used 64-bit storage since ABI v6. */
typedef struct {
	uint32_t struct_size;
	uint32_t elf_flags;
	uint64_t entry;
	uint64_t phdr_addr;
	uint64_t phent;
	uint64_t phnum;
	uint64_t min_vaddr;
	uint64_t load_end;
	char interpreter[256];
} kiki_runtime_image_info_t;

typedef enum {
	KIKI_OUTPUT_LAMP = 1,
	KIKI_OUTPUT_GI = 2,
	KIKI_OUTPUT_COIL = 3,
	/* A machine motor. manual_id is numbered in the service manual's Motor
	 * Reference table, which is a separate ID space from the Light Reference
	 * one, so a motor and a lamp may legitimately carry the same manual_id;
	 * the kind is what tells them apart. The value's meaning follows how the
	 * platform drives the mech:
	 *   - a position-controlled mech reports its SIGNED position, carried as
	 *     the two's-complement bit pattern in the event's uint32 value: read
	 *     it back with (int32_t)event.value;
	 *   - a motor driven from node-bus LP lines reports that line's drive
	 *     level, 0 when off, on the same 0..255 scale as a lamp level. A
	 *     multi-line H-bridge mech publishes one event per line (enable,
	 *     control 1, control 2), each under its own Motor Reference ID;
	 *   - a node-bus motor that runs toward a target switch (a profile with
	 *     motor_block_switch_targets) reports its SIGNED drive direction:
	 *     +1 toward the away switch, -1 toward home, 0 stopped. The host
	 *     moves the mech and closes its position switches; the move ends
	 *     when the target switch closes. The host does not know the target,
	 *     so it must hold each position switch it reaches closed until the
	 *     direction changes (or for a dwell covering a guest switch scan plus
	 *     one kiki_runtime_poll_outputs() call); a switch swept past within
	 *     a frame may be missed and the move then gives up.
	 * A level never reads as negative, so a host that only distinguishes
	 * driven from idle can test the value against 0 for any of these; one
	 * that follows a position or direction must read it signed. A host that does not animate
	 * mechs can ignore the kind, like any other. */
	KIKI_OUTPUT_MOTOR = 4,
} kiki_output_kind_t;

typedef struct {
	uint32_t struct_size;
	uint32_t kind;
	uint32_t manual_id;
	uint32_t value;
	/* Lamps only, and the same fields kiki_devbus_event_t carries -- see there
	 * for what they mean and how the 16 ms/count unit is derived. Repeated on
	 * this path because it is the compact stream a host drives its outputs from:
	 * a renderer deciding between snapping and ramping cannot reach the devbus
	 * snapshot to find out. `value` is the target level either way. */
	uint32_t fade;
	uint32_t fade_time;
	uint32_t fade_ms;
	uint64_t sequence;
} kiki_output_event_t;

/* One host-delivered actuation using the profile's numeric driver manual ID.
 * value is the emulated drive level, 0..255; zero is off. It is not calibrated
 * physical force, current, or energy.
 *
 * A positive duration_ms schedules an off event relative to host delivery,
 * unless a later event for that driver replaces the deadline. Zero means no
 * automatic expiry; held outputs and explicit kick/hold/off sequences use
 * subsequent events to change or stop the drive.
 *
 * Process events in returned order. Equal positive events may represent
 * distinct pulses and must not be collapsed into a level-change comparison.
 * sequence identifies delivery order, not the original command timestamp.
 * Load/reset starts a new sequence; checkpoint restore can rewind it.
 *
 * Values describe the current emulation model. Not every board path preserves
 * separate kick and hold stages or exact firmware timing. */
typedef struct {
	uint32_t struct_size;
	uint32_t manual_id;
	uint32_t value;
	uint32_t duration_ms;
	uint64_t sequence;
} kiki_coil_event_t;

/* Milliseconds per unit of a node-bus LED fade count; see
 * kiki_devbus_event_t::fade_time for the full firmware derivation. Integer by
 * construction -- the derivation lands on a whole number of milliseconds, so no
 * float enters the output path. */
#define KIKI_LAMP_FADE_MS_PER_COUNT 16u

/* 2: lamp events gained the node-bus fade selection and duration
 * (`fade`, `fade_time`, `fade_ms`) on both kiki_devbus_event_t and
 * kiki_output_event_t.
 *
 * NOTE FOR CONSUMERS: version 2 changed sizeof(kiki_output_event_t) (and
 * kiki_devbus_event_t reused its `reserved` word, so that struct is the same
 * size). Both are written into caller-supplied arrays, so a host built against
 * version 1 headers mis-strides and overruns its buffer -- it corrupts the
 * caller's stack, it does not fail cleanly. Every ABI consumer (the VPX plugin,
 * the Gadget) must be REBUILT against this header, not merely relinked. A host
 * that stages these headers from a pinned commit must re-stage. */
#define KIKI_DEVBUS_VERSION 2u
#define KIKI_DEVBUS_CHANNEL_COUNT 32u
#define KIKI_DEVBUS_CHANNEL_BYTES 16u
#define KIKI_DEVBUS_WIRE_LABEL_CAPACITY 24u
#define KIKI_DEVBUS_ADDRESS_CAPACITY 24u
#define KIKI_DEVBUS_MANUAL_ID_CAPACITY 16u
#define KIKI_DEVBUS_NAME_CAPACITY 64u
#define KIKI_DEVBUS_SOURCE_CAPACITY 32u
#define KIKI_DEVBUS_OPERATION_CAPACITY 24u
#define KIKI_DEVBUS_LETTER_CAPACITY 8u

typedef enum {
	KIKI_DEVBUS_SWITCH = 1,
	KIKI_DEVBUS_DRIVER = 2,
	KIKI_DEVBUS_LAMP = 3,
	KIKI_DEVBUS_SERVO = 4,
	KIKI_DEVBUS_TOPPER = 5,
	KIKI_DEVBUS_HARDWARE_OUTPUTS = 6,
} kiki_devbus_kind_t;

#define KIKI_DEVBUS_DRIVER_KIND_UNKNOWN UINT32_MAX

/* Versioned, copy-only equivalent of one shim_devbus change record. Every
 * address and index is physical/profile metadata; no guest pointer escapes.
 * `state` is the physical switch level or actuator active state and `logical`
 * is the guest-facing switch level after the profile's resting polarity. */
typedef struct {
	uint32_t struct_size;
	uint32_t event_version;
	uint32_t kind;
	uint32_t slot;
	uint32_t index;
	uint32_t state;
	uint32_t logical;
	uint32_t invert;
	uint32_t edge;
	uint32_t flap;
	uint32_t level;
	uint32_t duration_ms;
	uint32_t position;
	uint32_t red;
	uint32_t green;
	uint32_t blue;
	uint32_t profiled;
	uint32_t driver_kind;
	uint32_t lamp_kind;
	/* Lamps only. The node-bus LED command selects, per LED, whether the board
	 * ramps to the new level or snaps to it. `fade` is that selection, `fade_time`
	 * the raw wire fade count, and `fade_ms` its duration in milliseconds.
	 *
	 * The ramp is generated by the node board's LED driver, so no intermediate
	 * level ever reaches the bus and none is reported here: a faded transition
	 * still publishes only its target `level`. A consumer that wants a curve must
	 * draw one, and should show that it inferred it.
	 *
	 * fade_ms = fade_time * 16 is a nominal model, not exact convergence.
	 * Deadpool LE 1.16.0 instruction-level checks found integer rounding and
	 * a signed-table exception at count 1; internal levels are not measured
	 * optical brightness. Repeated active fades retime the remaining distance.
	 * The nominal 16 ms/count unit is derived from the node
	 * board firmware, not guessed: the board runs at 72 MHz (SYSPLLCTRL 0x45 ->
	 * 12 MHz IRC x6, MAINCLKSEL = PLL, SYSAHBCLKDIV = 1), SysTick reload 56249 ->
	 * 1280 Hz tick; the LED level is held as (level+1)<<7 and stepped by
	 * step = (target-current) * tbl[t] >> 20, where tbl[t] = 51200/t (a 256-entry
	 * table). Convergence = 2^20/tbl[t] = 20.48*t ticks = 20.48*t / 1280 Hz =
	 * 16 ms * t. 51200 = 1280*40 ties the constant to the tick rate.
	 *
	 * Populated on Spike PWM LED boards (pinnode, coil4node,
	 * coil4_lednode). WS2812 strip boards use a different 60 Hz model with no
	 * such table and are NOT covered -- they report fade 0. Measured: Ghostbusters
	 * 0x0a (160 ms), Beatles 0x04 (64 ms), Godzilla 0x14 (320 ms), Deadpool 0x3c
	 * (960 ms). */
	uint32_t fade;
	uint32_t fade_time;
	uint32_t fade_ms;
	uint64_t sequence;
	uint64_t timestamp_ns;
	char wire_label[KIKI_DEVBUS_WIRE_LABEL_CAPACITY];
	char address[KIKI_DEVBUS_ADDRESS_CAPACITY];
	char manual_id[KIKI_DEVBUS_MANUAL_ID_CAPACITY];
	char name[KIKI_DEVBUS_NAME_CAPACITY];
	char source[KIKI_DEVBUS_SOURCE_CAPACITY];
	char operation[KIKI_DEVBUS_OPERATION_CAPACITY];
	char letter[KIKI_DEVBUS_LETTER_CAPACITY];
	uint32_t hardware_outputs_valid;
	uint8_t hardware_outputs[8];
} kiki_devbus_event_t;

typedef struct {
	uint32_t struct_size;
	uint32_t snapshot_version;
	uint32_t channel_count;
	uint32_t channel_bytes;
	uint32_t entry_capacity;
	uint32_t entry_count;
	uint32_t total_entries;
	uint32_t reserved;
	uint64_t sequence;
	uint64_t timestamp_ns;
	uint64_t total_events;
	uint64_t dropped_events;
	uint8_t channels[KIKI_DEVBUS_CHANNEL_COUNT]
	                [KIKI_DEVBUS_CHANNEL_BYTES];
} kiki_devbus_snapshot_t;

#define KIKI_IO_STATS_VERSION 1u

typedef struct {
	uint32_t struct_size;
	uint32_t stats_version;
	uint32_t pending_output_events;
	uint32_t pending_coil_events;
	uint64_t dropped_input_transitions;
	uint64_t dropped_output_events;
	uint64_t dropped_lamp_events;
	uint64_t dropped_gi_events;
	uint64_t dropped_coil_events;
} kiki_io_stats_t;

#define KIKI_SWITCH_DIAGNOSTICS_VERSION 1u

typedef struct {
	uint32_t struct_size;
	uint32_t diagnostics_version;
	uint32_t manual_id;
	uint32_t channel;
	uint32_t bit_index;
	uint32_t desired_closed;
	uint32_t visible_closed;
	uint32_t pending_transitions;
	uint64_t setter_calls;
	uint64_t changed_setter_calls;
	uint64_t serialized_scans;
	uint64_t serialized_closed_scans;
	uint64_t serialized_transitions;
	uint64_t serialized_closed_runs;
	uint64_t last_transition_scan;
	uint64_t last_closed_scan;
} kiki_switch_diagnostics_t;

/* Reserved ABI 9 types and values. The retired Spike 1 diagnostic exports
 * return UNSUPPORTED_GUEST and do not populate these structures. */
#define KIKI_SPIKE1_MOTOR_DIAGNOSTICS_VERSION 1u

/* Values reported by kiki_spike1_motor_diagnostics_t.phase. They describe the
 * deterministic emulator handshake, not physical velocity or direction. */
#define KIKI_SPIKE1_MOTOR_PHASE_IDLE           0u
#define KIKI_SPIKE1_MOTOR_PHASE_AWAIT_MOVING   1u
#define KIKI_SPIKE1_MOTOR_PHASE_AWAIT_COMPLETE 2u

typedef struct {
	uint32_t struct_size;
	uint32_t diagnostics_version;
	uint32_t slot_index;
	uint32_t slot_capacity;
	uint32_t slots_used;
	uint32_t used;
	uint32_t configured;
	uint32_t node;
	uint32_t motor;
	uint32_t phase; /* KIKI_SPIKE1_MOTOR_PHASE_* */
	int32_t current_position;
	int32_t target_position;
	uint64_t configure_commands;
	uint64_t update_commands;
	uint64_t status_commands;
	uint64_t home_commands;
	uint64_t away_commands;
	uint64_t go_commands;
	uint64_t stop_commands;
	uint64_t malformed_frames;
	uint64_t unknown_motor_commands;
	uint64_t unconfigured_motor_commands;
	uint64_t slot_exhaustions;
	uint64_t status_nak_replies;
	uint64_t latch_clobbers;
} kiki_spike1_motor_diagnostics_t;

#define KIKI_SPIKE1_NODE_DIAGNOSTICS_VERSION 1u

typedef struct {
	uint32_t struct_size;
	uint32_t diagnostics_version;
	uint32_t node;
	uint32_t message_count;
	uint64_t status_replies;
	uint64_t addressed_incomplete_writes;
	uint64_t memory_read_failures;
} kiki_spike1_node_diagnostics_t;

typedef enum {
	KIKI_AUDIO_S16_LE = 1,
} kiki_audio_format_t;

typedef struct {
	uint32_t struct_size;
	uint32_t format;
	uint32_t sample_rate;
	uint32_t channels;
	uint32_t frame_bytes;
	uint32_t capacity_frames;
} kiki_audio_info_t;

typedef struct {
	uint32_t struct_size;
	uint32_t queued_frames;
	uint32_t high_water_frames;
	uint32_t capacity_frames;
	uint64_t write_calls;
	uint64_t read_calls;
	uint64_t produced_frames;
	uint64_t consumed_frames;
	uint64_t overrun_frames;
	uint64_t underrun_frames;
} kiki_audio_stats_t;

typedef enum {
	KIKI_DISPLAY_RGB24 = 1,
	/* One byte per pixel carrying the panel's own shade, 0..15. */
	KIKI_DISPLAY_DMD_LEVEL4 = 2,
	/* Four bytes per pixel (R, G, B, 0xff) for direct GPU texture upload. */
	KIKI_DISPLAY_RGBA32 = 3,
} kiki_display_pixel_format_t;

typedef enum {
	KIKI_DISPLAY_ORIGIN_TOP_LEFT = 1,
	KIKI_DISPLAY_ORIGIN_BOTTOM_LEFT = 2,
} kiki_display_origin_t;

typedef enum {
	KIKI_DISPLAY_TECHNOLOGY_UNKNOWN = 0,
	KIKI_DISPLAY_TECHNOLOGY_LCD = 1,
	KIKI_DISPLAY_TECHNOLOGY_DOT_MATRIX_LED = 2,
} kiki_display_technology_t;

typedef struct {
	uint32_t struct_size;
	uint32_t display_index;
	uint32_t pixel_format;
	uint32_t origin;
	uint32_t width;
	uint32_t height;
	uint32_t row_bytes;
	uint32_t frame_bytes;
	uint64_t generation;
	uint32_t technology;
	uint32_t reserved;
} kiki_display_info_t;

typedef struct {
	uint32_t struct_size;
	uint32_t display_index;
	uint32_t pixel_format;
	uint32_t origin;
	uint32_t width;
	uint32_t height;
	uint32_t row_bytes;
	uint32_t bytes_written;
	uint64_t generation;
	uint64_t sequence;
	uint64_t presented_us;
} kiki_display_frame_t;

typedef struct {
	uint32_t struct_size;
	uint32_t display_index;
	uint32_t ready_frames;
	uint32_t reserved;
	uint64_t published_frames;
	uint64_t read_frames;
	uint64_t dropped_frames;
	uint64_t superseded_frames;
	uint64_t latest_sequence;
	uint64_t renderer_commands;
	uint64_t renderer_presents;
	uint64_t renderer_captures;
	uint64_t renderer_errors;
	/* Accepted batches include synthetic DRM page-flip fallback jobs. */
	uint64_t renderer_submitted_batches;
	/* Accepted guest-present operations; excludes synthetic fallback jobs. */
	uint64_t renderer_submitted_presents;
	/* Failed/stopping/uninitialized rejection after validation, allocation,
	 * and video retention; does not count every failed submission attempt. */
	uint64_t renderer_dropped_submissions;
	/* Reserved present-boundary diagnostic. Zero without page-flip support. */
	uint64_t drm_page_flip_ioctls;
	/* Flip immediately preceded by an accepted guest present on the same
	 * guest render thread. */
	uint64_t drm_flips_present_paired;
	/* Conservative fallback captures (no paired present). */
	uint64_t drm_flips_present_unpaired;
	uint64_t drm_page_flip_capture_failures;
	/* /dev/kiki-gl write() attempts, failures, and the most recent positive
	 * Linux errno (0 = none). */
	uint64_t guest_gl_writes;
	uint64_t guest_gl_write_failures;
	uint64_t guest_gl_write_last_error;
} kiki_display_stats_t;

#define KIKI_DISPLAY_TEXT_FRAME_VERSION 1u
#define KIKI_DISPLAY_TEXT_ITEM_CAPACITY 128u
#define KIKI_DISPLAY_TEXT_NAME_CAPACITY 96u
#define KIKI_DISPLAY_TEXT_VALUE_CAPACITY 256u

typedef enum {
	KIKI_DISPLAY_TEXT_SOURCE_RADIUM = 1,
	KIKI_DISPLAY_TEXT_SOURCE_NUKLEAR = 2,
	KIKI_DISPLAY_TEXT_SOURCE_DIRECT = 3,
} kiki_display_text_source_t;

typedef enum {
	KIKI_DISPLAY_TEXT_SOURCE_MASK_RADIUM = 1u << 0,
	KIKI_DISPLAY_TEXT_SOURCE_MASK_NUKLEAR = 1u << 1,
	KIKI_DISPLAY_TEXT_SOURCE_MASK_DIRECT = 1u << 2,
} kiki_display_text_source_mask_t;

typedef enum {
	KIKI_DISPLAY_TEXT_ITEM_RENDERED = 1u << 0,
	KIKI_DISPLAY_TEXT_ITEM_NAME_TRUNCATED = 1u << 1,
	KIKI_DISPLAY_TEXT_ITEM_VALUE_TRUNCATED = 1u << 2,
} kiki_display_text_item_flags_t;

typedef enum {
	KIKI_DISPLAY_TEXT_FRAME_AVAILABLE = 1u << 0,
	KIKI_DISPLAY_TEXT_FRAME_PROFILE_VERIFIED = 1u << 1,
	/* At least one known display text pipeline is not captured yet. */
	KIKI_DISPLAY_TEXT_FRAME_PARTIAL = 1u << 2,
	KIKI_DISPLAY_TEXT_FRAME_OVERFLOW = 1u << 3,
} kiki_display_text_frame_flags_t;

/* Host-owned semantic rendering result. element_id is an opaque, runtime-local
 * identity and never a guest pointer. name_utf8 and text_utf8 are always NUL
 * terminated; their byte lengths exclude that terminator. */
typedef struct {
	uint32_t struct_size;
	uint32_t source;
	uint32_t flags;
	uint32_t draw_order;
	uint32_t name_bytes;
	uint32_t text_bytes;
	uint64_t element_id;
	char name_utf8[KIKI_DISPLAY_TEXT_NAME_CAPACITY];
	char text_utf8[KIKI_DISPLAY_TEXT_VALUE_CAPACITY];
} kiki_display_text_item_t;

typedef struct {
	uint32_t struct_size;
	uint32_t frame_version;
	uint32_t display_index;
	uint32_t flags;
	uint32_t captured_sources;
	uint32_t item_capacity;
	uint32_t item_count;
	uint32_t reserved;
	uint64_t generation;
	uint64_t sequence;
	uint64_t frame_number;
	uint64_t captured_us;
	kiki_display_text_item_t items[KIKI_DISPLAY_TEXT_ITEM_CAPACITY];
} kiki_display_text_frame_t;

typedef struct {
	uint32_t struct_size;
	uint32_t enabled;
	uint32_t backend_available;
	uint32_t session_count;
	uint32_t queued_jobs;
	uint32_t reserved;
	uint64_t submitted_configs;
	uint64_t submitted_packets;
	uint64_t submitted_resets;
	uint64_t decoded_frames;
	uint64_t dropped_queue;
	uint64_t dropped_backend;
	uint64_t dropped_tokens;
	uint64_t decode_errors;
	uint64_t frame_hits;
	uint64_t frame_misses;
	uint64_t renderer_uploads;
	uint64_t renderer_misses;
	uint32_t backend_mask;
	uint32_t preferred_backend;
	uint64_t hardware_decoded_frames;
	uint64_t software_decoded_frames;
	uint64_t hardware_fallbacks;
} kiki_video_stats_t;

typedef struct {
	uint32_t struct_size;
	uint32_t successful_clones;
	uint32_t guest_threads;
	uint32_t madvise_count;
	uint64_t syscalls;
	uint64_t last_madvise_address;
	uint64_t last_madvise_length;
	uint32_t last_madvise_advice;
	uint32_t reserved;
	/* SPI transfer counter, retained for existing ABI v9 consumers. Zero on
	 * Spike 2, where switch polling rides the node-bus UART instead. */
	uint64_t spi_transfers;
	char last_missing_open[128];
} kiki_runtime_progress_t;

typedef enum {
	KIKI_MMAP_FAILURE_NONE = 0,
	KIKI_MMAP_FAILURE_ADDRESS_SPACE = 1,
	KIKI_MMAP_FAILURE_MAP_CAPACITY = 2,
	KIKI_MMAP_FAILURE_FILE_VIEW = 3,
	KIKI_MMAP_FAILURE_HOST_RESERVE = 4,
	KIKI_MMAP_FAILURE_GUEST_ATTACH = 5,
	KIKI_MMAP_FAILURE_PAGE_TRACKING = 6,
	KIKI_MMAP_FAILURE_PROTECT = 7,
	/* A private file mapping at or above the large-file threshold asked for
	 * guest write access. The direct host view is read-only, so the request is
	 * refused with EACCES instead of ENOMEM -- but it is still an mmap failure
	 * and must appear in the allocator diagnostics like every other one. */
	KIKI_MMAP_FAILURE_WRITABLE_FILE_VIEW = 8,
} kiki_mmap_failure_reason_t;

typedef struct {
	uint32_t struct_size;
	uint32_t brk_rejection_count;
	uint64_t last_failed_brk_requested;
	uint64_t last_failed_brk_current;
	uint64_t last_failed_brk_limit;
	uint32_t mmap_failure_count;
	uint32_t last_failed_mmap_protection;
	uint64_t last_failed_mmap_requested;
	uint64_t last_failed_mmap_length;
	uint32_t last_failed_mmap_flags;
	uint32_t last_failed_mmap_active_maps;
	uint32_t mmap_capacity;
	uint32_t last_failed_mmap_reason;
	uint64_t last_failed_mmap_cursor;
	uint64_t mmap_limit;
} kiki_runtime_allocator_diagnostics_t;

#define KIKI_CLONE_DIAGNOSTICS_VERSION 1u
#define KIKI_CLONE_FAILURE_STAGE_CAPACITY 16u

typedef enum {
	KIKI_CLONE_FAILURE_NONE = 0,
	KIKI_CLONE_FAILURE_UNSUPPORTED_FLAGS = 1,
	KIKI_CLONE_FAILURE_INVALID_ARGUMENT = 2,
	KIKI_CLONE_FAILURE_STOPPING = 3,
	KIKI_CLONE_FAILURE_THREAD_CAPACITY = 4,
	KIKI_CLONE_FAILURE_PARENT_TID_READ = 5,
	KIKI_CLONE_FAILURE_CHILD_TID_READ = 6,
	KIKI_CLONE_FAILURE_CHILD_ALLOCATION = 7,
	KIKI_CLONE_FAILURE_ENGINE_OPEN = 8,
	KIKI_CLONE_FAILURE_CPU_CONFIGURATION = 9,
	KIKI_CLONE_FAILURE_MEMORY_ATTACH = 10,
	KIKI_CLONE_FAILURE_HOOK_INSTALL = 11,
	KIKI_CLONE_FAILURE_REGISTER_COPY = 12,
	KIKI_CLONE_FAILURE_PARENT_TID_WRITE = 13,
	KIKI_CLONE_FAILURE_CHILD_TID_WRITE = 14,
	KIKI_CLONE_FAILURE_HOST_THREAD_CREATE = 15,
} kiki_clone_failure_stage_t;

typedef struct {
	uint32_t struct_size;
	uint32_t diagnostics_version;
	uint64_t attempts;
	uint64_t failures;
	uint64_t failure_counts[KIKI_CLONE_FAILURE_STAGE_CAPACITY];
	uint64_t last_failure_sequence;
	uint64_t last_syscall_sequence;
	uint32_t successful_clones;
	uint32_t thread_capacity;
	uint32_t thread_count;
	uint32_t thread_high_water;
	uint32_t last_parent_tid;
	uint32_t last_stage;
	uint64_t last_pc;
	uint32_t last_guest_errno;
	int32_t last_host_error;
	uint32_t last_native_error;
	uint32_t last_thread_count;
	uint64_t last_arguments[5];
} kiki_runtime_clone_diagnostics_t;

#define KIKI_SCHEDULER_DIAGNOSTICS_VERSION 1u
#define KIKI_SCHEDULER_THREAD_CAPACITY 64u

typedef enum {
	KIKI_THREAD_RUNNABLE = 1,
	KIKI_THREAD_WAITING = 2,
	KIKI_THREAD_DONE = 3,
} kiki_thread_state_t;

typedef enum {
	KIKI_THREAD_WAIT_NONE = 0,
	KIKI_THREAD_WAIT_BQL = 1,
	KIKI_THREAD_WAIT_UART = 2,
	KIKI_THREAD_WAIT_EVENTFD = 3,
	KIKI_THREAD_WAIT_NANOSLEEP = 4,
	KIKI_THREAD_WAIT_POLL = 5,
	KIKI_THREAD_WAIT_TIMER_SIGNAL = 6,
	KIKI_THREAD_WAIT_FUTEX = 7,
} kiki_thread_wait_reason_t;

/* PC fields are safe slice-boundary/syscall samples. The diagnostics query
 * never reads a CPU register concurrently with guest execution. */
typedef struct {
	uint32_t struct_size;
	uint32_t tid;
	uint32_t state;
	uint32_t wait_reason;
	uint32_t last_syscall;
	uint32_t reserved;
	uint64_t current_pc;
	uint64_t last_pc;
	uint64_t syscall_count;
	uint64_t slice_count;
	uint64_t futex_wait_count;
	uint64_t futex_wake_count;
	uint64_t futex_other_count;
	uint64_t futex_cmp_requeue_count;
	uint64_t futex_wake_op_count;
	uint64_t futex_wait_bitset_count;
	uint64_t bql_wait_total_us;
	uint64_t bql_wait_current_us;
	uint64_t bql_wait_max_us;
	uint64_t first_run_ms;
	uint64_t last_run_ms;
	uint64_t last_slice_us;
	uint64_t max_slice_us;
	char name[16];
} kiki_runtime_thread_diagnostics_t;

typedef struct {
	uint32_t struct_size;
	uint32_t diagnostics_version;
	uint32_t thread_capacity;
	uint32_t thread_count;
	uint32_t thread_high_water;
	uint32_t runnable_threads;
	uint32_t waiting_threads;
	uint32_t done_threads;
	uint32_t runnable_high_water;
	uint32_t waiting_high_water;
	uint32_t done_high_water;
	uint64_t uptime_ms;
	uint64_t total_syscalls;
	uint64_t total_slices;
	kiki_runtime_thread_diagnostics_t threads[KIKI_SCHEDULER_THREAD_CAPACITY];
} kiki_runtime_scheduler_diagnostics_t;

#define KIKI_GUEST_MEMORY_REGION_VERSION 1u
#define KIKI_GUEST_MEMORY_READ_MAX (64u * 1024u)
#define KIKI_GUEST_MEMORY_WRITE_MAX (64u * 1024u)

typedef enum {
	KIKI_GUEST_MEMORY_REGION_UNKNOWN = 0,
	KIKI_GUEST_MEMORY_REGION_IMAGE = 1,
	KIKI_GUEST_MEMORY_REGION_INTERPRETER = 2,
	KIKI_GUEST_MEMORY_REGION_STACK = 3,
	KIKI_GUEST_MEMORY_REGION_HEAP = 4,
	KIKI_GUEST_MEMORY_REGION_MMAP = 5,
	KIKI_GUEST_MEMORY_REGION_RUNTIME = 6,
} kiki_guest_memory_region_kind_t;

#define KIKI_GUEST_MEMORY_PROTECTION_READ (1u << 0)
#define KIKI_GUEST_MEMORY_PROTECTION_WRITE (1u << 1)
#define KIKI_GUEST_MEMORY_PROTECTION_EXECUTE (1u << 2)
#define KIKI_GUEST_MEMORY_REGION_FILE_BACKED (1u << 0)
#define KIKI_GUEST_MEMORY_REGION_SHARED (1u << 1)
#define KIKI_GUEST_MEMORY_REGION_MIXED_PROTECTION (1u << 2)
#define KIKI_GUEST_MEMORY_WRITE_ALLOW_PROTECTION_OVERRIDE (1u << 0)

typedef struct {
	uint32_t struct_size;
	uint32_t region_version;
	uint32_t kind;
	uint32_t protection;
	uint32_t flags;
	uint32_t reserved;
	uint64_t base;
	uint64_t size;
	uint64_t present_bytes;
	uint64_t backing_offset;
	char name[128];
} kiki_runtime_guest_memory_region_t;

#define KIKI_LED_DECODE_EVENT_VERSION 1u
#define KIKI_LED_DECODE_MAX_PAYLOAD 240u
#define KIKI_LED_DECODE_MAX_EVENTS 512u

typedef enum {
	KIKI_LED_DECODE_EVENT_LAMP = 1,
	KIKI_LED_DECODE_EVENT_TOPPER_LETTER = 2,
} kiki_led_decode_event_kind_t;

typedef struct {
	uint32_t struct_size;
	uint32_t event_version;
	uint32_t kind;
	uint32_t slot;
	uint32_t index;
	uint32_t active;
	uint32_t level;
	char letter[8];
	char source[32];
} kiki_led_decode_event_t;

/* Stateful offline target decoder. This additive interface leaves the older
 * per-packet query and its event layout unchanged. No guest or device is run. */
#define KIKI_NODEBUS_DECODE_MAX_PAYLOAD 253u
#define KIKI_NODEBUS_DECODE_MAX_EVENTS 2024u
typedef struct kiki_nodebus_decoder kiki_nodebus_decoder_t;
typedef struct {
	kiki_led_decode_event_t target;
	uint32_t fade;
	uint32_t fade_time;
} kiki_nodebus_decode_event_t;

#define KIKI_IC_EVENT_VERSION 1u
#define KIKI_IC_EVENT_METHOD_CAPACITY 16u
#define KIKI_IC_EVENT_URL_CAPACITY 512u
#define KIKI_IC_EVENT_CONTENT_TYPE_CAPACITY 128u
#define KIKI_IC_EVENT_BODY_CAPACITY 2048u

typedef enum {
	KIKI_IC_EVENT_REQUEST = 1,
	KIKI_IC_EVENT_RESPONSE = 2,
} kiki_ic_event_direction_t;

typedef enum {
	KIKI_IC_EVENT_BODY_TRUNCATED = 1u << 0,
} kiki_ic_event_flags_t;

/* Bounded, local diagnostic record of traffic handled by the in-process
 * Insider Connected service. Bodies may contain account identifiers, so hosts
 * must keep these records local and present them only in an explicit tool. */
typedef struct {
	uint32_t struct_size;
	uint32_t event_version;
	uint64_t sequence;
	uint64_t uptime_us;
	uint32_t direction;
	uint32_t flags;
	int32_t http_status;
	uint32_t body_bytes;
	char method[KIKI_IC_EVENT_METHOD_CAPACITY];
	char url[KIKI_IC_EVENT_URL_CAPACITY];
	char content_type[KIKI_IC_EVENT_CONTENT_TYPE_CAPACITY];
	char body[KIKI_IC_EVENT_BODY_CAPACITY];
} kiki_ic_event_t;

#define KIKI_CRASH_DIAGNOSTICS_VERSION 1u
#define KIKI_CRASH_FRAME_CAPACITY 32u
#define KIKI_CRASH_REASON_NONE 0u
#define KIKI_CRASH_REASON_GUEST_SIGNAL 1u
#define KIKI_CRASH_REASON_CPU_FAULT 2u
/* Preserve the original ABI v9 spelling for existing hosts. */
#define KIKI_CRASH_REASON_UNICORN_FAULT KIKI_CRASH_REASON_CPU_FAULT
#define KIKI_CRASH_REASON_GUEST_BRK 3u
#define KIKI_CRASH_REASON_HOST_REQUEST 4u
#define KIKI_CRASH_REASON_NONZERO_EXIT 5u

typedef struct {
	uint32_t struct_size;
	uint32_t diagnostics_version;
	uint64_t sequence;
	uint32_t reason;
	uint32_t signal_number;
	uint32_t fatal;
	uint32_t profile_tables_available;
	uint32_t tid;
	uint32_t frame_count;
	uint32_t frame_chain_truncated;
	uint32_t reserved;
	uint64_t pc;
	uint64_t lr;
	uint64_t sp;
	uint64_t fp;
	uint64_t pstate;
	uint64_t x0;
	uint64_t x1;
	uint64_t x2;
	uint64_t x8;
	uint64_t fault_address;
	uint64_t frames[KIKI_CRASH_FRAME_CAPACITY];
	uint64_t frame_rvas[KIKI_CRASH_FRAME_CAPACITY];
	char thread_name[16];
} kiki_runtime_crash_diagnostics_t;

#define KIKI_EXIT_DIAGNOSTICS_VERSION 1u

typedef struct {
	uint32_t struct_size;
	uint32_t diagnostics_version;
	uint64_t sequence;
	int32_t status;
	uint32_t tid;
	uint32_t exit_group;
	uint32_t process_exit;
	uint64_t pc;
} kiki_runtime_exit_diagnostics_t;

#define KIKI_UNKNOWN_SYSCALL_DIAGNOSTICS_VERSION 1u
#define KIKI_UNKNOWN_SYSCALL_CAPACITY 16u
#define KIKI_RECENT_SYSCALL_DIAGNOSTICS_VERSION 1u
#define KIKI_RECENT_SYSCALL_CAPACITY 64u
#define KIKI_DRIVER_COMMAND_DIAGNOSTICS_VERSION 1u
#define KIKI_DRIVER_COMMAND_CAPACITY 64u
#define KIKI_DRIVER_REQUEST_CAPTURE 32u
#define KIKI_UART_INPUT_RESPONSE_DIAGNOSTICS_VERSION 2u
#define KIKI_UART_INPUT_RESPONSE_CAPACITY 512u
#define KIKI_UART_INPUT_RESPONSE_CAPTURE 66u
#define KIKI_UART_READ_PROVENANCE_DIAGNOSTICS_VERSION 2u
#define KIKI_UART_READ_PROVENANCE_CAPACITY 128u
#define KIKI_UART_READ_PROVENANCE_CAPTURE 64u
#define KIKI_UART_READ_TAG_RUN_CAPACITY 16u
#define KIKI_SWITCH_TRANSLATION_DIAGNOSTICS_VERSION 1u
#define KIKI_SWITCH_TRANSLATION_CAPACITY 512u
#define KIKI_SWITCH_TRANSLATION_BYTES 8u
#define KIKI_SWITCH_EVENT_DIAGNOSTICS_VERSION 1u
#define KIKI_SWITCH_EVENT_CAPACITY 128u
#define KIKI_BALL_DEVICE_EVENT_DIAGNOSTICS_VERSION 1u
#define KIKI_BALL_DEVICE_EVENT_CAPACITY 256u
#define KIKI_START_DIAGNOSTICS_VERSION 1u
#define KIKI_START_DIAGNOSTIC_DEVICE_CAPACITY 16u
#define KIKI_START_DIAGNOSTIC_NAME_CAPACITY 64u
#define KIKI_EVENT_QUEUE_DIAGNOSTICS_VERSION 1u
#define KIKI_EVENT_QUEUE_ENTRY_CAPACITY 64u
#define KIKI_PROFILE_PROBE_DIAGNOSTICS_VERSION 1u
#define KIKI_PROFILE_PROBE_CAPACITY 32u
#define KIKI_PROFILE_PROBE_TAG_CAPACITY 64u
#define KIKI_PROFILE_PROBE_LABEL_CAPACITY 96u

typedef struct {
	uint32_t struct_size;
	uint32_t tid;
	uint32_t number;
	uint32_t reserved;
	uint64_t pc;
	uint64_t arguments[7];
	uint64_t sequence;
} kiki_runtime_unknown_syscall_entry_t;

/* This is a copy-only snapshot: entries are ordered oldest to newest and no
 * returned pointer aliases runtime storage. It may be queried concurrently
 * with execution, including after a fail-fast transition, until stop, destroy,
 * or a new load tears down that execution. The bounded ring retains the latest
 * KIKI_UNKNOWN_SYSCALL_CAPACITY events and counts overwritten older events. */
typedef struct {
	uint32_t struct_size;
	uint32_t diagnostics_version;
	uint32_t entry_capacity;
	uint32_t entry_count;
	uint64_t total_events;
	uint64_t overwritten_events;
	kiki_runtime_unknown_syscall_entry_t
		entries[KIKI_UNKNOWN_SYSCALL_CAPACITY];
} kiki_runtime_unknown_syscall_diagnostics_t;

/* A synchronized copy of the latest dispatched calls, including supported
 * calls immediately before a failure and the failing call itself. Entries are
 * ordered oldest to newest and use the process-wide recorded-dispatch sequence.
 * Some fast device calls can bypass this ring. total_events includes those
 * calls; overwritten_events counts all calls absent from the ring, including
 * intentionally unrecorded calls. The latest sequence can therefore be below
 * total_events, and a non-full ring can accompany a larger total. */
typedef struct {
	uint32_t struct_size;
	uint32_t diagnostics_version;
	uint32_t entry_capacity;
	uint32_t entry_count;
	uint64_t total_events;
	uint64_t overwritten_events;
	kiki_runtime_unknown_syscall_entry_t
		entries[KIKI_RECENT_SYSCALL_CAPACITY];
} kiki_runtime_recent_syscall_diagnostics_t;

typedef struct {
	uint32_t struct_size;
	uint32_t tid;
	uint32_t syscall_number;
	uint32_t node;
	uint64_t pc;
	uint32_t command;
	uint32_t request_length;
	uint32_t captured_length;
	int32_t decode_result;
	uint32_t reserved;
	uint64_t sequence;
	uint64_t write_sequence;
	uint64_t syscall_sequence;
	uint64_t request_hash;
	uint8_t request[KIKI_DRIVER_REQUEST_CAPTURE];
} kiki_runtime_driver_command_entry_t;

/* A synchronized copy of raw physical-driver requests accepted by the UART.
 * Entries are ordered oldest to newest and retain the complete-request hash,
 * a bounded byte prefix, the decoder result, and the originating guest write
 * or writev syscall. The ring excludes lamp and input traffic. */
typedef struct {
	uint32_t struct_size;
	uint32_t diagnostics_version;
	uint32_t entry_capacity;
	uint32_t entry_count;
	uint64_t total_commands;
	uint64_t overwritten_commands;
	uint64_t total_uart_writes;
	kiki_runtime_driver_command_entry_t
		entries[KIKI_DRIVER_COMMAND_CAPACITY];
} kiki_runtime_driver_command_diagnostics_t;

typedef struct {
	uint32_t struct_size;
	uint32_t node;
	uint32_t command;
	int32_t queue_result;
	uint32_t write_tid;
	uint32_t write_syscall_number;
	uint64_t write_pc;
	uint32_t request_length;
	uint32_t response_length;
	uint32_t captured_length;
	uint32_t pending_before;
	uint32_t pending_after;
	uint32_t bytes_consumed;
	uint32_t bytes_discarded;
	uint32_t read_calls;
	uint32_t coalesced_read_calls;
	uint32_t first_read_tid;
	uint64_t first_read_pc;
	uint64_t first_read_destination_address;
	uint32_t first_read_requested;
	uint32_t first_read_returned;
	uint32_t last_read_tid;
	uint64_t last_read_pc;
	uint64_t last_read_destination_address;
	uint32_t last_read_requested;
	uint32_t last_read_returned;
	uint32_t discard_calls;
	uint32_t last_discard_tid;
	uint64_t last_discard_pc;
	uint64_t sequence;
	uint64_t write_sequence;
	uint64_t input_scan_sequence;
	uint64_t write_syscall_sequence;
	uint64_t request_hash;
	uint64_t first_read_sequence;
	uint64_t last_read_sequence;
	uint64_t first_read_syscall_sequence;
	uint64_t last_read_syscall_sequence;
	uint64_t last_discard_syscall_sequence;
	uint8_t response[KIKI_UART_INPUT_RESPONSE_CAPTURE];
} kiki_runtime_uart_input_response_entry_t;

/* A synchronized copy of input command replies from generation through FIFO
 * consumption. Each byte is tagged without changing the wire data, allowing a
 * caller to distinguish split reads, coalesced reads, pending data, and input
 * flushes while correlating the reply to one serialized switch scan. */
typedef struct {
	uint32_t struct_size;
	uint32_t diagnostics_version;
	uint32_t entry_capacity;
	uint32_t entry_count;
	uint64_t total_responses;
	uint64_t overwritten_responses;
	uint64_t dropped_uart_responses;
	uint64_t total_uart_reads;
	uint64_t total_uart_discards;
	uint64_t untracked_consumed_bytes;
	uint32_t pending_uart_bytes;
	uint32_t pending_input_bytes;
	kiki_runtime_uart_input_response_entry_t
		entries[KIKI_UART_INPUT_RESPONSE_CAPACITY];
} kiki_runtime_uart_input_response_diagnostics_t;

typedef struct {
	uint64_t response_sequence;
	uint32_t byte_count;
	uint32_t source_identity;
} kiki_runtime_uart_read_tag_run_t;

typedef struct {
	uint32_t struct_size;
	uint32_t tid;
	uint32_t syscall_number;
	uint32_t requested_length;
	uint32_t returned_length;
	uint32_t captured_length;
	uint32_t tag_run_count;
	uint32_t tag_run_overflow;
	uint64_t pc;
	uint64_t link_register;
	uint64_t destination_address;
	uint64_t sequence;
	uint64_t uart_read_sequence;
	uint64_t syscall_sequence;
	uint8_t bytes[KIKI_UART_READ_PROVENANCE_CAPTURE];
	kiki_runtime_uart_read_tag_run_t
		tag_runs[KIKI_UART_READ_TAG_RUN_CAPACITY];
} kiki_runtime_uart_read_provenance_entry_t;

/* A synchronized, bounded witness of selected guest UART reads. Each entry
 * preserves the exact returned byte prefix and every contiguous FIFO tag run,
 * allowing a playtest to prove whether a reader consumed its own selected
 * reply, untagged traffic, or deliberately ignored traffic. */
typedef struct {
	uint32_t struct_size;
	uint32_t diagnostics_version;
	uint32_t entry_capacity;
	uint32_t entry_count;
	uint64_t total_records;
	uint64_t overwritten_records;
	uint64_t total_uart_reads;
	uint64_t window_generation;
	uint64_t cleared_window_records;
	uint32_t requested_length_min;
	uint32_t requested_length_max;
	uint32_t destination_enabled;
	uint32_t destination_address;
	kiki_runtime_uart_read_provenance_entry_t
		entries[KIKI_UART_READ_PROVENANCE_CAPACITY];
} kiki_runtime_uart_read_provenance_diagnostics_t;

typedef struct {
	uint32_t struct_size;
	uint32_t tid;
	uint32_t channel;
	uint32_t source_valid;
	uint64_t source_address;
	uint64_t previous_address;
	uint64_t link_register;
	uint32_t previous_valid;
	uint32_t reserved;
	uint64_t sequence;
	uint64_t uptime_us;
	uint8_t source[KIKI_SWITCH_TRANSLATION_BYTES];
	uint8_t previous[KIKI_SWITCH_TRANSLATION_BYTES];
} kiki_runtime_switch_translation_entry_t;

/* A BQL-synchronized copy of guest calls to the profile's switch-translation
 * function. The source bytes are the function's wire image at entry and the
 * previous bytes are the guest channel state it will compare against. The hook
 * observes registers and memory only and is absent when the profile has no
 * verified switch anchors. */
typedef struct {
	uint32_t struct_size;
	uint32_t diagnostics_version;
	uint32_t entry_capacity;
	uint32_t entry_count;
	uint32_t tracing_enabled;
	uint32_t channel_state_bytes;
	uint64_t translate_address;
	uint64_t channel_state_base;
	uint64_t channel_state_stride;
	uint64_t total_calls;
	uint64_t overwritten_calls;
	kiki_runtime_switch_translation_entry_t
		entries[KIKI_SWITCH_TRANSLATION_CAPACITY];
} kiki_runtime_switch_translation_diagnostics_t;

typedef enum {
	KIKI_SWITCH_EVENT_ENQUEUE = 1,
	KIKI_SWITCH_EVENT_DISPATCH = 2,
	KIKI_SWITCH_EVENT_SCHEDULE = 3,
} kiki_runtime_switch_event_kind_t;

typedef struct {
	uint32_t struct_size;
	uint32_t tid;
	uint32_t kind;
	uint32_t runtime_switch_id;
	uint64_t instruction_address;
	uint64_t entry_address;
	uint64_t link_register;
	uint64_t handler_address;
	uint32_t edge_count;
	uint32_t reconstructed_state;
	uint32_t entry_state;
	uint32_t entry_state_valid;
	uint32_t event_id;
	uint32_t handler_flags;
	uint64_t sequence;
	uint64_t uptime_us;
} kiki_runtime_switch_event_entry_t;

/* A BQL-synchronized copy of the guest's pending-switch enqueue and
 * dispatch-ready boundaries. The observer records registers and one state byte
 * before the profiled instruction executes; it does not alter guest state. */
typedef struct {
	uint32_t struct_size;
	uint32_t diagnostics_version;
	uint32_t entry_capacity;
	uint32_t entry_count;
	uint32_t tracing_enabled;
	uint32_t reserved;
	uint64_t enqueue_address;
	uint64_t dispatch_address;
	uint64_t schedule_address;
	uint64_t total_events;
	uint64_t overwritten_events;
	kiki_runtime_switch_event_entry_t entries[KIKI_SWITCH_EVENT_CAPACITY];
} kiki_runtime_switch_event_diagnostics_t;

typedef enum {
	KIKI_BALL_DEVICE_EVENT_UPDATE = 1,
	KIKI_BALL_DEVICE_EVENT_INCREMENT = 2,
	KIKI_BALL_DEVICE_EVENT_DECREMENT = 3,
	KIKI_BALL_DEVICE_EVENT_COUNT_WRITE = 4,
	KIKI_BALL_DEVICE_EVENT_CALLBACK = 5,
} kiki_runtime_ball_device_event_kind_t;

typedef struct {
	uint32_t struct_size;
	uint32_t tid;
	uint32_t kind;
	uint32_t device_index;
	uint64_t instruction_address;
	uint64_t link_register;
	uint64_t object_address;
	uint64_t callback_address;
	uint32_t switch_id;
	uint32_t switch_state;
	uint32_t event_code;
	uint32_t count_before;
	uint32_t count_after;
	uint32_t count_valid;
	uint64_t sequence;
	uint64_t uptime_us;
} kiki_runtime_ball_device_event_entry_t;

/* A BQL-synchronized copy of exact-profile device events. Update entries prove
 * delivery to the ball-device state machine; increment/decrement entries prove
 * an accepted transfer and expose the count immediately before and after the
 * guest's normal commit instruction. */
typedef struct {
	uint32_t struct_size;
	uint32_t diagnostics_version;
	uint32_t entry_capacity;
	uint32_t entry_count;
	uint32_t tracing_enabled;
	uint32_t reserved;
	uint64_t update_address;
	uint64_t increment_address;
	uint64_t decrement_address;
	uint64_t total_events;
	uint64_t overwritten_events;
	kiki_runtime_ball_device_event_entry_t
		entries[KIKI_BALL_DEVICE_EVENT_CAPACITY];
} kiki_runtime_ball_device_event_diagnostics_t;

typedef enum {
	KIKI_START_DIAGNOSTICS_UNAVAILABLE = 0,
	KIKI_START_DIAGNOSTICS_VALID = 1,
	KIKI_START_DIAGNOSTICS_INVALID_PROFILE = 2,
	KIKI_START_DIAGNOSTICS_UNREADABLE_MEMORY = 3,
	KIKI_START_DIAGNOSTICS_INVALID_DATA = 4,
} kiki_start_diagnostics_status_t;

typedef enum {
	KIKI_START_DIAGNOSTIC_FAILURE_NONE = 0,
	KIKI_START_DIAGNOSTIC_FAILURE_PROFILE = 1,
	KIKI_START_DIAGNOSTIC_FAILURE_PHASE = 2,
	KIKI_START_DIAGNOSTIC_FAILURE_PERSONALITY = 3,
	KIKI_START_DIAGNOSTIC_FAILURE_INSTALLED_BALLS = 4,
	KIKI_START_DIAGNOSTIC_FAILURE_DEVICE_COUNT_POINTER = 5,
	KIKI_START_DIAGNOSTIC_FAILURE_DEVICE_TABLE_POINTER = 6,
	KIKI_START_DIAGNOSTIC_FAILURE_DEVICE_CARDINALITY = 7,
	KIKI_START_DIAGNOSTIC_FAILURE_DEVICE_ROW = 8,
	KIKI_START_DIAGNOSTIC_FAILURE_DEVICE_NAME = 9,
} kiki_start_diagnostic_failure_stage_t;

typedef enum {
	KIKI_START_DIAGNOSTIC_PHASE = 1u << 0,
	KIKI_START_DIAGNOSTIC_PERSONALITY = 1u << 1,
	KIKI_START_DIAGNOSTIC_BALL_ACCOUNTING = 1u << 2,
	/* A verified device-table snapshot without a separately proven installed
	 * ball count. The device entries are useful read-only evidence, but must
	 * not be presented as reconciled ball accounting. */
	KIKI_START_DIAGNOSTIC_BALL_DEVICES = 1u << 3,
} kiki_start_diagnostic_field_t;

typedef struct {
	uint32_t struct_size;
	uint32_t device_index;
	uint32_t ball_count;
	/* Exact-profile device state packed without changing the ABI layout.
	 * UINT32_MAX means that this layout has no verified state-word mapping.
	 * Otherwise:
	 * bits 0..15 state flags, 16..23 last callback event, and 24..31 the
	 * still-semantically-unknown auxiliary byte at object +0x1d. */
	uint32_t device_state_word;
	char name[KIKI_START_DIAGNOSTIC_NAME_CAPACITY];
} kiki_start_diagnostic_device_t;

/* Semantic, copy-only evidence for diagnosing a rejected Start input. The
 * runtime reads only addresses and layouts compiled into a verified machine
 * profile; this API is not a general guest-memory reader. A status other than
 * VALID is explicitly inconclusive, and valid_fields identifies which optional
 * profile sections were configured and read atomically. */
typedef struct {
	uint32_t struct_size;
	uint32_t diagnostics_version;
	uint32_t status;
	uint32_t valid_fields;
	uint32_t profile_verified;
	uint32_t phase_mask;
	uint32_t personality_words[2];
	uint32_t personality_applied;
	uint32_t installed_balls;
	uint32_t summed_balls;
	uint32_t balls_reconciled;
	uint32_t device_count;
	uint32_t device_capacity;
	uint32_t failed_device_index;
	uint32_t failure_stage;
	kiki_start_diagnostic_device_t
		devices[KIKI_START_DIAGNOSTIC_DEVICE_CAPACITY];
} kiki_runtime_start_diagnostics_t;

typedef enum {
	KIKI_EVENT_QUEUE_UNAVAILABLE = 0,
	KIKI_EVENT_QUEUE_VALID = 1,
	KIKI_EVENT_QUEUE_INVALID_PROFILE = 2,
	KIKI_EVENT_QUEUE_UNREADABLE_MEMORY = 3,
} kiki_event_queue_diagnostics_status_t;

typedef enum {
	KIKI_EVENT_QUEUE_WALK_EMPTY = 0,
	KIKI_EVENT_QUEUE_WALK_TERMINATED = 1,
	KIKI_EVENT_QUEUE_WALK_TRUNCATED = 2,
	KIKI_EVENT_QUEUE_WALK_CYCLE = 3,
} kiki_event_queue_walk_status_t;

typedef struct {
	uint32_t struct_size;
	uint32_t entry_address;
	uint32_t event_id;
	uint32_t flags;
	uint32_t previous_address;
	uint32_t next_address;
	int32_t remaining_ticks;
	uint32_t is_current;
} kiki_event_queue_entry_t;

/* BQL-coherent, copy-only view of a verified guest cooperative scheduler.
 * The queue layout and all guest addresses come from the exact machine
 * profile; this API is not a general memory reader. A bounded traversal makes
 * corruption explicit through walk_status instead of following arbitrary or
 * cyclic pointers indefinitely. */
typedef struct {
	uint32_t struct_size;
	uint32_t diagnostics_version;
	uint32_t status;
	uint32_t profile_verified;
	uint32_t queue_state_address;
	uint32_t head_address;
	uint32_t current_address;
	uint32_t tail_address;
	uint32_t free_address;
	uint32_t entry_count;
	uint32_t entry_capacity;
	uint32_t walk_status;
	uint32_t current_in_queue;
	uint32_t tail_matches_walk;
	uint32_t failed_address;
	uint32_t reserved;
	kiki_event_queue_entry_t entries[KIKI_EVENT_QUEUE_ENTRY_CAPACITY];
} kiki_runtime_event_queue_diagnostics_t;

typedef enum {
	KIKI_PROFILE_PROBES_UNAVAILABLE = 0,
	KIKI_PROFILE_PROBES_VALID = 1,
	KIKI_PROFILE_PROBES_PARTIAL = 2,
	KIKI_PROFILE_PROBES_INVALID_PROFILE = 3,
	KIKI_PROFILE_PROBES_UNREADABLE_MEMORY = 4,
} kiki_profile_probe_diagnostics_status_t;

typedef enum {
	KIKI_PROFILE_PROBE_UNAVAILABLE = 0,
	KIKI_PROFILE_PROBE_VALID = 1,
	KIKI_PROFILE_PROBE_UNREADABLE_MEMORY = 2,
	KIKI_PROFILE_PROBE_NULL_POINTER = 3,
	KIKI_PROFILE_PROBE_INVALID_ADDRESS = 4,
} kiki_profile_probe_status_t;

typedef struct {
	uint32_t struct_size;
	uint32_t probe_index;
	uint32_t status;
	uint32_t width;
	uint32_t dereference_count;
	uint32_t tag_bytes;
	uint32_t label_bytes;
	uint32_t reserved;
	uint64_t root_address;
	uint64_t value_address;
	uint64_t failed_address;
	uint32_t raw_value;
	uint32_t value;
	char tag_utf8[KIKI_PROFILE_PROBE_TAG_CAPACITY];
	char label_utf8[KIKI_PROFILE_PROBE_LABEL_CAPACITY];
} kiki_profile_probe_entry_t;

/* BQL-coherent, copy-only values selected by an exact verified machine
 * profile. Callers can filter the returned tags but cannot provide guest
 * addresses. One unreadable value produces PARTIAL evidence and an entry-local
 * failure without discarding other readable probes. */
typedef struct {
	uint32_t struct_size;
	uint32_t diagnostics_version;
	uint32_t status;
	uint32_t profile_verified;
	uint32_t probe_count;
	uint32_t probe_capacity;
	uint32_t valid_probe_count;
	uint32_t reserved;
	kiki_profile_probe_entry_t probes[KIKI_PROFILE_PROBE_CAPACITY];
} kiki_runtime_profile_probe_diagnostics_t;

#define KIKI_GUEST_TRACE_DIAGNOSTICS_VERSION 1u
#define KIKI_GUEST_TRACE_POINT_CAPACITY 8u
#define KIKI_GUEST_TRACE_EVENT_CAPACITY 256u
#define KIKI_GUEST_TRACE_TAG_CAPACITY 64u

typedef struct {
	uint32_t struct_size;
	uint32_t point_index;
	uint64_t sequence;
	uint64_t uptime_us;
	uint32_t tid;
	uint32_t reserved;
	uint64_t instruction_address;
	uint64_t link_register;
	uint32_t registers[6];
} kiki_guest_trace_entry_t;

typedef struct {
	uint32_t struct_size;
	uint32_t point_index;
	uint32_t tag_bytes;
	uint32_t reserved;
	uint64_t address;
	uint64_t hit_count;
	char tag_utf8[KIKI_GUEST_TRACE_TAG_CAPACITY];
} kiki_guest_trace_point_t;

typedef struct {
	uint32_t struct_size;
	uint32_t diagnostics_version;
	uint32_t profile_verified;
	uint32_t tracing_enabled;
	uint32_t point_count;
	uint32_t point_capacity;
	uint32_t entry_count;
	uint32_t entry_capacity;
	uint64_t total_events;
	uint64_t overwritten_events;
	kiki_guest_trace_point_t points[KIKI_GUEST_TRACE_POINT_CAPACITY];
	kiki_guest_trace_entry_t entries[KIKI_GUEST_TRACE_EVENT_CAPACITY];
} kiki_runtime_guest_trace_diagnostics_t;

KIKI_API uint32_t KIKI_CALL kiki_runtime_abi_version(void);
/* Process-wide switch for the runtime's console diagnostics (stderr). On by
 * default. A host that embeds the runtime turns it off to keep its own console
 * clean; the run directory logs are unaffected. */
KIKI_API void KIKI_CALL kiki_runtime_set_console_log(uint32_t enabled);
/* Returns a borrowed immutable status name in process-lifetime static storage.
 * The caller must not free or modify the returned string. */
KIKI_API const char *KIKI_CALL kiki_status_string(int32_t status);
/* Creates a runtime from a v9 configuration. The exported name carries the
 * ABI version so a host built against another ABI cannot resolve it at all;
 * a host that does resolve it is still refused with KIKI_STATUS_ABI_MISMATCH
 * unless struct_size, abi_magic, and abi_version all match this library. */
KIKI_API int32_t KIKI_CALL kiki_spike_create(
	const kiki_runtime_config_t *config, kiki_runtime_t **runtime);
/* Copies the selected runtime identity into caller-owned storage. This query is
 * valid after create and before load/start. It returns UNSUPPORTED_GUEST when
 * no exact profile resolved. Callers must serialize it with lifecycle calls.
 * Oversized callers retain their unknown tail; undersized v2 callers fail. */
KIKI_API int32_t KIKI_CALL kiki_runtime_get_descriptor(
	const kiki_runtime_t *runtime, kiki_runtime_descriptor_t *descriptor);
/* Additive ABI v9 opt-in; existing config/descriptor layouts are unchanged.
 * Call only in CREATED, before the first admitted load attempt (including a
 * failed attempt). The default for Spike 2 on x86-64 is
 * "dynarmic". The retired "unicorn"
 * name returns NOT_IMPLEMENTED. A build missing the applicable backend
 * cannot load that platform. The first load attempt freezes selection.
 * NULL, empty and unknown names return INVALID_ARGUMENT; invalid UTF-8 returns
 * INVALID_UTF8. A recognized backend omitted from the build or incompatible
 * native profiling options return NOT_IMPLEMENTED, after the state check.
 * Failure retains the previous selection and lifecycle state. Selection is
 * per instance and never falls back. An explicit selection overrides any
 * create-time POSIX KIKI_CPU_BACKEND selection before the first load attempt.
 * Both Dynarmic adapters retain the ABI v9 experimental capability flag.
 * This flag is independent of whether the host used a platform default.
 * Callers must serialize selection with lifecycle operations. */
KIKI_API int32_t KIKI_CALL kiki_runtime_set_cpu_backend(
	kiki_runtime_t *runtime, const char *name_utf8);
/* Available throughout the runtime's lifetime; safe alongside execution.
 * Supply at least V1_SIZE. Undersized callers fail without changing storage;
 * oversized callers retain their unknown tail. Serialize with destruction. */
KIKI_API int32_t KIKI_CALL kiki_runtime_get_cpu_backend(
	const kiki_runtime_t *runtime, kiki_runtime_cpu_backend_info_t *info);
KIKI_API size_t KIKI_CALL kiki_machine_profile_count(void);
KIKI_API int32_t KIKI_CALL kiki_machine_profile_get_info(
	size_t profile_index, kiki_machine_profile_info_t *info);
KIKI_API int32_t KIKI_CALL kiki_machine_profile_get_switch(
	const char *profile_id_utf8, size_t switch_index,
	kiki_machine_switch_info_t *info);
/* The switch that plays a cabinet role (kiki_switch_role_t) in a profile.
 * Returns INVALID_ARGUMENT when the profile has no switch in that role. */
KIKI_API int32_t KIKI_CALL kiki_machine_profile_find_switch_role(
	const char *profile_id_utf8, uint32_t role,
	kiki_machine_switch_info_t *info);
KIKI_API int32_t KIKI_CALL kiki_machine_profile_get_driver(
	const char *profile_id_utf8, size_t driver_index,
	kiki_machine_driver_info_t *info);
KIKI_API int32_t KIKI_CALL kiki_machine_profile_get_lamp(
	const char *profile_id_utf8, size_t lamp_index,
	kiki_machine_lamp_info_t *info);
/* Enumerates the same required/base nodes reported by node_count. Optional
 * package nodes are not returned, even when enabled by default. */
KIKI_API int32_t KIKI_CALL kiki_machine_profile_get_node(
	const char *profile_id_utf8, size_t node_index,
	kiki_machine_node_info_t *info);
/* Optional node-LCD media configuration; call after create and before load.
 * Preloads an instance-owned snapshot of numbered P6 PPM frames at the profile's
 * panel geometry. UTF-8 path; NULL/empty clears the provider. Explicit calls
 * override KIKI_NODE_LCD_BANK for this instance only. Failure retains the old
 * bank. Returns INVALID_STATE after load, UNSUPPORTED_GUEST without a node LCD,
 * INVALID_UTF8 for invalid text, or IO_ERROR if the bank cannot be prepared.
 * Additive ABI v9 entry point; config struct layout is unchanged. */
KIKI_API int32_t KIKI_CALL kiki_runtime_set_node_lcd_bank_path(
	kiki_runtime_t *runtime, const char *directory_utf8);

KIKI_API int32_t KIKI_CALL kiki_runtime_load(kiki_runtime_t *runtime);
KIKI_API int32_t KIKI_CALL kiki_runtime_start(kiki_runtime_t *runtime);
/* Configure one physical Spike-2 node before the first successful start.
 * Duplicate node claims and mixed observation/external policies are rejected.
 * Observation may target an undeclared node; external ownership, suppression,
 * and host-authored responses require a node declared by the machine profile. */
KIKI_API int32_t KIKI_CALL kiki_runtime_configure_node_board(
	kiki_runtime_t *runtime, const kiki_node_board_config_t *config);
/* Enable allocation-free wire provenance for one ordinary node reply before
 * runtime start. This is diagnostic-only: it cannot change guest-visible
 * transport bytes, scheduling, or node ownership. */
KIKI_API int32_t KIKI_CALL kiki_runtime_configure_uart_reply_trace(
	kiki_runtime_t *runtime, uint32_t node, uint32_t command);
/* Capture UART reads whose requested byte count is within the inclusive
 * pre-start range. This diagnostic observes FIFO ownership only and cannot
 * change bytes, scheduling, node ownership, or guest-visible read results. */
KIKI_API int32_t KIKI_CALL kiki_runtime_configure_uart_read_trace(
	kiki_runtime_t *runtime,
	uint32_t requested_length_min,
	uint32_t requested_length_max);
/* Optionally restrict selected-read provenance to one exact nonzero guest
 * output address. The address is only compared with the read syscall argument;
 * it is never dereferenced by this configuration API. */
KIKI_API int32_t KIKI_CALL kiki_runtime_configure_uart_read_trace_destination(
	kiki_runtime_t *runtime, uint32_t destination_address);
/* Clear only retained UART-read provenance while execution is active. This
 * starts a bounded diagnostic window without changing FIFO bytes, replies,
 * trace selection, scheduling, or any guest-visible device behavior. */
KIKI_API int32_t KIKI_CALL kiki_runtime_clear_uart_read_provenance(
	kiki_runtime_t *runtime);
/* Select one exact verified guest trace point before load. Call once per tag;
 * duplicate tags are rejected. The profile-owned tag is resolved by the
 * runtime, so callers never supply an instruction address. Omit this optional
 * configuration to retain the profile's full catalogue. */
KIKI_API int32_t KIKI_CALL kiki_runtime_configure_guest_trace(
	kiki_runtime_t *runtime, const char *tag_utf8);
/* Register an immutable response matcher before start. The returned one-based
 * rule id remains stable for the runtime lifetime. Equal-specificity matchers
 * whose selector domains can overlap are rejected. */
KIKI_API int32_t KIKI_CALL kiki_runtime_configure_node_response_rule(
	kiki_runtime_t *runtime, const kiki_node_response_rule_t *rule,
	uint32_t *rule_id);
/* Atomically publish one raw response-body snapshot. The runtime adds the
 * guest-requested padding/truncation, checksum, and trailer. This setter is
 * valid before and during execution and must have one serialized host writer. */
KIKI_API int32_t KIKI_CALL kiki_runtime_set_node_response(
	kiki_runtime_t *runtime, const kiki_node_response_t *response);
/* Poll exact captured requests in guest order. `request_bytes` is one reusable
 * flat slab; each header indexes its complete request through offset/length.
 * A slab smaller than the maximum 258-byte UART request is rejected so a
 * queued request can never permanently prevent progress. For WAIT_FOR_HOST
 * claims, this also acknowledges the preceding successful poll's batch, even
 * when this poll returns no requests. Use one serialized polling consumer. */
KIKI_API int32_t KIKI_CALL kiki_runtime_poll_node_requests(
	kiki_runtime_t *runtime,
	kiki_node_request_t *requests,
	size_t request_capacity,
	uint8_t *request_bytes,
	size_t request_byte_capacity,
	size_t *request_count,
	size_t *request_bytes_written);
KIKI_API int32_t KIKI_CALL kiki_runtime_get_node_io_stats(
	const kiki_runtime_t *runtime, kiki_node_io_stats_t *stats);
KIKI_API int32_t KIKI_CALL kiki_runtime_get_node_firmware_diagnostics(
	const kiki_runtime_t *runtime, uint8_t node,
	kiki_node_firmware_diagnostics_t *diagnostics);
KIKI_API void KIKI_CALL kiki_runtime_stop(kiki_runtime_t *runtime);
KIKI_API void KIKI_CALL kiki_runtime_destroy(kiki_runtime_t *runtime);
/* Reports whether this configured runtime can create and restore live
 * checkpoints. The answer includes platform support and custom node-board
 * ownership, and is valid before the runtime is started. */
KIKI_API int32_t KIKI_CALL kiki_runtime_get_checkpoint_support(
	const kiki_runtime_t *runtime, int32_t *supported);
/* Captures a true live rules/CPU/memory/device save state. Version 1 is
 * deliberately session-local: restore is accepted only by the same running
 * runtime. Guest CPU threads, descriptors, mmap topology, writable memory,
 * virtual monotonic clock, and emulated devices are restored to the saved
 * state. External mutable host-file contents are not rewound; open descriptor
 * positions are. Audio/video/display queues are reset on restore and repopulate
 * from subsequent guest presentation. Calls are blocking. Spike 2 gates host
 * switch setters and output polling while copying the device graph. Media rings
 * use their own concurrent reset barriers. Callers must still serialize checkpoint
 * and lifecycle operations. A restore that fails after mutation stops the
 * runtime rather than exposing a partially restored game. Eligibility is
 * rejected before any caller-owned checkpoint payload is inspected. */
KIKI_API int32_t KIKI_CALL kiki_runtime_checkpoint_create(
	kiki_runtime_t *runtime,
	kiki_runtime_checkpoint_t **checkpoint);
KIKI_API int32_t KIKI_CALL kiki_runtime_checkpoint_restore(
	kiki_runtime_t *runtime,
	const kiki_runtime_checkpoint_t *checkpoint);
KIKI_API int32_t KIKI_CALL kiki_runtime_checkpoint_get_info(
	const kiki_runtime_checkpoint_t *checkpoint,
	kiki_checkpoint_info_t *info);
KIKI_API void KIKI_CALL kiki_runtime_checkpoint_destroy(
	kiki_runtime_checkpoint_t *checkpoint);
KIKI_API int32_t KIKI_CALL kiki_runtime_state(const kiki_runtime_t *runtime);
/* Returns a borrowed pointer to a thread-local error snapshot. It remains valid
 * only until the next kiki_runtime_last_error call on the same host thread;
 * callers must copy it before then and must never free or modify it. */
KIKI_API const char *KIKI_CALL kiki_runtime_last_error(const kiki_runtime_t *runtime);
KIKI_API int32_t KIKI_CALL kiki_runtime_get_image_info(
	const kiki_runtime_t *runtime, kiki_runtime_image_info_t *info);
KIKI_API int32_t KIKI_CALL kiki_runtime_get_progress(
	const kiki_runtime_t *runtime, kiki_runtime_progress_t *progress);
KIKI_API int32_t KIKI_CALL kiki_runtime_get_allocator_diagnostics(
	const kiki_runtime_t *runtime,
	kiki_runtime_allocator_diagnostics_t *diagnostics);
KIKI_API int32_t KIKI_CALL kiki_runtime_get_clone_diagnostics(
	const kiki_runtime_t *runtime,
	kiki_runtime_clone_diagnostics_t *diagnostics);
KIKI_API int32_t KIKI_CALL kiki_runtime_get_scheduler_diagnostics(
	const kiki_runtime_t *runtime,
	kiki_runtime_scheduler_diagnostics_t *diagnostics);
/* Copies a stable, address-sorted view of the one emulated process address
 * space. The required count and topology generation are returned even when
 * region_capacity is too small. Pass NULL/0 to query the required count.
 * Raw guest bytes are deliberately separate from ordinary diagnostics. */
KIKI_API int32_t KIKI_CALL kiki_runtime_get_guest_memory_regions(
	const kiki_runtime_t *runtime,
	kiki_runtime_guest_memory_region_t *regions, size_t region_capacity,
	size_t *region_count, uint64_t *topology_generation);
/* Reads at most KIKI_GUEST_MEMORY_READ_MAX bytes while guest execution and
 * mapping changes are quiesced. */
KIKI_API int32_t KIKI_CALL kiki_runtime_read_guest_memory(
	const kiki_runtime_t *runtime, uint64_t address,
	void *destination, size_t length);
/* Atomically compares and replaces one bounded span while guest execution is
 * quiesced. Writes crossing a mapping boundary fail. Read-only/executable
 * spans require the explicit protection-override flag. Translated code and
 * TLB state are invalidated before execution resumes. */
KIKI_API int32_t KIKI_CALL kiki_runtime_compare_and_write_guest_memory(
	kiki_runtime_t *runtime, uint64_t address,
	const void *expected_bytes, const void *replacement_bytes, size_t length,
	uint64_t expected_topology_generation, uint32_t flags,
	uint64_t *observed_topology_generation);
/* Replays one captured node-output command through the exact decoder compiled
 * into this runtime. It does not create or mutate a runtime instance. The
 * caller supplies the explicit machine profile and bounded payload; required
 * event count is returned even when event_capacity is too small. */
KIKI_API int32_t KIKI_CALL kiki_runtime_decode_led_packet(
	const char *profile_id_utf8, uint8_t slot, uint8_t command,
	const uint8_t *payload, size_t payload_length,
	kiki_led_decode_event_t *events, size_t event_capacity,
	size_t *event_count);
/* Contexts are independent and caller-serialized; destroy before unloading the
 * library. Create again to rewind. Each platform uses its production decoder.
 * decode accepts normalized inner commands, never bridge envelopes/responses.
 * Only physical lamp targets are emitted (not derived topper letters).
 * Supply the recorded optional-feature mask when valid, otherwise profile
 * defaults apply. Targets include fade selectors, not interpolated brightness.
 * A buffer of MAX_EVENTS is required: smaller buffers return BUFFER_TOO_SMALL
 * before changing state, with that required capacity in event_count.
 * Success with zero events means no lamp emission, not verified command support.
 * Invalid calls leave state unchanged. No outputs are sent to a live machine. */
KIKI_API int32_t KIKI_CALL kiki_nodebus_decoder_create(
	const char *profile_id_utf8, kiki_nodebus_decoder_t **decoder);
KIKI_API int32_t KIKI_CALL kiki_nodebus_decoder_decode(
	kiki_nodebus_decoder_t *decoder, uint8_t slot, uint8_t command,
	const uint8_t *payload, size_t payload_length,
	uint32_t optional_mask_valid, uint64_t optional_mask,
	kiki_nodebus_decode_event_t *events, size_t event_capacity,
	size_t *event_count);
KIKI_API void KIKI_CALL kiki_nodebus_decoder_destroy(kiki_nodebus_decoder_t *decoder);
/* Reads records newer than after_sequence in sequence order. A wrapped ring is
 * explicit through dropped_before_sequence; latest_sequence lets callers
 * retain a stable cursor when no new records are available. */
KIKI_API int32_t KIKI_CALL kiki_runtime_read_ic_events(
	const kiki_runtime_t *runtime, uint64_t after_sequence,
	kiki_ic_event_t *events, size_t event_capacity, size_t *event_count,
	uint64_t *latest_sequence, uint64_t *dropped_before_sequence);
KIKI_API int32_t KIKI_CALL kiki_runtime_get_crash_diagnostics(
	const kiki_runtime_t *runtime,
	kiki_runtime_crash_diagnostics_t *diagnostics);
KIKI_API int32_t KIKI_CALL kiki_runtime_get_exit_diagnostics(
	const kiki_runtime_t *runtime,
	kiki_runtime_exit_diagnostics_t *diagnostics);
KIKI_API int32_t KIKI_CALL kiki_runtime_get_unknown_syscall_diagnostics(
	const kiki_runtime_t *runtime,
	kiki_runtime_unknown_syscall_diagnostics_t *diagnostics);
KIKI_API int32_t KIKI_CALL kiki_runtime_get_recent_syscall_diagnostics(
	const kiki_runtime_t *runtime,
	kiki_runtime_recent_syscall_diagnostics_t *diagnostics);
KIKI_API int32_t KIKI_CALL kiki_runtime_get_driver_command_diagnostics(
	const kiki_runtime_t *runtime,
	kiki_runtime_driver_command_diagnostics_t *diagnostics);
KIKI_API int32_t KIKI_CALL
kiki_runtime_get_uart_input_response_diagnostics(
	const kiki_runtime_t *runtime,
	kiki_runtime_uart_input_response_diagnostics_t *diagnostics);
KIKI_API int32_t KIKI_CALL kiki_runtime_get_uart_read_provenance_diagnostics(
	const kiki_runtime_t *runtime,
	kiki_runtime_uart_read_provenance_diagnostics_t *diagnostics);
KIKI_API int32_t KIKI_CALL
kiki_runtime_get_switch_translation_diagnostics(
	const kiki_runtime_t *runtime,
	kiki_runtime_switch_translation_diagnostics_t *diagnostics);
KIKI_API int32_t KIKI_CALL kiki_runtime_get_switch_event_diagnostics(
	const kiki_runtime_t *runtime,
	kiki_runtime_switch_event_diagnostics_t *diagnostics);
KIKI_API int32_t KIKI_CALL kiki_runtime_get_ball_device_event_diagnostics(
	const kiki_runtime_t *runtime,
	kiki_runtime_ball_device_event_diagnostics_t *diagnostics);
/* Development-only observer control. Enabling while running installs the
 * selected profile hooks under the process BQL and starts a fresh bounded
 * capture; disabling removes them but retains the last snapshot. A queued
 * guest-trace selection starts capture before the first guest instruction.
 * Normal runtime input never requires this call. */
KIKI_API int32_t KIKI_CALL kiki_runtime_set_switch_translation_tracing(
	kiki_runtime_t *runtime, int32_t enabled);
KIKI_API int32_t KIKI_CALL kiki_runtime_get_start_diagnostics(
	const kiki_runtime_t *runtime,
	kiki_runtime_start_diagnostics_t *diagnostics);
/* Optional ABI-9 extension. Completion means the exact-profile startup gates
 * were observed clearing once, not that credits or hardware permit Start.
 * Unsupported hosts/engines must neither block input nor invent readiness. */
#define KIKI_STARTUP_STATUS_VERSION 1u
typedef enum {
    KIKI_STARTUP_UNAVAILABLE = 0,
    KIKI_STARTUP_INITIALIZING = 1,
    KIKI_STARTUP_UNKNOWN = 2,
    KIKI_STARTUP_COMPLETE = 3
} kiki_startup_state_t;
typedef struct {
    uint32_t struct_size;
    uint32_t status_version;
    uint32_t status;
    uint32_t reason_flags;
    uint64_t runtime_instance_id;
    uint64_t session_generation;
    uint64_t reinitialization_generation;
    uint32_t required_roots;
    uint32_t entered_roots;
    uint32_t completed_roots;
    uint32_t reserved;
} kiki_runtime_startup_status_t;
enum {
    KIKI_STARTUP_REASON_PROFILE = 1u,
    KIKI_STARTUP_REASON_HOOKS = 2u,
    KIKI_STARTUP_REASON_NOT_RUNNING = 4u,
    KIKI_STARTUP_REASON_UNREADABLE = 8u,
    KIKI_STARTUP_REASON_LINEAGE = 16u,
    KIKI_STARTUP_REASON_RESTORED = 32u,
    KIKI_STARTUP_REASON_QUEUE = 64u
};
KIKI_API int32_t KIKI_CALL kiki_runtime_get_startup_status(
    const kiki_runtime_t *runtime, kiki_runtime_startup_status_t *status);

KIKI_API int32_t KIKI_CALL kiki_runtime_get_event_queue_diagnostics(
	const kiki_runtime_t *runtime,
	kiki_runtime_event_queue_diagnostics_t *diagnostics);
KIKI_API int32_t KIKI_CALL kiki_runtime_get_profile_probes(
	const kiki_runtime_t *runtime,
	kiki_runtime_profile_probe_diagnostics_t *diagnostics);
KIKI_API int32_t KIKI_CALL kiki_runtime_get_guest_trace_diagnostics(
	const kiki_runtime_t *runtime,
	kiki_runtime_guest_trace_diagnostics_t *diagnostics);
/* Development-only semantic device rescan. This queues the exact profiled
 * guest scheduler entry at a repeated frame-callback boundary; it does not replace the ball count.
 * Hosts must record every use and only request it for a pending device. */
KIKI_API int32_t KIKI_CALL kiki_runtime_debug_rescan_ball_device(
	kiki_runtime_t *runtime, uint32_t device_index);
/* Development-only portable equivalent of the reference SIGUSR2 event sweep.
 * It queues the verified profile's bounded event/cmode diagnostic on the
 * lifecycle worker and returns immediately. */
KIKI_API int32_t KIKI_CALL kiki_runtime_debug_event_sweep(
	kiki_runtime_t *runtime);
/* Optional guest signal diagnostic. Check support before use.
 * A target_tid of zero selects the main thread. */
KIKI_API int32_t KIKI_CALL kiki_runtime_debug_signal(
	kiki_runtime_t *runtime, uint32_t signal_number, uint32_t target_tid);
/* Development-only semantic-state repair. This operation is accepted only
 * for an exact verified profile and a bounded ball-device index/count. Hosts
 * must record every use; normal simulation must never depend on it. */
KIKI_API int32_t KIKI_CALL kiki_runtime_debug_set_ball_device_count(
	kiki_runtime_t *runtime, uint32_t device_index, uint32_t ball_count,
	uint32_t *previous_count);
KIKI_API size_t KIKI_CALL kiki_runtime_poll_outputs(
	kiki_runtime_t *runtime, kiki_output_event_t *events, size_t capacity);
/* Current lamp and GI levels, indexed by manual id and evaluated using the
 * selected application model. Qualified pin nodes project digital pulse density
 * under nominal continuous service; qualified WS-only nodes retain serialized
 * bytes from integer fades and interleaved patterns at nominal 60 Hz.
 * Unqualified nodes retain compatibility fades. `sequence` advances on every
 * accepted output write. During lighting work, and once when its endpoint still needs delivery,
 * arrays can change without a new sequence. Counts identify which arrays were
 * copied; unchanged arrays have zero counts and are left untouched.
 * active_fades includes pending serialized levels and one entry for each WS
 * board with enabled pattern work, including delays. An unfinished bounded
 * projection reports nonzero active_fades as a retry signal, not a channel count. Continue
 * polling while active_fades is nonzero, including the first call that returns
 * zero active fades. Empty/null buffer queries do not acknowledge pending
 * levels; an omitted lamp or GI bank remains pending independently. A nonempty
 * truncated buffer acknowledges its requested prefix. When replacing a buffer
 * or expanding its capacity, request a fresh snapshot with after_sequence set
 * to UINT64_MAX. Load/reset/checkpoint restore invalidate the sampling baseline.
 * Same single-consumer rules as kiki_runtime_poll_outputs. */
typedef struct kiki_output_levels {
	uint32_t struct_size;
	uint64_t sequence;
	uint32_t lamp_count;
	uint32_t gi_count;
	uint32_t active_fades;
} kiki_output_levels_t;
/* Offline lighting playback, interface version 1. Independent caller-serialized
 * contexts use the production node decoder and output-level store, with no game
 * process or host actuation. The clock is caller supplied (ns, currently evaluated
 * at the production model's millisecond resolution) and must never go backwards.
 * Feed normalized node command/payload bytes in original order, including unknown
 * commands. Flags: bit 0 = recorded optional mask valid; bit 1 = lamp processing
 * disabled. No decoded targets or fade instructions are accepted from the host.
 * Sample returns current lamp/GI levels indexed by the profile's numeric manual
 * IDs, not targets. Recreate to rewind. Samples advance the context clock.
 * Small buffers return required counts without advancing. API-invalid calls do
 * not mutate state. Node feed/sample may return NOT_IMPLEMENTED when a WS pattern
 * time jump exceeds one million service slices before finding an exact cycle;
 * the clock, commands and output arrays remain unchanged. Sample intermediate
 * times to advance such a replay without dropping steps. Malformed protocol payloads can change decoder state and
 * should invalidate that replay. Success is not proof an opcode is implemented.
 * Version 1 supports Spike normalized node traffic. Unsupported profiles
 * are rejected at create. Normalized WS-node commands use this API; direct
 * bridge strip commands use the separate bridge interface below. The caller
 * must disclose missing input evidence. */
#define KIKI_LIGHTING_REPLAY_VERSION 1u
#define KIKI_LIGHTING_REPLAY_LAMPS 1024u
#define KIKI_LIGHTING_REPLAY_GI 1024u
typedef struct kiki_lighting_replay kiki_lighting_replay_t;
KIKI_API uint32_t KIKI_CALL kiki_lighting_replay_version(void);
KIKI_API int32_t KIKI_CALL kiki_lighting_replay_create(
	const char *profile_id_utf8, kiki_lighting_replay_t **replay);
KIKI_API int32_t KIKI_CALL kiki_lighting_replay_feed(
	kiki_lighting_replay_t *replay, uint64_t time_ns,
	uint8_t slot, uint8_t command, const uint8_t *payload, size_t payload_length,
	uint32_t flags, uint64_t optional_mask);
/* Additive symbol; discover separately from the version-1 command interface.
 * Record physical node-UART activity independently of command acceptance,
 * including foreign-address or rejected packets. Bits select receiving slots;
 * absent/disabled/unqualified slots have no modeled effect. Currently advances
 * qualified Spike plain-pin and WS-only lamp inactivity on nominal clocks.
 * Commands do not imply this event. Replay without receive evidence must disclose
 * that inactivity is unmodeled. The same clock ordering and bounded-work refusal
 * rules as node feed apply. */
KIKI_API int32_t KIKI_CALL kiki_lighting_replay_receive(
	kiki_lighting_replay_t *replay, uint64_t time_ns, uint32_t receiving_slots);
KIKI_API int32_t KIKI_CALL kiki_lighting_replay_sample(
	kiki_lighting_replay_t *replay, uint64_t time_ns,
	uint8_t *lamps, size_t lamp_capacity, uint8_t *gi, size_t gi_capacity,
	kiki_output_levels_t *levels);
KIKI_API void KIKI_CALL kiki_lighting_replay_destroy(kiki_lighting_replay_t *replay);
/* Additive bridge-lighting interface, independent of node replay version 1.
 * One backbox endpoint, with no node slot or manual lamp ID. Raw PWM registers
 * describe firmware output requests, not measured optical brightness. */
#define KIKI_BRIDGE_LIGHTING_VERSION 1u
#define KIKI_BRIDGE_LIGHTING_SPIKE2_050 1u
#define KIKI_BRIDGE_LIGHTING_RESERVED_2 2u /* Reserved model value. */
typedef struct kiki_bridge_lighting {
	uint32_t struct_size;
	uint32_t interface_version;
	uint64_t sample_time_ns;
	uint32_t model;
	uint32_t readback_value;
	uint32_t readback_max;
	uint32_t pwm_period_register;
	uint32_t pwm_compare_register;
	uint32_t pwm_divider;
	uint32_t pwm_shift;
	uint32_t transition_active;
} kiki_bridge_lighting_t;
/* struct_size >= sizeof(kiki_bridge_lighting_t); preserve caller size and
 * trailing bytes. Errors leave the result unchanged. Spike 2 readback is 0..255,
 * period/compare/shift are raw registers, divider is zero (inapplicable).
 * The transition flag reflects retained state. Service timing is nominal. */
KIKI_API uint32_t KIKI_CALL kiki_bridge_lighting_version(void);
/* Optional LCD-backlight request state, independent of the backbox. */
#define KIKI_BRIDGE_LCD_BACKLIGHT_VERSION 1u
typedef struct kiki_bridge_lcd_backlight {
	uint32_t struct_size;
	uint32_t interface_version;
	uint64_t sample_time_ns;
	uint32_t model;
	uint32_t percent;
	uint32_t enable_gpio_high;
	uint32_t pwm_period_register;
	uint32_t pwm_compare_register;
	uint32_t pwm_divider_register;
} kiki_bridge_lcd_backlight_t;
/* Initialize percent75; setters clamp to100 with no fade. GPIO15 is high at
 * requested zero, low otherwise. Period9999 and divider192 are raw registers;
 * compare is the low16 channel field, excluding the retained other channel.
 * struct_size >= sizeof; preserve caller size/tail and all output on error.
 * Live query lifecycle, qualification and resource-fault rules match the
 * backbox query below. An accepted short sub4/5 reads unmodeled retained
 * packet storage and makes the live LCD query NOT_IMPLEMENTED until full reset;
 * transport reset retains this invalidity. Sampling does not mutate the device. */
KIKI_API uint32_t KIKI_CALL kiki_bridge_lcd_backlight_version(void);
KIKI_API int32_t KIKI_CALL kiki_runtime_read_bridge_lcd_backlight(
	kiki_runtime_t *runtime, kiki_bridge_lcd_backlight_t *lighting);
/* Shares replay's nondecreasing clock. This observes only the backlight
 * projection; LCD halt completion, status and content are outside the API. */
KIKI_API int32_t KIKI_CALL kiki_lighting_replay_sample_bridge_lcd_backlight(
	kiki_lighting_replay_t *replay, uint64_t time_ns,
	kiki_bridge_lcd_backlight_t *lighting);
/* Observational and non-consuming: copy under device ownership, then evaluate
 * the copy at one captured host-monotonic ns timestamp. No output-ring writes.
 * Concurrent guest execution, stop and Spike 2 checkpoint restore are supported;
 * callers serialize load/start/reset/destroy against this query.
 * Before start/after stop or without a live kernel: INVALID_STATE.
 * A platform/bridge without a qualified model: UNSUPPORTED_GUEST.
 * If observation becomes unavailable, reset before retrying. */
KIKI_API int32_t KIKI_CALL kiki_runtime_read_bridge_lighting(
	kiki_runtime_t *runtime, kiki_bridge_lighting_t *lighting);
/* Feed each normalized request once, without framing or checksums.
 * Spike 2 accepts 09 (2 bytes), 0A (0) and 0B (1). Unknown commands return
 * NOT_IMPLEMENTED, invalid lengths return INVALID_ARGUMENT, and unqualified
 * profiles return UNSUPPORTED_GUEST. Rejection does not advance time or
 * mutate state. Replay uses one nondecreasing ns clock. Time zero is the
 * initial bridge state. Disclose any missing capture history. */
KIKI_API int32_t KIKI_CALL kiki_lighting_replay_feed_bridge(
	kiki_lighting_replay_t *replay, uint64_t time_ns, uint8_t command,
	const uint8_t *payload, size_t payload_length);
/* Advance the shared replay clock, evaluate a copy, and leave firmware state
 * and output queues untouched. Repeated same-time samples are identical;
 * sampling frequency cannot change subsequent command behavior. */
KIKI_API int32_t KIKI_CALL kiki_lighting_replay_sample_bridge(
	kiki_lighting_replay_t *replay, uint64_t time_ns,
	kiki_bridge_lighting_t *lighting);
/* Additive direct-strip capability; discover this symbol independently of the
 * bridge/backbox and node-replay versions. Channels are raw Q8 uint16
 * values in firmware order. Query the selected profile for support. */
#define KIKI_BRIDGE_STRIP_VERSION 1u
#define KIKI_BRIDGE_STRIP_CHANNELS 1536u
#define KIKI_BRIDGE_STRIP_UNCONFIGURED 0u
#define KIKI_BRIDGE_STRIP_LOCAL 1u
#define KIKI_BRIDGE_STRIP_ACCELERATOR 2u
typedef struct kiki_bridge_strip {
	uint32_t struct_size;
	uint32_t interface_version;
	uint64_t sample_time_ns;
	uint32_t model;
	uint32_t chain;
	uint32_t mode;
	uint32_t channel_count;
	uint32_t channel_capacity;
	uint32_t active_fades;
	uint32_t segment_counts[4];
} kiki_bridge_strip_t;
KIKI_API uint32_t KIKI_CALL kiki_bridge_strip_version(void);
/* chain=0..2; capacity is in uint16 elements. Copies all 1536 retained channels,
 * including those outside the currently serviced channel_count prefix.
 * active_fades counts nonzero steps in that prefix. Unconfigured/accelerator
 * modes retain local state without servicing it; accelerator output itself is
 * not modeled. Nominal continuous 20ms service, not measured MCU scheduling.
 * struct_size >= sizeof(kiki_bridge_strip_t); caller size/tail are preserved.
 * BUFFER_TOO_SMALL fills metadata only. Other errors leave outputs unchanged.
 * Live query ownership/lifecycle rules match read_bridge_lighting above.
 * Successful resource resets retain valid raw observations. DMA exhaustion or
 * PIO allocation panic invalidates both strip and backbox observations until
 * full runtime reset; transport reopen does not restore validity. This is a
 * qualification boundary, not a claim that hardware panic is permanent. */
KIKI_API int32_t KIKI_CALL kiki_runtime_read_bridge_strip(
	kiki_runtime_t *runtime, uint32_t chain, uint16_t *channels, size_t capacity,
	kiki_bridge_strip_t *strip);
/* Same shared replay clock and copy-only sampling as sample_bridge. A small
 * buffer does not advance time. This capability also enables feed_bridge
 * commands 29 (3/9 bytes or one-byte GPIO mask/resource reset), 2A (contiguous),
 * 2B (repeated pattern), 2C (nonempty I2S resource control), and 2F
 * (compact), bounded by the 509-byte envelope and 1536-channel allocation.
 * Unsafe malformed spans reject atomically with INVALID_ARGUMENT. Setters for
 * an accelerator-configured chain return NOT_IMPLEMENTED without mutation.
 * A signed-negative one-byte 29 consumes partial reset effects, retaining phase
 * and segment maps. 2C uses payload bit 0 and shares PIO space with strips.
 * A command reaching DMA exhaustion or PIO panic is consumed with OK; subsequent
 * bridge feeds and both bridge samples return NOT_IMPLEMENTED unchanged until
 * context recreation. Recovery timing is unqualified. GPIO masks preserve raw
 * service; this capability exposes neither physical routing nor I2S audio. */
KIKI_API int32_t KIKI_CALL kiki_lighting_replay_sample_bridge_strip(
	kiki_lighting_replay_t *replay, uint64_t time_ns, uint32_t chain,
	uint16_t *channels, size_t capacity, kiki_bridge_strip_t *strip);
/* A long lighting catch-up returns OK with zero lamp/GI counts, the caller's
 * after_sequence, active_fades nonzero, and unchanged arrays. Continue polling;
 * no partial frame is published or acknowledged as the requested time. */
KIKI_API int32_t KIKI_CALL kiki_runtime_read_output_levels(
	kiki_runtime_t *runtime, uint64_t after_sequence,
	uint8_t *lamps, size_t lamp_capacity,
	uint8_t *gi, size_t gi_capacity,
	kiki_output_levels_t *levels);
/* One designated consumer drains driver actuations and advances their timed
 * transitions. Returns at most capacity records; polling consumes them.
 * Continue polling regularly to deliver hold/off transitions, including when
 * no new guest command arrives. Do not race load/start/stop/destroy.
 * Fan records out to host callbacks or cached queries after this single drain;
 * additional consumers would divide the stream. Coil actuations are delivered
 * here, not mirrored by poll_outputs(). */
KIKI_API size_t KIKI_CALL kiki_runtime_poll_coils(
	kiki_runtime_t *runtime, kiki_coil_event_t *events, size_t capacity);
/* Optional, read-only held-button reflex permission. Discover this symbol
 * independently; ABI-v9 engines may omit it. Manual IDs must resolve to a
 * switch and coil on the same qualified plain LPC1313 node. OK writes 0 when
 * disarmed, 1 when armed, 2 while CPU drive owns the output (use native coils).
 * Complex/conditional programs, unsupported
 * nodes and stale/busy snapshots return NOT_IMPLEMENTED without writing output.
 * No guest execution, switch injection, device advance or queue consumption.
 * Serialize load/start/stop/destroy against this call. Permission is a current
 * observation, not a guarantee about a future guest command. */
KIKI_API int32_t KIKI_CALL kiki_runtime_read_switch_rule(
	kiki_runtime_t *runtime, uint32_t switch_id, uint32_t driver_id, uint32_t *armed);
/* Optional host pause. Discover this symbol independently; ABI-v9 engines may
 * omit it. Nonzero `paused` parks guest execution at a slice boundary and
 * freezes the guest monotonic and realtime clocks; zero resumes, and the
 * guest does not see the paused span. Repeated calls with the same state are
 * OK. Spike 2 (ARMHF) only: other platforms return NOT_IMPLEMENTED and keep
 * running. Runtime-owned host timers (node fades, coil expiry, motor ticks)
 * keep host time. Requires RUNNING; stop and destroy end a pause. Serialize
 * load/start/stop/destroy against this call. */
KIKI_API int32_t KIKI_CALL kiki_runtime_set_paused(
	kiki_runtime_t *runtime, uint32_t paused);
/* One designated consumer polls the merged switch/output stream. Records are
 * globally sequenced across its two lock-free producer paths. */
KIKI_API size_t KIKI_CALL kiki_runtime_poll_devbus(
	kiki_runtime_t *runtime, kiki_devbus_event_t *events, size_t capacity);
/* Captures the current channel images plus every observed output shadow.
 * A running guest may update switch levels during the copy. An unreadable
 * guest channel uses the host input model. Callers must not race this
 * query against load/start/stop/destroy. `snapshot->entry_capacity` describes
 * `entries`; total_entries always reports the required count. BUFFER_TOO_SMALL
 * is returned after filling the supplied prefix, allowing the caller to resize
 * and retry. */
KIKI_API int32_t KIKI_CALL kiki_runtime_get_devbus_snapshot(
	const kiki_runtime_t *runtime, kiki_devbus_snapshot_t *snapshot,
	kiki_devbus_event_t *entries);
/* Returns a lock-free, approximate snapshot for the current loaded/run
 * session. Counters reset when load/start resets the device queues; polling
 * never resets them. The call is safe concurrently with the emulation worker
 * and host polling/input threads. As with the other queries, callers must not
 * race it against load/start/stop/destroy. The runtime does not retain `stats`,
 * which must remain valid only for the duration of this call. */
KIKI_API int32_t KIKI_CALL kiki_runtime_get_io_stats(
	const kiki_runtime_t *runtime, kiki_io_stats_t *stats);
/* Switch setters for one runtime must be serialized by one designated host
 * simulation thread. They are allocation-free and use atomic input paths. A live
 * checkpoint may also make them yield while it copies device state. They may
 * run beside the emulation worker and one designated coil-polling thread, but
 * callers must not race them against each other or load/start/stop/destroy. */
KIKI_API int32_t KIKI_CALL kiki_runtime_set_switch(
	kiki_runtime_t *runtime, uint32_t manual_id, int32_t closed);
/* Spike bounded numeric switch transaction. The complete same-node
 * group is validated before mutation, and that node's guest scan cannot observe
 * only a prefix of it. Cross-node groups are rejected because guests scan nodes
 * independently. This is intended for physically simultaneous topology changes,
 * not for replacing ordered switch pulses. */
KIKI_API int32_t KIKI_CALL kiki_runtime_set_switch_batch(
	kiki_runtime_t *runtime, const kiki_switch_state_t *states, size_t count);
/* Queues one host-provided QR payload for the active machine's
 * reader. The runtime copies and validates the payload before returning. A
 * second scan is rejected until the guest consumes the pending one. */
KIKI_API int32_t KIKI_CALL kiki_runtime_queue_qr_scan(
	kiki_runtime_t *runtime, const char *payload_utf8);
/* Replaces the local Insider Connected player identity while the runtime is
 * alive. The next IC request and the next queued nine-digit Insider token use
 * the new values, so a host can switch players without restarting the game.
 * An empty or NULL UUID clears the identity and an empty or NULL name clears
 * the display name; the local IC service then serves its defaults. Rejects
 * non-UTF-8 text, a UUID that is not canonical 8-4-4-4-12 hex, and a name of
 * 128 bytes or more. */
KIKI_API int32_t KIKI_CALL kiki_runtime_set_player_identity(
	kiki_runtime_t *runtime, const char *player_uuid_utf8,
	const char *player_name_utf8);
/* Returns a response snapshot for one numeric switch. It distinguishes host
 * setter calls from transitions serialized into guest node scans using each
 * platform's native input snapshot path. It is safe alongside the emulation
 * worker and the 1 kHz setter, but must not race load/start/stop/destroy. */
KIKI_API int32_t KIKI_CALL kiki_runtime_get_switch_diagnostics(
	const kiki_runtime_t *runtime, uint32_t manual_id,
	kiki_switch_diagnostics_t *diagnostics);
/* String-manual-ID diagnostics getter, mirroring kiki_runtime_set_switch_id so
 * host tools that drive switches by canonical manual ID (numeric or cabinet Cn)
 * can read back the same switch they set without re-deriving the encoded ID. */
KIKI_API int32_t KIKI_CALL kiki_runtime_get_switch_diagnostics_id(
	const kiki_runtime_t *runtime, const char *manual_id_utf8,
	kiki_switch_diagnostics_t *diagnostics);
/* Reserved ABI 9 export. Valid runtime/output arguments return UNSUPPORTED_GUEST.
 * Null arguments or an undersized structure return INVALID_ARGUMENT. The caller's
 * output is unchanged on either result. */
KIKI_API int32_t KIKI_CALL kiki_runtime_get_spike1_motor_diagnostics(
	const kiki_runtime_t *runtime, uint32_t slot_index,
	kiki_spike1_motor_diagnostics_t *diagnostics);
/* Reserved ABI 9 export. Valid arguments return UNSUPPORTED_GUEST. Null arguments,
 * an undersized structure, or a node outside 0..127 return INVALID_ARGUMENT.
 * The caller's output is unchanged on either result. */
KIKI_API int32_t KIKI_CALL kiki_runtime_get_spike1_node_diagnostics(
	const kiki_runtime_t *runtime, uint32_t node,
	kiki_spike1_node_diagnostics_t *diagnostics);
/* String-manual-ID convenience API for tools and cabinet/service switches
 * (for example C9). It shares the setter's single-host-thread requirement.
 * High-frequency callers with numeric IDs should continue using the setter
 * above. */
KIKI_API int32_t KIKI_CALL kiki_runtime_set_switch_id(
	kiki_runtime_t *runtime, const char *manual_id_utf8, int32_t closed);
KIKI_API int32_t KIKI_CALL kiki_runtime_get_audio_info(
	const kiki_runtime_t *runtime, kiki_audio_info_t *info);
KIKI_API size_t KIKI_CALL kiki_runtime_read_audio_s16(
	kiki_runtime_t *runtime, int16_t *interleaved_samples,
	size_t frame_capacity);
KIKI_API int32_t KIKI_CALL kiki_runtime_get_audio_stats(
	const kiki_runtime_t *runtime, kiki_audio_stats_t *stats);
KIKI_API void KIKI_CALL kiki_runtime_flush_audio(kiki_runtime_t *runtime);
KIKI_API int32_t KIKI_CALL kiki_runtime_get_display_count(
	const kiki_runtime_t *runtime, uint32_t *count);
KIKI_API int32_t KIKI_CALL kiki_runtime_get_display_info(
	const kiki_runtime_t *runtime, uint32_t index,
	kiki_display_info_t *info);
/* Copies the newest logical display frame into caller-owned memory, in the
 * pixel format that display reports. The host chooses the presentation
 * destination; no native window, texture, or toolkit object is owned or
 * accepted by the runtime ABI. */
KIKI_API int32_t KIKI_CALL kiki_runtime_read_display_frame(
	kiki_runtime_t *runtime, uint32_t index, uint64_t after_sequence,
	void *destination, size_t capacity, kiki_display_frame_t *frame);
/* The RGB24-only form of the call above. A display published in any other
 * format (such as KIKI_DISPLAY_RGBA32 when KIKI_RUNTIME_FLAG_DISPLAY_RGBA32_BOTTOM_LEFT
 * is set) fails with KIKI_STATUS_INVALID_STATE; it is never converted. */
KIKI_API int32_t KIKI_CALL kiki_runtime_read_display_rgb24(
	kiki_runtime_t *runtime, uint32_t index, uint64_t after_sequence,
	void *destination, size_t capacity, kiki_display_frame_t *frame);
KIKI_API int32_t KIKI_CALL kiki_runtime_get_display_stats(
	const kiki_runtime_t *runtime, uint32_t index,
	kiki_display_stats_t *stats);
/* Reads the latest changed semantic display snapshot. As with RGB24, an OK
 * result whose sequence did not advance means there is no newer snapshot.
 * Unsupported profiles return KIKI_STATUS_UNSUPPORTED_GUEST. */
KIKI_API int32_t KIKI_CALL kiki_runtime_read_display_text(
	kiki_runtime_t *runtime, uint32_t index, uint64_t after_sequence,
	kiki_display_text_frame_t *frame);

/* Zero-copy GPU display sharing (additive, optional).
 *
 * When enabled on primary display 0 after kiki_runtime_start(), Kiki blits
 * rendered frames on GPU directly into a multi-buffered shared D3D11 RGBA8
 * surface ring on Windows and skips PBO/CPU readback. Hosts on platforms or
 * graphics backends without support receive KIKI_STATUS_NOT_IMPLEMENTED and
 * continue using kiki_runtime_read_display_frame(). */
typedef enum {
	KIKI_DISPLAY_SHARE_NONE = 0,
	KIKI_DISPLAY_SHARE_D3D11_SHARED_HANDLE = 1,
	KIKI_DISPLAY_SHARE_D3D11_SRV = 2,
	/* Exports borrowed ID3D12Resource* pointers (always backed by
	 * DXGI_FORMAT_R8G8B8A8_TYPELESS) opened on the host's ID3D12Device.
	 * The host creates its own typed SRV (R8G8B8A8_UNORM_SRGB or
	 * R8G8B8A8_UNORM); producer->consumer completion is gated internally
	 * via an ID3D11Fence before acquire returns a frame. */
	KIKI_DISPLAY_SHARE_D3D12_RESOURCE = 3
} kiki_display_share_kind_t;

enum {
	/* For KIKI_DISPLAY_SHARE_D3D11_SRV, request DXGI_FORMAT_R8G8B8A8_UNORM_SRGB
	 * shader-resource views for hosts that render in a linear color space. For KIKI_DISPLAY_SHARE_D3D12_RESOURCE, backing textures are always
	 * DXGI_FORMAT_R8G8B8A8_TYPELESS and the host chooses its typed SRV format. */
	KIKI_DISPLAY_SHARE_FLAG_SRGB = 1u << 0,
	/* host_graphics_handle is a device child (for example a managed host's native
	 * texture pointer: an ID3D11ShaderResourceView* on D3D11 or an
	 * ID3D12Resource* on D3D12) rather than a raw ID3D11Device* / ID3D12Device*.
	 * Kiki derives the consumer device via GetDevice(). */
	KIKI_DISPLAY_SHARE_FLAG_HOST_HANDLE_IS_DEVICE_CHILD = 1u << 1,
	/* Request bottom-left texture origin (image bottom at row 0), matching
	 * hosts that sample external textures with bottom-left UVs on D3D11 and D3D12.
	 * Leave clear for standard top-left DirectX textures (image top at row 0). */
	KIKI_DISPLAY_SHARE_FLAG_BOTTOM_LEFT_ORIGIN = 1u << 2
};

typedef struct {
	uint32_t struct_size;
	uint32_t display_index;
	uint32_t share_kind;
	uint32_t flags;
	uint32_t width;
	uint32_t height;
	uint32_t slot_count;
	uint32_t origin;
	uint64_t generation;
	/* Borrowed handle/pointer for slot 0 (already initialized to opaque black
	 * and pinned until released via release_slot_mask). Not AddRef'd for the
	 * caller; owned by Kiki until sharing is disabled, replaced, or destroyed. */
	uintptr_t initial_resource;
} kiki_display_shared_info_t;

typedef struct {
	uint32_t struct_size;
	uint32_t display_index;
	uint32_t share_kind;
	uint32_t slot_index;
	uint32_t width;
	uint32_t height;
	uint64_t generation;
	uint64_t sequence;
	uint64_t presented_us;
	/* Borrowed handle/pointer (DXGI HANDLE, ID3D11ShaderResourceView*, or
	 * ID3D12Resource*) owned by Kiki; not AddRef'd for the caller. */
	uintptr_t resource;
} kiki_display_shared_frame_t;

/* Enables or replaces shared GPU display output for display 0 (primary) or
 * display 1 (GL-backed secondary display; node-LCD secondary displays return
 * KIKI_STATUS_NOT_IMPLEMENTED and continue using CPU frames).
 *
 * Ownership & GPU lifetime contract:
 * - Returned initial_resource and frame_out->resource pointers are borrowed
 *   from the active shared ring (Kiki retains ownership; callers must NOT
 *   Release()/CloseHandle() them).
 * - A pinned slot (slot 0 from enable, or any slot returned by acquire) may
 *   only be released via release_slot_mask after all consumer GPU work
 *   referencing that slot has completed.
 * - Before calling kiki_runtime_disable_display_sharing(), replacing sharing
 *   with another kiki_runtime_enable_display_sharing(), or destroying the
 *   runtime, the host must serialize with acquire calls and confirm all
 *   consumer GPU work referencing borrowed resources has completed. */
KIKI_API int32_t KIKI_CALL kiki_runtime_enable_display_sharing(
	kiki_runtime_t *runtime, uint32_t index, uint32_t share_kind,
	uint32_t flags, uintptr_t host_graphics_handle,
	kiki_display_shared_info_t *info_out);
/* Releases any previously pinned slots whose bit is set in release_slot_mask
 * (bit i = slot i; UINT32_MAX releases all prior slots except the newly
 * acquired slot, or except the last acquired slot when no newer frame is
 * ready), then acquires the newest GPU-completed shared frame (> after_sequence)
 * and pins its slot until later released. Must be serialized with disable,
 * replacement, and runtime destroy. */
KIKI_API int32_t KIKI_CALL kiki_runtime_acquire_shared_display_frame(
	kiki_runtime_t *runtime, uint32_t index, uint64_t after_sequence,
	uint32_t release_slot_mask, kiki_display_shared_frame_t *frame_out);
/* Disables shared GPU display output and releases Kiki's references to the
 * shared surfaces. Callers must confirm all consumer GPU work referencing
 * borrowed resources has completed before calling this function. */
KIKI_API int32_t KIKI_CALL kiki_runtime_disable_display_sharing(
	kiki_runtime_t *runtime, uint32_t index);

KIKI_API int32_t KIKI_CALL kiki_runtime_get_video_stats(
	const kiki_runtime_t *runtime, kiki_video_stats_t *stats);

#ifdef __cplusplus
}
#endif

#endif
