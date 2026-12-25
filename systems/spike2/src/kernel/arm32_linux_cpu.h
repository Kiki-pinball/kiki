#ifndef KIKI_EMU_ARM32_LINUX_CPU_H
#define KIKI_EMU_ARM32_LINUX_CPU_H

#include <stddef.h>
#include <stdint.h>
#include <stdio.h>
#include "platforms/spike/guest/audio_control.h"

#include "cpu/cpu.h"
#include "guest/guest_mem_cpu.h"
#include "host/host_fs.h"
#include "kernel/linux_display_text.h"

#ifdef __cplusplus
extern "C" {
#endif

struct spike2_uart;
struct nodebus_bridge_lamp;
struct spike2_uart_driver_command_diagnostics;
struct spike2_uart_input_response_diagnostics;
struct spike2_uart_read_provenance_diagnostics;
struct spike2_spi;
struct spike2_i2c;

#define ARM32_LINUX_STARTUP_POINT_COUNT 5u
enum { ARM32_STARTUP_HOOK_FAILURE = 5, ARM32_STARTUP_RESTORE = 6,
       ARM32_STARTUP_READ_FAILURE = 7 };
typedef int (*arm32_linux_startup_read_fn)(void *, uint32_t, void *, size_t);
/* Called from exact code hooks, or restore before children resume. Never call
 * a kernel/public snapshot API recursively; use only the supplied reader. */
typedef void (*arm32_linux_startup_event_fn)(void *, unsigned, uint32_t,
    uint32_t, uint32_t, arm32_linux_startup_read_fn, void *);

typedef size_t (*arm32_linux_pcm_write_t)(
	void *user, const int16_t *interleaved_samples, size_t frame_count);

#define ARM32_LINUX_VIDEO_SUBMISSION_MAX (5u * 1024u * 1024u)

/* The request pointer is a host copy valid only for the callback duration.
 * Implementations must enqueue compressed data and return promptly; decoding
 * while the guest cooperative execution lock is held is forbidden. */
typedef int (*arm32_linux_video_submit_t)(
	void *user, const uint8_t *request, size_t request_bytes);
/* Synchronous video exchange for the frame acquire/release/reset operations.
 * The kernel releases the guest execution lock for the call. The callback
 * must initialize both response outputs; a non-NULL response uses
 * malloc-compatible storage and its ownership transfers to the synthetic fd. */
typedef int (*arm32_linux_video_exchange_t)(
	void *user, const uint8_t *request, size_t request_bytes,
	uint8_t **response, size_t *response_bytes);

#define ARM32_LINUX_GL_SUBMISSION_MAX (64u * 1024u * 1024u)
#define ARM32_LINUX_GL_RESPONSE_MAX (64u * 1024u * 1024u)

/* The callback takes the malloc-owned command buffer even on failure.
 * It must initialize both response outputs.
 * Any non-NULL response must use malloc-compatible storage; ownership transfers
 * to the synthetic fd, including when the callback reports failure. */
typedef int (*arm32_linux_gl_submit_t)(
	void *user, uint8_t *commands, size_t command_bytes,
	uint8_t **response, size_t *response_bytes);
typedef int (*arm32_linux_http_exchange_t)(
	void *user, const char *method, const char *url,
	const uint8_t *body, size_t body_bytes,
	int32_t *status, char content_type[128],
	uint8_t **response, size_t *response_bytes);
typedef int (*arm32_linux_local_service_exchange_t)(
	void *user, const uint8_t *request, size_t request_bytes,
	uint8_t **response, size_t *response_bytes);

#define ARM32_LINUX_DISPLAY_TEXT_ITEM_CAPACITY \
	KIKI_LINUX_DISPLAY_TEXT_ITEM_CAPACITY
#define ARM32_LINUX_DISPLAY_TEXT_NAME_CAPACITY \
	KIKI_LINUX_DISPLAY_TEXT_NAME_CAPACITY
#define ARM32_LINUX_DISPLAY_TEXT_VALUE_CAPACITY \
	KIKI_LINUX_DISPLAY_TEXT_VALUE_CAPACITY
#define ARM32_LINUX_RADIUM_RENDER_SIGNATURE_SIZE \
	KIKI_LINUX_RADIUM_RENDER_SIGNATURE_SIZE
#define ARM32_LINUX_DISPLAY_TEXT_SOURCE_RADIUM \
	KIKI_LINUX_DISPLAY_TEXT_SOURCE_RADIUM
#define ARM32_LINUX_DISPLAY_TEXT_ITEM_RENDERED \
	KIKI_LINUX_DISPLAY_TEXT_ITEM_RENDERED
#define ARM32_LINUX_DISPLAY_TEXT_ITEM_NAME_TRUNCATED \
	KIKI_LINUX_DISPLAY_TEXT_ITEM_NAME_TRUNCATED
#define ARM32_LINUX_DISPLAY_TEXT_ITEM_VALUE_TRUNCATED \
	KIKI_LINUX_DISPLAY_TEXT_ITEM_VALUE_TRUNCATED
#define ARM32_LINUX_DISPLAY_TEXT_FRAME_OVERFLOW \
	KIKI_LINUX_DISPLAY_TEXT_FRAME_OVERFLOW
#define ARM32_LINUX_GUEST_TRACE_POINT_CAPACITY 8u
#define ARM32_LINUX_GUEST_TRACE_EVENT_CAPACITY 256u
#define ARM32_LINUX_GUEST_TRACE_REGISTER_COUNT 6u
#define ARM32_LINUX_SWITCH_CHANNEL_ALIAS_CAPACITY 32u

typedef kiki_linux_display_text_item_t arm32_linux_display_text_item_t;
typedef kiki_linux_display_text_frame_t arm32_linux_display_text_frame_t;
typedef kiki_linux_display_text_publish_t arm32_linux_display_text_publish_t;

typedef struct {
	const guest_mem_t *memory;
	uint32_t protection;
} arm32_linux_region_t;

typedef struct {
	uint64_t base;
	uint64_t size;
	uint64_t present_bytes;
	uint64_t backing_offset;
	uint32_t protection;
	uint32_t kind;
	uint32_t flags;
} arm32_linux_memory_region_t;

#define ARM32_LINUX_MEMORY_REGION_IMAGE 1u
#define ARM32_LINUX_MEMORY_REGION_INTERPRETER 2u
#define ARM32_LINUX_MEMORY_REGION_STACK 3u
#define ARM32_LINUX_MEMORY_REGION_HEAP 4u
#define ARM32_LINUX_MEMORY_REGION_MMAP 5u
#define ARM32_LINUX_MEMORY_REGION_RUNTIME 6u
#define ARM32_LINUX_MEMORY_REGION_FILE_BACKED (1u << 0)
#define ARM32_LINUX_MEMORY_REGION_SHARED (1u << 1)

typedef struct {
	const char *sysroot_path;
	const char *game_root_path;
	/* Complete materialized writable view for mutable guest paths. This is not
	 * an OverlayFS upper and no missing lower object is copied up. Game and
	 * sysroot paths remain read-only. May be empty for read-only harnesses. */
	const char *state_root_path;
	const char *executable_guest_path;
	/* Optional cabinet-path overrides. executable_target_guest_path identifies
	 * the extracted active title that backs game_guest_root_path while argv[0],
	 * /proc/self/exe, and cwd use the canonical cabinet launch contract. */
	const char *executable_target_guest_path;
	const char *game_guest_root_path;
	const char *initial_cwd;
	uint32_t heap_base;
	uint32_t heap_size;
	uint32_t mmap_base;
	uint32_t mmap_limit;
	uint32_t stack_limit;
	uint32_t pid;
	uint32_t tid;
	const arm32_linux_region_t *fixed_regions;
	size_t fixed_region_count;
	uint32_t slice_instructions;
	/* Run separate guest pthread engines concurrently. Memory-topology syscalls
	 * still stop all engines before changing their shared mappings. */
	int concurrent_execution;
	/* Synthesize the ARM kuser helper page at 0xffff0000 (get_tls / cmpxchg /
	 * memory_barrier / helper_version). Available to static ARMv5
	 * guests, which reach TLS and atomics through it rather than TPIDRURO/LDREX.
	 * Spike 2 (ARMv7) leaves this 0. */
	int kuser_helpers;
	struct spike2_uart *spike2_uart;
	struct spike2_spi *spike2_spi;
	struct spike2_i2c *spike2_i2c;
	/* Expose a staged Spike 2 FAT boot partition at /mnt/boot, with a
	 * rootfs-packaged /boot compatibility fallback for older merged roots. */
	int spike2_boot_partition_view;
	/* Make Spike 2's three fixed GameSD presence probes succeed in access(2).
	 * This does not synthesize files for open(2) or stat(2). */
	int spike2_game_sd_access_compat;
	/* Expose Spike 2's runtime-owned route-netlink and interface-ioctl view.
	 * No host socket or host interface identity crosses this boundary. */
	int spike2_network_monitor;
	void *pcm_user;
	arm32_linux_pcm_write_t pcm_write;
	/* Optional sink for /dev/kiki-audio-cabinet: the Spike 2 cabinet
	 * speaker's SGTL5000 stream (S16_LE stereo, same rate as pcm_write).
	 * When NULL the path does not exist and the guest drops that stream. */
	arm32_linux_pcm_write_t cabinet_pcm_write;
	kiki_audio_mixer_write_fn mixer_write;
	void *video_user;
	arm32_linux_video_submit_t video_submit;
	arm32_linux_video_exchange_t video_exchange;
	/* Consumes a private read-only VFS file on every outcome; runs outside BQL.
	 * `extent` bounds the clip when it is a ROM-set archive member. */
	int (*video_open_file)(void *user, uint32_t cookie, FILE *file,
		const kiki_host_fs_extent_t *extent,
		uint8_t **response, size_t *response_bytes);
	void *gl_user;
	arm32_linux_gl_submit_t gl_submit;
	/* HTTP and nonempty local-service callbacks are serialized in request
	 * order with the guest execution lock released. They may perform host I/O
	 * but must not access guest memory or re-enter the kernel. The socket
	 * caller waits for completion; sibling guest threads remain runnable. */
	/* Runtime-owned HTTP service for loopback port 8345. The guest still
	 * creates a TCP socket and writes an HTTP request; the callback owns the
	 * controlled server boundary. Its malloc-compatible response body transfers
	 * to the kernel descriptor. */
	void *http_user;
	arm32_linux_http_exchange_t http_exchange;
	/* Optional in-process peer for the exact abstract
	 * @/usr/local/spike/agent.uds listener. An initial callback with an empty
	 * request supplies the peer greeting; later callbacks receive each guest
	 * stream write. Responses use malloc-compatible ownership and must not
	 * exceed local_service_response_capacity. */
	void *local_service_user;
	arm32_linux_local_service_exchange_t local_service_exchange;
	size_t local_service_response_capacity;
	void *display_text_user;
	arm32_linux_display_text_publish_t display_text_publish;
	/* Optional verified Radium Text object interception. */
	uint32_t radium_text_render_address;
	uint32_t radium_text_vtable_address_point;
	uint32_t radium_text_frame_boundary_address;
	uint32_t radium_text_name_string_offset;
	uint32_t radium_text_value_string_offset;
	uint32_t radium_text_render_enabled_offset;
	uint8_t radium_text_render_signature[
		ARM32_LINUX_RADIUM_RENDER_SIGNATURE_SIZE];
	/* Optional profile anchors for the switch-translation boundary. A configured
	 * channel alias normalizes the physical UART selector to the separate guest
	 * channel used to build its runtime switch map. Diagnostic tracing
	 * additionally records this boundary; channel_state_bytes is currently
	 * limited to eight wire bytes. */
	uint32_t switch_translate_address;
	uint32_t switch_channel_state_base;
	uint32_t switch_channel_state_stride;
	uint32_t switch_channel_state_bytes;
	uint32_t switch_channel_alias_count;
	uint32_t switch_channel_alias_guest[
		ARM32_LINUX_SWITCH_CHANNEL_ALIAS_CAPACITY];
	uint32_t switch_channel_alias_wire[
		ARM32_LINUX_SWITCH_CHANNEL_ALIAS_CAPACITY];
	uint32_t switch_event_enqueue_address;
	uint32_t switch_event_dispatch_address;
	uint32_t switch_event_schedule_address;
	/* Optional exact-profile ball-device trace anchors. These hooks observe the
	 * normal device update entry and its two count commits without changing
	 * registers or memory. */
	uint32_t ball_device_update_address;
	uint32_t ball_device_increment_address;
	uint32_t ball_device_decrement_address;
	uint32_t ball_device_table_address;
	uint32_t ball_device_stride;
	uint32_t ball_device_object_offset;
	uint32_t ball_device_count_offset;
	uint32_t ball_device_first;
	uint32_t ball_device_last;
	/* Optional exact-profile instruction landmarks. These are installed only
	 * while diagnostic tracing is enabled and never alter guest state. */
	uint32_t guest_trace_point_count;
	uint32_t guest_trace_point_addresses[
		ARM32_LINUX_GUEST_TRACE_POINT_CAPACITY];
	/* Zero selects every configured point for backward compatibility. A
	 * nonzero mask selects a profile-resolved subset before guest execution. */
	uint32_t guest_trace_point_mask;
	/* Optional R0-R5 retention predicates. A zero mask retains every hit. */
	uint32_t guest_trace_point_register_filter_indices[
		ARM32_LINUX_GUEST_TRACE_POINT_CAPACITY];
	uint32_t guest_trace_point_register_filter_masks[
		ARM32_LINUX_GUEST_TRACE_POINT_CAPACITY];
	uint32_t guest_trace_point_register_filter_values[
		ARM32_LINUX_GUEST_TRACE_POINT_CAPACITY];
	/* Optional read-only indirect predicates. A zero width disables the
	 * predicate; nonzero widths are one or four bytes, based at R0-R5 (0-5)
	 * or SP (6), with an explicit signed offset. A one-hop predicate reads a
	 * little-endian u32 pointer before adding the pointee offset. */
	uint32_t guest_trace_point_indirect_filter_bases[
		ARM32_LINUX_GUEST_TRACE_POINT_CAPACITY];
	int32_t guest_trace_point_indirect_filter_offsets[
		ARM32_LINUX_GUEST_TRACE_POINT_CAPACITY];
	uint32_t guest_trace_point_indirect_filter_dereference_counts[
		ARM32_LINUX_GUEST_TRACE_POINT_CAPACITY];
	int32_t guest_trace_point_indirect_filter_pointee_offsets[
		ARM32_LINUX_GUEST_TRACE_POINT_CAPACITY];
	uint32_t guest_trace_point_indirect_filter_widths[
		ARM32_LINUX_GUEST_TRACE_POINT_CAPACITY];
	uint32_t guest_trace_point_indirect_filter_masks[
		ARM32_LINUX_GUEST_TRACE_POINT_CAPACITY];
	uint32_t guest_trace_point_indirect_filter_values[
		ARM32_LINUX_GUEST_TRACE_POINT_CAPACITY];
	/* Exact profile-owned SIGEV_THREAD timer contract. A zero callback leaves
	 * timer_create unsupported for profiles without verified provenance. */
	uint32_t frame_timer_callback_address;
	uint32_t frame_timer_callback_argument;
	/* Experimental Spike 2 bootstrap only: accept the first validated Jessie
	 * SIGEV_THREAD_ID request's live ARM callback instead of profile addresses.
	 * The single-timer, helper-TID and relative-time constraints still apply. */
	int discover_frame_timer;
	/* Optional exact entry which identifies and names the guest dispatch thread. */
	uint32_t proc_dispatch_address;
	/* Optional exact-profile, repeatedly entered ARM function boundary used to
	 * run one explicit development guest call and then resume the original call. */
	uint32_t debug_guest_call_address;
	/* Development and CI fail closed on unknown syscalls. Production hosts may
	 * opt into a diagnosed -ENOSYS result so the guest can apply its fallback. */
	int continue_on_unknown_syscall;
	/* Required caller-owned main CPU/domain. Destroy the kernel before these. */
	kiki_cpu_t *cpu;
	/* Optional stored ROM-set archives (host/host_archive.h). When set, the
	 * game directory behind game_guest_root_path is the archive's top level
	 * (its root/ and boot/ hidden) instead of a directory below
	 * game_root_path, and the sysroot is the archive's root/ directory
	 * instead of the sysroot_path directory. */
	const char *game_archive_path;
	const char *sysroot_archive_path;
    uint32_t startup_addresses[ARM32_LINUX_STARTUP_POINT_COUNT];
    arm32_linux_startup_event_fn startup_event;
    void *startup_user;
	/* Optional callbacks for boot virtual-clock fast-forwarding:
	 * startup_complete_probe returns 1 when startup is complete, 0 while
	 * still initializing, and -1 on fatal/invalid startup state.
	 * boot_clock_advance_notify receives every monotonic virtual-clock delta
	 * (in nanoseconds) so host-side simulated devices stay aligned with guest
	 * time; it must be lock-free and never re-enter the kernel. */
	int (*startup_complete_probe)(
		void *user, arm32_linux_startup_read_fn read, void *read_user);
	void (*boot_clock_advance_notify)(void *user, uint64_t delta_ns);
	void *boot_clock_user;
	/* Optional lock-free callbacks/flags owned by the caller for the kernel's
	 * entire lifetime:
	 * boot_ff_external_disarm: mutable atomic_int (0=armed, 1=committing, 2=disarmed).
	 * external_host_busy: non-zero while host-acknowledged node work is pending. */
	void *boot_ff_external_disarm;
	int (*external_host_busy)(void *user);
} arm32_linux_cpu_config_t;

/* Opaque, caller-owned handle. Destroy the kernel before its caller-owned CPU. */
typedef struct {
	void *implementation;
} arm32_linux_t;

/* Session-local ARM32 execution checkpoint. The implementation owns detached
 * CPU state and writable guest pages; callers must destroy it before unloading
 * the CPU backend library. It cannot be restored across backends or sessions. */
typedef struct arm32_linux_checkpoint arm32_linux_checkpoint_t;

/* Runs while every guest engine is stopped at a checkpoint-safe execution
 * boundary and the process BQL is held. Capture callbacks copy host-device
 * state into their owner; restore callbacks replace it from that copy. */
typedef int (*arm32_linux_checkpoint_extension_fn)(
	void *user, int restoring);

typedef enum {
	ARM32_LINUX_MMAP_FAILURE_NONE = 0,
	ARM32_LINUX_MMAP_FAILURE_ADDRESS_SPACE = 1,
	ARM32_LINUX_MMAP_FAILURE_MAP_CAPACITY = 2,
	ARM32_LINUX_MMAP_FAILURE_FILE_VIEW = 3,
	ARM32_LINUX_MMAP_FAILURE_HOST_RESERVE = 4,
	ARM32_LINUX_MMAP_FAILURE_GUEST_ATTACH = 5,
	ARM32_LINUX_MMAP_FAILURE_PAGE_TRACKING = 6,
	ARM32_LINUX_MMAP_FAILURE_PROTECT = 7,
	/* A private file mapping at or above the large-file threshold asked for
	 * guest write access. The direct host view is read-only, so the request is
	 * refused with EACCES instead of ENOMEM -- but it is still an mmap failure
	 * and must appear in the allocator diagnostics like every other one. */
	ARM32_LINUX_MMAP_FAILURE_WRITABLE_FILE_VIEW = 8,
} arm32_linux_mmap_failure_reason_t;

typedef struct {
	uint32_t brk_rejection_count;
	uint32_t last_failed_brk_requested;
	uint32_t last_failed_brk_current;
	uint32_t last_failed_brk_limit;
	uint32_t mmap_failure_count;
	uint32_t last_failed_mmap_requested;
	uint32_t last_failed_mmap_length;
	uint32_t last_failed_mmap_protection;
	uint32_t last_failed_mmap_flags;
	uint32_t last_failed_mmap_active_maps;
	uint32_t mmap_capacity;
	uint32_t last_failed_mmap_cursor;
	uint32_t mmap_limit;
	uint32_t last_failed_mmap_reason;
} arm32_linux_allocator_diagnostics_t;

#define ARM32_LINUX_CLONE_FAILURE_STAGE_CAPACITY 16u

typedef enum {
	ARM32_LINUX_CLONE_FAILURE_NONE = 0,
	ARM32_LINUX_CLONE_FAILURE_UNSUPPORTED_FLAGS = 1,
	ARM32_LINUX_CLONE_FAILURE_INVALID_ARGUMENT = 2,
	ARM32_LINUX_CLONE_FAILURE_STOPPING = 3,
	ARM32_LINUX_CLONE_FAILURE_THREAD_CAPACITY = 4,
	ARM32_LINUX_CLONE_FAILURE_PARENT_TID_READ = 5,
	ARM32_LINUX_CLONE_FAILURE_CHILD_TID_READ = 6,
	ARM32_LINUX_CLONE_FAILURE_CHILD_ALLOCATION = 7,
	ARM32_LINUX_CLONE_FAILURE_ENGINE_OPEN = 8,
	ARM32_LINUX_CLONE_FAILURE_CPU_CONFIGURATION = 9,
	ARM32_LINUX_CLONE_FAILURE_MEMORY_ATTACH = 10,
	ARM32_LINUX_CLONE_FAILURE_HOOK_INSTALL = 11,
	ARM32_LINUX_CLONE_FAILURE_REGISTER_COPY = 12,
	ARM32_LINUX_CLONE_FAILURE_PARENT_TID_WRITE = 13,
	ARM32_LINUX_CLONE_FAILURE_CHILD_TID_WRITE = 14,
	ARM32_LINUX_CLONE_FAILURE_HOST_THREAD_CREATE = 15,
} arm32_linux_clone_failure_stage_t;

typedef struct {
	uint64_t attempts;
	uint64_t failures;
	uint64_t failure_counts[ARM32_LINUX_CLONE_FAILURE_STAGE_CAPACITY];
	uint64_t last_failure_sequence;
	uint64_t last_syscall_sequence;
	uint32_t successful_clones;
	uint32_t thread_capacity;
	uint32_t thread_count;
	uint32_t thread_high_water;
	uint32_t last_parent_tid;
	uint32_t last_pc;
	uint32_t last_stage;
	uint32_t last_guest_errno;
	int32_t last_host_error;
	uint32_t last_native_error;
	uint32_t last_thread_count;
	uint32_t last_arguments[5];
} arm32_linux_clone_diagnostics_t;

#define ARM32_LINUX_SCHEDULER_THREAD_CAPACITY 64u

typedef enum {
	ARM32_LINUX_THREAD_RUNNABLE = 1,
	ARM32_LINUX_THREAD_WAITING = 2,
	ARM32_LINUX_THREAD_DONE = 3,
} arm32_linux_thread_state_t;

typedef enum {
	ARM32_LINUX_THREAD_WAIT_NONE = 0,
	ARM32_LINUX_THREAD_WAIT_BQL = 1,
	ARM32_LINUX_THREAD_WAIT_UART = 2,
	ARM32_LINUX_THREAD_WAIT_EVENTFD = 3,
	ARM32_LINUX_THREAD_WAIT_NANOSLEEP = 4,
	ARM32_LINUX_THREAD_WAIT_POLL = 5,
	ARM32_LINUX_THREAD_WAIT_TIMER_SIGNAL = 6,
	ARM32_LINUX_THREAD_WAIT_FUTEX = 7,
} arm32_linux_thread_wait_reason_t;

/* PC fields are cached at slice/syscall boundaries; snapshotting never reads
 * live Unicorn registers from a second native thread. */
typedef struct {
	uint32_t tid;
	uint32_t state;
	uint32_t wait_reason;
	uint64_t last_syscall_pc;
	uint64_t last_arguments[7];
	int64_t last_result;
	uint32_t last_result_valid;
	uint64_t exit_lr;
	uint64_t exit_sp;
	uint32_t last_syscall;
	uint32_t current_pc;
	uint32_t last_pc;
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
} arm32_linux_thread_diagnostics_t;

typedef struct {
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
	arm32_linux_thread_diagnostics_t
		threads[ARM32_LINUX_SCHEDULER_THREAD_CAPACITY];
} arm32_linux_scheduler_diagnostics_t;

#define ARM32_LINUX_UNKNOWN_SYSCALL_CAPACITY 16u
#define ARM32_LINUX_RECENT_SYSCALL_CAPACITY 64u

typedef struct {
	uint64_t sequence;
	uint32_t tid;
	uint32_t number;
	uint32_t pc;
	uint32_t arguments[7];
} arm32_linux_unknown_syscall_entry_t;

typedef struct {
	uint32_t entry_count;
	uint64_t total_events;
	uint64_t overwritten_events;
	arm32_linux_unknown_syscall_entry_t
		entries[ARM32_LINUX_UNKNOWN_SYSCALL_CAPACITY];
} arm32_linux_unknown_syscall_diagnostics_t;

typedef struct {
	uint32_t entry_count;
	uint64_t total_events;
	uint64_t overwritten_events;
	arm32_linux_unknown_syscall_entry_t
		entries[ARM32_LINUX_RECENT_SYSCALL_CAPACITY];
} arm32_linux_recent_syscall_diagnostics_t;

#define ARM32_LINUX_SWITCH_TRANSLATION_CAPACITY 512u
#define ARM32_LINUX_SWITCH_TRANSLATION_BYTES 8u

typedef struct {
	uint64_t sequence;
	uint64_t uptime_us;
	uint32_t tid;
	uint32_t channel;
	uint32_t source_address;
	uint32_t previous_address;
	uint32_t link_register;
	uint32_t source_valid;
	uint32_t previous_valid;
	uint8_t source[ARM32_LINUX_SWITCH_TRANSLATION_BYTES];
	uint8_t previous[ARM32_LINUX_SWITCH_TRANSLATION_BYTES];
} arm32_linux_switch_translation_entry_t;

typedef struct {
	uint32_t entry_count;
	uint32_t tracing_enabled;
	uint32_t translate_address;
	uint32_t channel_state_base;
	uint32_t channel_state_stride;
	uint32_t channel_state_bytes;
	uint32_t reserved;
	uint64_t total_calls;
	uint64_t overwritten_calls;
	arm32_linux_switch_translation_entry_t
		entries[ARM32_LINUX_SWITCH_TRANSLATION_CAPACITY];
} arm32_linux_switch_translation_diagnostics_t;

#define ARM32_LINUX_SWITCH_EVENT_CAPACITY 128u

typedef enum {
	ARM32_LINUX_SWITCH_EVENT_ENQUEUE = 1,
	ARM32_LINUX_SWITCH_EVENT_DISPATCH = 2,
	ARM32_LINUX_SWITCH_EVENT_SCHEDULE = 3,
} arm32_linux_switch_event_kind_t;

typedef struct {
	uint64_t sequence;
	uint64_t uptime_us;
	uint32_t tid;
	uint32_t kind;
	uint32_t instruction_address;
	uint32_t entry_address;
	uint32_t runtime_switch_id;
	uint32_t edge_count;
	uint32_t reconstructed_state;
	uint32_t entry_state;
	uint32_t entry_state_valid;
	uint32_t link_register;
	uint32_t event_id;
	uint32_t handler_address;
	uint32_t handler_flags;
} arm32_linux_switch_event_entry_t;

typedef struct {
	uint32_t entry_count;
	uint32_t tracing_enabled;
	uint32_t enqueue_address;
	uint32_t dispatch_address;
	uint32_t schedule_address;
	uint64_t total_events;
	uint64_t overwritten_events;
	arm32_linux_switch_event_entry_t
		entries[ARM32_LINUX_SWITCH_EVENT_CAPACITY];
} arm32_linux_switch_event_diagnostics_t;

#define ARM32_LINUX_BALL_DEVICE_EVENT_CAPACITY 256u

typedef enum {
	ARM32_LINUX_BALL_DEVICE_EVENT_UPDATE = 1,
	ARM32_LINUX_BALL_DEVICE_EVENT_INCREMENT = 2,
	ARM32_LINUX_BALL_DEVICE_EVENT_DECREMENT = 3,
	ARM32_LINUX_BALL_DEVICE_EVENT_COUNT_WRITE = 4,
	ARM32_LINUX_BALL_DEVICE_EVENT_CALLBACK = 5,
} arm32_linux_ball_device_event_kind_t;

typedef struct {
	uint64_t sequence;
	uint64_t uptime_us;
	uint32_t tid;
	uint32_t kind;
	uint32_t instruction_address;
	uint32_t link_register;
	uint32_t device_index;
	uint32_t switch_id;
	uint32_t switch_state;
	uint32_t object_address;
	uint32_t callback_address;
	uint32_t event_code;
	uint32_t count_before;
	uint32_t count_after;
	uint32_t count_valid;
} arm32_linux_ball_device_event_entry_t;

typedef struct {
	uint32_t entry_count;
	uint32_t tracing_enabled;
	uint32_t update_address;
	uint32_t increment_address;
	uint32_t decrement_address;
	uint64_t total_events;
	uint64_t overwritten_events;
	arm32_linux_ball_device_event_entry_t
		entries[ARM32_LINUX_BALL_DEVICE_EVENT_CAPACITY];
} arm32_linux_ball_device_event_diagnostics_t;

typedef struct {
	uint64_t sequence;
	uint64_t uptime_us;
	uint32_t tid;
	uint32_t point_index;
	uint32_t instruction_address;
	uint32_t link_register;
	uint32_t registers[6];
} arm32_linux_guest_trace_entry_t;

typedef struct {
	uint32_t point_count;
	uint32_t entry_count;
	uint32_t tracing_enabled;
	uint32_t point_addresses[ARM32_LINUX_GUEST_TRACE_POINT_CAPACITY];
	uint64_t point_hits[ARM32_LINUX_GUEST_TRACE_POINT_CAPACITY];
	uint64_t total_events;
	uint64_t overwritten_events;
	arm32_linux_guest_trace_entry_t
		entries[ARM32_LINUX_GUEST_TRACE_EVENT_CAPACITY];
} arm32_linux_guest_trace_diagnostics_t;

/* Installs the main ARM EABI SVC hook, creates the fixed brk heap, and
 * initializes the process-wide VFS, VM, and cooperative thread state. */
int arm32_linux_init_cpu(
	arm32_linux_t *linux,
	const arm32_linux_cpu_config_t *config,
	const char **error);

void arm32_linux_destroy(arm32_linux_t *linux);
void arm32_linux_drain_lock_events(arm32_linux_t *linux);

/* Run the primary guest cooperatively. This call blocks on the caller's native
 * worker thread and joins every guest-created child before it returns. */
int arm32_linux_run_cpu(
	arm32_linux_t *linux, uint32_t start_pc, kiki_cpu_status_t *run_error);

/* Thread-safe stop signal. Guest engines observe it at a bounded execution
 * boundary even when concurrent execution uses unlimited instruction slices. */
void arm32_linux_request_stop(arm32_linux_t *linux);

/* Thread-safe host pause. Pausing parks every guest worker at a slice
 * boundary and freezes the guest monotonic and realtime clocks, so futex
 * deadlines, interval timers and nanosleep do not run out while paused.
 * Resuming removes the paused span from guest time. Repeated calls with the
 * same state are no-ops. A checkpoint may still run while paused. Host-side
 * runtime timers (node-bus fades, coil expiry, UART motor ticks) keep host
 * time. Returns 0, or -1 for an uninitialized kernel. */
int arm32_linux_set_paused(arm32_linux_t *linux, int paused);
int arm32_linux_is_paused(const arm32_linux_t *linux);
void arm32_linux_set_startup_root_completed(arm32_linux_t *linux, int completed);
void arm32_linux_disarm_boot_fast_forward(arm32_linux_t *linux, const char *reason);
uint64_t arm32_linux_boot_clock_offset_ns(const arm32_linux_t *linux);

#if defined(KIKI_ARM32_LINUX_TEST_SUPPORT)
/* One-shot admission gate for deterministic checkpoint/late-executor tests.
 * The hook runs without state_lock held, before the executor becomes active. */
void arm32_linux_test_before_execution_enter_once(
	arm32_linux_t *linux, void (*hook)(void *), void *user);
int arm32_linux_test_checkpoint_requested(arm32_linux_t *linux);
/* Test-only stop request that deliberately omits the UART condition broadcasts
 * so timed-wait recovery can be proven without relying on a real missed signal. */
void arm32_linux_test_request_stop_without_uart_wake(
	arm32_linux_t *linux);
#endif

/* Wake a guest UART writer after the host drains externally-owned node
 * requests. Stop and UART close broadcast the same condition so shutdown never
 * depends on a host poll. */
void arm32_linux_notify_node_request_space(arm32_linux_t *linux);

/* Capture and restore one same-process execution state. Every guest thread is
 * parked at a CPU execution boundary, so no native syscall stack is part of
 * the checkpoint. Restore reconciles guest threads, mappings, descriptors,
 * writable memory, and the guest monotonic clock to the captured state. */
int arm32_linux_checkpoint_create(
	arm32_linux_t *linux,
	arm32_linux_checkpoint_t **checkpoint,
	arm32_linux_checkpoint_extension_fn extension,
	void *extension_user,
	const char **error);
int arm32_linux_checkpoint_restore(
	arm32_linux_t *linux,
	const arm32_linux_checkpoint_t *checkpoint,
	arm32_linux_checkpoint_extension_fn extension,
	void *extension_user,
	const char **error);
void arm32_linux_checkpoint_destroy(
	arm32_linux_checkpoint_t *checkpoint);
uint32_t arm32_linux_checkpoint_thread_count(
	const arm32_linux_checkpoint_t *checkpoint);
uint32_t arm32_linux_checkpoint_page_count(
	const arm32_linux_checkpoint_t *checkpoint);
uint64_t arm32_linux_checkpoint_payload_bytes(
	const arm32_linux_checkpoint_t *checkpoint);

/* Join completed/spawned child host threads. Primarily useful to focused tests;
 * arm32_linux_run_cpu and arm32_linux_destroy also perform this cleanup. */
void arm32_linux_join_threads(arm32_linux_t *linux);
uint32_t arm32_linux_thread_count(const arm32_linux_t *linux);
uint32_t arm32_linux_clone_count(const arm32_linux_t *linux);
/* Internal kernel observability; cached CPUs are excluded from thread_count. */
void arm32_linux_engine_pool_diagnostics(
	const arm32_linux_t *linux, uint32_t *idle, uint64_t *reused);
uint64_t arm32_linux_syscall_count(const arm32_linux_t *linux);
/* Return 0 when a fault is available, -1 otherwise. The memory detail getter
 * retains read/write protected/unmapped faults and their captured context. */
int arm32_linux_last_fault_cpu(
	const arm32_linux_t *linux, uint32_t *tid, uint32_t *pc,
	uint32_t *cpsr, uint32_t *instruction, kiki_cpu_status_t *error);
int arm32_linux_last_memory_fault_cpu(
	const arm32_linux_t *linux, kiki_cpu_status_t *status,
	uint32_t *address, uint32_t *size,
	uint64_t *value, uint32_t *mapping_base, uint32_t *mapping_size,
	uint32_t *recorded_protection, uint32_t *parent_protection,
	uint32_t *child_protection, uint32_t *r0, uint32_t *r1, uint32_t *r2,
	uint32_t *r3, uint32_t *r4, uint32_t *r5, uint32_t *r6, uint32_t *r7,
	uint32_t *lr);

/* Drive one syscall on a CPU owned by this kernel without executing SVC.
 * The caller keeps that CPU/thread alive and idle throughout the call; do not
 * race execution, teardown or another dispatch on it. Acquires the kernel BQL.
 * CPSR.T must hold the architectural resume state; pc is the post-SVC PC. */
int32_t arm32_linux_dispatch_cpu(
	arm32_linux_t *linux, kiki_cpu_t *cpu, uint32_t number,
	const uint32_t arguments[7], uint32_t pc, int *stop);

/* Low-level read without locking or pausing execution. The caller keeps the
 * main CPU and mappings alive and idle, or runs in that CPU's execution-owner
 * callback. Host readers of a running kernel use arm32_linux_guest_snapshot. */
int arm32_linux_guest_read(
	const arm32_linux_t *linux, uint32_t address, void *destination, size_t length);
int arm32_linux_guest_write(
	arm32_linux_t *linux, uint32_t address, const void *source, size_t length);
int arm32_linux_memory_regions(
	arm32_linux_t *linux, arm32_linux_memory_region_t *regions,
	size_t region_capacity, size_t *region_count,
	uint64_t *topology_generation);
int arm32_linux_guest_compare_and_write(
	arm32_linux_t *linux, uint32_t address, const void *expected_bytes,
	const void *replacement_bytes, size_t length,
	uint64_t expected_topology_generation, int allow_protection_override,
	uint64_t *observed_topology_generation);
/* Same idle/execution-owner and lifetime requirements as guest_read above. */
int arm32_linux_guest_string(
	const arm32_linux_t *linux, uint32_t address, char *destination, size_t capacity);

typedef int (*arm32_linux_snapshot_read_fn)(
	void *read_user, uint32_t address, void *destination, size_t length);
typedef int (*arm32_linux_snapshot_fn)(
	void *snapshot_user, arm32_linux_snapshot_read_fn read_memory,
	void *read_user);
typedef int (*arm32_linux_mutation_write_fn)(
	void *write_user, uint32_t address, const void *source, size_t length);
typedef int (*arm32_linux_mutation_fn)(
	void *mutation_user, arm32_linux_snapshot_read_fn read_memory,
	arm32_linux_mutation_write_fn write_memory, void *memory_user);

/* Run one bounded host diagnostic while owning the process BQL, so all reads
 * observe a coherent guest-memory point. The callback must only copy through
 * read_memory and must not call back into ARM32 Linux. The owner must keep the
 * arm32_linux_t lifetime pinned until this function returns. */
int arm32_linux_guest_snapshot(
	const arm32_linux_t *linux, arm32_linux_snapshot_fn snapshot,
	void *snapshot_user);

/* Run one bounded development mutation while owning the process BQL. The
 * callback may only copy through read_memory/write_memory and must not call
 * back into ARM32 Linux. This exists for explicit diagnostic intervention,
 * not normal emulation or table I/O. */
int arm32_linux_guest_mutation(
	arm32_linux_t *linux, arm32_linux_mutation_fn mutation,
	void *mutation_user);

/* Queue one development-only ARM guest call at the next configured boundary.
 * The call runs on that guest thread with its argument in r0, then restores the
 * interrupted general-purpose, VFP/NEON, and condition state before the
 * original function continues. */
int arm32_linux_debug_request_guest_call(
	arm32_linux_t *linux, uint32_t function_address, uint32_t argument);

/* Deliver a signal to the guest by invoking the handler it registered through
 * rt_sigaction, with the signal number in r0. This is ordinary Linux process
 * behaviour and carries no per-game knowledge: the guest supplies the handler
 * address itself. Returns 0 when the call was queued, non-zero when the signal
 * has no guest handler (SIG_DFL/SIG_IGN) or no call can be queued. */
int arm32_linux_deliver_signal(arm32_linux_t *linux, int signal_number);

/* Report Spike 2 mains failure through the live IIO attribute polled by the
 * guest power monitor. Returns non-zero for a missing machine. */
int arm32_linux_set_power_failed(arm32_linux_t *linux, int failed);
/* Queue the shutdown signal and let a paused guest run its save handler. */
int arm32_linux_begin_power_off(arm32_linux_t *linux, int signal_number);

/* Outcome of the tkill/tgkill argument rules. Exposed so the regression test
 * can cover them directly; only SIGABRT is implemented, so any other non-zero
 * signal must report UNSUPPORTED rather than a false success. */
typedef enum {
	ARM32_TGKILL_INVALID = 0,
	ARM32_TGKILL_NO_SUCH_GROUP = 1,
	ARM32_TGKILL_EXISTENCE = 2,
	ARM32_TGKILL_TERMINATE = 3,
	ARM32_TGKILL_UNSUPPORTED = 4,
} arm32_tgkill_action_t;

arm32_tgkill_action_t arm32_tgkill_classify(
	int is_tgkill, int32_t tgid, int32_t tid, int32_t signal, uint32_t pid);

/* True when a guest thread ended the process with tkill/tgkill and a fatal
 * signal, which is a guest abort rather than an emulator limitation. */
int arm32_linux_stopped_on_fatal_signal(const arm32_linux_t *linux);
int arm32_linux_fatal_signal_detail(
	const arm32_linux_t *linux, uint32_t *signal, uint32_t *tid,
	uint32_t *target_tid, uint32_t *pc);

/* Non-zero when the guest ended its own process: exit_group from any thread, or
 * exit(2) on the initial thread. Both leave the run loop returning cleanly with
 * no Unicorn error, so without this the stop is indistinguishable from one the
 * emulator could not explain. status is the raw guest argument; Spike games use
 * a non-zero status for their own watchdog exits. */
int arm32_linux_guest_exit_detail(
	const arm32_linux_t *linux, uint32_t *syscall_number, uint32_t *status,
	uint32_t *tid, uint32_t *pc);

int arm32_linux_stopped_on_unknown(const arm32_linux_t *linux);
uint32_t arm32_linux_unknown_tid(const arm32_linux_t *linux);
uint32_t arm32_linux_unknown_number(const arm32_linux_t *linux);
uint32_t arm32_linux_unknown_pc(const arm32_linux_t *linux);
int arm32_linux_unknown_arguments(
	const arm32_linux_t *linux, uint32_t arguments[7]);
void arm32_linux_clear_unknown(arm32_linux_t *linux);
int arm32_linux_last_madvise(
	const arm32_linux_t *linux, uint32_t *address, uint32_t *length,
	uint32_t *advice, uint32_t *count);
int arm32_linux_allocator_diagnostics(
	const arm32_linux_t *linux,
	arm32_linux_allocator_diagnostics_t *diagnostics);
int arm32_linux_clone_diagnostics(
	const arm32_linux_t *linux,
	arm32_linux_clone_diagnostics_t *diagnostics);
int arm32_linux_scheduler_diagnostics(
	const arm32_linux_t *linux,
	arm32_linux_scheduler_diagnostics_t *diagnostics);
/* Nonblocking snapshot for the independent diagnostic recorder. */
int arm32_linux_try_scheduler_diagnostics(
	const arm32_linux_t *linux,
	arm32_linux_scheduler_diagnostics_t *diagnostics);
int arm32_linux_unknown_syscall_diagnostics(
	const arm32_linux_t *linux,
	arm32_linux_unknown_syscall_diagnostics_t *diagnostics);
int arm32_linux_recent_syscall_diagnostics(
	const arm32_linux_t *linux,
	arm32_linux_recent_syscall_diagnostics_t *diagnostics);
int arm32_linux_switch_translation_diagnostics(
	const arm32_linux_t *linux,
	arm32_linux_switch_translation_diagnostics_t *diagnostics);
int arm32_linux_switch_event_diagnostics(
	const arm32_linux_t *linux,
	arm32_linux_switch_event_diagnostics_t *diagnostics);
int arm32_linux_ball_device_event_diagnostics(
	const arm32_linux_t *linux,
	arm32_linux_ball_device_event_diagnostics_t *diagnostics);
int arm32_linux_guest_trace_diagnostics(
	const arm32_linux_t *linux,
	arm32_linux_guest_trace_diagnostics_t *diagnostics);
/* Enables only profile-owned guest instruction points. Unlike switch
 * translation tracing, it does not install switch or ball-device observers. */
int arm32_linux_set_guest_tracing(arm32_linux_t *linux, int enabled);
int arm32_linux_set_switch_translation_tracing(
	arm32_linux_t *linux, int enabled);
int arm32_linux_driver_command_diagnostics(
	const arm32_linux_t *linux,
	struct spike2_uart_driver_command_diagnostics *diagnostics);
/* Copy host POD and sample the clock once under UART ownership. The caller
 * pins kernel lifetime and excludes device checkpoint restore. No mutation. */
int arm32_linux_bridge_lighting_snapshot(const arm32_linux_t *linux,
	struct nodebus_bridge_lamp *lamp, uint64_t *sample_ns);
/* Advance host-polled UART devices under the same lock as guest commands.
 * Returns 1 if the locked tick ran, or 0 if no UART or periodic tick was
 * active. */
int arm32_linux_tick_spike2_devices(arm32_linux_t *linux);
int arm32_linux_input_response_diagnostics(
	const arm32_linux_t *linux,
	struct spike2_uart_input_response_diagnostics *diagnostics);
int arm32_linux_uart_read_provenance_diagnostics(
	const arm32_linux_t *linux,
	struct spike2_uart_read_provenance_diagnostics *diagnostics);
int arm32_linux_clear_uart_read_provenance(arm32_linux_t *linux);
int arm32_linux_last_missing_open(
	const arm32_linux_t *linux, char *path, size_t capacity);

#ifdef __cplusplus
}
#endif

#endif
