#pragma once

/* Internal, statically linked machine services. An ARMHF-only build registers
 * none. Machine state belongs to one runtime from create to
 * destroy. No host ABI contains this table or any of the implementation types.
 *
 * stop_locked enters and returns with the runtime mutex held. It must release
 * the mutex before joining workers, call runtime_join_and_flush once, and
 * reacquire it before detaching the captured handles. Query callbacks that
 * take lease_started consume the lease on every return path. */
typedef struct kiki_machine_ops {
	kiki_runtime_platform_t platform;
	int (*profile_matches)(const machine_profile_t *profile);
	const char *(*ic_wire_title)(const machine_profile_t *profile);
	size_t state_bytes;
	const char *cpu_name;
	const kiki_cpu_backend_t *(*cpu_backend)(void);
	int top_down, retain_video, reports_exit;
	/* Video wire formats this machine adds to its own decoder; may be NULL. */
	const struct kiki_video_extension *video_extension;
	void (*apply_audio)(const kiki_runtime_t *runtime, const int16_t *input,
		int16_t *output, size_t frames);
	void (*refresh_logging)(kiki_runtime_t *runtime, int8_t cached);
	int (*has_display_text)(const machine_radium_text_profile_t *radium, uintptr_t frame_boundary);
	void (*bind_switches)(kiki_runtime_t *runtime);
	void (*request_stop)(kiki_runtime_t *runtime);
	int (*submit_video)(kiki_runtime_t *runtime, const uint8_t *request, size_t request_bytes);
	int (*kernel_active)(const kiki_runtime_t *runtime);
	void (*reset)(kiki_runtime_t *runtime);
	void (*init)(kiki_runtime_t *runtime);
	const char * (*cpu_incompatible)(const kiki_runtime_t *runtime);
	int32_t (*load)(kiki_runtime_t *runtime);
	int (*qr_supported)(const kiki_runtime_t *runtime);
	int32_t (*start)(kiki_runtime_t *runtime);
	int32_t (*sweep_locked)(kiki_runtime_t *runtime);
	int32_t (*debug_signal)(kiki_runtime_t *runtime, uint32_t signal_number, uint32_t target_tid);
	int (*power_off)(kiki_runtime_t *runtime, uint32_t signal_number, unsigned timeout_ms);
	void (*stop_locked)(kiki_runtime_t *runtime, host_thread_t *worker, host_thread_t *scan_request_worker);
	void (*destroy)(kiki_runtime_t *runtime);
	int32_t (*image_info)(const kiki_runtime_t *runtime, kiki_runtime_image_info_t *info);
	void (*progress)(const kiki_runtime_t *runtime, kiki_runtime_progress_t *progress);
	int32_t (*get_allocator)(const kiki_runtime_t *runtime,
	kiki_runtime_allocator_diagnostics_t *diagnostics, int lease_started);
	int32_t (*get_clone)(const kiki_runtime_t *runtime,
	kiki_runtime_clone_diagnostics_t *diagnostics, int lease_started);
	int32_t (*get_scheduler)(const kiki_runtime_t *runtime,
	kiki_runtime_scheduler_diagnostics_t *diagnostics, int nonblocking,
	kiki_diagnostic_thread_context_t *contexts);
	int32_t (*get_crash)(const kiki_runtime_t *runtime,
	kiki_runtime_crash_diagnostics_t *diagnostics);
	int32_t (*get_unknown_syscall)(const kiki_runtime_t *runtime,
	kiki_runtime_unknown_syscall_diagnostics_t *diagnostics, int lease_started);
	int32_t (*get_recent_syscall)(const kiki_runtime_t *runtime,
	kiki_runtime_recent_syscall_diagnostics_t *diagnostics, int lease_started);
	int32_t (*get_driver_command)(const kiki_runtime_t *runtime,
	kiki_runtime_driver_command_diagnostics_t *diagnostics, int lease_started);
	int (*regions)(kiki_runtime_t *runtime,
		kiki_runtime_guest_memory_region_t *regions, size_t region_capacity,
		size_t *region_count, uint64_t *topology_generation);
	int (*read_memory)(kiki_runtime_t *runtime, uint64_t address, void *destination, size_t length);
	int (*compare_write)(kiki_runtime_t *runtime, uint64_t address,
	const void *expected_bytes, const void *replacement_bytes, size_t length,
	uint64_t expected_topology_generation, uint32_t flags,
	uint64_t *observed_topology_generation);
	int (*start_diagnostics)(kiki_runtime_t *runtime, const machine_start_diag_profile_t *profile,
		kiki_runtime_start_diagnostics_t *diagnostics);
	int (*startup_status)(kiki_runtime_t *runtime, kiki_runtime_startup_status_t *status);
	int32_t (*read_bridge)(kiki_runtime_t *runtime, kiki_bridge_lighting_t *lighting);
	int32_t (*read_lcd)(kiki_runtime_t *runtime, kiki_bridge_lcd_backlight_t *lighting);
	int32_t (*read_strip)(kiki_runtime_t *runtime, uint32_t chain, uint16_t *channels, size_t capacity, kiki_bridge_strip_t *strip);
	void (*display_stats)(const kiki_runtime_t *runtime, kiki_display_stats_t *stats);
	int (*switch_closed)(const kiki_runtime_t *runtime, const machine_switch_t *sw);
	uint32_t (*switch_channels)(kiki_runtime_t *runtime, uint8_t channels[KIKI_DEVBUS_CHANNEL_COUNT][KIKI_DEVBUS_CHANNEL_BYTES]);
	int32_t (*set_switch)(kiki_runtime_t *runtime, const char *manual_id, int32_t closed);
	int32_t (*set_switch_batch)(kiki_runtime_t *runtime, const kiki_switch_state_t *states, size_t count);
	int32_t (*switch_diagnostics)(const kiki_runtime_t *runtime, const machine_switch_t *sw, kiki_switch_diagnostics_t *diagnostics);
} kiki_machine_ops_t;

/* The machine an additional adapter registered for this platform, or NULL
 * for a platform the shared runtime drives itself. The composition generates
 * the registry; selection never depends on which other adapters are linked.
 * Resolved once when a runtime is created. */
const kiki_machine_ops_t *runtime_machine_for_platform(kiki_runtime_platform_t platform);
