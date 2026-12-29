#ifndef KIKI_RUNTIME_INTERNAL_H
#define KIKI_RUNTIME_INTERNAL_H

/* Shared by the runtime and linked machine implementations only. */
#include "api/kiki_runtime.h"
#include "api/kiki_runtime_platform.h"
#include <kiki/kiki_game_formats.h>
#include "api/kiki_runtime_control.h"
#include "api/kiki_audio_ring.h"
#include "platforms/spike/audio_gain.h"
#include "api/kiki_coil_ring.h"
#include "api/kiki_bridge_lighting.h"
#include "api/kiki_conagent.h"
#include "api/kiki_scan_request.h"
#include "api/kiki_display_frame.h"
#include "api/kiki_node_lcd_display.h"
#include "api/kiki_node_lcd_bank.h"
#include "api/kiki_devbus.h"
#include "nodebus/devbus_driver_op.h"
#include "api/kiki_guest_resource.h"
#ifndef KIKI_MACHINE_ONLY
#include "api/kiki_node_bridge.h"
#endif
#include "api/kiki_output_ring.h"
#include "api/kiki_output_levels_reader.h"
#include "api/kiki_runtime_profile.h"
#include "api/kiki_runtime_discovery.h"
#include "api/kiki_runtime_game_path.h"
#include "api/kiki_runtime_display_text_profile.h"
#include "api/kiki_runtime_display_text_equal.h"
#include "api/kiki_runtime_worker.h"
#include "api/kiki_diagnostic_recorder.h"
#ifndef KIKI_MACHINE_ONLY
#include "platforms/spike2/api/kiki_runtime_spike2.h"
#include "platforms/spike2/cabinet_audio.h"
#endif
#include "api/kiki_start_diagnostics.h"
#include "api/kiki_event_queue_diagnostics.h"
#include "api/kiki_startup.h"
#include "api/kiki_profile_probes.h"
#include "control/kiki_control_server.h"

#include "guest/guest_mem_cpu.h"
#include "host/utf8_path.h"
#ifndef KIKI_MACHINE_ONLY
#include "emu/arm32_process_cpu.h"
#include "emu/arm32_address_space.h"
#endif
#include "host/host_archive.h"
#include "host/host_fs.h"
#include "host/run_log.h"
#include "host/led_record.h"
#include "host/host_thread.h"
#include "host/sha256.h"
#ifndef KIKI_MACHINE_ONLY
#include "kernel/arm32_linux_cpu.h"
#endif
#include "kernel/guest_vfs.h"
#include "platforms/spike/kernel/spike2_i2c.h"
#ifndef KIKI_MACHINE_ONLY
#include "platforms/spike/kernel/spike2_input.h"
#endif
#include "platforms/spike/kernel/nodebus_output.h"
#ifndef KIKI_MACHINE_ONLY
#include "platforms/spike2/kernel/spike2_patches.h"
#include "platforms/spike2/kernel/spike2_spi.h"
#include "platforms/spike2/kernel/spike2_uart.h"
#endif
#ifndef KIKI_MACHINE_ONLY
#include "loader/elf32_loader_cpu.h"
#endif
#include "graphics/kiki_gl_renderer.h"
#include "graphics/kiki_display_d3d11.h"
#include "video/kiki_video_decoder.h"
#include "ic_server/kiki_ic_service.h"

#include <ctype.h>
#include <errno.h>
#include <stdarg.h>
#include <stdio.h>
#include <stdatomic.h>
#include <stdlib.h>
#include <string.h>
#include <time.h>
#ifndef KIKI_ENABLE_DYNARMIC
#define KIKI_ENABLE_DYNARMIC 0
#endif
#if KIKI_ENABLE_DYNARMIC
#include "cpu/cpu_dynarmic.h"
#endif

#define fprintf(stream, ...) \
	kiki_run_log_fprintf((stream), "runtime.log", __VA_ARGS__)
#define EEPROM_LOG(stream, ...) \
	kiki_run_log_fprintf((stream), "shim_game.log", __VA_ARGS__)

#if defined(_MSC_VER)
#define KIKI_THREAD_LOCAL __declspec(thread)
#else
#define KIKI_THREAD_LOCAL _Thread_local
#endif

#define KIKI_PATH_CAPACITY 2048
#define KIKI_ERROR_CAPACITY 512
#define KIKI_PLAYER_UUID_CAPACITY 64
#define KIKI_PLAYER_NAME_CAPACITY 128
#define KIKI_INTERPRETER_BASE 0x10000000u
#define KIKI_STACK_BASE ARM32_PROCESS_STACK_BASE
#define KIKI_STACK_SIZE ARM32_PROCESS_STACK_SIZE
/* Worker pthread RLIMIT_STACK: 1 MiB leaves >45x headroom above observed
 * ~22 KiB peak worker depth while cutting eager per-thread Windows commit. */
#define KIKI_WORKER_STACK_LIMIT 0x00100000u
#define KIKI_HEAP_SIZE 0x0c000000u
#define KIKI_PAGE_SIZE 0x00001000u
#define KIKI_COIL_EXPIRY_CAPACITY 64u
#define KIKI_CONTROL_SWITCH_CAPACITY 512u
#define KIKI_IC_EVENT_RING_CAPACITY 32u

_Static_assert(
	KIKI_RUNTIME_WORKER_ERROR_CAPACITY == KIKI_ERROR_CAPACITY,
	"worker and runtime error capacities must match");

enum {
	KIKI_SWITCH_OWNER_EMBEDDER = 0,
	KIKI_SWITCH_OWNER_ACQUIRING = 1,
	KIKI_SWITCH_OWNER_ATTACHMENT = 2,
	KIKI_SWITCH_OWNER_RELEASING = 3,
};

enum {
	KIKI_QR_GUEST_NOTIFICATION_NONE = 0,
	KIKI_QR_GUEST_NOTIFICATION_ARM_REQUIRED = 1,
	KIKI_QR_GUEST_NOTIFICATION_ARMED = 2,
	KIKI_QR_GUEST_NOTIFICATION_CLEAR_REQUIRED = 3,
};

typedef struct {
	atomic_uint_least64_t embedder_generation;
	atomic_int embedder_closed;
	uint64_t takeover_cutoff;
	uint8_t takeover_closed;
	uint8_t attachment_closed;
	uint8_t takeover_valid;
	uint8_t attachment_dirty;
} kiki_control_switch_t;

typedef struct {
	atomic_uint_least64_t published_sequence;
	kiki_ic_event_t event;
} kiki_ic_event_slot_t;

#ifndef KIKI_MACHINE_ONLY
_Static_assert(
	KIKI_DISPLAY_TEXT_ITEM_CAPACITY ==
		ARM32_LINUX_DISPLAY_TEXT_ITEM_CAPACITY,
	"semantic display item capacities must match");
_Static_assert(
	KIKI_DISPLAY_TEXT_NAME_CAPACITY ==
		ARM32_LINUX_DISPLAY_TEXT_NAME_CAPACITY,
	"semantic display name capacities must match");
_Static_assert(
	KIKI_DISPLAY_TEXT_VALUE_CAPACITY ==
		ARM32_LINUX_DISPLAY_TEXT_VALUE_CAPACITY,
	"semantic display value capacities must match");
_Static_assert(
	KIKI_GUEST_TRACE_POINT_CAPACITY ==
		ARM32_LINUX_GUEST_TRACE_POINT_CAPACITY,
	"guest trace point capacities must match");
_Static_assert(
	KIKI_GUEST_TRACE_EVENT_CAPACITY ==
		ARM32_LINUX_GUEST_TRACE_EVENT_CAPACITY,
	"guest trace event capacities must match");
_Static_assert(
	KIKI_NODE_RESPONSE_BODY_CAPACITY ==
		SPIKE2_UART_NODE_RESPONSE_BODY_CAPACITY,
	"custom node response body capacities must match");
#endif
_Static_assert(
	sizeof(kiki_node_board_config_t) == 80u,
	"custom node-board config ABI layout changed");
_Static_assert(
	sizeof(kiki_node_response_rule_t) == 88u,
	"custom node response rule ABI layout changed");
_Static_assert(
	sizeof(kiki_node_response_t) == 88u,
	"custom node response snapshot ABI layout changed");
_Static_assert(
	sizeof(kiki_node_request_t) == 64u,
	"custom node request ABI layout changed");
_Static_assert(
	sizeof(kiki_node_io_stats_t) == 56u,
	"custom node I/O stats ABI layout changed");
_Static_assert(
	KIKI_RUNTIME_PLATFORM_UNKNOWN == 0 &&
	KIKI_RUNTIME_PLATFORM_SPIKE2_ARMHF == 1 &&

	KIKI_RUNTIME_PLATFORM_SPIKE1_ARMEL == 3,
	"public runtime platform values changed");
_Static_assert(
	KIKI_RUNTIME_PROFILE_ID_CAPACITY == 128u &&
	offsetof(kiki_runtime_descriptor_t, abi_magic) == 4u &&
	offsetof(kiki_runtime_descriptor_t, runtime_instance_id) == 8u &&
	offsetof(kiki_runtime_descriptor_t, session_generation) == 16u &&
	offsetof(kiki_runtime_descriptor_t, abi_version) == 24u &&
	offsetof(kiki_runtime_descriptor_t, descriptor_version) == 28u &&
	offsetof(kiki_runtime_descriptor_t, profile_id_utf8) == 40u &&
	KIKI_RUNTIME_DESCRIPTOR_V2_SIZE == 168u &&
	sizeof(kiki_runtime_descriptor_t) == 168u,
	"runtime descriptor v2 ABI layout changed");
_Static_assert(
	KIKI_RUNTIME_ABI_VERSION == 1u &&
	KIKI_RUNTIME_ABI_MAGIC != KIKI_RUNTIME_ABI_VERSION &&
	offsetof(kiki_runtime_config_t, abi_magic) == 4u &&
	offsetof(kiki_runtime_config_t, profile_id_utf8) == 8u &&
	offsetof(kiki_runtime_config_t, flags) == 8u + sizeof(void *) &&
	offsetof(kiki_runtime_config_t, abi_version) == 12u + sizeof(void *) &&
	offsetof(kiki_runtime_config_t, game_path_utf8) == 16u + sizeof(void *) &&
	offsetof(kiki_runtime_config_t, control_port) ==
		offsetof(kiki_runtime_config_t, optional_node_feature_overrides) + 8u &&
	sizeof(kiki_runtime_config_t) == KIKI_SPIKE_CONFIG_SIZE,
	"internal Spike configuration layout changed");
#ifndef KIKI_MACHINE_ONLY
_Static_assert(
	KIKI_SWITCH_BATCH_MAX <= SPIKE2_INPUT_BATCH_MAX,
	"public switch batch exceeds the input device capacity");
#endif
_Static_assert(
	KIKI_RUNTIME_OPTIONAL_FEATURE_TOPPER ==
		(UINT64_C(1) <<
		 (NODEBUS_OPTIONAL_FEATURE_TOPPER - 1)),
	"public optional-feature bit no longer matches the machine profile");

typedef struct {
	uint32_t manual_id;
	uint32_t value;
	uint64_t due_ms;
	uint8_t occupied;
	uint8_t active;
} kiki_coil_expiry_t;

struct kiki_machine_ops;
struct kiki_machine_state;

struct kiki_runtime {
	const struct kiki_machine_ops *machine;
	struct kiki_machine_state *machine_state;

	uint64_t instance_id;
	uint64_t session_generation;
    host_mutex_t startup_mutex;
    host_mutex_t display_share_mutex;
    kiki_startup_observer_t startup;
    machine_startup_profile_t startup_profile;
    machine_event_queue_profile_t startup_queue;
	atomic_int state;
	atomic_uint_least64_t boot_clock_offset_ns;
	atomic_int boot_ff_disarm_requested;
	char game_path[KIKI_PATH_CAPACITY];
	char game_root_path[KIKI_PATH_CAPACITY];
	char guest_game_path[KIKI_PATH_CAPACITY];
	char sysroot_path[KIKI_PATH_CAPACITY];
	char state_path[KIKI_PATH_CAPACITY];
	char profile_id[KIKI_PATH_CAPACITY];
	kiki_runtime_discovery_t discovery;
	char game_sha256[65];
	char player1_uuid[KIKI_PLAYER_UUID_CAPACITY];
	char player1_name[KIKI_PLAYER_NAME_CAPACITY];
	uint64_t optional_node_features;
	uint8_t qr_scan[KIKI_QR_SCAN_PAYLOAD_CAPACITY];
	uint16_t qr_scan_length;
	uint16_t qr_scan_consumed;
	uint8_t qr_scan_status;
	uint8_t qr_scan_announced;
	uint8_t qr_scan_chunks_complete;
	uint64_t qr_scan_sequence;
	uint64_t qr_scan_completed_sequence;
	/* Ephemeral attribution only. Never checkpoint or restore a web login. */
	char qr_linked_uuid[KIKI_PLAYER_UUID_CAPACITY];
	atomic_uint qr_guest_notification_state;
	atomic_uint qr_guest_notification_failures;
	FILE *game_file;
	/* The pinned executable's bytes within game_file: the whole file, or the
	 * game member of a ROM set. */
	kiki_host_fs_extent_t game_extent;
	/* game_path or sysroot_path names a stored Spike 2 ROM-set archive rather
	 * than an executable or a directory (see kiki_runtime_config_t). */
	int game_rom_set;
	int sysroot_rom_set;
	char machine_hostname[65];
	uint16_t control_port;
	char control_bind_address[16];
	char run_dir[4096];
	uint32_t run_log_acquired;
	struct kiki_control_server *control_server;
	atomic_uint switch_input_owner;
	atomic_uint active_embedder_setters;
	atomic_uint release_waiting_setters;
	atomic_uint release_in_progress;
	atomic_uint_least64_t embedder_switch_generation;
	kiki_control_switch_t control_switches[KIKI_CONTROL_SWITCH_CAPACITY];
	atomic_uint_least64_t ic_event_sequence;
	kiki_ic_event_slot_t ic_events[KIKI_IC_EVENT_RING_CAPACITY];
	const machine_profile_t *profile;
	kiki_runtime_platform_t platform;
	kiki_host_fs_root_t game_root_fs;
	kiki_host_fs_root_t sysroot_fs;
	kiki_host_fs_root_t state_fs;
	kiki_host_fs_lock_t state_lock;
	char error[KIKI_ERROR_CAPACITY];
	char first_error[KIKI_ERROR_CAPACITY];
	kiki_diagnostic_recorder_t *diagnostic_recorder;
	int diagnostics_finished;
	kiki_cpu_domain_t *cpu_domain;
	kiki_cpu_t *cpu;
	const kiki_cpu_backend_t *selected_cpu_backend;
	const kiki_cpu_backend_t *active_cpu_backend;
	int cpu_backend_frozen;
	guest_mem_t game_memory;
	guest_mem_t interpreter_memory;
	guest_mem_t stack_memory;
#ifndef KIKI_MACHINE_ONLY
	elf32_image_t image;
	elf32_image_t interpreter;
	arm32_process_start_t start;
	arm32_linux_t linux;
#endif
	int i2c_persistence_fallback_logged;
	kiki_conagent_t conagent;
	kiki_ic_profile_cache_t *ic_profile_cache;
	kiki_runtime_worker_context_t worker_context;
	host_thread_t *worker;
	/* Polls the host login request file (api/kiki_scan_request.h); NULL
	 * when the profile has no QR reader or the runtime has no state root. */
	host_thread_t *scan_request_worker;
	host_mutex_t mutex;
	host_cond_t query_idle;
	int mutex_initialized;
	int query_sync_initialized;
	int execution_queries_closing;
	uint32_t active_execution_queries;
	atomic_uint device_checkpointing;
	atomic_uint active_device_users;
	int stop_requested;
	/* Host power-off intent leaves guest/device scheduling alive for NVRAM. */
	int power_off_requested;
	int guest_exit_valid;
	int32_t guest_exit_status;
	uint32_t guest_exit_tid;
	uint32_t guest_exit_group;
	uint32_t guest_process_exit;
	uint64_t guest_exit_sequence;
	uint64_t guest_exit_pc;
	kiki_output_ring_t outputs;
	kiki_output_levels_reader_t output_levels_reader;
	kiki_coil_ring_t coil_outputs;
	kiki_audio_ring_t audio_outputs;
	spike_audio_gain_t audio_gain;
	/* Spike 2 cabinet speaker stream, mixed into the backbox stream. */
#ifndef KIKI_MACHINE_ONLY
	spike_cabinet_audio_t cabinet_audio;
#endif
	kiki_display_frame_store_t display_frames;
	/* A Spike 2 title's profile-declared second framebuffer display
	 * (machine_secondary_display_t), fed by the renderer's secondary presents. */
	kiki_display_frame_store_t secondary_frames;
	int secondary_display_available;
	uint8_t secondary_first_logged;
	/* A Spike 2 title's profile-declared primary panel
	 * (machine_primary_display_t): display 0 and the render target take its
	 * size, and a 180-degree panel mount is undone during RGBA->RGB24 capture. */
	uint32_t primary_display_width;
	uint32_t primary_display_height;
	uint8_t primary_display_override;
	uint16_t primary_rotation_degrees;
	kiki_display_frame_write_t primary_display_write;
	kiki_display_frame_write_t secondary_display_write;
	uint8_t display_rgba32_bottom_left;
	kiki_node_lcd_display_t node_lcd_display;
	int node_lcd_display_available;
	kiki_node_lcd_bank_t *node_lcd_bank; /* KIKI_NODE_LCD_BANK, else NULL */
	struct runtime_node_lcd_log {
		uint32_t frame; uint8_t brightness; uint8_t seen;
		uint64_t window_ns, bright_ns; uint32_t in_window, suppressed;
		uint32_t last_suppressed;
	} node_lcd_log[4]; /* KIKI_LOG_NODE_LCD per-panel rate limiter */
	kiki_devbus_t *devbus;
#define KIKI_RUNTIME_SHARED_DISPLAY_CAPACITY 2u
	atomic_uint_least64_t display_generation[KIKI_RUNTIME_SHARED_DISPLAY_CAPACITY];
	kiki_display_text_frame_t display_text_frame;
	uint64_t display_text_generation;
	uint64_t display_text_sequence;
	int display_text_supported;
	uint32_t flags;
	kiki_video_manager_t *video_manager;
	kiki_gl_renderer_t *gl_renderer;
	kiki_display_d3d11_t *display_shared[KIKI_RUNTIME_SHARED_DISPLAY_CAPACITY];
	int gl_renderer_started;
	kiki_coil_expiry_t coil_expiries[KIKI_COIL_EXPIRY_CAPACITY];
	size_t active_coil_expiry_count;
	uint64_t next_coil_delivery_sequence;
	nodebus_output_sink_t output_sink;
#ifndef KIKI_MACHINE_ONLY
	kiki_node_bridge_t *node_bridge;
#endif
	uint8_t uart_reply_trace_enabled;
	uint8_t uart_reply_trace_node;
	uint8_t uart_reply_trace_command;
	uint8_t uart_read_trace_enabled;
	uint32_t uart_read_trace_requested_length_min;
	uint32_t uart_read_trace_requested_length_max;
	uint8_t uart_read_trace_destination_enabled;
	uint32_t uart_read_trace_destination_address;
	uint8_t guest_trace_enable_on_start;
	uint32_t guest_trace_point_mask;
#ifndef KIKI_MACHINE_ONLY
	spike2_input_t inputs;
	kiki_runtime_spike2_feedback_t driver_feedback;
	spike2_uart_t uart;
	spike2_spi_t spi;
	struct eeprom_writer *eeprom_writer;
#endif
	spike2_i2c_t i2c;
	uint8_t log_nodebus;
	uint8_t boot_present_trace;
};

#ifndef KIKI_MACHINE_ONLY
struct kiki_runtime_checkpoint {
	spike_audio_gain_snapshot_t audio_gain;
	uint32_t checkpoint_version;
	uint32_t capability_flags;
	uint32_t platform;
	uint64_t runtime_instance_id;
	uint64_t session_generation;
	char profile_id[KIKI_CHECKPOINT_PROFILE_ID_CAPACITY];
	arm32_linux_checkpoint_t *arm32;
	spike2_input_t inputs;
	nodebus_output_sink_t output_sink;
	spike2_uart_t uart;
	spike2_spi_t spi;
	spike2_i2c_t i2c;
	uint64_t captured_at_ns;
	kiki_conagent_t conagent;
	uint8_t qr_scan[KIKI_QR_SCAN_PAYLOAD_CAPACITY];
	uint16_t qr_scan_length;
	uint16_t qr_scan_consumed;
	uint8_t qr_scan_status;
	uint8_t qr_scan_announced;
	uint8_t qr_scan_chunks_complete;
	kiki_output_ring_t outputs;
	kiki_coil_ring_t coil_outputs;
	kiki_devbus_checkpoint_t *devbus;
	kiki_coil_expiry_t coil_expiries[KIKI_COIL_EXPIRY_CAPACITY];
	size_t active_coil_expiry_count;
	uint64_t next_coil_delivery_sequence;
	uint64_t captured_at_ms;
	uint64_t captured_host_ms;
	uint64_t payload_bytes;
};
#endif

/* Session services used by platform workers. */
void runtime_initialize_outputs(kiki_runtime_t *runtime);
void runtime_reset_outputs(kiki_runtime_t *runtime);
int runtime_ensure_state_directory(kiki_runtime_t *runtime, const char *relative);
int runtime_worker_running(kiki_runtime_t *runtime);
int runtime_worker_delay(kiki_runtime_t *runtime, unsigned milliseconds);
void runtime_refresh_logging_flags(kiki_runtime_t *runtime);
void runtime_reset_display(kiki_runtime_t *runtime);
uintptr_t runtime_display_text_frame_boundary_va(
	const kiki_runtime_t *runtime);
int runtime_has_display_text_profile(const kiki_runtime_t *runtime);
int32_t prepare_runtime_state(kiki_runtime_t *runtime);
spike2_i2c_persistence_t runtime_i2c_persistence(
	kiki_runtime_t *runtime);
int runtime_nodebus_contract_legacy(void);
uint64_t runtime_uart_monotonic_ns(void *user);
int runtime_read_guest_memory(
	void *user, uint64_t address, void *destination, size_t length);
int runtime_read_guest_memory_synchronized(
	void *user, uint64_t address, void *destination, size_t length);
int runtime_write_guest_memory(
	void *user, uint64_t address, const void *source, size_t length);
int runtime_read_guest_memory_direct(
	void *user, uint64_t address, void *destination, size_t length);

int runtime_write_mixer(void *user, const kiki_audio_mixer_command_t *command);
size_t runtime_write_pcm(
	void *user, const int16_t *interleaved_samples, size_t frame_count);
void runtime_pcm_sink_state(
	void *user, size_t *pending_frames, uint64_t *underrun_frames);
uint64_t runtime_feedback_clock(void *user);
static inline uint64_t runtime_device_now_ns(const kiki_runtime_t *runtime)
{
	uint64_t now_ns = host_now_ns();
	if (!runtime)
		return now_ns;
	uint64_t offset_ns = atomic_load_explicit(
		(atomic_uint_least64_t *)&runtime->boot_clock_offset_ns,
		memory_order_acquire);
	return now_ns > UINT64_MAX - offset_ns ? UINT64_MAX : now_ns + offset_ns;
}

static inline uint64_t runtime_device_now_ms(const kiki_runtime_t *runtime)
{
	uint64_t now_ms = host_now_ms();
	if (!runtime)
		return now_ms;
	uint64_t offset_ms = atomic_load_explicit(
		(atomic_uint_least64_t *)&runtime->boot_clock_offset_ns,
		memory_order_acquire) / UINT64_C(1000000);
	return now_ms > UINT64_MAX - offset_ms ? UINT64_MAX : now_ms + offset_ms;
}
void runtime_publish_display_text(
	void *user, const kiki_linux_display_text_frame_t *observed);
void runtime_install_devbus_observers(kiki_runtime_t *runtime);

int runtime_submit_gl(
	void *user, const uint8_t *commands, size_t command_bytes,
	uint8_t **response, size_t *response_bytes);
int runtime_submit_video(
	void *user, const uint8_t *request, size_t request_bytes);
int runtime_exchange_video(
	void *user, const uint8_t *request, size_t request_bytes,
	uint8_t **response, size_t *response_bytes);
#ifndef KIKI_MACHINE_ONLY
int runtime_observe_qr_pending(void *user, uint16_t *length, uint8_t *status);
size_t runtime_observe_qr_chunk(void *user, uint16_t offset, uint8_t requested,
	uint8_t *destination, size_t capacity);

int runtime_node_lcd_log_enabled(void);
void runtime_publish_spike2_switch_change(
	kiki_runtime_t *runtime, uint8_t channel, uint8_t bit_index, int closed,
	uint64_t now_ms);
int runtime_driver_observer(
	uint8_t slot, uint8_t index, const machine_driver_t *driver,
	uint8_t level, uint16_t duration_ms, const char *source, void *user);
int runtime_initialize_spike2_devices(
	kiki_runtime_t *runtime, int report_feedback_diagnostics);
void runtime_reset_spike2_devices(kiki_runtime_t *runtime);
#endif
void runtime_lock(kiki_runtime_t *runtime);
void runtime_unlock(kiki_runtime_t *runtime);
void runtime_drain_execution_queries(kiki_runtime_t *runtime);
kiki_runtime_state_t read_state_locked(const kiki_runtime_t *runtime);
void set_state_locked(
	kiki_runtime_t *runtime, kiki_runtime_state_t state);
int runtime_ic_http_exchange(
	void *user, const char *method, const char *url,
	const uint8_t *body, size_t body_bytes,
	int32_t *status, char content_type[128],
	uint8_t **response, size_t *response_bytes);
int runtime_conagent_exchange(
	void *user, const uint8_t *request, size_t request_bytes,
	uint8_t **response, size_t *response_bytes);
int32_t kiki_internal_fail(kiki_runtime_t *runtime, int32_t status, const char *message);
void runtime_clear_qr_scan_locked(kiki_runtime_t *runtime);
int runtime_qr_pending(void *user, uint16_t *length, uint8_t *status);
size_t runtime_qr_chunk(void *user, uint16_t offset, uint8_t requested,
	uint8_t *destination, size_t capacity);
int runtime_init_sysroot(
	const kiki_runtime_t *runtime, kiki_host_fs_root_t *root);
void runtime_powerdist_firmware_digest(
	kiki_runtime_t *runtime, char digest[KIKI_SHA256_HEX_CAPACITY]);
void runtime_destroy_cpu(kiki_runtime_t *runtime);
kiki_cpu_status_t runtime_create_cpu(kiki_runtime_t *runtime,
                                           kiki_cpu_model_t model,
                                           uint32_t domain_flags);
void teardown_execution(kiki_runtime_t *runtime);

void runtime_prepare_worker(
	kiki_runtime_t *runtime, void *kernel, uint64_t entry);
void runtime_shim_log_always(const char *format, ...);

int runtime_begin_execution_query(kiki_runtime_t *runtime, int *lease_started);
void runtime_end_execution_query(kiki_runtime_t *runtime, int lease_started);
void runtime_devbus_switch(
	const machine_switch_t *sw, int closed, const char *source, void *user);
uint64_t runtime_take_present(kiki_runtime_t *runtime, int *trace);
void runtime_join_and_flush(kiki_runtime_t *runtime, host_thread_t *worker);
void runtime_format_encoded_manual_id(
	uint32_t manual_id, char *text, size_t capacity);
void publish_guest_memory_region(
	kiki_runtime_guest_memory_region_t *destination, uint64_t base,
	uint64_t size, uint64_t present_bytes, uint64_t backing_offset,
	uint32_t protection, uint32_t kind, uint32_t flags);

#include "api/kiki_machine.h"

#endif
