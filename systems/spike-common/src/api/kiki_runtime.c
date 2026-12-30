#include "platforms/spike/kernel/spike_eeprom.h"
#include "host/diagnostic_env.h"
#include "api/kiki_runtime_internal.h"

static KIKI_THREAD_LOCAL char kiki_error_snapshot[KIKI_ERROR_CAPACITY];
static atomic_uint_least64_t kiki_next_runtime_instance_id = 1;

/* GL submission and DRM page flip are consecutive syscalls from the same
 * guest render thread. Carry the exact accepted present sequence on that host
 * worker; a different-thread or present-less flip falls back unconditionally
 * rather than guessing from a racy process-global counter. */
static KIKI_THREAD_LOCAL kiki_runtime_t *kiki_pending_present_runtime;
static KIKI_THREAD_LOCAL uint64_t kiki_pending_present_sequence;
static KIKI_THREAD_LOCAL uint8_t kiki_pending_present_trace;
static KIKI_THREAD_LOCAL kiki_runtime_t *kiki_present_trace_runtime;
static KIKI_THREAD_LOCAL uint64_t kiki_present_trace_last_ms;
static KIKI_THREAD_LOCAL uint64_t kiki_present_trace_ordinal;

static int copy_path(char *destination, size_t capacity, const char *source);
static int is_path_separator(char value);
static kiki_runtime_state_t read_state(const kiki_runtime_t *runtime);
static void runtime_begin_device_access(kiki_runtime_t *runtime);
static void runtime_end_device_access(kiki_runtime_t *runtime);
static void runtime_begin_device_checkpoint(kiki_runtime_t *runtime);
static void runtime_end_device_checkpoint(kiki_runtime_t *runtime);

void runtime_refresh_logging_flags(kiki_runtime_t *runtime)
{
	if (!runtime)
		return;
	runtime->log_nodebus = kiki_debug_logs_enabled();
	const char *boot_trace = kiki_diagnostic_getenv("KIKI_BOOT_PRESENT_TRACE");
	runtime->boot_present_trace =
		boot_trace && boot_trace[0] && strcmp(boot_trace, "0") != 0 ? 1u : 0u;
	int8_t cached = runtime->log_nodebus ? 1 : 0;
	runtime->output_sink.log_nodebus_cached = cached;
#ifndef KIKI_MACHINE_ONLY
	runtime->uart.log_nodebus_cached = cached;
#endif
	runtime->i2c.log_nodebus_cached = cached;
	if (runtime->gl_renderer)
		kiki_gl_renderer_set_boot_present_trace(
			runtime->gl_renderer, runtime->boot_present_trace);
	if (runtime->machine)
		runtime->machine->refresh_logging(runtime, cached);
}

/* The CPU backend of the session's own machine, if it has one. */
static const kiki_cpu_backend_t *runtime_machine_cpu_backend(const kiki_runtime_t *runtime)
{
	return runtime->machine && runtime->machine->cpu_backend
		? runtime->machine->cpu_backend() : NULL;
}

static int runtime_cpu_backend_experimental(
	const kiki_runtime_t *runtime, const kiki_cpu_backend_t *backend)
{
	if (backend && backend == runtime_machine_cpu_backend(runtime))
		return 1;
#if KIKI_ENABLE_DYNARMIC
	if (backend == kiki_cpu_dynarmic_backend())
		return 1;
#endif
	return 0;
}
static int32_t runtime_queue_qr_scan_with_identity(
	kiki_runtime_t *runtime, const char *player_uuid_utf8,
	const char *player_name_utf8, const char *payload_utf8,
	const char **reason, uint64_t *sequence);
int runtime_qr_pending(
	void *user, uint16_t *length, uint8_t *status);
size_t runtime_qr_chunk(
	void *user, uint16_t offset, uint8_t requested,
	uint8_t *destination, size_t capacity);

static void runtime_release_display_sharing_index_locked(
	kiki_runtime_t *runtime, uint32_t index)
{
	if (!runtime || index >= KIKI_RUNTIME_SHARED_DISPLAY_CAPACITY)
		return;
	if (runtime->gl_renderer)
		(void)kiki_gl_renderer_set_display_shared_for_index(
			runtime->gl_renderer, index, NULL);
	runtime_lock(runtime);
	kiki_display_d3d11_t *shared = runtime->display_shared[index];
	runtime->display_shared[index] = NULL;
	runtime_unlock(runtime);
	if (shared)
		kiki_display_d3d11_release(shared);
}

static void runtime_release_display_sharing_locked(kiki_runtime_t *runtime)
{
	if (!runtime)
		return;
	for (uint32_t i = 0u; i < KIKI_RUNTIME_SHARED_DISPLAY_CAPACITY; ++i)
		runtime_release_display_sharing_index_locked(runtime, i);
}

static void runtime_release_display_sharing_index(
	kiki_runtime_t *runtime, uint32_t index)
{
	if (!runtime || !runtime->mutex_initialized ||
	    index >= KIKI_RUNTIME_SHARED_DISPLAY_CAPACITY)
		return;
	host_mutex_lock(&runtime->display_share_mutex);
	runtime_release_display_sharing_index_locked(runtime, index);
	host_mutex_unlock(&runtime->display_share_mutex);
}

static void runtime_release_display_sharing(kiki_runtime_t *runtime)
{
	if (!runtime || !runtime->mutex_initialized)
		return;
	host_mutex_lock(&runtime->display_share_mutex);
	runtime_release_display_sharing_locked(runtime);
	host_mutex_unlock(&runtime->display_share_mutex);
}

void runtime_reset_display(kiki_runtime_t *runtime)
{
	if (!runtime)
		return;
	if (runtime->gl_renderer && runtime->gl_renderer_started)
		kiki_gl_renderer_discard_captures(runtime->gl_renderer);
	kiki_display_frame_reset(&runtime->display_frames);
	if (runtime->secondary_display_available)
		kiki_display_frame_reset(&runtime->secondary_frames);
	if (runtime->node_lcd_display_available)
		kiki_node_lcd_display_reset(&runtime->node_lcd_display);
	if (runtime->mutex_initialized)
		host_mutex_lock(&runtime->display_share_mutex);
	kiki_display_d3d11_t *shared[KIKI_RUNTIME_SHARED_DISPLAY_CAPACITY] = {0};
	runtime_lock(runtime);
	for (uint32_t i = 0u; i < KIKI_RUNTIME_SHARED_DISPLAY_CAPACITY; ++i) {
		shared[i] = runtime->display_shared[i];
		if (shared[i])
			kiki_display_d3d11_retain(shared[i]);
	}
	runtime_unlock(runtime);
	for (uint32_t i = 0u; i < KIKI_RUNTIME_SHARED_DISPLAY_CAPACITY; ++i) {
		uint64_t new_gen = atomic_fetch_add_explicit(
			&runtime->display_generation[i], 1u, memory_order_acq_rel) + 1u;
		if (shared[i]) {
			kiki_display_d3d11_reset(shared[i], new_gen);
			kiki_display_d3d11_release(shared[i]);
		}
	}
	if (runtime->mutex_initialized)
		host_mutex_unlock(&runtime->display_share_mutex);
}

uintptr_t runtime_display_text_frame_boundary_va(
	const kiki_runtime_t *runtime)
{
	const machine_profile_t *profile = runtime ? runtime->profile : NULL;
	const machine_radium_text_profile_t *radium =
		profile ? profile->radium_text : NULL;
	const machine_frame_timer_profile_t *timer =
		profile ? profile->frame_timer : NULL;
	if (radium && radium->frame_boundary_va)
		return radium->frame_boundary_va;
	if (radium && radium->layout !=
	        MACHINE_RADIUM_TEXT_LAYOUT_RADIUM_OBJECT)
		return 0;
	return timer && timer->verified ? timer->callback_va : 0;
}

int runtime_has_display_text_profile(const kiki_runtime_t *runtime)
{
	const machine_profile_t *profile = runtime ? runtime->profile : NULL;
	const machine_radium_text_profile_t *radium =
		profile ? profile->radium_text : NULL;
	uintptr_t frame_boundary =
		runtime_display_text_frame_boundary_va(runtime);
	if (!kiki_runtime_display_text_profile_valid(
	        radium, runtime ? runtime->platform :
	            KIKI_RUNTIME_PLATFORM_UNKNOWN,
	        frame_boundary))
		return 0;
	if (runtime->machine) {
		return runtime->machine->has_display_text(radium, frame_boundary);
	}
#ifdef KIKI_MACHINE_ONLY
	return 0;
#else
	if (runtime->platform != KIKI_RUNTIME_PLATFORM_SPIKE2_ARMHF)
		return 0;
	kiki_runtime_display_text_arm32_addresses_t addresses;
	return kiki_runtime_display_text_profile_resolve_arm32(
		radium, runtime->platform, runtime->image.load_bias,
		frame_boundary, &addresses) == 0;
#endif
}

static uint32_t runtime_display_text_source_mask(
	const kiki_runtime_t *runtime)
{
	const machine_radium_text_profile_t *radium =
		runtime && runtime->profile ? runtime->profile->radium_text : NULL;
	return kiki_runtime_display_text_profile_source_mask(radium);
}

static int runtime_has_guest_trace_profile(const kiki_runtime_t *runtime)
{
#ifdef KIKI_MACHINE_ONLY
	(void)runtime;
	return 0;
#else
	const machine_guest_trace_profile_t *profile =
		runtime && runtime->profile ? runtime->profile->guest_trace : NULL;
	if (!profile || !profile->verified || !profile->points ||
	    !profile->point_count ||
	    profile->point_count > KIKI_GUEST_TRACE_POINT_CAPACITY)
		return 0;
	for (size_t index = 0; index < profile->point_count; index++) {
		const machine_guest_trace_point_t *point = &profile->points[index];
		uint32_t resolved_address;
		uint32_t indirect_width = point->indirect_filter_width;
		uint32_t indirect_value_limit =
			indirect_width == 1u ? UINT32_C(0xff) : UINT32_MAX;
		if (!point->tag || !point->tag[0] ||
		    strlen(point->tag) >= KIKI_GUEST_TRACE_TAG_CAPACITY ||
		    !point->address ||
		    kiki_runtime_profile_resolve_arm32_rva(
		        runtime->platform, runtime->image.load_bias,
		        point->address, &resolved_address) != 0 ||
		    (point->register_filter_mask &&
		     (point->register_filter_index >=
			  ARM32_LINUX_GUEST_TRACE_REGISTER_COUNT ||
		      (point->register_filter_value &
		       ~point->register_filter_mask) != 0u)) ||
		    (!indirect_width &&
		     (point->indirect_filter_base || point->indirect_filter_offset ||
		      point->indirect_filter_dereference_count ||
		      point->indirect_filter_pointee_offset ||
		      point->indirect_filter_mask || point->indirect_filter_value)) ||
		    (indirect_width &&
		     ((indirect_width != 1u && indirect_width != 4u) ||
		      point->indirect_filter_base >
			  ARM32_LINUX_GUEST_TRACE_REGISTER_COUNT ||
		      point->indirect_filter_dereference_count > 1u ||
		      (point->indirect_filter_dereference_count == 0u &&
		       point->indirect_filter_pointee_offset != 0) ||
		      point->indirect_filter_offset < -256 ||
		      point->indirect_filter_offset > 256 ||
		      point->indirect_filter_pointee_offset < -256 ||
		      point->indirect_filter_pointee_offset > 256 ||
		      !point->indirect_filter_mask ||
		      (point->indirect_filter_mask & ~indirect_value_limit) != 0u ||
		      (point->indirect_filter_value &
		       ~point->indirect_filter_mask) != 0u)))
			return 0;
		for (size_t prior = 0; prior < index; prior++)
			if (profile->points[prior].address == point->address ||
			    strcmp(profile->points[prior].tag, point->tag) == 0)
				return 0;
	}
	return 1;
#endif
}

static void runtime_reset_display_text(kiki_runtime_t *runtime)
{
	if (!runtime)
		return;
	runtime_lock(runtime);
	runtime->display_text_generation++;
	/* Keep sequence monotonic for the lifetime of the runtime so a caller's
	 * after_sequence cursor remains valid across load/start/stop reuse. */
	runtime->display_text_supported =
		runtime_has_display_text_profile(runtime);
	memset(&runtime->display_text_frame, 0,
	       sizeof(runtime->display_text_frame));
	runtime->display_text_frame.struct_size =
		sizeof(runtime->display_text_frame);
	runtime->display_text_frame.frame_version =
		KIKI_DISPLAY_TEXT_FRAME_VERSION;
	runtime->display_text_frame.display_index = 0;
	runtime->display_text_frame.item_capacity =
		KIKI_DISPLAY_TEXT_ITEM_CAPACITY;
	runtime->display_text_frame.generation =
		runtime->display_text_generation;
	if (runtime->display_text_supported) {
		runtime->display_text_frame.flags =
			KIKI_DISPLAY_TEXT_FRAME_AVAILABLE |
			KIKI_DISPLAY_TEXT_FRAME_PROFILE_VERIFIED |
			KIKI_DISPLAY_TEXT_FRAME_PARTIAL;
		runtime->display_text_frame.captured_sources =
			runtime_display_text_source_mask(runtime);
	}
	runtime_unlock(runtime);
}

int runtime_ensure_state_directory(kiki_runtime_t *runtime, const char *relative)
{
	if (!runtime || !runtime->state_fs.initialized || !relative || !relative[0])
		return -1;
	char path[KIKI_PATH_CAPACITY];
	if (copy_path(path, sizeof(path), relative) != 0)
		return -1;
	for (char *cursor = path;; cursor++) {
		if (*cursor && !is_path_separator(*cursor))
			continue;
		char saved = *cursor;
		*cursor = '\0';
		if (kiki_host_fs_mkdir(&runtime->state_fs, path, 0775) != 0) {
			if (errno != EEXIST)
				return -1;
			kiki_host_fs_metadata_t metadata;
			if (kiki_host_fs_metadata(
			        &runtime->state_fs, path, 0, &metadata) != 0 ||
			    !metadata.is_directory)
				return -1;
		}
		if (!saved)
			break;
		*cursor = '/';
	}
	return 0;
}

static void runtime_sample_diagnostics(void *user, kiki_diagnostic_sample_t *sample);
static int32_t runtime_read_scheduler(
	const kiki_runtime_t *runtime,
	kiki_runtime_scheduler_diagnostics_t *diagnostics, int nonblocking,
	kiki_diagnostic_thread_context_t *contexts);
int32_t kiki_internal_fail(
	kiki_runtime_t *runtime, int32_t status, const char *message);

static int create_runtime_state_layout(kiki_runtime_t *runtime)
{
	if (!runtime || !runtime->state_path[0])
		return 0;
	int state_existed = 1;
	if (!runtime->state_fs.initialized) {
		kiki_path_metadata_t metadata;
		state_existed = kiki_path_stat(runtime->state_path, &metadata) == 0;
		if (kiki_host_fs_root_init(
		        &runtime->state_fs, runtime->state_path, 1) != 0)
			return -1;
		int overlaps_sysroot = runtime->sysroot_fs.initialized &&
			kiki_host_fs_roots_overlap(
				&runtime->sysroot_fs, &runtime->state_fs) != 0;
		int overlaps_game_root = runtime->game_root_fs.initialized &&
			kiki_host_fs_roots_overlap(
				&runtime->game_root_fs, &runtime->state_fs) != 0;
		if (overlaps_sysroot || overlaps_game_root) {
			kiki_host_fs_root_destroy(&runtime->state_fs);
			if (!state_existed)
				(void)kiki_path_rmdir(runtime->state_path);
			return -2;
		}
	}
	if (!runtime->state_lock.locked &&
	    kiki_host_fs_lock(
	        &runtime->state_fs, ".kiki-runtime.lock",
	        &runtime->state_lock) != 0)
		return -3;
	static const char *directories[] = {
		"connectivity/dump/cores",
		"data/nv",
		"dev/shm",
#if !defined(_WIN32)
		"gl-shader-cache",
#endif
		"media",
		"tmp/cache",
		"tmp/kiki",
		"tmp/kiki/home",
		"var/run/wpa_supplicant",
		"var/tmp",
	};
	for (size_t index = 0;
	     index < sizeof(directories) / sizeof(directories[0]); index++)
		if (runtime_ensure_state_directory(runtime, directories[index]) != 0)
			return -1;
	if (!runtime->profile || !runtime->profile->game_dir_name ||
	    !runtime->profile->game_dir_name[0])
		return -1;
	char game_nv_path[KIKI_PATH_CAPACITY];
	int written = snprintf(
		game_nv_path, sizeof(game_nv_path), "data/nv/%s",
		runtime->profile->game_dir_name);
	if (written < 0 || (size_t)written >= sizeof(game_nv_path) ||
	    runtime_ensure_state_directory(runtime, game_nv_path) != 0)
		return -1;
	return 0;
}

int32_t prepare_runtime_state(kiki_runtime_t *runtime)
{
	int layout_result = create_runtime_state_layout(runtime);
	if (layout_result == -2)
		return kiki_internal_fail(runtime, KIKI_STATUS_INVALID_ARGUMENT,
		            "writable state must be outside the read-only Stern and game roots");
	if (layout_result == -3)
		return kiki_internal_fail(runtime, KIKI_STATUS_INVALID_STATE,
		            "writable state is already owned by another runtime");
	if (layout_result != 0)
		return kiki_internal_fail(runtime, KIKI_STATUS_IO_ERROR,
		            "could not create the runtime state directory layout");
	return KIKI_STATUS_OK;
}

static int runtime_i2c_state_file(
	const kiki_runtime_t *runtime, uint8_t slave,
	char *path, size_t capacity)
{
	if (!runtime || !runtime->profile || !runtime->state_path[0] ||
	    !path || capacity == 0)
		return -1;
	int written = snprintf(
		path, capacity, "data/nv/%s/EEPROM/eeprom_%02x.bin",
		runtime->profile->game_dir_name,
		(unsigned)slave);
	return written < 0 || (size_t)written >= capacity ? -1 : 0;
}

/* The reference logs the EEPROM state file by absolute path
 * (usb/shim_eeprom.c:168/196); resolve the state-relative name against the
 * runtime state root for those lines. */
static void runtime_i2c_state_file_absolute(
	const kiki_runtime_t *runtime, const char *relative,
	char *absolute, size_t capacity)
{
	int written = snprintf(
		absolute, capacity, "%s/%s", runtime->state_path, relative);
	if (written < 0 || (size_t)written >= capacity)
		(void)snprintf(absolute, capacity, "%s", relative);
}

static int runtime_i2c_load(
	void *user, uint8_t slave, uint8_t *destination,
	size_t capacity, size_t *loaded_length)
{
	kiki_runtime_t *runtime = (kiki_runtime_t *)user;
	if (!destination || !loaded_length)
		return -1;
	*loaded_length = 0;
	char path[KIKI_PATH_CAPACITY];
	if (runtime_i2c_state_file(runtime, slave, path, sizeof(path)) != 0 ||
	    !runtime->state_fs.initialized) {
		if (getenv("KIKI_LOG_NODEBUS"))
			EEPROM_LOG(
				stderr,
				"[eeprom_%02x] persistence FALLBACK: "
				"runtime state root unavailable; starting blank\n",
				(unsigned)slave);
		return -1;
	}
	FILE *file = kiki_host_fs_open(&runtime->state_fs, path, 0, "rb");
	if (!file) {
		/* Never hand an erased image to a running guest when
		 * an existing save was inaccessible. A missing chip is normal. */
		int open_error = errno;
		if (runtime->machine && open_error != ENOENT) {
			EEPROM_LOG(stderr, "[eeprom_%02x] failed to open %s: %s\n",
				(unsigned)slave, path, strerror(open_error));
			return -1;
		}
		if (getenv("KIKI_LOG_NODEBUS")) {
			if (open_error == ENOENT)
				EEPROM_LOG(
					stderr,
					"[eeprom_%02x] no prior file at %s; "
					"starting blank (0xff fill)\n",
					(unsigned)slave, path);
			else
				EEPROM_LOG(
					stderr,
					"[eeprom_%02x] load FALLBACK at %s: %s; "
					"starting blank\n",
					(unsigned)slave, path, strerror(open_error));
		}
		return 0;
	}
	size_t count = fread(destination, 1, capacity, file);
	int failed = ferror(file) != 0;
	if (fclose(file) != 0)
		failed = 1;
	if (failed) {
		if (getenv("KIKI_LOG_NODEBUS"))
			EEPROM_LOG(
				stderr,
				"[eeprom_%02x] FAILED to load %s: %s\n",
				(unsigned)slave, path, strerror(errno));
		return -1;
	}
	*loaded_length = count;
	{
		char absolute[KIKI_PATH_CAPACITY];
		runtime_i2c_state_file_absolute(
			runtime, path, absolute, sizeof(absolute));
		EEPROM_LOG(
			stderr,
			"[eeprom_%02x] loaded %zu bytes from %s\n",
			(unsigned)slave, count, absolute);
	}
	return 0;
}

/* Stage complete images before publishing. Keep the primary in place even
 * while replacing its one backup, so a failed save never removes it. */
static int runtime_i2c_stage(
	kiki_runtime_t *runtime, const char *path, const uint8_t *data, size_t size)
{
	FILE *file = kiki_host_fs_open(&runtime->state_fs, path, 0, "wb");
	if (!file)
		return -1;
	int failed = fwrite(data, 1, size, file) != size ||
		kiki_host_fs_stream_sync(file) != 0;
	if (fclose(file) != 0)
		failed = 1;
	return failed ? -1 : 0;
}

static int runtime_i2c_backup(kiki_runtime_t *runtime, const char *path)
{
	FILE *file = kiki_host_fs_open(&runtime->state_fs, path, 0, "rb");
	if (!file)
		return errno == ENOENT ? 0 : -1;
	uint8_t previous[SPIKE2_I2C_EEPROM_SIZE];
	size_t count = fread(previous, 1, sizeof(previous), file);
	int failed = ferror(file);
	if (fclose(file) != 0 || failed)
		return -1;

	char backup[KIKI_PATH_CAPACITY + 4], temp[KIKI_PATH_CAPACITY + 8];
	snprintf(backup, sizeof(backup), "%s.bak", path);
	snprintf(temp, sizeof(temp), "%s.tmp", backup);
	if (runtime_i2c_stage(runtime, temp, previous, count) == 0 &&
	    kiki_host_fs_rename(&runtime->state_fs, temp, backup, 1) == 0)
		return 0;
	int saved_errno = errno;
	(void)kiki_host_fs_unlink(&runtime->state_fs, temp);
	errno = saved_errno;
	return -1;
}

static int runtime_i2c_save(
	void *user, uint8_t slave, const uint8_t *source, size_t length)
{
	kiki_runtime_t *runtime = (kiki_runtime_t *)user;
	char path[KIKI_PATH_CAPACITY];
	if (!source || runtime_i2c_state_file(runtime, slave, path, sizeof(path)) != 0)
		return -1;
	char temp[KIKI_PATH_CAPACITY + 4];
	snprintf(temp, sizeof(temp), "%s.tmp", path);
	int staged = runtime_i2c_stage(runtime, temp, source, length);
	if (staged != 0 && errno == ENOENT) {
		char directory[KIKI_PATH_CAPACITY];
		snprintf(directory, sizeof(directory), "data/nv/%s/EEPROM",
			runtime->profile->game_dir_name);
		if (runtime_ensure_state_directory(runtime, directory) == 0)
			staged = runtime_i2c_stage(runtime, temp, source, length);
	}
	if (staged != 0 ||
	    (!runtime->machine && runtime_i2c_backup(runtime, path) != 0) ||
	    kiki_host_fs_rename(&runtime->state_fs, temp, path, 1) != 0) {
		int saved_errno = errno;
		(void)kiki_host_fs_unlink(&runtime->state_fs, temp);
		EEPROM_LOG(stderr, "[eeprom_%02x] failed to save %s: %s\n",
			(unsigned)slave, path, strerror(saved_errno));
		return -1;
	}
	if (kiki_diagnostic_getenv("KIKI_EEPROM_LOG"))
		EEPROM_LOG(stderr, "[eeprom_%02x] flushed %zu bytes to %s\n",
			(unsigned)slave, length, path);
	return 0;
}

#ifndef KIKI_MACHINE_ONLY
enum { EEPROM_BATCH_MS = 1000, EEPROM_RETRY_MS = 3000 };

typedef struct {
	uint8_t slave;
	uint8_t data[SPIKE2_I2C_EEPROM_SIZE];
	uint64_t due_ms;
	int final_retry, failed;
} pending_eeprom_t;

struct eeprom_writer {
	host_thread_t *thread;
	host_mutex_t mutex;
	host_cond_t wake;
	int closing;
	pending_eeprom_t pending[SPIKE2_I2C_EEPROM_COUNT];
};

/* Only the guest touches live EEPROM memory. A burst overwrites one pending
 * image without moving its deadline, even when the disk is behind. */
static int runtime_i2c_queue(
	void *user, uint8_t slave, const uint8_t *source, size_t length)
{
	kiki_runtime_t *runtime = user;
	struct eeprom_writer *writer = runtime->eeprom_writer;
	for (size_t i = 0; i < SPIKE2_I2C_EEPROM_COUNT; ++i) {
		pending_eeprom_t *slot = &writer->pending[i];
		if (slot->slave != slave || length != sizeof(slot->data))
			continue;
		host_mutex_lock(&writer->mutex);
		memcpy(slot->data, source, length);
		if (!slot->due_ms) {
			slot->due_ms = host_now_ms() + EEPROM_BATCH_MS;
			host_cond_signal(&writer->wake);
		}
		host_mutex_unlock(&writer->mutex);
		return 0;
	}
	return -1;
}

static void runtime_i2c_worker(void *user)
{
	kiki_runtime_t *runtime = user;
	struct eeprom_writer *writer = runtime->eeprom_writer;
	uint8_t image[SPIKE2_I2C_EEPROM_SIZE];
	host_mutex_lock(&writer->mutex);
	for (;;) {
		pending_eeprom_t *next = NULL;
		for (size_t i = 0; i < SPIKE2_I2C_EEPROM_COUNT; ++i) {
			pending_eeprom_t *slot = &writer->pending[i];
			if (slot->due_ms && (!next || slot->due_ms < next->due_ms))
				next = slot;
		}
		if (!next) {
			if (writer->closing)
				break;
			host_cond_wait(&writer->wake, &writer->mutex);
			continue;
		}
		uint64_t now = host_now_ms();
		if (next->due_ms > now) {
			host_cond_timedwait(&writer->wake, &writer->mutex,
				(unsigned)(next->due_ms - now));
			continue;
		}

		/* Clear before unlocking. New writes during I/O schedule their own
		 * save, and a retry always uses the newest bytes in the slot. */
		memcpy(image, next->data, sizeof(image));
		next->due_ms = 0;
		host_mutex_unlock(&writer->mutex);
		int failed = runtime_i2c_save(runtime, next->slave, image, sizeof(image));
		host_mutex_lock(&writer->mutex);
		next->failed = failed;
		if (failed && !next->final_retry) {
			next->final_retry = writer->closing;
			next->due_ms = host_now_ms() + EEPROM_RETRY_MS;
		}
	}
	host_mutex_unlock(&writer->mutex);
}

static int runtime_i2c_finish(kiki_runtime_t *runtime)
{
	struct eeprom_writer *writer = runtime->eeprom_writer;
	if (!writer)
		return 0;
	host_mutex_lock(&writer->mutex);
	writer->closing = 1;
	for (size_t i = 0; i < SPIKE2_I2C_EEPROM_COUNT; ++i)
		if (writer->pending[i].due_ms)
			writer->pending[i].due_ms = 1;
	host_cond_signal(&writer->wake);
	host_mutex_unlock(&writer->mutex);
	host_thread_join(writer->thread);
	/* Queue acceptance cleared dirty. Only after the writer and guest have
	 * stopped can we safely return uncommitted images to the live bus. */
	int failed = 0;
	for (size_t i = 0; i < SPIKE2_I2C_EEPROM_COUNT; ++i) {
		if (!writer->pending[i].failed) continue;
		runtime->i2c.eeprom[i].dirty = 1;
		failed = 1;
	}
	runtime->i2c.persistence.save = runtime_i2c_save;
	runtime->eeprom_writer = NULL;
	host_cond_destroy(&writer->wake);
	host_mutex_destroy(&writer->mutex);
	free(writer);
	return failed;
}

static void runtime_i2c_begin(kiki_runtime_t *runtime)
{
	if (!runtime->i2c.persistence.save)
		return;
	/* Without a worker, retain dirty bytes for stop instead of doing disk
	 * I/O on each emulated I2C transaction. */
	runtime->i2c.persistence.flush_on_write = 0;
	struct eeprom_writer *writer = calloc(1, sizeof(*writer));
	if (!writer)
		return;
	for (size_t i = 0; i < SPIKE2_I2C_EEPROM_COUNT; ++i)
		writer->pending[i].slave = runtime->i2c.eeprom[i].slave;
	host_mutex_init(&writer->mutex);
	host_cond_init(&writer->wake);
	runtime->eeprom_writer = writer;
	writer->thread = host_thread_create(runtime_i2c_worker, runtime);
	if (writer->thread) {
		runtime->i2c.persistence.save = runtime_i2c_queue;
		runtime->i2c.persistence.flush_on_write = 1;
		return;
	}
	runtime_i2c_finish(runtime);
}
#endif

spike2_i2c_persistence_t runtime_i2c_persistence(
	kiki_runtime_t *runtime)
{
	spike2_i2c_persistence_t persistence = {
		.user = runtime,
	};
	if (runtime && runtime->state_path[0]) {
		persistence.load = runtime_i2c_load;
		persistence.save = runtime_i2c_save;
		persistence.flush_on_write = 1;
	} else if (runtime && getenv("KIKI_LOG_NODEBUS") &&
	           !runtime->i2c_persistence_fallback_logged) {
		runtime->i2c_persistence_fallback_logged = 1;
		EEPROM_LOG(
			stderr,
			"[nodebus] EEPROM persistence FALLBACK: no runtime state root; "
			"using in-memory dirty images\n");
	}
	return persistence;
}

static void runtime_node_firmware_diagnostics(
	const kiki_runtime_t *runtime,
	uint8_t node,
	kiki_node_firmware_diagnostics_t *diagnostics)
{
	memset(diagnostics, 0, sizeof(*diagnostics));
	diagnostics->struct_size = sizeof(*diagnostics);
	diagnostics->diagnostics_version = KIKI_NODE_FIRMWARE_DIAGNOSTICS_VERSION;
	diagnostics->node = node;
	const machine_nodebus_profile_t *nodebus =
		runtime && runtime->profile ? runtime->profile->nodebus : NULL;
	if (!nodebus)
		return;
	diagnostics->firmware_v1 = nodebus->firmware_v1;
	diagnostics->firmware_v2 = nodebus->firmware_v2;
	diagnostics->firmware_v3 = nodebus->firmware_v3;
	diagnostics->firmware_v0 = nodebus->firmware_v0;
#ifndef KIKI_MACHINE_ONLY
	kiki_runtime_spike2_firmware_probe_t probe;
	if (kiki_runtime_spike2_probe_firmware_version(
		runtime->profile, runtime->image.load_bias,
		&runtime->game_memory, node, &probe)) {
		diagnostics->firmware_v1 = probe.firmware_v1;
		diagnostics->firmware_v2 = probe.firmware_v2;
		diagnostics->firmware_v3 = probe.firmware_v3;
		diagnostics->firmware_v0 = probe.firmware_v0;
	}
	diagnostics->reader_stage = probe.reader_stage;
	diagnostics->chip_id = probe.chip_id;
	diagnostics->key1 = probe.key1;
	diagnostics->key2 = probe.key2;
	diagnostics->node_record_va = probe.node_record_va;
	diagnostics->firmware_list_head_va = probe.firmware_list_head_va;
	diagnostics->firmware_record_va = probe.firmware_record_va;
	diagnostics->classifier_status = probe.classifier_status;
	diagnostics->valid_gate = probe.valid_gate;
	diagnostics->simple_gate = probe.simple_gate;
#endif
	if (!nodebus->slot_versions)
		return;
	for (size_t index = 0; index < nodebus->slot_version_count; index++) {
		const machine_nodebus_slot_version_t *version =
			&nodebus->slot_versions[index];
		if (version->slot != node)
			continue;
		diagnostics->firmware_v1 = version->firmware_v1;
		diagnostics->firmware_v2 = version->firmware_v2;
		diagnostics->firmware_v3 = version->firmware_v3;
		diagnostics->firmware_v0 = version->firmware_v0;
		break;
	}
}

/* Monotonic clock for the UART's deferred response delivery. */
/* Node-bus contract switch, both platforms. Default: the reference runtime's
 * contract (a guest UART write is never refused on host lighting state; a
 * bounded guest reads). KIKI_NODEBUS_CONTRACT=legacy restores the
 * reservation gates and the unbounded read for comparison. */
int runtime_nodebus_contract_legacy(void)
{
	const char *contract = kiki_diagnostic_getenv("KIKI_NODEBUS_CONTRACT");
	return contract && strcmp(contract, "legacy") == 0;
}

uint64_t runtime_uart_monotonic_ns(void *user)
{
	return runtime_device_now_ns((const kiki_runtime_t *)user);
}

/* Resolve the engine lazily. Devices may bind before an image is loaded. */
int runtime_read_guest_memory(
	void *user, uint64_t address, void *destination, size_t length)
{
	kiki_runtime_t *runtime = (kiki_runtime_t *)user;
	if (!runtime || !runtime->cpu || address + length < address)
		return -1;
	return !length || kiki_cpu_read_memory(runtime->cpu, address, destination, length) == KIKI_CPU_OK
		       ? 0
		       : -1;
}

/* For host worker/UI threads: serialized with dispatch so a read can never
 * race a mapping mutation. In-dispatch callers must keep using
 * runtime_read_guest_memory (the process lock is not recursive). */

int runtime_write_guest_memory(
	void *user, uint64_t address, const void *source, size_t length)
{
	kiki_runtime_t *runtime = (kiki_runtime_t *)user;
	if (!runtime || !runtime->cpu || address + length < address)
		return -1;
	return !length || kiki_cpu_write_memory(runtime->cpu, address, source, length) == KIKI_CPU_OK
		       ? 0
		       : -1;
}

/* Lock-free reader for the harness snapshot path: copies straight off the
 * shared game backing without stopping emulation or taking the process lock
 * (the devbus snapshot contract). */
int runtime_read_guest_memory_direct(
	void *user, uint64_t address, void *destination, size_t length)
{
	kiki_runtime_t *runtime = (kiki_runtime_t *)user;
	if (!runtime || !runtime->game_memory.host || address + length < address)
		return -1;
	uint64_t memory_base = runtime->game_memory.base;
	if (address < memory_base)
		return -1;
	uint64_t memory_offset = address - memory_base;
	if (memory_offset > runtime->game_memory.size ||
	    length > runtime->game_memory.size - (size_t)memory_offset)
		return -1;
	const uint8_t *source =
		(const uint8_t *)guest_to_host(&runtime->game_memory, address);
	if (!source)
		return -1;
	memcpy(destination, source, length);
	return 0;
}

int runtime_write_mixer(void *user, const kiki_audio_mixer_command_t *command)
{
	kiki_runtime_t *runtime = user;
	return spike_audio_gain_mixer(&runtime->audio_gain, command);
}

size_t runtime_write_pcm(
	void *user, const int16_t *interleaved_samples, size_t frame_count)
{
	kiki_runtime_t *runtime = (kiki_runtime_t *)user;
	if (!runtime)
		return 0;
	/* KIKI_AUDIO_TAP=1: append every guest-submitted frame to
	 * audio_tap.pcm (interleaved stereo S16_LE at the ring rate) ahead of
	 * ring pacing. An audible artifact present in this dump originates in
	 * the guest's submitted PCM. audio_output_tap.pcm records the applied
	 * hardware gain before host playback.
	 * Single-producer path, so the lazy gate needs no synchronization. */
	static int tap_state; /* 0 unknown, 1 on, -1 off */
	if (tap_state == 0)
		tap_state = kiki_diagnostic_getenv("KIKI_AUDIO_TAP") ? 1 : -1;
	if (tap_state == 1)
		(void)kiki_run_log_write(
			"audio_tap.pcm", interleaved_samples,
			frame_count * KIKI_AUDIO_RING_FRAME_BYTES);
	int16_t scaled[2048 * 2];
#ifndef KIKI_MACHINE_ONLY
	int16_t cabinet[2048 * 2];
	int cabinet_mix = runtime->platform == KIKI_RUNTIME_PLATFORM_SPIKE2_ARMHF &&
		spike_cabinet_audio_active(&runtime->cabinet_audio);
#endif
	size_t total = 0;
	while (total < frame_count) {
		size_t frames = frame_count - total;
		if (frames > 2048) frames = 2048;
#ifndef KIKI_MACHINE_ONLY
		if (cabinet_mix) {
			/* A short cabinet stream (underrun) mixes silence for the rest. */
			size_t cabinet_frames = spike_cabinet_audio_pop(
				&runtime->cabinet_audio, cabinet, frames);
			spike_audio_gain_apply_spike2_cabinet(&runtime->audio_gain,
				interleaved_samples + total * 2, cabinet, cabinet_frames,
				scaled, frames);
		} else
#endif
		if (runtime->machine && runtime->machine->apply_audio) {
			runtime->machine->apply_audio(runtime,
				interleaved_samples + total * 2, scaled, frames);
		} else {
			spike_audio_gain_apply(&runtime->audio_gain,
				interleaved_samples + total * 2, scaled, frames);
		}
		if (tap_state == 1)
			(void)kiki_run_log_write("audio_output_tap.pcm", scaled,
				frames * KIKI_AUDIO_RING_FRAME_BYTES);
		size_t written = kiki_audio_ring_write(&runtime->audio_outputs, scaled, frames);
		total += written;
		if (written < frames) break;
	}
	return total;
}

#ifndef KIKI_MACHINE_ONLY
/* Spike 2's cabinet speaker stream (/dev/kiki-audio-cabinet). It is queued
 * and mixed into the backbox stream by runtime_write_pcm, which owns pacing,
 * so this sink accepts every frame. KIKI_AUDIO_TAP also dumps it to
 * audio_cabinet_tap.pcm. */
static size_t runtime_write_cabinet_pcm(
	void *user, const int16_t *interleaved_samples, size_t frame_count)
{
	kiki_runtime_t *runtime = (kiki_runtime_t *)user;
	if (!runtime)
		return 0;
	static int tap_state; /* 0 unknown, 1 on, -1 off; single producer */
	if (tap_state == 0)
		tap_state = kiki_diagnostic_getenv("KIKI_AUDIO_TAP") ? 1 : -1;
	if (tap_state == 1)
		(void)kiki_run_log_write(
			"audio_cabinet_tap.pcm", interleaved_samples,
			frame_count * KIKI_AUDIO_RING_FRAME_BYTES);
	return spike_cabinet_audio_push(
		&runtime->cabinet_audio, interleaved_samples, frame_count);
}
#endif

/* What the sink still holds and how much silence it has padded. Audio pacing
 * anchors the guest's lead to these (see pace_audio_write). */
void runtime_pcm_sink_state(
	void *user, size_t *pending_frames, uint64_t *underrun_frames)
{
	kiki_runtime_t *runtime = (kiki_runtime_t *)user;
	kiki_audio_ring_stats_t stats;
	if (!runtime)
		return;
	memset(&stats, 0, sizeof(stats));
	kiki_audio_ring_get_stats(&runtime->audio_outputs, &stats);
	*pending_frames = stats.queued_frames;
	*underrun_frames = stats.underrun_frames;
}

uint64_t runtime_feedback_clock(void *user)
{
	return runtime_device_now_ms((const kiki_runtime_t *)user);
}

#ifndef KIKI_MACHINE_ONLY
/* The primary panel descriptor when it applies: Spike 2 only. Titles that
 * declare a non-standard primary panel (e.g. a playfield LCD) use that size;
 * standard Spike 2 backbox LCD titles default to their native 1360x768 panel
 * (avoiding 2x pixel rasterization and readback overhead) unless
 * KIKI_SPIKE2_DISPLAY_1080P=1 opts into upscaled 1920x1080 presentation. */
static const machine_primary_display_t *runtime_primary_display(
	const machine_profile_t *profile, kiki_runtime_platform_t platform)
{
	static const machine_primary_display_t spike2_native_backbox_display = {
		.width = 1360u,
		.height = 768u,
		.rotation_degrees = 0u,
		.label = "Backbox LCD",
	};
	if (platform != KIKI_RUNTIME_PLATFORM_SPIKE2_ARMHF)
		return NULL;
	if (profile && profile->primary_display) {
		const machine_primary_display_t *primary = profile->primary_display;
		if (primary->width != 0 && primary->height != 0 &&
		    (primary->rotation_degrees == 0 ||
		     primary->rotation_degrees == 180))
			return primary;
	}
	const char *upscale = kiki_diagnostic_getenv("KIKI_SPIKE2_DISPLAY_1080P");
	if (upscale && upscale[0] == '1' && upscale[1] == '\0')
		return NULL;
	return &spike2_native_backbox_display;
}
#endif

static uint8_t *runtime_acquire_rgb24(
	void *user, size_t byte_count, void **out_token)
{
	kiki_runtime_t *runtime = (kiki_runtime_t *)user;
	if (!runtime || !out_token || runtime->primary_display_write.store)
		return NULL;
	if (!kiki_display_frame_begin_write(
	        &runtime->display_frames, byte_count,
	        &runtime->primary_display_write))
		return NULL;
	*out_token = &runtime->primary_display_write;
	return runtime->primary_display_write.pixels;
}

static void runtime_finish_rgb24(
	void *user, void *token, uint64_t presented_us, int commit)
{
	(void)user;
	kiki_display_frame_write_t *write = (kiki_display_frame_write_t *)token;
	if (!write)
		return;
	if (commit)
		kiki_display_frame_commit_write(write, presented_us);
	else
		kiki_display_frame_abort_write(write);
}

static uint8_t *runtime_acquire_secondary_rgb24(
	void *user, uint32_t width, uint32_t height, size_t byte_count,
	void **out_token)
{
	kiki_runtime_t *runtime = (kiki_runtime_t *)user;
	if (!runtime || !out_token || !runtime->secondary_display_available ||
	    runtime->secondary_display_write.store)
		return NULL;
	kiki_display_frame_info_t info;
	kiki_display_frame_get_info(&runtime->secondary_frames, &info);
	if (width != info.width || height != info.height ||
	    byte_count != info.frame_bytes)
		return NULL;
	if (!kiki_display_frame_begin_write(
	        &runtime->secondary_frames, byte_count,
	        &runtime->secondary_display_write))
		return NULL;
	*out_token = &runtime->secondary_display_write;
	return runtime->secondary_display_write.pixels;
}

static void runtime_finish_secondary_rgb24(
	void *user, void *token, uint64_t presented_us, int commit)
{
	kiki_runtime_t *runtime = (kiki_runtime_t *)user;
	kiki_display_frame_write_t *write = (kiki_display_frame_write_t *)token;
	if (!write)
		return;
	if (commit) {
		kiki_display_frame_commit_write(write, presented_us);
		if (runtime && !runtime->secondary_first_logged) {
			runtime->secondary_first_logged = 1;
			kiki_run_log_fprintf(stderr, "runtime.log",
				"[display] secondary display %ux%u published its first frame\n",
				(unsigned)runtime->secondary_frames.info.width,
				(unsigned)runtime->secondary_frames.info.height);
		}
	} else {
		kiki_display_frame_abort_write(write);
	}
}

void runtime_publish_display_text(
	void *user, const kiki_linux_display_text_frame_t *observed)
{
	kiki_runtime_t *runtime = (kiki_runtime_t *)user;
	if (!runtime || !observed ||
	    observed->item_count > KIKI_LINUX_DISPLAY_TEXT_ITEM_CAPACITY)
		return;
	runtime_lock(runtime);
	if (!runtime->display_text_supported ||
	    kiki_runtime_display_text_contents_equal(
	        &runtime->display_text_frame, observed)) {
		runtime_unlock(runtime);
		return;
	}
	kiki_display_text_frame_t *frame = &runtime->display_text_frame;
	uint64_t generation = runtime->display_text_generation;
	uint64_t sequence = ++runtime->display_text_sequence;
	memset(frame, 0, sizeof(*frame));
	frame->struct_size = sizeof(*frame);
	frame->frame_version = KIKI_DISPLAY_TEXT_FRAME_VERSION;
	frame->display_index = 0;
	frame->flags = KIKI_DISPLAY_TEXT_FRAME_AVAILABLE |
		KIKI_DISPLAY_TEXT_FRAME_PROFILE_VERIFIED |
		KIKI_DISPLAY_TEXT_FRAME_PARTIAL;
	if (observed->flags & KIKI_LINUX_DISPLAY_TEXT_FRAME_OVERFLOW)
		frame->flags |= KIKI_DISPLAY_TEXT_FRAME_OVERFLOW;
	frame->captured_sources = runtime_display_text_source_mask(runtime);
	frame->item_capacity = KIKI_DISPLAY_TEXT_ITEM_CAPACITY;
	frame->item_count = observed->item_count;
	frame->generation = generation;
	frame->sequence = sequence;
	frame->frame_number = observed->frame_number;
	frame->captured_us = observed->captured_us;
	for (uint32_t index = 0; index < observed->item_count; index++) {
		const kiki_linux_display_text_item_t *source =
			&observed->items[index];
		kiki_display_text_item_t *destination = &frame->items[index];
		destination->struct_size = sizeof(*destination);
		destination->source = source->source;
		destination->flags = source->flags;
		destination->draw_order = source->draw_order;
		destination->name_bytes = source->name_bytes;
		destination->text_bytes = source->text_bytes;
		destination->element_id = source->element_id;
		memcpy(destination->name_utf8, source->name_utf8,
		       source->name_bytes + 1u);
		memcpy(destination->text_utf8, source->text_utf8,
		       source->text_bytes + 1u);
	}
	runtime_unlock(runtime);
}

static void runtime_devbus_lamp(
	uint8_t slot, uint16_t index, uint8_t active, uint8_t level,
	uint8_t fade, uint8_t fade_time, const char *source, void *user)
{
	kiki_runtime_t *runtime = (kiki_runtime_t *)user;
	if (runtime)
		kiki_devbus_note_lamp(
			runtime->devbus, slot, index, active, level, fade, fade_time,
			source);
}

static int runtime_devbus_driver(
	uint8_t slot, uint8_t index, const machine_driver_t *driver,
	uint8_t level, uint16_t duration_ms, const char *source, void *user)
{
	kiki_runtime_t *runtime = (kiki_runtime_t *)user;
#ifndef KIKI_MACHINE_ONLY
	if (!runtime_driver_observer(slot, index, driver, level, duration_ms, source, user)) return 0;
#endif
	if (runtime)
		kiki_devbus_note_driver(
			runtime->devbus, slot, index, level, duration_ms, source);
	/* Chain to main's mech-feedback observer (motor end-position switches)
	 * so both consumers ride the single driver-observer slot. */
	return 1;
}

static void runtime_devbus_servo(
	uint8_t slot, uint8_t index, uint8_t active, uint16_t position,
	uint16_t duration_ms, const char *source, void *user)
{
	kiki_runtime_t *runtime = (kiki_runtime_t *)user;
	if (runtime)
		kiki_devbus_note_servo(
			runtime->devbus, slot, index, active, position, duration_ms,
			source);
}

static void runtime_devbus_topper(
	uint8_t slot, uint8_t index, const char *letter, uint8_t active,
	uint8_t level, const char *source, void *user)
{
	kiki_runtime_t *runtime = (kiki_runtime_t *)user;
	if (runtime)
		kiki_devbus_note_topper(
			runtime->devbus, slot, index, letter, active, level, source);
}

static void runtime_log_volume_switch(
	const machine_switch_t *sw, int closed, const char *source)
{
	if (sw && sw->channel == 0 &&
	    (sw->bit_idx == 9 || sw->bit_idx == 10 ||
	     sw->bit_idx == 18 || sw->bit_idx == 19))
		kiki_run_log_printf("audio_control.log",
			"[audio-control] input %s manual=%s closed=%d source=%s\n",
			sw->address, sw->manual_id, closed, source ? source : "unknown");
}

void runtime_devbus_switch(
	const machine_switch_t *sw, int closed, const char *source, void *user)
{
	kiki_runtime_t *runtime = (kiki_runtime_t *)user;
	if (runtime) {
		kiki_devbus_note_switch(runtime->devbus, sw, closed, source);
		runtime_log_volume_switch(sw, closed, source);
	}
}

void runtime_install_devbus_observers(kiki_runtime_t *runtime)
{
	nodebus_output_set_lamp_observer(
		&runtime->output_sink, runtime_devbus_lamp, runtime);
	nodebus_output_set_driver_observer(
		&runtime->output_sink, runtime_devbus_driver, runtime);
	nodebus_output_set_servo_observer(
		&runtime->output_sink, runtime_devbus_servo, runtime);
	nodebus_output_set_topper_letter_observer(
		&runtime->output_sink, runtime_devbus_topper, runtime);
	if (runtime->machine)
		runtime->machine->bind_switches(runtime);
}

uint64_t runtime_take_present(kiki_runtime_t *runtime, int *trace)
{
	if (kiki_pending_present_runtime != runtime)
		return 0;
	uint64_t sequence = kiki_pending_present_sequence;
	*trace = kiki_pending_present_trace;
	kiki_pending_present_runtime = NULL;
	kiki_pending_present_sequence = 0;
	kiki_pending_present_trace = 0;
	return sequence;
}

static int runtime_submit_owned_gl(
	void *user, uint8_t *commands, size_t command_bytes,
	uint8_t **response, size_t *response_bytes)
{
	kiki_runtime_t *runtime = (kiki_runtime_t *)user;
	if (!runtime || !runtime->gl_renderer) {
		free(commands);
		return -1;
	}
	uint64_t last_submitted_present = 0;
	int result = kiki_gl_renderer_submit_owned(
		runtime->gl_renderer, commands, command_bytes,
		response, response_bytes, &last_submitted_present);
	if (result == 0 && last_submitted_present) {
		kiki_pending_present_runtime = runtime;
		kiki_pending_present_sequence = last_submitted_present;
		kiki_pending_present_trace = 0;
		if (runtime->boot_present_trace) {
			uint64_t now_ms = host_now_ms();
			if (kiki_present_trace_runtime != runtime) {
				kiki_present_trace_runtime = runtime;
				kiki_present_trace_last_ms = 0;
				kiki_present_trace_ordinal = 0;
			}
			uint64_t gap_ms = kiki_present_trace_last_ms &&
				now_ms >= kiki_present_trace_last_ms
					? now_ms - kiki_present_trace_last_ms : 0;
			uint64_t ordinal = ++kiki_present_trace_ordinal;
			kiki_present_trace_last_ms = now_ms;
			kiki_pending_present_trace =
				ordinal <= UINT64_C(8) || gap_ms >= UINT64_C(1000);
			if (kiki_pending_present_trace)
				kiki_run_log_fprintf(stderr, "runtime.log",
					"[boot-present-runtime] accepted ordinal=%llu "
					"gap_ms=%llu sequence=%llu bytes=%llu\n",
					(unsigned long long)ordinal,
					(unsigned long long)gap_ms,
					(unsigned long long)last_submitted_present,
					(unsigned long long)command_bytes);
		}
	} else if (result != 0 &&
	           kiki_pending_present_runtime == runtime) {
		/* The interposer forwards the DRM flip even when its immediately
		 * preceding present write fails. Never let that flip consume an
		 * older successful sequence and suppress the conservative fallback. */
		kiki_pending_present_runtime = NULL;
		kiki_pending_present_sequence = 0;
		kiki_pending_present_trace = 0;
	}
	if (result != 0) {
		runtime_lock(runtime);
		snprintf(
			runtime->error, sizeof(runtime->error),
			"in-process GLES submission failed: %s",
			kiki_gl_renderer_last_error(runtime->gl_renderer));
		set_state_locked(runtime, KIKI_RUNTIME_FAILED);
		if (!runtime->first_error[0])
			copy_path(runtime->first_error, sizeof(runtime->first_error), runtime->error);
		runtime->stop_requested = 1;
		runtime_unlock(runtime);
		if (runtime->machine)
			runtime->machine->request_stop(runtime);
#ifndef KIKI_MACHINE_ONLY
		else
			arm32_linux_request_stop(&runtime->linux);
#endif
	}
	return result;
}

/* Other machines still supply a borrowed command span. */
int runtime_submit_gl(
	void *user, const uint8_t *commands, size_t command_bytes,
	uint8_t **response, size_t *response_bytes)
{
	if (!commands || !command_bytes) return -1;
	uint8_t *copy = malloc(command_bytes);
	if (!copy) return -1;
	memcpy(copy, commands, command_bytes);
	return runtime_submit_owned_gl(user, copy, command_bytes, response, response_bytes);
}

int runtime_submit_video(
	void *user, const uint8_t *request, size_t request_bytes)
{
	kiki_runtime_t *runtime = (kiki_runtime_t *)user;
	if (!runtime || !runtime->video_manager)
		return -1;
	if (runtime->machine)
		return runtime->machine->submit_video(runtime, request, request_bytes);
	kiki_video_status_t result = kiki_video_manager_submit(
		runtime->video_manager, request, request_bytes);
	return result == KIKI_VIDEO_STATUS_OK ? 0 : -1;
}

int runtime_exchange_video(
	void *user, const uint8_t *request, size_t request_bytes,
	uint8_t **response, size_t *response_bytes)
{
	kiki_runtime_t *runtime = (kiki_runtime_t *)user;
	if (!runtime || !runtime->video_manager || !response || !response_bytes)
		return -1;
	kiki_video_status_t result = kiki_video_manager_exchange(
		runtime->video_manager, request, request_bytes,
		response, response_bytes);
	return result == KIKI_VIDEO_STATUS_OK ? 0 : -1;
}

#ifndef KIKI_MACHINE_ONLY
static int runtime_open_video_file(void *user, uint32_t cookie, FILE *file,
	const kiki_host_fs_extent_t *extent, uint8_t **response, size_t *response_bytes)
{
	kiki_runtime_t *runtime = user;
	if (!runtime || !runtime->video_manager) { fclose(file); return -1; }
	return kiki_video_manager_open_media_file_extent(runtime->video_manager,
		cookie, file, extent, response, response_bytes) == KIKI_VIDEO_STATUS_OK ? 0 : -1;
}
#endif

void runtime_initialize_outputs(kiki_runtime_t *runtime)
{
	kiki_output_ring_init(&runtime->outputs);
	kiki_output_levels_reader_reset(&runtime->output_levels_reader);
	kiki_coil_ring_init(&runtime->coil_outputs);
	nodebus_output_sink_init(
		&runtime->output_sink, runtime->profile,
		&runtime->outputs, &runtime->coil_outputs);
	nodebus_output_sink_set_optional_features(
		&runtime->output_sink, runtime->optional_node_features);
	nodebus_output_sink_set_clock(
		&runtime->output_sink, runtime_feedback_clock, runtime);
	runtime_install_devbus_observers(runtime);
}

void runtime_reset_outputs(kiki_runtime_t *runtime)
{
	atomic_store_explicit(&runtime->boot_clock_offset_ns, 0u, memory_order_release);
	kiki_output_ring_init(&runtime->outputs);
	kiki_output_levels_reader_reset(&runtime->output_levels_reader);
	kiki_coil_ring_init(&runtime->coil_outputs);
	kiki_audio_ring_reset(&runtime->audio_outputs);
	spike_audio_gain_reset(&runtime->audio_gain);
#ifndef KIKI_MACHINE_ONLY
	spike_cabinet_audio_reset(&runtime->cabinet_audio);
#endif
	memset(runtime->coil_expiries, 0, sizeof(runtime->coil_expiries));
	runtime->active_coil_expiry_count = 0;
	runtime->next_coil_delivery_sequence = 1;
	kiki_devbus_reset(runtime->devbus, runtime->profile);
	nodebus_output_sink_reset(&runtime->output_sink);
}

/* KIKI_LOG_NODE_LCD=1 diagnostics. Read once; unset costs one branch. */
int runtime_node_lcd_log_enabled(void)
{
	static int state = -1;
	if (state < 0) {
		const char *value = kiki_diagnostic_getenv("KIKI_LOG_NODE_LCD");
		state = value && value[0] && strcmp(value, "0") != 0;
	}
	return state;
}

static void runtime_node_lcd_bank_miss(void *user, uint32_t frame,
	const char *reason)
{
	(void)user;
	if (!runtime_node_lcd_log_enabled())
		return;
	if (reason && strcmp(reason, "missing") != 0)
		kiki_run_log_printf("nodebus_bridge.log",
			"[node-lcd] bank miss %u (%s)\n", frame, reason);
	else
		kiki_run_log_printf("nodebus_bridge.log",
			"[node-lcd] bank miss %u\n", frame);
}

/* One line per published frame index change, at most 20 per second per panel
 * (skipped ones are counted on the next line). Brightness-only changes, which
 * a fade emits thousands of times a second, are logged at most every 100 ms and
 * never consume the frame-index budget. */

void runtime_lock(kiki_runtime_t *runtime)
{
	if (runtime && runtime->mutex_initialized)
		host_mutex_lock(&runtime->mutex);
}

void runtime_unlock(kiki_runtime_t *runtime)
{
	if (runtime && runtime->mutex_initialized)
		host_mutex_unlock(&runtime->mutex);
}

/* Host switch setters and output consumers normally remain lock-free. After
 * guest memory has already been captured, a live checkpoint briefly closes
 * this gate while its parked-guest extension copies the much smaller device
 * graph. The double-check after joining the reader count prevents a caller that
 * observed the old gate value from entering behind the checkpoint. The
 * seq_cst RMW pairs provide the StoreLoad ordering this two-atomic gate needs
 * on weak-memory hosts. */
static void runtime_begin_device_access(kiki_runtime_t *runtime)
{
	for (;;) {
		while (atomic_load_explicit(
			       &runtime->device_checkpointing,
			       memory_order_acquire))
			host_thread_yield();
		atomic_fetch_add_explicit(
			&runtime->active_device_users, 1u,
			memory_order_seq_cst);
		if (!atomic_load_explicit(
			    &runtime->device_checkpointing,
			    memory_order_acquire))
			return;
		atomic_fetch_sub_explicit(
			&runtime->active_device_users, 1u,
			memory_order_release);
	}
}

static void runtime_end_device_access(kiki_runtime_t *runtime)
{
	atomic_fetch_sub_explicit(
		&runtime->active_device_users, 1u, memory_order_release);
}

static void runtime_begin_device_checkpoint(kiki_runtime_t *runtime)
{
	unsigned expected = 0;
	while (!atomic_compare_exchange_weak_explicit(
		       &runtime->device_checkpointing, &expected, 1u,
		       memory_order_seq_cst, memory_order_acquire)) {
		expected = 0;
		host_thread_yield();
	}
	while (atomic_load_explicit(
		       &runtime->active_device_users, memory_order_acquire))
		host_thread_yield();
}

static void runtime_end_device_checkpoint(kiki_runtime_t *runtime)
{
	atomic_store_explicit(
		&runtime->device_checkpointing, 0u, memory_order_release);
}

int runtime_begin_execution_query(
	kiki_runtime_t *runtime, int *lease_started)
{
	if (!runtime || !lease_started)
		return KIKI_STATUS_INVALID_ARGUMENT;
	*lease_started = 0;
	runtime_lock(runtime);
	kiki_runtime_state_t current_state = read_state_locked(runtime);
	int valid_state = current_state == KIKI_RUNTIME_RUNNING ||
	                  current_state == KIKI_RUNTIME_FAILED;
	int can_lease = valid_state && !runtime->execution_queries_closing &&
#ifdef KIKI_MACHINE_ONLY
		runtime->machine->kernel_active(runtime);
#else
		(runtime->machine ? runtime->machine->kernel_active(runtime)
		                  : runtime->linux.implementation != NULL);
#endif
	if (can_lease) {
		runtime->active_execution_queries++;
		*lease_started = 1;
	}
	int closing = runtime->execution_queries_closing;
	runtime_unlock(runtime);
	/* A failed setup can have no Linux object. Let callers retain their former
	 * per-getter result without creating a meaningless lifetime lease. */
	return valid_state && !closing
		? KIKI_STATUS_OK : KIKI_STATUS_INVALID_STATE;
}

void runtime_end_execution_query(
	kiki_runtime_t *runtime, int lease_started)
{
	if (!runtime || !lease_started)
		return;
	runtime_lock(runtime);
	if (runtime->active_execution_queries)
		runtime->active_execution_queries--;
	if (!runtime->active_execution_queries && runtime->query_sync_initialized)
		host_cond_broadcast(&runtime->query_idle);
	runtime_unlock(runtime);
}

/* Stop has already joined the execution worker before calling this helper.
 * Waiting releases the lifecycle mutex, so a snapshot that is waiting for or
 * holding the process BQL can finish without forming mutex -> BQL -> mutex. */
void runtime_drain_execution_queries(kiki_runtime_t *runtime)
{
	if (!runtime)
		return;
	runtime_lock(runtime);
	while (runtime->active_execution_queries)
		(void)host_cond_timedwait(
			&runtime->query_idle, &runtime->mutex, 50u);
	runtime_unlock(runtime);
}

static kiki_runtime_state_t read_state(const kiki_runtime_t *runtime)
{
	if (!runtime)
		return KIKI_RUNTIME_FAILED;
	return (kiki_runtime_state_t)atomic_load_explicit(
		&runtime->state, memory_order_acquire);
}

kiki_runtime_state_t read_state_locked(const kiki_runtime_t *runtime)
{
	return (kiki_runtime_state_t)atomic_load_explicit(
		&runtime->state, memory_order_relaxed);
}

void set_state_locked(
	kiki_runtime_t *runtime, kiki_runtime_state_t state)
{
	atomic_store_explicit(&runtime->state, (int)state, memory_order_release);
}

static int copy_path(char *destination, size_t capacity, const char *source)
{
	if (!source) {
		destination[0] = '\0';
		return 0;
	}
	size_t length = strlen(source);
	if (length >= capacity)
		return -1;
	memcpy(destination, source, length + 1);
	return 0;
}

static void runtime_publish_ic_event(
	kiki_runtime_t *runtime, uint32_t direction, const char *method,
	const char *url, int32_t http_status, const char *content_type,
	const uint8_t *body, size_t body_bytes)
{
	if (!runtime)
		return;
	/* The lifecycle mutex also makes the ring payload and its committed cursor
	 * one publication transaction. An atomic slot marker alone cannot make a
	 * concurrent plain struct copy race-free when a wrapped writer reuses it. */
	runtime_lock(runtime);
	uint64_t sequence = atomic_load_explicit(
		&runtime->ic_event_sequence, memory_order_relaxed) + 1u;
	kiki_ic_event_slot_t *slot = &runtime->ic_events[
		(sequence - 1u) % KIKI_IC_EVENT_RING_CAPACITY];
	kiki_ic_event_t *event = &slot->event;
	memset(event, 0, sizeof(*event));
	event->struct_size = sizeof(*event);
	event->event_version = KIKI_IC_EVENT_VERSION;
	event->sequence = sequence;
	event->uptime_us = host_now_ns() / 1000u;
	event->direction = direction;
	event->http_status = http_status;
	event->body_bytes = body_bytes > UINT32_MAX
		? UINT32_MAX : (uint32_t)body_bytes;
	(void)snprintf(event->method, sizeof(event->method), "%s",
		method ? method : "");
	(void)snprintf(event->url, sizeof(event->url), "%s", url ? url : "");
	(void)snprintf(event->content_type, sizeof(event->content_type), "%s",
		content_type ? content_type : "");
	size_t copy_bytes = body_bytes;
	if (copy_bytes >= sizeof(event->body)) {
		copy_bytes = sizeof(event->body) - 1u;
		event->flags |= KIKI_IC_EVENT_BODY_TRUNCATED;
	}
	if (copy_bytes && body)
		memcpy(event->body, body, copy_bytes);
	event->body[copy_bytes] = '\0';
	atomic_store_explicit(
		&slot->published_sequence, sequence, memory_order_relaxed);
	atomic_store_explicit(
		&runtime->ic_event_sequence, sequence, memory_order_release);
	runtime_unlock(runtime);
}

static int runtime_connected_players(const kiki_runtime_t *runtime)
{
	const kiki_linked_platform_t *platform = kiki_platform_by_id(runtime->platform);
	return platform && platform->connected_players;
}

int runtime_ic_http_exchange(
	void *user, const char *method, const char *url,
	const uint8_t *body, size_t body_bytes,
	int32_t *status, char content_type[128],
	uint8_t **response, size_t *response_bytes)
{
	kiki_runtime_t *runtime = (kiki_runtime_t *)user;
	if (!runtime || !runtime->profile || !runtime->state_path[0] ||
	    !method || !url || !status ||
	    !content_type || !response || !response_bytes ||
	    (body_bytes && !body))
		return -1;
	char local_ic_dir[KIKI_PATH_CAPACITY];
	int directory_length = snprintf(
		local_ic_dir, sizeof(local_ic_dir), "%s/local_ic",
		runtime->state_path);
	if (directory_length < 0 ||
	    (size_t)directory_length >= sizeof(local_ic_dir))
		return -1;
	char *body_text = (char *)malloc(body_bytes + 1u);
	if (!body_text)
		return -1;
	if (body_bytes)
		memcpy(body_text, body, body_bytes);
	body_text[body_bytes] = '\0';
	runtime_publish_ic_event(
		runtime, KIKI_IC_EVENT_REQUEST, method, url, 0, "",
		body, body_bytes);

	const machine_profile_t *profile = runtime->profile;
	kiki_ic_service_config_t service_config;
	memset(&service_config, 0, sizeof(service_config));
	service_config.struct_size = sizeof(service_config);
	service_config.local_ic_dir = local_ic_dir;
	service_config.profile_cache = runtime->ic_profile_cache;
	service_config.game_id = profile->game_id;
	service_config.local_players_only = !runtime_connected_players(runtime);
	service_config.game_version = profile->game_version;
	service_config.profile_id = profile->profile_id;
	if (runtime->machine && runtime->machine->ic_wire_title)
		service_config.wire_title = runtime->machine->ic_wire_title(profile);
	service_config.machine_configuration_code =
		profile->machine_configuration_code;
	service_config.stern_model_code = profile->stern_model_code;
	service_config.stern_game_number = profile->stern_game_number;
	/* The host may replace the player identity from its own thread at any
	 * time (kiki_runtime_set_player_identity); snapshot it under the runtime
	 * lock so one request never sees a half-written UUID or name. */
	char player_uuid[KIKI_PLAYER_UUID_CAPACITY];
	char player_name[KIKI_PLAYER_NAME_CAPACITY];
	runtime_lock(runtime);
	memcpy(player_uuid, runtime->player1_uuid, sizeof(player_uuid));
	memcpy(player_name, runtime->player1_name, sizeof(player_name));
	runtime_unlock(runtime);
	service_config.player_uuid = player_uuid[0] ? player_uuid : NULL;
	service_config.player_name = player_name[0] ? player_name : NULL;
	service_config.force_cloud_offline =
		(runtime->flags & KIKI_RUNTIME_FLAG_IC_ONLINE) == 0;
	service_config.record_scores =
		(runtime->flags & KIKI_RUNTIME_FLAG_RECORD_SCORES) != 0;

	kiki_ic_service_request_t service_request;
	memset(&service_request, 0, sizeof(service_request));
	service_request.struct_size = sizeof(service_request);
	service_request.method = method;
	service_request.url = url;
	service_request.body = body_text;
	service_request.user_agent = "kiki-runtime";
	kiki_ic_service_response_t service_response;
	memset(&service_response, 0, sizeof(service_response));
	service_response.struct_size = sizeof(service_response);
	int result = kiki_ic_service_handle(
		&service_config, &service_request, &service_response);
	free(body_text);
	if (result != 0 || service_response.status <= 0 ||
	    !service_response.content_type || !service_response.body) {
		kiki_run_log_fprintf(
			stderr, "ic_server.log",
			"[ic_server] %s %s -> 0 0 bytes context=%s\n",
			method, url, runtime->state_path);
		kiki_ic_service_response_release(&service_response);
		return -1;
	}
	int type_length = snprintf(
		content_type, 128u, "%s", service_response.content_type);
	if (type_length < 0 || type_length >= 128) {
		kiki_ic_service_response_release(&service_response);
		return -1;
	}
	runtime_publish_ic_event(
		runtime, KIKI_IC_EVENT_RESPONSE, method, url,
		service_response.status, service_response.content_type,
		(const uint8_t *)service_response.body,
		service_response.body_length);
	kiki_run_log_fprintf(
		stderr, "ic_server.log",
		"[ic_server] %s %s -> %d %zu bytes context=%s\n",
		method, url, service_response.status,
		service_response.body_length, runtime->state_path);
	*status = service_response.status;
	*response = (uint8_t *)service_response.body;
	*response_bytes = service_response.body_length;
	service_response.body = NULL;
	kiki_ic_service_response_release(&service_response);
	return 0;
}

/* Stores one conagent file transfer (an Insider avatar, for example) at
 * its guest path. The exchange runs inside the guest's write() on the
 * agent socket with the execution lock released, so this stays on the host
 * filesystem and never re-enters the kernel: the guest VFS answers
 * /connectivity/... opens from <state_path>/connectivity/... before it
 * looks anywhere else (guest_vfs_resolve_existing), so the file is visible
 * to the game's next open(). Write-to-temp then rename keeps a torn file
 * from ever carrying the requested name. */
static int runtime_conagent_file_sink(
	void *user, const char *guest_path,
	const uint8_t *bytes, size_t length)
{
	kiki_runtime_t *runtime = (kiki_runtime_t *)user;
	if (!runtime || !runtime->state_fs.initialized || !guest_path ||
	    guest_path[0] != '/' || (length && !bytes))
		return -1;
	size_t guest_length = strlen(guest_path);
	if (strstr(guest_path, "/../") || strstr(guest_path, "/./") ||
	    (guest_length >= 3u &&
	     strcmp(guest_path + guest_length - 3u, "/..") == 0) ||
	    guest_path[guest_length - 1u] == '/')
		return -1;
	char relative[KIKI_PATH_CAPACITY];
	if (guest_vfs_mutable_state_relative(
		    guest_path, relative, sizeof(relative)) != 0)
		return -1;
	char *separator = strrchr(relative, '/');
	if (!separator || separator == relative)
		return -1;
	*separator = '\0';
	int parents = runtime_ensure_state_directory(runtime, relative);
	*separator = '/';
	if (parents != 0)
		return -1;
	char temp_path[KIKI_PATH_CAPACITY];
	int written = snprintf(
		temp_path, sizeof(temp_path), "%s.part", relative);
	if (written < 0 || (size_t)written >= sizeof(temp_path))
		return -1;
	FILE *file = kiki_host_fs_open(&runtime->state_fs, temp_path, 0, "wb");
	if (!file)
		return -1;
	int failed =
		(length && fwrite(bytes, 1, length, file) != length) ||
		kiki_host_fs_stream_sync(file) != 0;
	if (fclose(file) != 0)
		failed = 1;
	if (!failed &&
	    kiki_host_fs_rename(
		    &runtime->state_fs, temp_path, relative, 1) != 0)
		failed = 1;
	if (failed) {
		int saved_errno = errno;
		(void)kiki_host_fs_unlink(&runtime->state_fs, temp_path);
		errno = saved_errno;
		return -1;
	}
	return 0;
}

int runtime_conagent_exchange(
	void *user, const uint8_t *request, size_t request_bytes,
	uint8_t **response, size_t *response_bytes)
{
	kiki_runtime_t *runtime = (kiki_runtime_t *)user;
	return runtime
		? kiki_conagent_exchange(
			&runtime->conagent,
			runtime_ic_http_exchange,
			runtime_conagent_file_sink, runtime,
			request, request_bytes,
			response, response_bytes)
		: -1;
}

static int normalize_machine_hostname(
	char destination[65], const char *source)
{
	size_t output = 0;
	if (source) {
		for (const unsigned char *cursor = (const unsigned char *)source;
		     *cursor; ++cursor) {
			unsigned char value = *cursor;
			int allowed =
				(value >= 'A' && value <= 'Z') ||
				(value >= 'a' && value <= 'z') ||
				(value >= '0' && value <= '9') ||
				value == '.' || value == '_' || value == '-';
			if (!allowed)
				continue;
			if (output >= 64u)
				return -1;
			destination[output++] = (char)value;
		}
	}
	if (!output) {
		memcpy(destination, "000000", 7u);
		if (getenv("KIKI_LOG_NODEBUS"))
			kiki_run_log_fprintf(stderr, "runtime.log",
				"[nodebus] machine hostname FALLBACK to 000000: "
				"local configuration is absent or normalizes empty\n");
		return 0;
	}
	destination[output] = '\0';
	return 0;
}

int32_t kiki_internal_fail(kiki_runtime_t *runtime, int32_t status, const char *message)
{
	if (runtime) {
		runtime_lock(runtime);
		snprintf(runtime->error, sizeof(runtime->error), "%s", message ? message : "unknown error");
		if (status != KIKI_STATUS_INVALID_STATE && status != KIKI_STATUS_MISSING_RUNTIME &&
		    status != KIKI_STATUS_NOT_IMPLEMENTED)
			set_state_locked(runtime, KIKI_RUNTIME_FAILED);
		if (read_state_locked(runtime) == KIKI_RUNTIME_FAILED && !runtime->first_error[0])
			copy_path(runtime->first_error, sizeof(runtime->first_error), runtime->error);
		runtime_unlock(runtime);
	}
	return status;
}

static int32_t runtime_nonfatal_error(
	kiki_runtime_t *runtime, int32_t status, const char *message)
{
	if (runtime) {
		runtime_lock(runtime);
		snprintf(
			runtime->error, sizeof(runtime->error), "%s",
			message ? message : "unknown error");
		runtime_unlock(runtime);
	}
	return status;
}

static int valid_sha256(const char *value)
{
	if (!value || strlen(value) != 64u)
		return 0;
	for (size_t index = 0; index < 64u; ++index) {
		char character = value[index];
		if (!((character >= '0' && character <= '9') ||
		      (character >= 'a' && character <= 'f')))
			return 0;
	}
	return 1;
}

static uint64_t runtime_optional_feature_defaults(
	const machine_profile_t *profile)
{
	const machine_nodebus_profile_t *nodebus =
		profile ? profile->nodebus : NULL;
	uint64_t features = 0;
	if (!nodebus || !nodebus->optional_slots)
		return features;
	for (size_t index = 0; index < nodebus->optional_slot_count; ++index) {
		const machine_nodebus_optional_slot_t *optional =
			&nodebus->optional_slots[index];
		if (!optional->enabled_by_default ||
		    optional->feature <= NODEBUS_OPTIONAL_FEATURE_NONE ||
		    optional->feature > 64)
			continue;
		features |= UINT64_C(1) << (optional->feature - 1);
	}
	return features & KIKI_RUNTIME_OPTIONAL_FEATURE_TOPPER;
}

static int runtime_qr_parse_uuid(const char *text, uint8_t output[16])
{
	if (!text || !output)
		return 0;
	int nibble_count = 0;
	uint8_t high_nibble = 0;
	for (const unsigned char *cursor = (const unsigned char *)text;
	     *cursor; ++cursor) {
		int nibble;
		if (*cursor >= '0' && *cursor <= '9')
			nibble = (int)(*cursor - '0');
		else if (*cursor >= 'a' && *cursor <= 'f')
			nibble = (int)(*cursor - 'a') + 10;
		else if (*cursor >= 'A' && *cursor <= 'F')
			nibble = (int)(*cursor - 'A') + 10;
		else if (*cursor == '-')
			continue;
		else
			return 0;
		if (nibble_count >= 32)
			return 0;
		if ((nibble_count & 1) == 0)
			high_nibble = (uint8_t)(nibble << 4);
		else
			output[nibble_count / 2] =
				(uint8_t)(high_nibble | (uint8_t)nibble);
		nibble_count++;
	}
	return nibble_count == 32;
}

static int runtime_uuid_is_canonical(const char *text)
{
	if (!text || strlen(text) != 36u)
		return 0;
	for (size_t index = 0; index < 36u; ++index) {
		if (index == 8u || index == 13u ||
		    index == 18u || index == 23u) {
			if (text[index] != '-')
				return 0;
			continue;
		}
		unsigned char value = (unsigned char)text[index];
		if (!((value >= '0' && value <= '9') ||
		      (value >= 'a' && value <= 'f') ||
		      (value >= 'A' && value <= 'F')))
			return 0;
	}
	return 1;
}

static int runtime_qr_is_insider_token(const char *payload)
{
	if (!payload || strlen(payload) != 9u)
		return 0;
	for (size_t index = 0; index < 9u; ++index)
		if (payload[index] < '0' || payload[index] > '9')
			return 0;
	return 1;
}

/* `player1_uuid` is the caller's snapshot of runtime->player1_uuid, taken
 * under the runtime lock: kiki_runtime_set_player_identity may replace that
 * array from another host thread while a nine-digit Insider token is being
 * expanded here. */
static int32_t runtime_prepare_qr_scan(
	const char *player1_uuid, const char *payload_utf8,
	uint8_t output[KIKI_QR_SCAN_PAYLOAD_CAPACITY], uint16_t *output_length)
{
	if (!player1_uuid || !payload_utf8 || !output || !output_length)
		return KIKI_STATUS_INVALID_ARGUMENT;
	if (kiki_utf8_validate(payload_utf8) != 0)
		return KIKI_STATUS_INVALID_UTF8;
	size_t length = strlen(payload_utf8);
	if (length > KIKI_QR_SCAN_PAYLOAD_CAPACITY)
		return KIKI_STATUS_INVALID_ARGUMENT;
	char trimmed[KIKI_QR_SCAN_PAYLOAD_CAPACITY + 1u];
	memcpy(trimmed, payload_utf8, length + 1u);
	while (length > 0u &&
	       (trimmed[length - 1u] == '\n' || trimmed[length - 1u] == '\r' ||
	        trimmed[length - 1u] == ' ' || trimmed[length - 1u] == '\t'))
		trimmed[--length] = '\0';
	if (!length)
		return KIKI_STATUS_INVALID_ARGUMENT;
	uint8_t uuid[16];
	if (runtime_qr_parse_uuid(trimmed, uuid)) {
		memcpy(output, uuid, sizeof(uuid));
		*output_length = (uint16_t)sizeof(uuid);
		return KIKI_STATUS_OK;
	}
	if (runtime_qr_is_insider_token(trimmed)) {
		if (!runtime_qr_parse_uuid(player1_uuid, uuid)) {
			memset(uuid, 0, sizeof(uuid));
			memcpy(uuid, trimmed, length);
		}
		memcpy(output, uuid, sizeof(uuid));
		*output_length = (uint16_t)sizeof(uuid);
		return KIKI_STATUS_OK;
	}
	memcpy(output, trimmed, length);
	*output_length = (uint16_t)length;
	return KIKI_STATUS_OK;
}

void runtime_clear_qr_scan_locked(kiki_runtime_t *runtime)
{
	runtime->qr_linked_uuid[0] = 0;
	memset(runtime->qr_scan, 0, sizeof(runtime->qr_scan));
	runtime->qr_scan_length = 0;
	runtime->qr_scan_consumed = 0;
	runtime->qr_scan_status = 0;
	runtime->qr_scan_announced = 0;
	runtime->qr_scan_chunks_complete = 0;
	atomic_store_explicit(
		&runtime->qr_guest_notification_state,
		KIKI_QR_GUEST_NOTIFICATION_NONE, memory_order_release);
	atomic_store_explicit(
		&runtime->qr_guest_notification_failures, 0u,
		memory_order_relaxed);
}

static int runtime_read_qr_pending(
	void *user, uint16_t *length, uint8_t *status, int apply_effects)
{
	kiki_runtime_t *runtime = (kiki_runtime_t *)user;
	if (!runtime || !length || !status)
		return 0;
	runtime_lock(runtime);
	/* Some machines publish completion from a separate guest worker. */
	if (runtime->qr_scan_chunks_complete && (!apply_effects || runtime->machine)) {
		runtime_unlock(runtime);
		return 0;
	}
	if (runtime->qr_scan_chunks_complete)
		runtime_clear_qr_scan_locked(runtime);
	if (!runtime->qr_scan_length) {
		runtime_unlock(runtime);
		return 0;
	}
	*length = runtime->qr_scan_length;
	*status = runtime->qr_scan_status;
	if (apply_effects) runtime->qr_scan_announced = 1;
	runtime_unlock(runtime);
	return 1;
}

static size_t runtime_read_qr_chunk(
	void *user, uint16_t offset, uint8_t requested,
	uint8_t *destination, size_t capacity, int apply_effects)
{
	kiki_runtime_t *runtime = (kiki_runtime_t *)user;
	if (!runtime || !destination || !capacity)
		return 0;
	runtime_lock(runtime);
	/* Leave an asynchronous scan owned until the guest acknowledges it. */
	if (runtime->qr_scan_chunks_complete && (!apply_effects || runtime->machine)) {
		runtime_unlock(runtime);
		return 0;
	}
	if (runtime->qr_scan_chunks_complete)
		runtime_clear_qr_scan_locked(runtime);
	if (!runtime->qr_scan_length || !runtime->qr_scan_announced ||
	    offset != runtime->qr_scan_consumed ||
	    offset >= runtime->qr_scan_length) {
		runtime_unlock(runtime);
		return 0;
	}
	size_t count = (size_t)runtime->qr_scan_length - offset;
	if (requested && count > requested)
		count = requested;
	if (count > capacity)
		count = capacity;
	memcpy(destination, runtime->qr_scan + offset, count);
	if (apply_effects) {
		runtime->qr_scan_consumed = (uint16_t)(offset + count);
		if (runtime->qr_scan_consumed == runtime->qr_scan_length) {
			runtime->qr_scan_chunks_complete = 1;
			runtime->qr_scan_completed_sequence = runtime->qr_scan_sequence;
			if (runtime->qr_linked_uuid[0]) {
				kiki_ic_service_scan_consumed(runtime->ic_profile_cache, runtime->qr_linked_uuid);
				runtime->qr_linked_uuid[0] = 0;
			}
			if (atomic_load_explicit(
			        &runtime->qr_guest_notification_state,
			        memory_order_acquire) != KIKI_QR_GUEST_NOTIFICATION_NONE)
				atomic_store_explicit(
					&runtime->qr_guest_notification_state,
					KIKI_QR_GUEST_NOTIFICATION_CLEAR_REQUIRED,
					memory_order_release);
		}
	}
	runtime_unlock(runtime);
	return count;
}

int runtime_qr_pending(void *user, uint16_t *length, uint8_t *status)
{
	return runtime_read_qr_pending(user, length, status, 1);
}

int runtime_observe_qr_pending(void *user, uint16_t *length, uint8_t *status)
{
	return runtime_read_qr_pending(user, length, status, 0);
}

size_t runtime_qr_chunk(void *user, uint16_t offset, uint8_t requested,
	uint8_t *destination, size_t capacity)
{
	return runtime_read_qr_chunk(user, offset, requested, destination, capacity, 1);
}

size_t runtime_observe_qr_chunk(void *user, uint16_t offset, uint8_t requested,
	uint8_t *destination, size_t capacity)
{
	return runtime_read_qr_chunk(user, offset, requested, destination, capacity, 0);
}

static int is_path_separator(char value)
{
	return value == '/' || value == '\\';
}

/* A stored ROM set starts with a ZIP local header; an executable starts with
 * its ELF magic. The content decides, never the file name: a set below a
 * folder named "games" must not be read as an executable path. */
static int runtime_path_is_rom_set(const char *path)
{
	if (!path || !path[0])
		return 0;
	FILE *file = kiki_path_fopen(path, "rb");
	if (!file)
		return 0;
	unsigned char signature[4] = {0};
	size_t count = fread(signature, 1, sizeof(signature), file);
	fclose(file);
	return count == sizeof(signature) && signature[0] == 'P' &&
		signature[1] == 'K' && signature[2] == 3u && signature[3] == 4u;
}

int runtime_init_sysroot(
	const kiki_runtime_t *runtime, kiki_host_fs_root_t *root)
{
	return runtime->sysroot_rom_set
		? kiki_host_fs_root_init_archive(
			root, runtime->sysroot_path, KIKI_ROM_SET_ROOT_DIRECTORY, NULL)
		: kiki_host_fs_root_init(root, runtime->sysroot_path, 0);
}

/* A ROM set's top level is the game directory; the guest sees it at
 * /games/<profile game directory>, the cabinet path of an extracted card. */
static int32_t pin_rom_set_game(kiki_runtime_t *runtime)
{
	static const char *const rom_set_hidden[] = {
		KIKI_ROM_SET_ROOT_DIRECTORY, KIKI_ROM_SET_BOOT_DIRECTORY, NULL};
	const char *directory = runtime->profile ? runtime->profile->game_dir_name : NULL;
	if (!directory || !directory[0] || strpbrk(directory, "/\\") ||
	    !strcmp(directory, ".") || !strcmp(directory, ".."))
		return KIKI_STATUS_UNSUPPORTED_GUEST;
	int written = snprintf(runtime->guest_game_path,
		sizeof(runtime->guest_game_path), "/games/%s/game", directory);
	if (written < 0 || (size_t)written >= sizeof(runtime->guest_game_path) ||
	    copy_path(runtime->game_root_path, sizeof(runtime->game_root_path),
	              runtime->game_path) != 0)
		return KIKI_STATUS_INVALID_ARGUMENT;
	if (!runtime->game_root_fs.initialized &&
	    kiki_host_fs_root_init_archive(
	        &runtime->game_root_fs, runtime->game_path, "", rom_set_hidden) != 0)
		return KIKI_STATUS_IO_ERROR;
	if (!runtime->sysroot_fs.initialized &&
	    runtime_init_sysroot(runtime, &runtime->sysroot_fs) != 0)
		return KIKI_STATUS_MISSING_RUNTIME;
	runtime->game_file = kiki_host_fs_open_extent(
		&runtime->game_root_fs, "game", 1, "rb", &runtime->game_extent);
	return runtime->game_file ? KIKI_STATUS_OK : KIKI_STATUS_IO_ERROR;
}

static int32_t pin_inspected_game(kiki_runtime_t *runtime)
{
	if (runtime->game_rom_set) {
		if (!runtime->sysroot_path[0])
			return KIKI_STATUS_INVALID_ARGUMENT;
		return pin_rom_set_game(runtime);
	}
	if (!runtime->sysroot_path[0] && !runtime->game_sha256[0])
		return KIKI_STATUS_OK;
	if (!runtime->sysroot_path[0])
		return KIKI_STATUS_INVALID_ARGUMENT;
	if (kiki_runtime_derive_game_paths(
	        runtime->game_path,
	        runtime->game_root_path, sizeof(runtime->game_root_path),
	        runtime->guest_game_path, sizeof(runtime->guest_game_path)) != 0)
		return KIKI_STATUS_UNSUPPORTED_GUEST;
	if (!runtime->game_root_fs.initialized &&
	    kiki_host_fs_root_init(
	        &runtime->game_root_fs, runtime->game_root_path, 0) != 0)
		return KIKI_STATUS_IO_ERROR;
	if (!runtime->sysroot_fs.initialized &&
	    runtime_init_sysroot(runtime, &runtime->sysroot_fs) != 0)
		return KIKI_STATUS_MISSING_RUNTIME;
	/* The supplied game and Stern root are independent authorities. Pin the
	 * exact game through its own root while retaining the supplied sysroot for
	 * the loader and operating-system files. */
	runtime->game_file = kiki_host_fs_open_extent(
		&runtime->game_root_fs, runtime->guest_game_path + 1, 1, "rb",
		&runtime->game_extent);
	return runtime->game_file ? KIKI_STATUS_OK : KIKI_STATUS_IO_ERROR;
}

#ifndef KIKI_MACHINE_ONLY
static void runtime_initialize_node_lcd_display(kiki_runtime_t *runtime)
{
	const machine_node_lcd_display_t *panel = runtime->profile
		? runtime->profile->node_lcd_display : NULL;
	if (runtime->platform != KIKI_RUNTIME_PLATFORM_SPIKE2_ARMHF || !panel ||
	    !panel->width || !panel->height || runtime->secondary_display_available)
		return;
	if (!kiki_node_lcd_display_init(&runtime->node_lcd_display,
	        panel->width, panel->height)) {
		kiki_run_log_fprintf(stderr, "runtime.log",
			"[node-lcd] cannot allocate secondary display\n");
		return;
	}
	runtime->node_lcd_display_available = 1;
	/* Opt-in developer frame bank: <dir>/<frame>.ppm, black when absent. It is
	 * the only media provider; nothing is ever synthesised. */
	const char *bank_dir = kiki_diagnostic_getenv("KIKI_NODE_LCD_BANK");
	if (bank_dir && bank_dir[0]) {
		runtime->node_lcd_bank = kiki_node_lcd_bank_create(bank_dir,
			panel->width, panel->height, runtime_node_lcd_bank_miss, NULL);
		if (runtime->node_lcd_bank) {
			runtime->node_lcd_display.read_frame = kiki_node_lcd_bank_read_frame;
			runtime->node_lcd_display.media_user = runtime->node_lcd_bank;
		}
	}
	/* Enumeration describes the physical panel even before its media provider
	 * is available. Never supply synthetic pictures in a real game session. */
	kiki_run_log_fprintf(stderr, "runtime.log",
		"[node-lcd] %s: node %u panel %u, %ux%u; media provider %s\n",
		panel->label ? panel->label : "LCD", panel->node, panel->panel,
		panel->width, panel->height,
		runtime->node_lcd_bank ? "file bank" : "unavailable");
}
#endif

int32_t KIKI_CALL kiki_runtime_set_node_lcd_bank_path(
	kiki_runtime_t *runtime, const char *directory_utf8)
{
	if (!runtime) return KIKI_STATUS_INVALID_ARGUMENT;
	if (directory_utf8 && kiki_utf8_validate_text(directory_utf8) != 0)
		return KIKI_STATUS_INVALID_UTF8;
	runtime_lock(runtime);
	int32_t status = KIKI_STATUS_OK;
	if (read_state_locked(runtime) != KIKI_RUNTIME_CREATED) {
		status = KIKI_STATUS_INVALID_STATE; goto done;
	}
	if (!runtime->node_lcd_display_available) {
		status = KIKI_STATUS_UNSUPPORTED_GUEST; goto done;
	}
	const machine_node_lcd_display_t *panel = runtime->profile->node_lcd_display;
	kiki_node_lcd_bank_t *bank = NULL;
	if (directory_utf8 && directory_utf8[0]) {
		bank = kiki_node_lcd_bank_create(directory_utf8, panel->width,
			panel->height, runtime_node_lcd_bank_miss, NULL);
		if (!bank) { status = KIKI_STATUS_IO_ERROR; goto done; }
	}
	kiki_node_lcd_bank_destroy(runtime->node_lcd_bank);
	runtime->node_lcd_bank = bank;
	runtime->node_lcd_display.read_frame = bank ? kiki_node_lcd_bank_read_frame : NULL;
	runtime->node_lcd_display.media_user = bank;
	kiki_node_lcd_display_reset(&runtime->node_lcd_display);
	kiki_run_log_printf("runtime.log", "[node-lcd] configured bank: %zu frames; %s; %s\n",
		kiki_node_lcd_bank_frame_count(bank), bank ? directory_utf8 : "disabled",
		kiki_node_lcd_bank_is_mapped(bank) ? "mapped RGB565" : "loose frames");
done:
	runtime_unlock(runtime);
	return status;
}

/* Runtime owns the main CPU and domain across stop/start. Kernel teardown
 * releases every child before reload/destroy reaches this helper. */
void runtime_destroy_cpu(kiki_runtime_t *runtime)
{
	runtime_lock(runtime);
	runtime->active_cpu_backend = NULL;
	runtime_unlock(runtime);
	kiki_cpu_destroy(runtime->cpu);
	runtime->cpu = NULL;
	if (runtime->cpu_domain) {
		(void)kiki_cpu_domain_destroy(runtime->cpu_domain);
		runtime->cpu_domain = NULL;
	}
}

kiki_cpu_status_t runtime_create_cpu(kiki_runtime_t *runtime,
                                           kiki_cpu_model_t model,
                                           uint32_t domain_flags)
{
	kiki_cpu_status_t status = kiki_cpu_domain_create_ex(
		runtime->selected_cpu_backend, model, domain_flags, &runtime->cpu_domain);
	if (status == KIKI_CPU_OK)
		status = kiki_cpu_create(runtime->cpu_domain, &runtime->cpu);
	if (status != KIKI_CPU_OK)
		runtime_destroy_cpu(runtime);
	else {
		runtime_lock(runtime);
		runtime->active_cpu_backend = runtime->selected_cpu_backend;
		runtime_unlock(runtime);
		kiki_run_log_printf("runtime.log",
			"[cpu] instance=%llu backend=%s model=%u experimental=%u domain_flags=0x%x\n",
			(unsigned long long)runtime->instance_id,
			kiki_cpu_backend_name(runtime->selected_cpu_backend),
			(unsigned)model,
			runtime_cpu_backend_experimental(runtime, runtime->selected_cpu_backend) ? 1u : 0u,
			(unsigned)domain_flags);
	}
	return status;
}

static void release_guest_mapping(kiki_runtime_t *runtime, guest_mem_t *memory)
{
	if (!memory || !memory->host)
		return;
	if (runtime->cpu)
		(void)kiki_cpu_unmap(runtime->cpu, memory->base, memory->size);
	guest_mem_destroy(memory);
}

void teardown_execution(kiki_runtime_t *runtime)
{
	if (!runtime)
		return;
#ifndef KIKI_MACHINE_ONLY
	arm32_linux_destroy(&runtime->linux);
#endif
	if (runtime->machine)
		runtime->machine->reset(runtime);
	release_guest_mapping(runtime, &runtime->stack_memory);
	release_guest_mapping(runtime, &runtime->interpreter_memory);
#ifndef KIKI_MACHINE_ONLY
	memset(&runtime->interpreter, 0, sizeof(runtime->interpreter));
	memset(&runtime->start, 0, sizeof(runtime->start));
#endif
}

static int runtime_is_supported_platform(const kiki_runtime_t *runtime)
{
	return runtime && (runtime->platform == KIKI_RUNTIME_PLATFORM_SPIKE2_ARMHF ||
	                   runtime->machine);
}

static int runtime_has_verified_factory_config_sites(
	const kiki_runtime_t *runtime)
{
	const machine_patch_profile_t *patches =
		runtime && runtime->profile ? runtime->profile->patches : NULL;
	return patches && patches->runtime_patches_verified &&
		patches->factory_config_bl_sites &&
		patches->factory_config_bl_site_count != 0;
}

static int runtime_has_qr_reader(const kiki_runtime_t *runtime)
{
	if (!runtime || !runtime->profile)
		return 0;
	const machine_nodebus_profile_t *nodebus = runtime->profile->nodebus;
	if (!nodebus)
		return 0;
	if (nodebus->populated_slots)
		for (size_t index = 0; index < nodebus->populated_slot_count; index++)
			if (nodebus->populated_slots[index].role ==
			    NODEBUS_SLOT_ROLE_QR_READER)
				return 1;
	if (nodebus->optional_slots)
		for (size_t index = 0; index < nodebus->optional_slot_count; index++)
			if (nodebus->optional_slots[index].slot.role ==
			    NODEBUS_SLOT_ROLE_QR_READER)
				return 1;
	return 0;
}

uint32_t KIKI_CALL kiki_runtime_game_formats(uint32_t platform)
{
	const kiki_linked_platform_t *linked = kiki_platform_by_id(platform);
	return linked ? linked->formats : 0;
}

uint32_t KIKI_CALL kiki_runtime_abi_version(void)
{
	return KIKI_RUNTIME_ABI_VERSION;
}

void KIKI_CALL kiki_runtime_set_console_log(uint32_t enabled)
{
	kiki_run_log_set_console(enabled != 0);
}

const char *KIKI_CALL kiki_status_string(int32_t status)
{
	switch (status) {
	case KIKI_STATUS_OK: return "ok";
	case KIKI_STATUS_INVALID_ARGUMENT: return "invalid argument";
	case KIKI_STATUS_INVALID_STATE: return "invalid state";
	case KIKI_STATUS_IO_ERROR: return "I/O error";
	case KIKI_STATUS_UNSUPPORTED_GUEST: return "unsupported guest";
	case KIKI_STATUS_MISSING_RUNTIME: return "missing guest runtime";
	case KIKI_STATUS_NOT_IMPLEMENTED: return "not implemented";
	case KIKI_STATUS_INTERNAL_ERROR: return "internal error";
	case KIKI_STATUS_BUFFER_TOO_SMALL: return "buffer too small";
	case KIKI_STATUS_INVALID_UTF8: return "invalid UTF-8";
	case KIKI_STATUS_ABI_MISMATCH: return "runtime ABI mismatch";
	default: return "unknown status";
	}
}

static int runtime_option_separator(char value)
{
	return value == '\0' || value == ',' || value == ';' ||
	       isspace((unsigned char)value);
}

static int runtime_option_value_state(const char *value, size_t length)
{
	if (length == 0)
		return 1;
	if ((length == 1 && value[0] == '1') ||
	    (length == 2 && strncmp(value, "on", length) == 0) ||
	    (length == 3 && strncmp(value, "yes", length) == 0) ||
	    (length == 4 && strncmp(value, "true", length) == 0))
		return 1;
	if ((length == 1 && value[0] == '0') ||
	    (length == 2 && strncmp(value, "no", length) == 0) ||
	    (length == 3 && strncmp(value, "off", length) == 0) ||
	    (length == 5 && strncmp(value, "false", length) == 0))
		return 0;
	return -1;
}

static uint32_t runtime_flag_for_option(const char *name, size_t length)
{
#define MATCH_RUNTIME_OPTION(option) \
	(length == sizeof(option) - 1u && \
	 strncmp(name, option, sizeof(option) - 1u) == 0)
	if (MATCH_RUNTIME_OPTION("KIKI_RUNTIME_FLAG_FACTORY_CONFIG_INVALID") ||
	    MATCH_RUNTIME_OPTION("KIKI_RUNTIME_FLAG_SPIKE2_FACTORY_CONFIG_INVALID"))
		return KIKI_RUNTIME_FLAG_FACTORY_CONFIG_INVALID;
	if (MATCH_RUNTIME_OPTION("KIKI_RUNTIME_FLAG_QR_READER_DISCONNECTED") ||
	    MATCH_RUNTIME_OPTION("KIKI_RUNTIME_FLAG_SPIKE2_QR_READER_DISCONNECTED"))
		return KIKI_RUNTIME_FLAG_QR_READER_DISCONNECTED;
	if (MATCH_RUNTIME_OPTION("KIKI_RUNTIME_FLAG_IC_ONLINE") ||
	    MATCH_RUNTIME_OPTION("KIKI_RUNTIME_FLAG_SPIKE2_IC_ONLINE"))
		return KIKI_RUNTIME_FLAG_IC_ONLINE;
#undef MATCH_RUNTIME_OPTION
	return 0;
}

static uint32_t runtime_flags_from_options_environment(void)
{
	const char *options = getenv("KIKI_RUNTIME_OPTIONS");
	uint32_t flags = 0;
	while (options && *options) {
		while (*options && runtime_option_separator(*options))
			options++;
		const char *token = options;
		while (*options && !runtime_option_separator(*options))
			options++;
		const char *equals = token;
		while (equals < options && *equals != '=')
			equals++;
		uint32_t flag = runtime_flag_for_option(
			token, (size_t)(equals - token));
		int state = runtime_option_value_state(
			equals < options ? equals + 1 : options,
			equals < options ? (size_t)(options - equals - 1) : 0);
		if (flag && state >= 0) {
			if (state)
				flags |= flag;
			else
				flags &= ~flag;
		}
	}
	return flags;
}

int32_t KIKI_CALL kiki_spike_create(
	const kiki_runtime_config_t *config, kiki_runtime_t **out_runtime)
{
	if (!config || !out_runtime)
		return KIKI_STATUS_INVALID_ARGUMENT;
	*out_runtime = NULL;
	/* The v9 layout is fixed: no legacy prefix, no size-gated tail. A caller
	 * built against another ABI is refused before any other field is read. */
	if (config->struct_size != sizeof(*config) ||
	    config->abi_magic != KIKI_RUNTIME_ABI_MAGIC ||
	    config->abi_version != KIKI_RUNTIME_ABI_VERSION)
		return KIKI_STATUS_ABI_MISMATCH;
	if ((config->flags & ~KIKI_RUNTIME_FLAGS_SUPPORTED) != 0 ||
	    config->reserved16 != 0 || config->reserved32 != 0 ||
	    !config->game_path_utf8)
		return KIKI_STATUS_INVALID_ARGUMENT;
	int profile_free = (config->flags & KIKI_RUNTIME_FLAG_PROFILE_FREE) != 0;
	int has_profile = config->profile_id_utf8 && config->profile_id_utf8[0];
	if (profile_free || !has_profile)
		return KIKI_STATUS_INVALID_ARGUMENT;
	const char *machine_hostname_utf8 = config->machine_hostname_utf8;
	uint16_t control_port = config->control_port;
	const char *game_sha256_utf8 = config->game_sha256_utf8;
	uint64_t optional_node_features = config->optional_node_features;
	uint64_t optional_node_feature_overrides =
		config->optional_node_feature_overrides;
	const char *player1_uuid_utf8 = config->player1_uuid_utf8;
	const char *run_dir_utf8 = config->run_dir_utf8;
	const char *control_bind_address_utf8 = config->control_bind_address_utf8;
	if (((optional_node_features | optional_node_feature_overrides) &
	     ~KIKI_RUNTIME_OPTIONAL_FEATURE_TOPPER) != 0)
		return KIKI_STATUS_INVALID_ARGUMENT;
	if (kiki_utf8_validate(config->game_path_utf8) != 0 ||
	    (config->sysroot_path_utf8 &&
	     kiki_utf8_validate(config->sysroot_path_utf8) != 0) ||
	    (config->state_path_utf8 &&
	     kiki_utf8_validate(config->state_path_utf8) != 0) ||
	    (config->profile_id_utf8 &&
	     kiki_utf8_validate(config->profile_id_utf8) != 0) ||
	    (machine_hostname_utf8 &&
	     kiki_utf8_validate(machine_hostname_utf8) != 0) ||
	    (player1_uuid_utf8 &&
	     kiki_utf8_validate(player1_uuid_utf8) != 0) ||
	    (run_dir_utf8 && kiki_utf8_validate(run_dir_utf8) != 0) ||
	    (control_bind_address_utf8 &&
	     kiki_utf8_validate(control_bind_address_utf8) != 0))
		return KIKI_STATUS_INVALID_UTF8;
	control_bind_address_utf8 = kiki_control_bind_address(control_bind_address_utf8);
	if (!control_bind_address_utf8)
		return KIKI_STATUS_INVALID_ARGUMENT;
	if (game_sha256_utf8 && !valid_sha256(game_sha256_utf8))
		return KIKI_STATUS_INVALID_ARGUMENT;
	if (player1_uuid_utf8 && player1_uuid_utf8[0] &&
	    !runtime_uuid_is_canonical(player1_uuid_utf8))
		return KIKI_STATUS_INVALID_ARGUMENT;
	kiki_runtime_t *runtime = (kiki_runtime_t *)calloc(1, sizeof(*runtime));
	if (!runtime)
		return KIKI_STATUS_INTERNAL_ERROR;
	runtime->instance_id = atomic_fetch_add_explicit(
		&kiki_next_runtime_instance_id, 1, memory_order_relaxed);
	if (!runtime->instance_id)
		runtime->instance_id = atomic_fetch_add_explicit(
			&kiki_next_runtime_instance_id, 1, memory_order_relaxed);
	kiki_conagent_init(&runtime->conagent);
	host_mutex_init(&runtime->mutex);
	host_mutex_init(&runtime->startup_mutex);
	host_mutex_init(&runtime->display_share_mutex);
	runtime->mutex_initialized = 1;
	host_cond_init(&runtime->query_idle);
	runtime->query_sync_initialized = 1;
	atomic_init(&runtime->device_checkpointing, 0u);
	atomic_init(&runtime->active_device_users, 0u);
	atomic_init(&runtime->state, (int)KIKI_RUNTIME_CREATED);
	/* Generic hosts can forward runtime-owned option names without compiling
	 * against each newly added flag. Snapshot the process option text at create;
	 * explicit ABI flags remain authoritative and combine with those options. */
	uint32_t environment_flags = runtime_flags_from_options_environment();
	runtime->flags = config->flags | environment_flags;
	if (copy_path(runtime->game_path, sizeof(runtime->game_path), config->game_path_utf8) != 0 ||
	    copy_path(runtime->sysroot_path, sizeof(runtime->sysroot_path), config->sysroot_path_utf8) != 0 ||
	    copy_path(runtime->state_path, sizeof(runtime->state_path), config->state_path_utf8) != 0 ||
	    copy_path(runtime->profile_id, sizeof(runtime->profile_id), config->profile_id_utf8) != 0 ||
	    copy_path(runtime->game_sha256, sizeof(runtime->game_sha256), game_sha256_utf8) != 0 ||
	    copy_path(runtime->player1_uuid, sizeof(runtime->player1_uuid), player1_uuid_utf8) != 0 ||
	    copy_path(runtime->control_bind_address,
		    sizeof(runtime->control_bind_address),
		    control_bind_address_utf8) != 0 ||
	    copy_path(runtime->run_dir, sizeof(runtime->run_dir),
		    run_dir_utf8) != 0 ||
	    normalize_machine_hostname(
		    runtime->machine_hostname, machine_hostname_utf8) != 0) {
		host_cond_destroy(&runtime->query_idle);
		host_mutex_destroy(&runtime->display_share_mutex);
		host_mutex_destroy(&runtime->startup_mutex);
		host_mutex_destroy(&runtime->mutex);
		free(runtime);
		return KIKI_STATUS_INVALID_ARGUMENT;
	}
	runtime->control_port = control_port;
	runtime->game_rom_set = runtime_path_is_rom_set(runtime->game_path);
	runtime->sysroot_rom_set = runtime_path_is_rom_set(runtime->sysroot_path);
	/* An explicit profile names the game's mount under /games. */
	if ((runtime->game_rom_set || runtime->sysroot_rom_set) &&
	    (profile_free || !runtime->profile_id[0] ||
	     !(kiki_runtime_game_formats(kiki_runtime_profile_platform(
	         kiki_runtime_profile_resolve(runtime->profile_id, runtime->game_path))) &
	       KIKI_GAME_FORMAT_ROM_SET))) {
		host_cond_destroy(&runtime->query_idle);
		host_mutex_destroy(&runtime->display_share_mutex);
		host_mutex_destroy(&runtime->startup_mutex);
		host_mutex_destroy(&runtime->mutex);
		free(runtime);
		return KIKI_STATUS_UNSUPPORTED_GUEST;
	}
	runtime->profile = kiki_runtime_profile_resolve(runtime->profile_id, NULL);
	if (runtime->profile) {
		runtime->platform = kiki_runtime_profile_platform(runtime->profile);
		runtime->machine = runtime_machine_for_platform(runtime->platform);
	}
	if (!runtime->profile ||
#ifdef KIKI_MACHINE_ONLY
	    !runtime->machine ||
#endif
	    (runtime->machine && runtime->profile != &runtime->discovery.machine &&
	     (!runtime->machine->profile_matches || !runtime->machine->profile_matches(runtime->profile)))) {
		host_cond_destroy(&runtime->query_idle);
		host_mutex_destroy(&runtime->display_share_mutex);
		host_mutex_destroy(&runtime->startup_mutex);
		host_mutex_destroy(&runtime->mutex);
		free(runtime);
		return KIKI_STATUS_UNSUPPORTED_GUEST;
	}
	atomic_init(&runtime->switch_input_owner, KIKI_SWITCH_OWNER_EMBEDDER);
	atomic_init(&runtime->active_embedder_setters, 0u);
	atomic_init(&runtime->release_waiting_setters, 0u);
	atomic_init(&runtime->release_in_progress, 0u);
	atomic_init(&runtime->embedder_switch_generation, 0u);
	for (size_t item = 0; item < KIKI_CONTROL_SWITCH_CAPACITY; ++item) {
		atomic_init(&runtime->control_switches[item].embedder_generation, 0u);
		atomic_init(&runtime->control_switches[item].embedder_closed, 0);
	}
	atomic_init(&runtime->ic_event_sequence, 0u);
	for (size_t item = 0; item < KIKI_IC_EVENT_RING_CAPACITY; ++item)
		atomic_init(&runtime->ic_events[item].published_sequence, 0u);
#if KIKI_ENABLE_DYNARMIC
	if (runtime->platform == KIKI_RUNTIME_PLATFORM_SPIKE2_ARMHF)
		runtime->selected_cpu_backend = kiki_cpu_dynarmic_backend();
#endif
	if (runtime->machine) {
		runtime->machine_state = calloc(1, runtime->machine->state_bytes);
		if (!runtime->machine_state) {
			host_cond_destroy(&runtime->query_idle);
			host_mutex_destroy(&runtime->display_share_mutex);
			host_mutex_destroy(&runtime->startup_mutex);
			host_mutex_destroy(&runtime->mutex);
			free(runtime);
			return KIKI_STATUS_INTERNAL_ERROR;
		}
		runtime->selected_cpu_backend = runtime_machine_cpu_backend(runtime);
	}
	uint64_t default_optional_features =
		runtime_optional_feature_defaults(runtime->profile);
	runtime->optional_node_features =
		(default_optional_features & ~optional_node_feature_overrides) |
		(optional_node_features & optional_node_feature_overrides);
	runtime->devbus = kiki_devbus_create(runtime->profile);
	if (!runtime->devbus) {
		host_cond_destroy(&runtime->query_idle);
		host_mutex_destroy(&runtime->display_share_mutex);
		host_mutex_destroy(&runtime->startup_mutex);
		host_mutex_destroy(&runtime->mutex);
		free(runtime->machine_state);
		free(runtime);
		return KIKI_STATUS_INTERNAL_ERROR;
	}
	runtime_reset_display_text(runtime);
	kiki_output_ring_init(&runtime->outputs);
	kiki_output_levels_reader_reset(&runtime->output_levels_reader);
	kiki_audio_ring_init(&runtime->audio_outputs);
	spike_audio_gain_init(&runtime->audio_gain);
#ifndef KIKI_MACHINE_ONLY
	spike_cabinet_audio_init(&runtime->cabinet_audio);
#endif
	if (runtime->machine)
		runtime->machine->init(runtime);
#ifdef KIKI_MACHINE_ONLY
	runtime_initialize_outputs(runtime);
#else
	if (!runtime_initialize_spike2_devices(runtime, runtime->machine != NULL)) {
		kiki_devbus_destroy(runtime->devbus);
		host_cond_destroy(&runtime->query_idle);
		host_mutex_destroy(&runtime->display_share_mutex);
		host_mutex_destroy(&runtime->startup_mutex);
		host_mutex_destroy(&runtime->mutex);
		free(runtime->machine_state);
		free(runtime);
		return KIKI_STATUS_INTERNAL_ERROR;
	}
#endif
	runtime_refresh_logging_flags(runtime);
	uint32_t display_width = KIKI_DISPLAY_FRAME_DEFAULT_WIDTH;
	uint32_t display_height = KIKI_DISPLAY_FRAME_DEFAULT_HEIGHT;
	runtime->display_rgba32_bottom_left =
		(runtime->flags & KIKI_RUNTIME_FLAG_DISPLAY_RGBA32_BOTTOM_LEFT) != 0
			? 1u : 0u;
	uint32_t display_bytes_per_pixel = runtime->display_rgba32_bottom_left
		? 4u : KIKI_DISPLAY_FRAME_BYTES_PER_PIXEL;
	/* A Spike 2 title whose screen is not the standard backbox LCD renders
	 * and publishes at its own panel size; the guest shim learns that size
	 * from the launch environment (see the Spike 2 launch below). */
#ifdef KIKI_MACHINE_ONLY
	const machine_primary_display_t *primary_display = NULL;
#else
	const machine_primary_display_t *primary_display =
		runtime_primary_display(runtime->profile, runtime->platform);
#endif
	if (primary_display) {
		display_width = primary_display->width;
		display_height = primary_display->height;
		runtime->primary_display_width = primary_display->width;
		runtime->primary_display_height = primary_display->height;
		runtime->primary_display_override = 1u;
		runtime->primary_rotation_degrees =
			primary_display->rotation_degrees;
	}
	if (!kiki_display_frame_init(
	        &runtime->display_frames, display_width, display_height,
	        display_bytes_per_pixel)) {
#ifndef KIKI_MACHINE_ONLY
		kiki_runtime_spike2_feedback_destroy(&runtime->driver_feedback);
#endif
		kiki_devbus_destroy(runtime->devbus);
		host_cond_destroy(&runtime->query_idle);
		host_mutex_destroy(&runtime->display_share_mutex);
		host_mutex_destroy(&runtime->startup_mutex);
		host_mutex_destroy(&runtime->mutex);
		free(runtime->machine_state);
		free(runtime);
		return KIKI_STATUS_INTERNAL_ERROR;
	}
	/* Advertise a second display only for an explicit, complete mode. */
	if (runtime_is_supported_platform(runtime) &&
	    runtime->profile && runtime->profile->secondary_display &&
	    runtime->profile->secondary_display->fb_index != 0 &&
	    runtime->profile->secondary_display->width != 0 &&
	    runtime->profile->secondary_display->height != 0) {
		const machine_secondary_display_t *secondary =
			runtime->profile->secondary_display;
		if (kiki_display_frame_init(
		        &runtime->secondary_frames, secondary->width,
		        secondary->height, display_bytes_per_pixel))
			runtime->secondary_display_available = 1;
		else
			kiki_run_log_fprintf(stderr, "runtime.log",
			        "[display] cannot allocate the %s secondary display store\n",
			        secondary->label ? secondary->label : "declared");
	}
	for (uint32_t i = 0u; i < KIKI_RUNTIME_SHARED_DISPLAY_CAPACITY; ++i)
		atomic_init(&runtime->display_generation[i], 1);
	atomic_init(
		&runtime->qr_guest_notification_state,
		KIKI_QR_GUEST_NOTIFICATION_NONE);
	atomic_init(&runtime->qr_guest_notification_failures, 0u);
	if ((runtime->flags & KIKI_RUNTIME_FLAG_VIDEO_DECODE) != 0) {
		kiki_video_manager_config_t video_config;
		kiki_video_manager_config_init(&video_config);
		if (runtime->machine && runtime->machine->configure_video)
			runtime->machine->configure_video(&video_config);
		if (kiki_video_manager_create(
		        &video_config, &runtime->video_manager) != KIKI_VIDEO_STATUS_OK) {
			kiki_display_frame_destroy(&runtime->display_frames);
			kiki_devbus_destroy(runtime->devbus);
			host_cond_destroy(&runtime->query_idle);
			host_mutex_destroy(&runtime->display_share_mutex);
			host_mutex_destroy(&runtime->startup_mutex);
		host_mutex_destroy(&runtime->mutex);
			free(runtime->machine_state);
			free(runtime);
			return KIKI_STATUS_INTERNAL_ERROR;
		}
	}
	/* ANGLE can call the EGL blob callbacks synchronously inside glLinkProgram.
	 * Keep table-directory I/O off the Windows render thread. The renderer
	 * still accepts an explicit diagnostic KIKI_GL_SHADER_CACHE_DIR. */
	const char *shader_cache_dir = NULL;
#if !defined(_WIN32)
	char shader_cache_path[KIKI_PATH_CAPACITY];
	if (runtime->state_path[0]) {
		int written = snprintf(
			shader_cache_path, sizeof(shader_cache_path),
			"%s/gl-shader-cache", runtime->state_path);
		if (written > 0 && (size_t)written < sizeof(shader_cache_path))
			shader_cache_dir = shader_cache_path;
	}
#endif
	kiki_gl_renderer_config_t renderer_config = {
		.width = display_width,
		.height = display_height,
		/* Match the reference GL daemon's visible window: publish every page flip.
		 * Its separate frame-subscriber stream is the path downsampled to 1-in-2. */
		.capture_every_n_presents = 1u,
		.capture_user = runtime,
		.acquire_rgb24 = runtime_acquire_rgb24,
		.finish_rgb24 = runtime_finish_rgb24,
		.acquire_secondary_rgb24 = runtime_acquire_secondary_rgb24,
		.finish_secondary_rgb24 = runtime_finish_secondary_rgb24,
		.secondary_width = runtime->secondary_display_available
			? runtime->secondary_frames.info.width : 0u,
		.secondary_height = runtime->secondary_display_available
			? runtime->secondary_frames.info.height : 0u,
		.skip_secondary_capture =
			(runtime->flags & KIKI_RUNTIME_FLAG_SKIP_SECONDARY_DISPLAY) != 0u
				? 1u : 0u,
		.video_manager = runtime->video_manager,
		.present_source_top_down = runtime->machine && runtime->machine->top_down,
		.present_rotate_180 =
			runtime->primary_rotation_degrees == 180u ? 1u : 0u,
		.capture_rgba32_bottom_left = runtime->display_rgba32_bottom_left,
		.emit_host_graphics_stats =
			runtime->platform == KIKI_RUNTIME_PLATFORM_SPIKE2_ARMHF ? 1u : 0u,
		.null_teximage_retains_video = runtime->machine && runtime->machine->retain_video,
		.shader_cache_dir = shader_cache_dir,
	};
	if (kiki_gl_renderer_create(
	        &renderer_config, &runtime->gl_renderer) != 0) {
		kiki_video_manager_destroy(runtime->video_manager);
		kiki_display_frame_destroy(&runtime->display_frames);
		kiki_devbus_destroy(runtime->devbus);
		host_cond_destroy(&runtime->query_idle);
		host_mutex_destroy(&runtime->display_share_mutex);
		host_mutex_destroy(&runtime->startup_mutex);
		host_mutex_destroy(&runtime->mutex);
		free(runtime->machine_state);
		free(runtime);
		return KIKI_STATUS_INTERNAL_ERROR;
	}
	kiki_gl_renderer_set_boot_present_trace(
		runtime->gl_renderer, runtime->boot_present_trace);
	host_time_precision_begin();
	if (runtime->run_dir[0]) {
		if (kiki_run_log_acquire_directory(runtime, runtime->run_dir) != 0) {
			kiki_run_log_fprintf(stderr, "runtime.log",
				"[runtime] warning: diagnostic run directory '%s' "
				"could not be prepared; continuing without "
				"runtime-owned run logs\n",
				runtime->run_dir);
		} else {
			runtime->run_log_acquired = 1u;
		}
	}
	kiki_run_log_fprintf(stderr, "runtime.log",
		"[runtime-options] explicit=0x%08x environment=0x%08x "
		"effective=0x%08x factory_config_invalid=%u "
		"qr_reader_disconnected=%u ic_online=%u\n",
		config->flags, environment_flags, runtime->flags,
		(runtime->flags & KIKI_RUNTIME_FLAG_FACTORY_CONFIG_INVALID) != 0,
		(runtime->flags & KIKI_RUNTIME_FLAG_QR_READER_DISCONNECTED) != 0,
		(runtime->flags & KIKI_RUNTIME_FLAG_IC_ONLINE) != 0);
	int32_t pin_result = pin_inspected_game(runtime);
	if (pin_result != KIKI_STATUS_OK) {
		kiki_runtime_destroy(runtime);
		return pin_result;
	}
	if (profile_free)
		kiki_run_log_fprintf(stderr, "runtime.log",
			"[discovery] experimental image-only %s bootstrap: %s; "
			"registry bypassed; structural boards=%zu switches=%zu omitted=%u; "
			"software-country DIP bank=%u; "
			"no guest patches, guest-memory anchors or mechanism policies qualified\n",
			runtime->profile->platform, runtime->profile->game_dir_name,
			runtime->discovery.nodebus.populated_slot_count,
			runtime->discovery.machine.switch_count,runtime->discovery.omitted_boards,
			runtime->discovery.software_country_dip_bank);
	runtime->ic_profile_cache = kiki_ic_profile_cache_create();
#ifndef KIKI_MACHINE_ONLY
	runtime_initialize_node_lcd_display(runtime);
#endif
#ifndef _WIN32
	/* POSIX hosts can opt in without a settings UI. Resolve once per instance;
	 * a later explicit API selection remains authoritative until first load. */
	const char *cpu_environment = getenv("KIKI_CPU_BACKEND");
	if (cpu_environment && cpu_environment[0]) {
		int32_t cpu_status = kiki_runtime_set_cpu_backend(runtime, cpu_environment);
		if (cpu_status != KIKI_STATUS_OK) {
			kiki_runtime_destroy(runtime);
			return cpu_status;
		}
	}
#endif
	*out_runtime = runtime;
	return KIKI_STATUS_OK;
}

int32_t KIKI_CALL kiki_runtime_get_descriptor(
	const kiki_runtime_t *runtime_const,
	kiki_runtime_descriptor_t *descriptor)
{
	if (!runtime_const || !descriptor ||
	    descriptor->struct_size < KIKI_RUNTIME_DESCRIPTOR_V2_SIZE)
		return KIKI_STATUS_INVALID_ARGUMENT;
	kiki_runtime_t *runtime = (kiki_runtime_t *)runtime_const;
	uint32_t struct_size = descriptor->struct_size;
	size_t writable_size = struct_size < sizeof(*descriptor)
		? struct_size : sizeof(*descriptor);
	runtime_lock(runtime);
	const machine_profile_t *profile = runtime->profile;
	if (!profile || !profile->profile_id) {
		runtime_unlock(runtime);
		return KIKI_STATUS_UNSUPPORTED_GUEST;
	}
	memset(descriptor, 0, writable_size);
	descriptor->struct_size = struct_size;
	descriptor->abi_magic = KIKI_RUNTIME_ABI_MAGIC;
	descriptor->descriptor_version = KIKI_RUNTIME_DESCRIPTOR_VERSION;
	descriptor->abi_version = KIKI_RUNTIME_ABI_VERSION;
	descriptor->platform = (uint32_t)runtime->platform;
	descriptor->profile_selection =
		(runtime->flags & KIKI_RUNTIME_FLAG_PROFILE_FREE)
		? KIKI_RUNTIME_PROFILE_SELECTION_DISCOVERED
		: KIKI_RUNTIME_PROFILE_SELECTION_EXPLICIT;
	descriptor->runtime_instance_id = runtime->instance_id;
	descriptor->session_generation = runtime->session_generation;
	size_t profile_length = strlen(profile->profile_id);
	if (profile_length >= sizeof(descriptor->profile_id_utf8)) {
		runtime_unlock(runtime);
		return KIKI_STATUS_INTERNAL_ERROR;
	}
	memcpy(
		descriptor->profile_id_utf8, profile->profile_id,
		profile_length + 1u);
	runtime_unlock(runtime);
	return KIKI_STATUS_OK;
}

/* Preserve each adapter's existing restrictions on host profiling options. */
static const char *runtime_cpu_backend_incompatible_option(
	const kiki_runtime_t *runtime, const kiki_cpu_backend_t *backend)
{
	if (backend && backend == runtime_machine_cpu_backend(runtime))
		return runtime->machine->cpu_incompatible(runtime);
#if KIKI_ENABLE_DYNARMIC
	if (backend == kiki_cpu_dynarmic_backend()) {
		if (runtime->machine)
			return "dynarmic supports only A32 (Spike 2) games in this build";
		if (kiki_diagnostic_getenv("KIKI_ARM32_MONITOR_PROFILE"))
			return "dynarmic does not support KIKI_ARM32_MONITOR_PROFILE";
		return NULL;
	}
#endif
	return NULL;
}

/* ABI v9 callers distinguish an unavailable, formerly recognized backend
 * from a malformed override. This cannot select or register a backend. */
static int runtime_omitted_cpu_backend(const char *name)
{
	return !strcmp(name, "dynarmic-a64");
}

int32_t KIKI_CALL kiki_runtime_set_cpu_backend(
	kiki_runtime_t *runtime, const char *name_utf8)
{
	if (!runtime || !name_utf8 || !name_utf8[0])
		return KIKI_STATUS_INVALID_ARGUMENT;
	if (kiki_utf8_validate_text(name_utf8) != 0)
		return KIKI_STATUS_INVALID_UTF8;
	const kiki_cpu_backend_t *backend = NULL;
	if (strcmp(name_utf8, "dynarmic") == 0) {
#if KIKI_ENABLE_DYNARMIC
		backend = kiki_cpu_dynarmic_backend();
#endif
	} else if (runtime->machine && runtime->machine->cpu_name &&
	           !strcmp(name_utf8, runtime->machine->cpu_name)) {
		backend = runtime_machine_cpu_backend(runtime);
	} else if (runtime_omitted_cpu_backend(name_utf8)) {
		/* Recognized ABI v9 names retain their state-first rejection below. */
		backend = NULL;
	} else if (strcmp(name_utf8, "unicorn") != 0)
		return runtime_nonfatal_error(runtime, KIKI_STATUS_INVALID_ARGUMENT,
			"unknown CPU backend; clear the override to use the platform default");
	/* A legacy request is recognized but unavailable. Check the lifecycle
	 * first, as for any backend omitted from a build. Never substitute one. */
	runtime_lock(runtime);
	if (read_state_locked(runtime) != KIKI_RUNTIME_CREATED || runtime->cpu_backend_frozen) {
		runtime_unlock(runtime);
		return runtime_nonfatal_error(runtime, KIKI_STATUS_INVALID_STATE,
			"CPU backend selection is fixed before the first load attempt");
	}
	if (!backend) {
		runtime_unlock(runtime);
		return runtime_nonfatal_error(runtime, KIKI_STATUS_NOT_IMPLEMENTED,
			!strcmp(name_utf8, "unicorn")
				? "unicorn has been removed. Clear the CPU override to use the platform default."
				: runtime_omitted_cpu_backend(name_utf8)
				? "the selected game's platform does not use the requested CPU backend"
				: "this runtime was built without the requested CPU backend");
	}
	const char *incompatible = runtime_cpu_backend_incompatible_option(runtime, backend);
	if (incompatible) {
		runtime_unlock(runtime);
		return runtime_nonfatal_error(runtime, KIKI_STATUS_NOT_IMPLEMENTED, incompatible);
	}
	runtime->selected_cpu_backend = backend;
	runtime->error[0] = '\0';
	runtime_unlock(runtime);
	return KIKI_STATUS_OK;
}

int32_t KIKI_CALL kiki_runtime_get_cpu_backend(
	const kiki_runtime_t *runtime_const, kiki_runtime_cpu_backend_info_t *info)
{
	if (!runtime_const || !info ||
	    info->struct_size < KIKI_RUNTIME_CPU_BACKEND_INFO_V1_SIZE)
		return KIKI_STATUS_INVALID_ARGUMENT;
	kiki_runtime_t *runtime = (kiki_runtime_t *)runtime_const;
	uint32_t struct_size = info->struct_size;
	size_t writable_size = struct_size < sizeof(*info) ? struct_size : sizeof(*info);
	runtime_lock(runtime);
	memset(info, 0, writable_size);
	info->struct_size = struct_size;
	info->info_version = KIKI_RUNTIME_CPU_BACKEND_INFO_VERSION;
	info->experimental = runtime_cpu_backend_experimental(runtime, runtime->selected_cpu_backend);
	info->native_diagnostics_available = 0;
	copy_path(info->selected_name_utf8, sizeof(info->selected_name_utf8),
		kiki_cpu_backend_name(runtime->selected_cpu_backend));
	if (runtime->active_cpu_backend)
		copy_path(info->active_name_utf8, sizeof(info->active_name_utf8),
			kiki_cpu_backend_name(runtime->active_cpu_backend));
	runtime_unlock(runtime);
	return KIKI_STATUS_OK;
}

static const machine_profile_t *machine_catalog_profile(const char *profile_id)
{
	if (!profile_id || !profile_id[0])
		return NULL;
	const machine_profile_t *profile = shim_machine_profile_by_id(profile_id);
	return kiki_runtime_profile_platform(profile) !=
		KIKI_RUNTIME_PLATFORM_UNKNOWN ? profile : NULL;
}

static const machine_profile_t *machine_catalog_profile_at(size_t catalog_index)
{
	size_t current = 0;
	for (size_t index = 0; index < shim_machine_profile_count(); index++) {
		const machine_profile_t *profile = shim_machine_profile_at(index);
		if (kiki_runtime_profile_platform(profile) ==
		    KIKI_RUNTIME_PLATFORM_UNKNOWN)
			continue;
		if (current++ == catalog_index)
			return profile;
	}
	return NULL;
}

size_t KIKI_CALL kiki_machine_profile_count(void)
{
	size_t count = 0;
	for (size_t index = 0; index < shim_machine_profile_count(); index++)
		if (kiki_runtime_profile_platform(shim_machine_profile_at(index)) !=
		    KIKI_RUNTIME_PLATFORM_UNKNOWN)
			count++;
	return count;
}

static size_t machine_catalog_writable_size(
	uint32_t caller_size, size_t runtime_size)
{
	return caller_size < runtime_size ? caller_size : runtime_size;
}

int32_t KIKI_CALL kiki_machine_profile_get_info(
	size_t profile_index, kiki_machine_profile_info_t *info)
{
	if (!info || info->struct_size < KIKI_MACHINE_PROFILE_INFO_V1_SIZE)
		return KIKI_STATUS_INVALID_ARGUMENT;
	const machine_profile_t *profile = machine_catalog_profile_at(profile_index);
	if (!profile)
		return KIKI_STATUS_INVALID_ARGUMENT;
	uint32_t struct_size = info->struct_size;
	memset(info, 0, machine_catalog_writable_size(struct_size, sizeof(*info)));
	info->struct_size = struct_size;
	info->info_version = KIKI_MACHINE_PROFILE_INFO_VERSION;
	info->profile_id_utf8 = profile->profile_id;
	info->game_id_utf8 = profile->game_id;
	info->game_version_utf8 = profile->game_version;
	info->game_dir_name_utf8 = profile->game_dir_name;
	info->display_title_utf8 = profile->display_title;
	info->platform = (uint32_t)kiki_runtime_profile_platform(profile);
	if (profile->switch_count > UINT32_MAX ||
	    profile->driver_count > UINT32_MAX ||
	    profile->lamp_count > UINT32_MAX ||
	    (profile->nodebus && profile->nodebus->populated_slot_count > UINT32_MAX))
		return KIKI_STATUS_INTERNAL_ERROR;
	info->switch_count = (uint32_t)profile->switch_count;
	info->driver_count = (uint32_t)profile->driver_count;
	info->lamp_count = (uint32_t)profile->lamp_count;
	info->node_count = profile->nodebus
		? (uint32_t)profile->nodebus->populated_slot_count : 0u;
	return KIKI_STATUS_OK;
}

_Static_assert(
	(int)MACHINE_SWITCH_ROLE_LOCKBAR == (int)KIKI_SWITCH_ROLE_LOCKBAR &&
	(int)MACHINE_SWITCH_ROLE_START == (int)KIKI_SWITCH_ROLE_START,
	"machine_switch_role_t must match kiki_switch_role_t");

static void machine_catalog_fill_switch(
	kiki_machine_switch_info_t *info, const machine_switch_t *item)
{
	uint32_t struct_size = info->struct_size;
	memset(info, 0, machine_catalog_writable_size(struct_size, sizeof(*info)));
	info->struct_size = struct_size;
	info->info_version = KIKI_MACHINE_SWITCH_INFO_VERSION;
	info->manual_id_utf8 = item->manual_id;
	info->address_utf8 = item->address;
	info->name_utf8 = item->name;
	info->channel = item->channel;
	info->bit_index = item->bit_idx;
	info->runtime_id = item->sw_id_runtime;
	if (struct_size >= KIKI_MACHINE_SWITCH_INFO_V2_SIZE)
		info->role = item->role;
}

int32_t KIKI_CALL kiki_machine_profile_get_switch(
	const char *profile_id, size_t switch_index,
	kiki_machine_switch_info_t *info)
{
	if (!info || info->struct_size < KIKI_MACHINE_SWITCH_INFO_V1_SIZE)
		return KIKI_STATUS_INVALID_ARGUMENT;
	const machine_profile_t *profile = machine_catalog_profile(profile_id);
	if (!profile)
		return KIKI_STATUS_UNSUPPORTED_GUEST;
	if (switch_index >= profile->switch_count)
		return KIKI_STATUS_INVALID_ARGUMENT;
	machine_catalog_fill_switch(info, &profile->switches[switch_index]);
	return KIKI_STATUS_OK;
}

int32_t KIKI_CALL kiki_machine_profile_find_switch_role(
	const char *profile_id, uint32_t role,
	kiki_machine_switch_info_t *info)
{
	if (!info || info->struct_size < KIKI_MACHINE_SWITCH_INFO_V1_SIZE ||
	    role == KIKI_SWITCH_ROLE_NONE)
		return KIKI_STATUS_INVALID_ARGUMENT;
	const machine_profile_t *profile = machine_catalog_profile(profile_id);
	if (!profile)
		return KIKI_STATUS_UNSUPPORTED_GUEST;
	for (size_t index = 0; index < profile->switch_count; index++) {
		const machine_switch_t *item = &profile->switches[index];
		if (item->role == role && item->manual_id && item->manual_id[0]) {
			machine_catalog_fill_switch(info, item);
			return KIKI_STATUS_OK;
		}
	}
	return KIKI_STATUS_INVALID_ARGUMENT;
}

int32_t KIKI_CALL kiki_machine_profile_get_driver(
	const char *profile_id, size_t driver_index,
	kiki_machine_driver_info_t *info)
{
	if (!info || info->struct_size < KIKI_MACHINE_DRIVER_INFO_V1_SIZE)
		return KIKI_STATUS_INVALID_ARGUMENT;
	const machine_profile_t *profile = machine_catalog_profile(profile_id);
	if (!profile)
		return KIKI_STATUS_UNSUPPORTED_GUEST;
	if (driver_index >= profile->driver_count)
		return KIKI_STATUS_INVALID_ARGUMENT;
	const machine_driver_t *item = &profile->drivers[driver_index];
	uint32_t struct_size = info->struct_size;
	memset(info, 0, machine_catalog_writable_size(struct_size, sizeof(*info)));
	info->struct_size = struct_size;
	info->info_version = KIKI_MACHINE_DRIVER_INFO_VERSION;
	info->manual_id_utf8 = item->manual_id;
	info->address_utf8 = item->address;
	info->name_utf8 = item->name;
	info->slot = item->slot;
	info->index = item->dr_idx;
	info->kind = (uint32_t)item->kind;
	return KIKI_STATUS_OK;
}

int32_t KIKI_CALL kiki_machine_profile_get_lamp(
	const char *profile_id, size_t lamp_index,
	kiki_machine_lamp_info_t *info)
{
	if (!info || info->struct_size < KIKI_MACHINE_LAMP_INFO_V1_SIZE)
		return KIKI_STATUS_INVALID_ARGUMENT;
	const machine_profile_t *profile = machine_catalog_profile(profile_id);
	if (!profile)
		return KIKI_STATUS_UNSUPPORTED_GUEST;
	if (lamp_index >= profile->lamp_count)
		return KIKI_STATUS_INVALID_ARGUMENT;
	const machine_lamp_t *item = &profile->lamps[lamp_index];
	uint32_t struct_size = info->struct_size;
	memset(info, 0, machine_catalog_writable_size(struct_size, sizeof(*info)));
	info->struct_size = struct_size;
	info->info_version = KIKI_MACHINE_LAMP_INFO_VERSION;
	info->manual_id_utf8 = item->manual_id;
	info->address_utf8 = item->address;
	info->name_utf8 = item->name;
	info->slot = item->slot;
	info->index = item->lp_idx;
	info->kind = (uint32_t)item->kind;
	return KIKI_STATUS_OK;
}

int32_t KIKI_CALL kiki_machine_profile_get_node(
	const char *profile_id, size_t node_index,
	kiki_machine_node_info_t *info)
{
	if (!info || info->struct_size < KIKI_MACHINE_NODE_INFO_V1_SIZE)
		return KIKI_STATUS_INVALID_ARGUMENT;
	const machine_profile_t *profile = machine_catalog_profile(profile_id);
	if (!profile)
		return KIKI_STATUS_UNSUPPORTED_GUEST;
	if (!profile->nodebus || node_index >= profile->nodebus->populated_slot_count)
		return KIKI_STATUS_INVALID_ARGUMENT;
	const machine_nodebus_slot_t *item =
		&profile->nodebus->populated_slots[node_index];
	uint32_t struct_size = info->struct_size;
	memset(info, 0, machine_catalog_writable_size(struct_size, sizeof(*info)));
	info->struct_size = struct_size;
	info->info_version = KIKI_MACHINE_NODE_INFO_VERSION;
	info->node = item->slot;
	info->chip_id = item->chip_id;
	info->role = (uint32_t)item->role;
	return KIKI_STATUS_OK;
}

int32_t KIKI_CALL kiki_runtime_load(kiki_runtime_t *runtime)
{
	if (!runtime)
		return KIKI_STATUS_INVALID_ARGUMENT;
	kiki_runtime_state_t state = read_state(runtime);
	if (state != KIKI_RUNTIME_CREATED && state != KIKI_RUNTIME_STOPPED)
		return kiki_internal_fail(runtime, KIKI_STATUS_INVALID_STATE, "runtime must be created or stopped before load");
    host_mutex_lock(&runtime->startup_mutex);
    kiki_startup_reset(&runtime->startup, 0, KIKI_STARTUP_REASON_NOT_RUNNING);
    host_mutex_unlock(&runtime->startup_mutex);
	runtime_lock(runtime);
	runtime->cpu_backend_frozen = 1;
	int missing_cpu_backend = runtime->selected_cpu_backend == NULL;
	const char *incompatible_cpu_option = runtime_cpu_backend_incompatible_option(
		runtime, runtime->selected_cpu_backend);
	runtime_unlock(runtime);
	if (missing_cpu_backend)
		return kiki_internal_fail(runtime, KIKI_STATUS_NOT_IMPLEMENTED,
			"this build has no Dynarmic backend for the selected platform");
	if (incompatible_cpu_option)
		return kiki_internal_fail(runtime, KIKI_STATUS_NOT_IMPLEMENTED, incompatible_cpu_option);
	/* A clean guest exit publishes STOPPED from the worker itself, so a
	 * stop()-less STOPPED -> load() can still own unjoined worker handles
	 * whose auxiliary threads perform synchronized guest reads. stop() is
	 * idempotent: reap everything before touching the execution state. */
	kiki_runtime_stop(runtime);
	if (read_state(runtime) == KIKI_RUNTIME_FAILED)
		return KIKI_STATUS_IO_ERROR;
	runtime_lock(runtime);
	runtime->execution_queries_closing = 0;
	runtime_unlock(runtime);
	if (runtime->cpu) {
		teardown_execution(runtime);
		runtime_destroy_cpu(runtime);
		guest_mem_destroy(&runtime->game_memory);
	}
	if (runtime->flags & KIKI_RUNTIME_FLAG_PROFILE_FREE) {
		kiki_runtime_discovery_t checked;
		if ((runtime->flags & ~(KIKI_RUNTIME_FLAG_PROFILE_FREE |
		                       KIKI_RUNTIME_FLAG_VIDEO_DECODE |
		                       KIKI_RUNTIME_FLAG_UNKNOWN_SYSCALL_ENOSYS |
		                       KIKI_RUNTIME_FLAG_DISPLAY_RGBA32_BOTTOM_LEFT)) != 0)
			return kiki_internal_fail(runtime, KIKI_STATUS_UNSUPPORTED_GUEST,
			            "profile-free bootstrap supports only video, display format, and syscall diagnostic flags");
		if (kiki_runtime_discover(runtime->game_file, runtime->game_path,
		                         &checked) != 0 ||
		    strcmp(checked.machine.platform, runtime->profile->platform) ||
		    strcmp(checked.directory, runtime->discovery.directory))
			return kiki_internal_fail(runtime, KIKI_STATUS_UNSUPPORTED_GUEST,
			            "pinned image does not match discovered platform and game directory");
	} else {
		runtime->profile =
			kiki_runtime_profile_resolve(runtime->profile_id, runtime->game_path);
	}
	if (runtime->profile &&
	    runtime->platform != kiki_runtime_profile_platform(runtime->profile))
		return kiki_internal_fail(runtime, KIKI_STATUS_UNSUPPORTED_GUEST,
			"resolved platform changed since runtime creation");
	kiki_devbus_reset(runtime->devbus, runtime->profile);
	if (!runtime->profile)
		return kiki_internal_fail(runtime, KIKI_STATUS_UNSUPPORTED_GUEST,
		            runtime->profile_id[0]
		            ? "the requested machine profile id is not a known Spike game"
		            : "no compatible profiled Spike game matches the executable path");
	/* SPIKE 2 needs patches for executable bindings. Reject catalog-only
	 * profiles before reading the image or creating a CPU. */
	if (runtime->platform == KIKI_RUNTIME_PLATFORM_SPIKE2_ARMHF &&
	    !(runtime->flags & KIKI_RUNTIME_FLAG_PROFILE_FREE) &&
	    !runtime->profile->patches) {
		char message[sizeof(runtime->error)];
		snprintf(message, sizeof(message),
		         "%s is catalog-only. Cabinet inventory is available, but "
		         "executable runtime bindings are incomplete. This version cannot be launched.",
		         runtime->profile->profile_id);
		return kiki_internal_fail(runtime, KIKI_STATUS_UNSUPPORTED_GUEST, message);
	}
	if ((runtime->flags & KIKI_RUNTIME_FLAG_FACTORY_CONFIG_INVALID) != 0 &&
	    !runtime_is_supported_platform(runtime))
		return kiki_internal_fail(
			runtime, KIKI_STATUS_UNSUPPORTED_GUEST,
			"forced-invalid factory config is unavailable for this platform");
	if ((runtime->flags & KIKI_RUNTIME_FLAG_FACTORY_CONFIG_INVALID) != 0 &&
	    !runtime_has_verified_factory_config_sites(runtime))
		return kiki_internal_fail(
			runtime, KIKI_STATUS_UNSUPPORTED_GUEST,
			"active profile has no verified factory-config call sites");
	if ((runtime->flags & KIKI_RUNTIME_FLAG_QR_READER_DISCONNECTED) != 0 &&
	    !runtime_is_supported_platform(runtime))
		return kiki_internal_fail(
			runtime, KIKI_STATUS_UNSUPPORTED_GUEST,
			"forced-disconnected QR reader is unavailable for this platform");
	if ((runtime->flags & KIKI_RUNTIME_FLAG_QR_READER_DISCONNECTED) != 0 &&
	    !runtime_has_qr_reader(runtime))
		return kiki_internal_fail(
			runtime, KIKI_STATUS_UNSUPPORTED_GUEST,
			"active profile has no QR-reader node role");
	if ((runtime->flags & KIKI_RUNTIME_FLAG_IC_ONLINE) != 0 &&
	    !runtime_is_supported_platform(runtime))
		return kiki_internal_fail(
			runtime, KIKI_STATUS_UNSUPPORTED_GUEST,
			"Insider Connected is unavailable for this platform");
	if (runtime->machine)
		return runtime->machine->load(runtime);
#ifdef KIKI_MACHINE_ONLY
	return KIKI_STATUS_UNSUPPORTED_GUEST;
#else
	const char *load_error = NULL;
	/* The ARM32 Linux kernel invalidates every thread's CPU on cacheflush,
	 * the only way ARMv7 user code may publish code it wrote. */
	kiki_cpu_status_t error = runtime_create_cpu(
		runtime, KIKI_CPU_ARMV7,
		KIKI_CPU_DOMAIN_ANNOUNCED_CODE_WRITES |
		KIKI_CPU_DOMAIN_SHARED_ADDRESS_SPACE);
	if (error != KIKI_CPU_OK)
		return kiki_internal_fail(runtime, KIKI_STATUS_INTERNAL_ERROR,
		            kiki_cpu_status_string(error));
	int load_result = runtime->game_file
		? elf32_load_cpu_verified_extent_at(
			runtime->cpu, runtime->game_file, &runtime->game_extent, 0,
			runtime->game_sha256[0] ? runtime->game_sha256 : NULL,
			&runtime->image, &runtime->game_memory, &load_error)
		: elf32_load_cpu(
			runtime->cpu, runtime->game_path, &runtime->image,
			&runtime->game_memory, &load_error);
	if (load_result != 0) {
		runtime_destroy_cpu(runtime);
		guest_mem_destroy(&runtime->game_memory);
		return kiki_internal_fail(runtime, KIKI_STATUS_UNSUPPORTED_GUEST,
		            load_error ? load_error : "could not load ARM32 executable");
	}
	kiki_spike2_patch_result_t patch_result;
	kiki_spike2_factory_config_mode_t factory_config_mode =
		(runtime->flags &
		 KIKI_RUNTIME_FLAG_FACTORY_CONFIG_INVALID) != 0
			? KIKI_SPIKE2_FACTORY_CONFIG_FORCED_INVALID
			: KIKI_SPIKE2_FACTORY_CONFIG_EMULATED_VALID;
	kiki_spike2_ic_mode_t ic_mode =
		(runtime->flags & KIKI_RUNTIME_FLAG_IC_ONLINE) != 0
			? KIKI_SPIKE2_IC_LOCAL_SERVICE
			: KIKI_SPIKE2_IC_FORCED_OFFLINE;
	if (!(runtime->flags & KIKI_RUNTIME_FLAG_PROFILE_FREE) &&
	    kiki_spike2_apply_profile_patches(
	        runtime->profile, runtime->image.load_bias,
	        &runtime->game_memory, factory_config_mode,
	        ic_mode,
	        &patch_result) !=
	    KIKI_SPIKE2_PATCH_OK) {
		runtime_destroy_cpu(runtime);
		guest_mem_destroy(&runtime->game_memory);
		snprintf(runtime->error, sizeof(runtime->error),
		         "%s patch guard failed%s%s at 0x%08x "
		         "(expected 0x%08x, found 0x%08x)",
		         runtime->profile->profile_id,
		         patch_result.tag ? " for " : "",
		         patch_result.tag ? patch_result.tag : "",
		         patch_result.address, patch_result.expected, patch_result.actual);
		runtime_lock(runtime);
		set_state_locked(runtime, KIKI_RUNTIME_FAILED);
		if (!runtime->first_error[0])
			copy_path(runtime->first_error, sizeof(runtime->first_error), runtime->error);
		runtime_unlock(runtime);
		return KIKI_STATUS_UNSUPPORTED_GUEST;
	}
	if (ic_mode == KIKI_SPIKE2_IC_LOCAL_SERVICE &&
	    runtime->profile->patches->local_ic_word_patch_count != 0)
		kiki_run_log_fprintf(stderr, "runtime.log",
			"[spike2-patches] local IC presentation/cache policy "
			"applied for %s "
			"(%zu guarded sites)\n",
			runtime->profile->profile_id,
			runtime->profile->patches->local_ic_word_patch_count);
	if (factory_config_mode ==
	    KIKI_SPIKE2_FACTORY_CONFIG_FORCED_INVALID)
		kiki_run_log_fprintf(stderr, "runtime.log",
			"[spike2-patches] factory config forced invalid for %s "
			"(%zu applied, %zu already applied)\n",
			runtime->profile->profile_id, patch_result.applied_count,
			patch_result.already_applied_count);
	int32_t state_result = prepare_runtime_state(runtime);
	if (state_result != KIKI_STATUS_OK) {
		runtime_destroy_cpu(runtime);
		guest_mem_destroy(&runtime->game_memory);
		return state_result;
	}
	if (!runtime_initialize_spike2_devices(runtime, 1)) {
		runtime_destroy_cpu(runtime);
		guest_mem_destroy(&runtime->game_memory);
		return kiki_internal_fail(runtime, KIKI_STATUS_INTERNAL_ERROR,
		            "could not allocate Spike 2 driver feedback queue");
	}
	if ((runtime->flags &
	     KIKI_RUNTIME_FLAG_QR_READER_DISCONNECTED) != 0)
		kiki_run_log_fprintf(stderr, "runtime.log",
			"[spike2-uart] QR reader forced disconnected for %s\n",
			runtime->profile->profile_id);
	if ((runtime->flags & KIKI_RUNTIME_FLAG_IC_ONLINE) != 0)
		kiki_run_log_fprintf(stderr, "runtime.log",
			"[ic] Insider Connected cloud enabled for %s\n",
			runtime->profile->profile_id);
	if (spike2_i2c_load(&runtime->i2c) != SPIKE2_I2C_OK)
		return kiki_internal_fail(runtime, KIKI_STATUS_IO_ERROR,
		            "could not load Spike 2 EEPROM state");
	if (spike_repair_eeprom_markers(
	        runtime->profile, &runtime->i2c) != 0 &&
	    spike2_i2c_save(&runtime->i2c) != SPIKE2_I2C_OK)
		return kiki_internal_fail(runtime, KIKI_STATUS_IO_ERROR,
		            "could not persist repaired Spike 2 EEPROM state");
	runtime_reset_spike2_devices(runtime);
	runtime_reset_display(runtime);
	runtime_reset_display_text(runtime);
	runtime_lock(runtime);
	runtime->error[0] = '\0';
	set_state_locked(runtime, KIKI_RUNTIME_LOADED);
	runtime_unlock(runtime);
	return KIKI_STATUS_OK;
#endif
}

/* A guest that exits or crashes outside a debug run leaves no logs behind.
 * The run-log evidence rings always hold the last minutes of the guest's
 * stderr and the host video trace; write them next to the game state so the
 * failure can be read afterwards (the Gadget and the VPX plugin both keep the
 * state directory). The directory is named in the error text. */
static void runtime_dump_crash_evidence(
	kiki_runtime_t *runtime, char *error, size_t error_capacity)
{
	if (!runtime || !runtime->state_path[0])
		return;
	char root[KIKI_PATH_CAPACITY];
	int count = snprintf(root, sizeof(root), "%s/crash-evidence", runtime->state_path);
	if (count <= 0 || (size_t)count >= sizeof(root))
		return;
	(void)kiki_path_mkdir(root, 0755u);
	time_t now = time(NULL);
	struct tm stamp;
#if defined(_WIN32)
	(void)localtime_s(&stamp, &now);
#else
	(void)localtime_r(&now, &stamp);
#endif
	char directory[KIKI_PATH_CAPACITY];
	count = snprintf(directory, sizeof(directory),
		"%s/%04d%02d%02d-%02d%02d%02d", root,
		stamp.tm_year + 1900, stamp.tm_mon + 1, stamp.tm_mday,
		stamp.tm_hour, stamp.tm_min, stamp.tm_sec);
	if (count <= 0 || (size_t)count >= sizeof(directory))
		return;
	if (kiki_run_log_evidence_dump(directory, error) != 0)
		return;
	size_t used = strlen(error);
	if (used + 16u < error_capacity)
		(void)snprintf(error + used, error_capacity - used,
			" | evidence: %s", directory);
	kiki_run_log_fprintf(stderr, "runtime.log",
		"[runtime] failure evidence written to %s\n", directory);
}

static void runtime_publish_worker_result(
	void *user, const kiki_runtime_worker_result_t *result)
{
	kiki_runtime_t *runtime = (kiki_runtime_t *)user;
	if (!runtime || !result)
		return;
	char error[KIKI_ERROR_CAPACITY];
	copy_path(error, sizeof(error), result->error);
	runtime_lock(runtime);
	int power_off_exit = runtime->power_off_requested &&
		result->completed_process_exit;
	int failed = !runtime->stop_requested && !power_off_exit &&
		result->state == KIKI_RUNTIME_FAILED;
	runtime_unlock(runtime);
	/* A failure the host did not ask for: keep its evidence before the
	 * state is published (file writes stay outside the runtime lock). */
	if (failed)
		runtime_dump_crash_evidence(runtime, error, sizeof(error));
	runtime_lock(runtime);
	if (result->guest_exit_valid) {
		runtime->guest_exit_valid = 1;
		runtime->guest_exit_status = result->guest_exit_status;
		runtime->guest_exit_tid = result->guest_exit_tid;
		runtime->guest_exit_group = result->guest_exit_group;
		runtime->guest_process_exit = result->guest_process_exit;
		runtime->guest_exit_sequence = result->guest_exit_sequence;
		runtime->guest_exit_pc = result->guest_exit_pc;
	}
	if (runtime->stop_requested || power_off_exit) {
		if (read_state_locked(runtime) == KIKI_RUNTIME_RUNNING)
			set_state_locked(runtime, KIKI_RUNTIME_STOPPED);
	} else {
		copy_path(runtime->error, sizeof(runtime->error), error);
		set_state_locked(runtime, result->state);
		if (result->state == KIKI_RUNTIME_FAILED && !runtime->first_error[0])
			copy_path(runtime->first_error, sizeof(runtime->first_error), error);
	}
	runtime_unlock(runtime);
}

void runtime_prepare_worker(
	kiki_runtime_t *runtime, void *kernel, uint64_t entry)
{
	runtime->worker_context.kernel = kernel;
	runtime->worker_context.cpu = runtime->cpu;
	runtime->worker_context.entry = entry;
	runtime->worker_context.publish_user = runtime;
	runtime->worker_context.publish = runtime_publish_worker_result;
}

/* Boot-narrative lines the reference emits unconditionally; keeping them out
 * of the KIKI_LOG_NODEBUS gate keeps a default run diffable against the
 * retired reference. */
void runtime_shim_log_always(const char *format, ...)
{
	if (!format)
		return;
	char body[1024];
	va_list arguments;
	va_start(arguments, format);
	int written = vsnprintf(body, sizeof(body), format, arguments);
	va_end(arguments);
	if (written <= 0)
		return;
	body[sizeof(body) - 1u] = '\0';
	kiki_run_log_fprintf(
		stderr, "shim_game.log", "%s\n", body);
}

#ifndef KIKI_MACHINE_ONLY
static int runtime_configure_arm32_display_text(
	kiki_runtime_t *runtime, arm32_linux_cpu_config_t *linux_config)
{
	const machine_radium_text_profile_t *radium =
		runtime->profile->radium_text;
	uintptr_t frame_boundary =
		runtime_display_text_frame_boundary_va(runtime);
	if (!kiki_runtime_display_text_profile_valid(
	        radium, runtime->platform, frame_boundary))
		return 0;
	kiki_runtime_display_text_arm32_addresses_t addresses;
	if (kiki_runtime_display_text_profile_resolve_arm32(
	        radium, runtime->platform, runtime->image.load_bias,
	        frame_boundary, &addresses) != 0)
		return -1;
	linux_config->display_text_user = runtime;
	linux_config->display_text_publish = runtime_publish_display_text;
	linux_config->radium_text_render_address = addresses.render_address;
	linux_config->radium_text_vtable_address_point =
		addresses.vtable_address_point;
	linux_config->radium_text_frame_boundary_address =
		addresses.frame_boundary_address;
	linux_config->radium_text_name_string_offset = radium->name_string_offset;
	linux_config->radium_text_value_string_offset = radium->text_string_offset;
	linux_config->radium_text_render_enabled_offset =
		radium->render_enabled_offset;
	memcpy(
		linux_config->radium_text_render_signature,
		radium->render_signature,
		sizeof(linux_config->radium_text_render_signature));
	return 0;
}

static int runtime_configure_arm32_ball_diagnostics(
	const kiki_runtime_t *runtime, arm32_linux_cpu_config_t *linux_config)
{
	const machine_start_diag_profile_t *start_diag =
		runtime->profile->start_diag;
	if (!start_diag || !start_diag->verified)
		return 0;
	machine_start_diag_profile_t resolved;
	if (kiki_start_diagnostics_resolve_profile(
	        start_diag, runtime->platform, runtime->image.load_bias,
	        &resolved) != 0)
		return -1;
	linux_config->ball_device_update_address =
		(uint32_t)resolved.device_update_va;
	linux_config->ball_device_increment_address =
		(uint32_t)resolved.device_increment_va;
	linux_config->ball_device_decrement_address =
		(uint32_t)resolved.device_decrement_va;
	linux_config->ball_device_table_address =
		(uint32_t)resolved.device_table_va;
	linux_config->ball_device_stride = start_diag->device_stride;
	linux_config->ball_device_object_offset = start_diag->device_obj_off;
	linux_config->ball_device_count_offset = start_diag->device_count_off;
	linux_config->ball_device_first = start_diag->device_first;
	linux_config->ball_device_last = start_diag->device_last;
	return 0;
}

static void runtime_boot_clock_advance_notify(void *user, uint64_t delta_ns)
{
	kiki_runtime_t *runtime = (kiki_runtime_t *)user;
	if (!runtime || !delta_ns)
		return;
	atomic_fetch_add_explicit(
		&runtime->boot_clock_offset_ns, delta_ns, memory_order_release);
}

static int runtime_external_host_busy(void *user)
{
	kiki_runtime_t *runtime = (kiki_runtime_t *)user;
	if (!runtime || !runtime->node_bridge)
		return 0;
	return kiki_node_bridge_has_pending_host_request(runtime->node_bridge);
}

static int runtime_startup_complete_probe(
	void *user, arm32_linux_startup_read_fn read, void *read_user)
{
	kiki_runtime_t *runtime = (kiki_runtime_t *)user;
	if (!runtime)
		return -1;
	host_mutex_lock(&runtime->startup_mutex);
	if (!runtime->startup.supported || runtime->startup.reason) {
		host_mutex_unlock(&runtime->startup_mutex);
		return -1;
	}
	if (runtime->startup.latched) {
		host_mutex_unlock(&runtime->startup_mutex);
		return 1;
	}
	if (!runtime->startup.completed) {
		host_mutex_unlock(&runtime->startup_mutex);
		return 0;
	}
	/* Runs only when all guest threads are quiescent. Any non-initializing
	 * result (COMPLETE or UNKNOWN/UNAVAILABLE) disarms fast-forwarding. */
	kiki_startup_observer_t probe = runtime->startup;
	kiki_runtime_startup_status_t status;
	memset(&status, 0, sizeof(status));
	kiki_startup_snapshot(
		&probe, &runtime->startup_profile, &runtime->startup_queue,
		read, read_user, &status);
	int result = 0;
	if (status.status == KIKI_STARTUP_COMPLETE) {
		runtime->startup.latched = 1;
		result = 1;
	} else if (status.status != KIKI_STARTUP_INITIALIZING) {
		result = -1;
	}
	host_mutex_unlock(&runtime->startup_mutex);
	return result;
}

static void runtime_startup_event(void *user, unsigned event, uint32_t tid,
    uint32_t sp, uint32_t lr, arm32_linux_startup_read_fn read, void *read_user)
{
    kiki_runtime_t *runtime = user;
    /* CPU callbacks may run concurrently. This private mutex serializes only
     * the tiny observer; no public API/BQL acquisition under this lock. */
    host_mutex_lock(&runtime->startup_mutex);
    kiki_startup_event(&runtime->startup, &runtime->startup_profile, &runtime->startup_queue,
        event, tid, sp, lr, read, read_user);
    int completed = runtime->startup.completed != 0;
    int invalid = !runtime->startup.supported || runtime->startup.reason != 0;
    host_mutex_unlock(&runtime->startup_mutex);
    if (invalid)
        arm32_linux_disarm_boot_fast_forward(&runtime->linux, "startup_invalid");
    else
        arm32_linux_set_startup_root_completed(&runtime->linux, completed);
}

static void runtime_configure_startup(kiki_runtime_t *runtime, arm32_linux_cpu_config_t *config)
{
    const machine_profile_t *profile = runtime->profile;
    host_mutex_lock(&runtime->startup_mutex);
    kiki_startup_reset(&runtime->startup, 0, KIKI_STARTUP_REASON_PROFILE);
    if (!profile || !profile->startup || !profile->startup->verified ||
        !profile->event_queue || !profile->event_queue->verified) goto done;
    runtime->startup.reason = KIKI_STARTUP_REASON_LINEAGE;
    if (!profile->startup->game_sha256 ||
        strcmp(profile->startup->game_sha256, runtime->image.sha256) != 0 ||
        kiki_startup_resolve(profile->startup, runtime->platform, runtime->image.load_bias, &runtime->startup_profile) ||
        kiki_event_queue_diagnostics_resolve_profile(profile->event_queue, runtime->platform,
            runtime->image.load_bias, &runtime->startup_queue)) goto done;
    const machine_startup_profile_t *p = &runtime->startup_profile;
    const uintptr_t addresses[] = {p->initialization_entry_va, p->node_initialization_entry_va,
        p->root_entry_va, p->root_return_va, p->root_continuation_va};
    const uint32_t words[] = {p->initialization_entry_instruction, p->node_initialization_entry_instruction,
        p->root_entry_instruction, p->root_return_instruction, p->root_continuation_instruction};
    for (unsigned i = 0; i < ARM32_LINUX_STARTUP_POINT_COUNT; ++i) {
        uint8_t bytes[4];
        if (addresses[i] & 3) goto done;
        if (runtime_read_guest_memory(runtime, addresses[i], bytes, sizeof(bytes))) {
            runtime->startup.reason = KIKI_STARTUP_REASON_UNREADABLE; goto done;
        }
        uint32_t word = (uint32_t)bytes[0] | ((uint32_t)bytes[1]<<8) | ((uint32_t)bytes[2]<<16) | ((uint32_t)bytes[3]<<24);
        if (!words[i] || word != words[i]) goto done;
    }
    runtime->startup.supported = 1; runtime->startup.reason = 0;
    for (unsigned i = 0; i < ARM32_LINUX_STARTUP_POINT_COUNT; ++i) config->startup_addresses[i] = (uint32_t)addresses[i];
    config->startup_event = runtime_startup_event;
    config->startup_user = runtime;
    config->startup_complete_probe = runtime_startup_complete_probe;
    config->boot_clock_advance_notify = runtime_boot_clock_advance_notify;
    config->boot_clock_user = runtime;
    atomic_store_explicit(&runtime->boot_ff_disarm_requested, 0, memory_order_release);
    config->boot_ff_external_disarm = &runtime->boot_ff_disarm_requested;
    config->external_host_busy = runtime_external_host_busy;
done:
    host_mutex_unlock(&runtime->startup_mutex);
}

static int runtime_configure_arm32_guest_trace(
	const kiki_runtime_t *runtime, arm32_linux_cpu_config_t *linux_config)
{
	if (!runtime_has_guest_trace_profile(runtime))
		return runtime->guest_trace_point_mask ? -1 : 0;
	const machine_guest_trace_profile_t *guest_trace =
		runtime->profile->guest_trace;
	linux_config->guest_trace_point_count =
		(uint32_t)guest_trace->point_count;
	linux_config->guest_trace_point_mask = runtime->guest_trace_point_mask;
	for (size_t index = 0; index < guest_trace->point_count; index++) {
		if (kiki_runtime_profile_resolve_arm32_rva(
		        runtime->platform, runtime->image.load_bias,
		        guest_trace->points[index].address,
		        &linux_config->guest_trace_point_addresses[index]) != 0)
			return -1;
		linux_config->guest_trace_point_register_filter_indices[index] =
			guest_trace->points[index].register_filter_index;
		linux_config->guest_trace_point_register_filter_masks[index] =
			guest_trace->points[index].register_filter_mask;
		linux_config->guest_trace_point_register_filter_values[index] =
			guest_trace->points[index].register_filter_value;
		linux_config->guest_trace_point_indirect_filter_bases[index] =
			guest_trace->points[index].indirect_filter_base;
		linux_config->guest_trace_point_indirect_filter_offsets[index] =
			guest_trace->points[index].indirect_filter_offset;
		linux_config
			->guest_trace_point_indirect_filter_dereference_counts[index] =
			guest_trace->points[index].indirect_filter_dereference_count;
		linux_config->guest_trace_point_indirect_filter_pointee_offsets[index] =
			guest_trace->points[index].indirect_filter_pointee_offset;
		linux_config->guest_trace_point_indirect_filter_widths[index] =
			guest_trace->points[index].indirect_filter_width;
		linux_config->guest_trace_point_indirect_filter_masks[index] =
			guest_trace->points[index].indirect_filter_mask;
		linux_config->guest_trace_point_indirect_filter_values[index] =
			guest_trace->points[index].indirect_filter_value;
	}
	return 0;
}

static int32_t runtime_enable_arm32_guest_trace_on_start(
	kiki_runtime_t *runtime)
{
	if (!runtime->guest_trace_enable_on_start)
		return KIKI_STATUS_OK;
	if (arm32_linux_set_guest_tracing(&runtime->linux, 1) == 0)
		return KIKI_STATUS_OK;
	teardown_execution(runtime);
	return kiki_internal_fail(runtime, KIKI_STATUS_INTERNAL_ERROR,
	            "could not enable the configured guest trace before start");
}
#endif

/* The debug ControlProtocol server is platform-neutral: it uses the private
 * ownership arbiter over the shared platform switch and devbus machinery.
 * Every successful start path
 * publishes it, so a host's control_port behaves the same on both platforms;
 * kiki_runtime_stop tears it down before any platform dispatch. */
static void runtime_start_control_server(kiki_runtime_t *runtime)
{
	if (runtime->control_port && !runtime->control_server)
		runtime->control_server = kiki_control_server_start(
			runtime, runtime->profile,
			runtime->control_port,
			runtime->control_bind_address,
			runtime->profile_id,
			KIKI_RUNTIME_ABI_VERSION);
}

/* Host login requests by file (api/kiki_scan_request.h). A cooperating host
 * process that shares the runtime's state directory, but hosts the runtime in
 * another process, writes <state>/local_ic/scan_request.conf to hand the
 * running game a scan without an ABI call. The file is consumed once the scan
 * is queued or permanently rejected and kept while the guest cannot take it
 * yet. A dedicated thread polls at 4 Hz, within the reader's guest cadence. */
#define KIKI_SCAN_REQUEST_POLL_MS 250u
/* The claimed request is renamed here before it is read, so a poll never
 * consumes a file that is still on disk: a failed unlink can leave this name
 * behind, but it is never read on its own and the next claim overwrites it. */
#define KIKI_SCAN_REQUEST_CLAIM_FILE "local_ic/scan_request.claimed"

static void runtime_unlink_state_file(
	kiki_runtime_t *runtime, const char *relative)
{
	if (runtime->state_fs.initialized)
		(void)kiki_host_fs_unlink(&runtime->state_fs, relative);
}

/* Atomically claims the host request file, when present, by renaming it to a
 * private name and reading that. The rename makes the claim atomic against a
 * host that replaces the file mid-read (a newer login becomes a fresh request
 * the next poll picks up), and reading the private copy means the payload
 * lives in memory before any unlink: a failed unlink can never replay a login
 * the guest already took, because the poll only ever consumes a fresh claim,
 * never a file it finds on disk. Returns 1 and fills `request` when one was
 * claimed and parsed, 0 when none is waiting or the claimed file was
 * malformed (in which case it is already discarded). */
static int runtime_claim_scan_request(
	kiki_runtime_t *runtime, kiki_scan_request_t *request)
{
	if (!runtime->state_fs.initialized)
		return 0;
	if (kiki_host_fs_rename(
	        &runtime->state_fs, KIKI_SCAN_REQUEST_FILE,
	        KIKI_SCAN_REQUEST_CLAIM_FILE, 1) != 0)
		return 0;
	int claimed = 0;
	FILE *file = kiki_host_fs_open(
		&runtime->state_fs, KIKI_SCAN_REQUEST_CLAIM_FILE, 0, "rb");
	if (file) {
		char text[KIKI_SCAN_REQUEST_FILE_CAPACITY];
		size_t length = fread(text, 1, sizeof(text), file);
		int oversized = length == sizeof(text) && fgetc(file) != EOF;
		int failed = ferror(file) != 0;
		(void)fclose(file);
		if (!failed && !oversized &&
		    kiki_scan_request_parse(text, length, request))
			claimed = 1;
		else
			runtime_shim_log_always(
				"[qr] host scan request ignored: empty, "
				"oversized, or has no payload");
	}
	/* The bytes are in memory now; the private copy has done its job. */
	runtime_unlink_state_file(runtime, KIKI_SCAN_REQUEST_CLAIM_FILE);
	return claimed;
}

/* Receipts are best effort: a failed write cannot fail or stall a scan. Only
 * this worker writes them, and only callers supplying a request ID opt in. */
static void runtime_publish_scan_result(kiki_runtime_t *runtime,
	const char *id, const char *state, const char *reason)
{
	if (!id[0]) return;
	char text[2048];
	size_t length = kiki_scan_result_format(text, sizeof(text), id, state, reason);
	const char *temporary = KIKI_SCAN_RESULT_FILE ".tmp";
	FILE *file = kiki_host_fs_open(&runtime->state_fs, temporary, 0, "wb");
	int failed = !file || !length;
	if (file) {
		if (fwrite(text, 1, length, file) != length) failed = 1;
		if (fclose(file) != 0) failed = 1;
	}
	if (!failed && kiki_host_fs_rename(&runtime->state_fs, temporary,
	                                 KIKI_SCAN_RESULT_FILE, 1) != 0)
		failed = 1;
	runtime_shim_log_always("[qr] request %s: %s (%s)%s", id, state, reason,
		failed ? "; receipt write failed" : "");
	if (failed) runtime_unlink_state_file(runtime, temporary);
}

static const char *runtime_qr_unsupported_reason(kiki_runtime_t *runtime)
{
	if (!runtime_has_qr_reader(runtime)) return "qr_reader_unsupported";
	if (runtime->machine && !runtime->machine->qr_supported(runtime))
		return "qr_notification_unsupported";
	return NULL;
}

int runtime_worker_running(kiki_runtime_t *runtime)
{
	if (!runtime)
		return 0;
	runtime_lock(runtime);
	int running =
		read_state_locked(runtime) == KIKI_RUNTIME_RUNNING &&
		!runtime->stop_requested;
	runtime_unlock(runtime);
	return running;
}

int runtime_worker_delay(
	kiki_runtime_t *runtime, unsigned milliseconds)
{
	for (unsigned elapsed = 0; elapsed < milliseconds; elapsed += 50u) {
		if (!runtime_worker_running(runtime))
			return 0;
		unsigned slice = milliseconds - elapsed;
		if (slice > 50u)
			slice = 50u;
		host_sleep_us(slice * 1000u);
	}
	return runtime_worker_running(runtime);
}

static void runtime_scan_request_worker(void *argument)
{
	kiki_runtime_t *runtime = (kiki_runtime_t *)argument;
	if (!runtime) return;
	kiki_scan_request_t pending;
	int have_pending = 0, waiting_reported = 0;
	char tracking[KIKI_SCAN_REQUEST_ID_CAPACITY] = {0};
	uint64_t tracking_sequence = 0;
	unsigned tracking_polls = 0;
	while (runtime_worker_delay(runtime, KIKI_SCAN_REQUEST_POLL_MS)) {
#ifndef KIKI_MACHINE_ONLY
		if (!runtime->machine)
			arm32_linux_drain_lock_events(&runtime->linux);
#endif
		if (runtime->run_log_acquired)
			kiki_run_log_drain(runtime);
		if (tracking[0]) {
			runtime_lock(runtime);
			int consumed = runtime->qr_scan_completed_sequence == tracking_sequence;
			int replaced = runtime->qr_scan_sequence != tracking_sequence;
			runtime_unlock(runtime);
			if (consumed || replaced || ++tracking_polls >= 480u) {
				runtime_publish_scan_result(runtime, tracking,
					consumed ? "consumed" : "unconfirmed",
					consumed ? "reader_consumed" : "delivery_unconfirmed");
				tracking[0] = '\0';
			}
		}
		if (!have_pending) {
			if (!runtime_claim_scan_request(runtime, &pending)) continue;
			have_pending = 1;
			waiting_reported = 0;
		}
		if (pending.request_id[0] && pending.operation[0] &&
		    strcmp(pending.operation, "scan") != 0) {
			const char *reason = runtime_qr_unsupported_reason(runtime);
			int query = strcmp(pending.operation, "capabilities") == 0;
			runtime_publish_scan_result(runtime, pending.request_id,
				query ? (reason ? "unsupported" : "available") : "rejected",
				query ? (reason ? reason : "qr_available") : "operation_unsupported");
			have_pending = 0;
			continue;
		}
		const char *reason = NULL;
		uint64_t sequence = 0;
		int32_t status = runtime_queue_qr_scan_with_identity(runtime,
			pending.player_uuid[0] ? pending.player_uuid : NULL,
			pending.player_uuid[0] ? pending.player_name : NULL,
			pending.payload, &reason, &sequence);
		/* Preserve the legacy retry contract. New clients can distinguish
		 * a busy reader from a player-store or lifecycle failure. */
		if (status == KIKI_STATUS_INVALID_STATE &&
		    (!pending.request_id[0] || strcmp(reason, "scan_pending") == 0)) {
			if (!waiting_reported) {
				runtime_publish_scan_result(runtime, pending.request_id, "waiting", reason);
				waiting_reported = 1;
			}
			continue;
		}
		if (status == KIKI_STATUS_OK) {
			runtime_shim_log_always("[qr] host scan request queued");
			runtime_publish_scan_result(runtime, pending.request_id, "accepted", reason);
			if (pending.request_id[0]) {
				memcpy(tracking, pending.request_id, sizeof(tracking));
				tracking_sequence = sequence;
				tracking_polls = 0;
			}
		} else {
			runtime_shim_log_always("[qr] host scan request rejected (%d): %s",
				(int)status, kiki_runtime_last_error(runtime));
			runtime_publish_scan_result(runtime, pending.request_id, "rejected", reason);
		}
		have_pending = 0;
	}
	if (tracking[0]) runtime_publish_scan_result(runtime, tracking, "unconfirmed", "session_ended");
	if (have_pending) runtime_publish_scan_result(runtime, pending.request_id, "rejected", "session_ended");
}

static void runtime_start_scan_request_worker(kiki_runtime_t *runtime)
{
	if (!runtime->state_fs.initialized && !runtime->run_log_acquired)
		return;
	if (runtime->state_fs.initialized) {
		/* A request left behind by an earlier session must not log a player in
		 * at boot; only requests written while this session polls count. A
		 * request the host wrote during this boot is discarded too, so log the
		 * discard to keep an unexpectedly ignored login diagnosable. */
		FILE *stale = kiki_host_fs_open(
			&runtime->state_fs, KIKI_SCAN_REQUEST_FILE, 0, "rb");
		if (stale) {
			(void)fclose(stale);
			runtime_shim_log_always(
				"[qr] discarded a host scan request present at start; "
				"it predates this game session");
		}
		runtime_unlink_state_file(runtime, KIKI_SCAN_REQUEST_FILE);
		runtime_unlink_state_file(runtime, KIKI_SCAN_REQUEST_CLAIM_FILE);
	}
	runtime_lock(runtime);
	host_thread_t *worker = runtime->scan_request_worker;
	if (!worker) {
		worker = host_thread_create(
			runtime_scan_request_worker, runtime);
		runtime->scan_request_worker = worker;
	}
	runtime_unlock(runtime);
	if (!worker)
		runtime_shim_log_always(
			"[runtime] background worker unavailable; file requests disabled "
			"and buffered logs deferred until shutdown");
}

static int diagnostic_recorder_enabled(void)
{
	const char *value = kiki_diagnostic_getenv("KIKI_DIAGNOSTIC_RECORDER");
	return value && value[0] == '1' && value[1] == '\0';
}

/* Host-facing services that every platform start shares once its guest is
 * running: the optional control server and the login request poller. */
static void runtime_start_host_services(kiki_runtime_t *runtime)
{
	/* Periodic 1 Hz thread-history recording allocates ~2 MiB and writes JSONL
	 * to disk every second; keep it opt-in via KIKI_DIAGNOSTIC_RECORDER=1.
	 * Terminal failure snapshots still run on teardown when first_error is set. */
	if (runtime->run_log_acquired && !runtime->diagnostic_recorder &&
	    diagnostic_recorder_enabled()) {
		runtime->diagnostic_recorder = kiki_diagnostic_recorder_start(
			runtime->run_dir, runtime_sample_diagnostics, runtime);
		if (!runtime->diagnostic_recorder)
			kiki_run_log_printf("runtime.log", "[diagnostics] recorder unavailable\n");
	}
	runtime_start_control_server(runtime);
	runtime_start_scan_request_worker(runtime);
}

int32_t KIKI_CALL kiki_runtime_start(kiki_runtime_t *runtime)
{
	if (!runtime)
		return KIKI_STATUS_INVALID_ARGUMENT;
	if (read_state(runtime) != KIKI_RUNTIME_LOADED)
		return kiki_internal_fail(runtime, KIKI_STATUS_INVALID_STATE, "runtime must be loaded before start");
#ifndef KIKI_MACHINE_ONLY
	const char *node_error = NULL;
	int32_t node_status = kiki_node_bridge_validate_start(
		runtime->node_bridge, &node_error);
	if (node_status != KIKI_STATUS_OK)
		return runtime_nonfatal_error(
			runtime, node_status,
			node_error ? node_error
			           : "custom node-board configuration is incomplete");
#endif
	if (!runtime->sysroot_path[0])
		return kiki_internal_fail(runtime, KIKI_STATUS_MISSING_RUNTIME,
		            "a complete matching Stern root is required for real games "
		            "(synthetic roots are test-only)");
	runtime_lock(runtime);
	runtime->first_error[0] = '\0';
	runtime->diagnostics_finished = 0;
	runtime->session_generation++;
	if (!runtime->session_generation)
		runtime->session_generation++;
	runtime_unlock(runtime);
	runtime_refresh_logging_flags(runtime);
	if (runtime->machine) {
		const int32_t status = runtime->machine->start(runtime);
		if (status == KIKI_STATUS_OK)
			runtime_start_host_services(runtime);
		return status;
	}

#ifdef KIKI_MACHINE_ONLY
	return KIKI_STATUS_UNSUPPORTED_GUEST;
#else
	const char *video_path = getenv("KIKI_SPIKE2_VIDEO");
	if ((!video_path || strcmp(video_path, "gstreamer") != 0) &&
	    !kiki_video_direct_media_available())
		return kiki_internal_fail(runtime, KIKI_STATUS_MISSING_RUNTIME,
		            "Direct Spike 2 video is unavailable in this runtime build; "
		            "select GStreamer video or build with static FFmpeg support");

	if (!runtime->guest_game_path[0] || !runtime->game_root_path[0])
		return kiki_internal_fail(runtime, KIKI_STATUS_UNSUPPORTED_GUEST,
		            "Spike 2 game path must be below a games directory");
	if (strcmp(runtime->image.interp, "/lib/ld-linux.so.3") != 0)
		return kiki_internal_fail(runtime, KIKI_STATUS_UNSUPPORTED_GUEST,
		            "Spike 2 executable does not request the Jessie ARMHF loader");
	const char *setup_error = NULL;
	/* The executable is already mapped by kiki_runtime_load, so its extent is
	 * known before the interpreter is placed. The heap sits directly above the
	 * image and the interpreter above the heap, so KIKI_INTERPRETER_BASE is the
	 * floor for that placement rather than a fixed address. The heap occupies
	 * KIKI_HEAP_SIZE of the space beneath that floor, which leaves room for an
	 * image ending below 64 MiB; Rush LE 1.19.0 ends at about 183 MiB and would
	 * otherwise need a heap running into the loader. An image small enough to
	 * keep the heap under the floor resolves to exactly KIKI_INTERPRETER_BASE,
	 * which is every title that could start before this placement existed,
	 * since the previous code rejected the rest outright. */
	uint32_t image_end = (runtime->image.load_end + 0xfffu) & ~0xfffu;
	uint32_t mapped_end =
		(uint32_t)(runtime->game_memory.base + runtime->game_memory.size);
	uint32_t heap_base = mapped_end > image_end ? mapped_end : image_end;
	if (heap_base < runtime->image.load_end)
		return kiki_internal_fail(runtime, KIKI_STATUS_UNSUPPORTED_GUEST,
		            "Spike 2 executable leaves no valid ARM32 heap range");
	/* Keep one unmapped page above the brk ceiling. Under the fixed base the
	 * heap always ended far below the loader, so a guest running off the end of
	 * the heap faulted; placing the loader flush against heap_end would instead
	 * land that access in ld.so and let a stray write corrupt it silently. */
	uint64_t heap_end = (uint64_t)heap_base + KIKI_HEAP_SIZE + KIKI_PAGE_SIZE;
	uint64_t interpreter_base = heap_end > KIKI_INTERPRETER_BASE
		? ((heap_end + (KIKI_PAGE_SIZE - 1u)) & ~((uint64_t)KIKI_PAGE_SIZE - 1u))
		: KIKI_INTERPRETER_BASE;
	/* The loader has to start below the stack; how much arena its own size then
	 * leaves is settled further down against the mapping itself, which is the
	 * only point that knows how large the loader turned out to be. Bounding the
	 * base here also keeps the cast below exact. */
	if (interpreter_base >= KIKI_STACK_BASE)
		return kiki_internal_fail(runtime, KIKI_STATUS_UNSUPPORTED_GUEST,
		            "Spike 2 executable leaves no room below the stack for the "
		            "ARMHF interpreter");
	kiki_host_fs_root_t sysroot;
	if (runtime_init_sysroot(runtime, &sysroot) != 0)
		return kiki_internal_fail(runtime, KIKI_STATUS_MISSING_RUNTIME,
		            "could not securely open the Spike 2 ARMHF sysroot");
	kiki_host_fs_extent_t interpreter_extent;
	FILE *interpreter = kiki_host_fs_open_extent(
		&sysroot, runtime->image.interp + 1, 1, "rb", &interpreter_extent);
	if (!interpreter) {
		kiki_host_fs_root_destroy(&sysroot);
		return kiki_internal_fail(runtime, KIKI_STATUS_MISSING_RUNTIME,
		            "could not securely open the Jessie ARMHF interpreter");
	}
	if (elf32_load_cpu_verified_extent_at(
	        runtime->cpu, interpreter, &interpreter_extent,
	        (uint32_t)interpreter_base, NULL, &runtime->interpreter,
	        &runtime->interpreter_memory, &setup_error) != 0) {
		fclose(interpreter);
		kiki_host_fs_root_destroy(&sysroot);
		teardown_execution(runtime);
		return kiki_internal_fail(runtime, KIKI_STATUS_MISSING_RUNTIME,
		            setup_error ? setup_error : "could not load the Jessie ARMHF interpreter");
	}
	fclose(interpreter);
	kiki_host_fs_root_destroy(&sysroot);
	if (guest_mem_create_cpu(&runtime->stack_memory, runtime->cpu,
	                     KIKI_STACK_BASE, KIKI_STACK_SIZE) != KIKI_CPU_OK) {
		teardown_execution(runtime);
		return kiki_internal_fail(runtime, KIKI_STATUS_INTERNAL_ERROR,
		            "could not map the 2 MiB ARM32 process stack");
	}
	char resource_error[KIKI_ERROR_CAPACITY] = {0};
	if (kiki_guest_resource_stage(
	        runtime->state_path, resource_error, sizeof(resource_error)) != 0) {
		teardown_execution(runtime);
		return kiki_internal_fail(runtime, KIKI_STATUS_MISSING_RUNTIME, resource_error);
	}

	const kiki_runtime_spike2_launch_contract_t *launch =
		kiki_runtime_spike2_launch_contract();
	const char *guest_argv[] = { launch->executable_guest_path, NULL };
	/* The contract's environment plus the profile's secondary display, which
	 * the guest shim needs to size that window and route its swaps. */
	const char *spike2_envp[48];
	char secondary_display_environment[64];
	char primary_display_environment[64];
	size_t spike2_env_count = 0;
	for (size_t i = 0; launch->environment[i]; i++) {
		/* Leave room for the two display descriptors and the terminator. */
		if (spike2_env_count + 3u >= sizeof(spike2_envp) / sizeof(spike2_envp[0])) {
			teardown_execution(runtime);
			return kiki_internal_fail(runtime, KIKI_STATUS_INTERNAL_ERROR,
			            "Spike 2 launch environment exceeds the runtime's vector");
		}
		spike2_envp[spike2_env_count++] = launch->environment[i];
	}
	if (runtime->secondary_display_available) {
		const machine_secondary_display_t *secondary =
			runtime->profile->secondary_display;
		(void)snprintf(
			secondary_display_environment,
			sizeof(secondary_display_environment),
			"KIKI_SPIKE2_SECONDARY_DISPLAY=%ux%ux%u",
			(unsigned)secondary->fb_index, (unsigned)secondary->width,
			(unsigned)secondary->height);
		spike2_envp[spike2_env_count++] = secondary_display_environment;
	}
	if (runtime->primary_display_override) {
		(void)snprintf(
			primary_display_environment,
			sizeof(primary_display_environment),
			"KIKI_SPIKE2_PRIMARY_DISPLAY=%ux%u",
			(unsigned)runtime->primary_display_width,
			(unsigned)runtime->primary_display_height);
		spike2_envp[spike2_env_count++] = primary_display_environment;
	}
	/* Keep lifecycle evidence by default. Detailed successful operations are
	 * opt-in on both sides of the bridge; =0 disables the guest trace too. */
	{
		const char *timing = kiki_diagnostic_getenv("KIKI_VIDEO_TIMING");
		if (timing && (timing[0] == '0' || timing[0] == '1') &&
		    timing[1] == '\0' &&
		    spike2_env_count + 2u <
		        sizeof(spike2_envp) / sizeof(spike2_envp[0]))
			spike2_envp[spike2_env_count++] = timing[0] == '1'
				? "KIKI_GST_TRACE=1" : "KIKI_GST_TRACE=0";
	}
	{
		const char *video = getenv("KIKI_SPIKE2_VIDEO");
		if (video && strcmp(video, "gstreamer") == 0 && spike2_env_count + 2u <
		    sizeof(spike2_envp) / sizeof(spike2_envp[0]))
			spike2_envp[spike2_env_count++] = "KIKI_SPIKE2_VIDEO=gstreamer";
		const char *adapter = kiki_diagnostic_getenv("KIKI_SPIKE2_VIDEO_ADAPTER");
		if (adapter && !strcmp(adapter, "0") && spike2_env_count + 2u <
		    sizeof(spike2_envp) / sizeof(spike2_envp[0]))
			spike2_envp[spike2_env_count++] = "KIKI_SPIKE2_VIDEO_ADAPTER=0";
	}
	/* Diagnostic override for comparing playback at unit rate. */
	{
		const char *unit_rate = kiki_diagnostic_getenv("KIKI_VIDEO_UNIT_RATE");
		if (unit_rate && unit_rate[0] == '1' && unit_rate[1] == '\0' &&
		    spike2_env_count + 2u <
		        sizeof(spike2_envp) / sizeof(spike2_envp[0]))
			spike2_envp[spike2_env_count++] = "KIKI_VIDEO_UNIT_RATE=1";
	}
	spike2_envp[spike2_env_count] = NULL;
	if (arm32_process_setup_stack_cpu(
	        runtime->cpu, &runtime->stack_memory, &runtime->image,
	        &runtime->interpreter, launch->executable_guest_path, 1,
	        guest_argv, spike2_envp,
	        &runtime->start, &setup_error) != 0) {
		teardown_execution(runtime);
		return kiki_internal_fail(runtime, KIKI_STATUS_INTERNAL_ERROR,
		            setup_error ? setup_error : "could not construct the ARM32 process stack");
	}
	/* Put the dynamic arena immediately above the relocated interpreter and
	 * reserve one page for the timer trampoline installed by arm32_linux_init.
	 * A fixed 0x20000000 floor discarded nearly 256 MiB of usable 32-bit address
	 * space, which prevented late GStreamer pthread stacks from being reserved
	 * after large D&D asset mappings had loaded. */
	uint64_t mmap_base = (uint64_t)runtime->interpreter_memory.base +
		runtime->interpreter_memory.size + KIKI_PAGE_SIZE;
	mmap_base = (mmap_base + KIKI_PAGE_SIZE - 1u) &
		~((uint64_t)KIKI_PAGE_SIZE - 1u);
	if (mmap_base >= KIKI_STACK_BASE) {
		teardown_execution(runtime);
		return kiki_internal_fail(runtime, KIKI_STATUS_UNSUPPORTED_GUEST,
		            "ARMHF interpreter leaves no valid ARM32 mmap arena");
	}
	arm32_linux_cpu_config_t linux_config;
	memset(&linux_config, 0, sizeof(linux_config));
	linux_config.cpu = runtime->cpu;
	linux_config.sysroot_path = runtime->sysroot_path;
	linux_config.game_root_path = runtime->game_root_path;
	linux_config.game_archive_path =
		runtime->game_rom_set ? runtime->game_path : NULL;
	linux_config.sysroot_archive_path =
		runtime->sysroot_rom_set ? runtime->sysroot_path : NULL;
	linux_config.state_root_path = runtime->state_path;
	linux_config.executable_guest_path = launch->executable_guest_path;
	linux_config.executable_target_guest_path = runtime->guest_game_path;
	linux_config.game_guest_root_path = launch->game_guest_root_path;
	linux_config.initial_cwd = launch->initial_cwd;
	linux_config.heap_base = heap_base;
	linux_config.heap_size = KIKI_HEAP_SIZE;
	linux_config.mmap_base = (uint32_t)mmap_base;
	linux_config.mmap_limit = KIKI_STACK_BASE;
	linux_config.stack_limit = KIKI_WORKER_STACK_LIMIT;
	linux_config.pid = 1000u;
	linux_config.tid = 1000u;
	/* Diagnostic comparison with the existing cooperative scheduler.
	 * Keep concurrent execution as the default; only an explicit 1 opts in. */
	const char *serial_execution = getenv("KIKI_SPIKE2_SERIAL");
	linux_config.concurrent_execution =
		!serial_execution || strcmp(serial_execution, "1") != 0;
	if (!linux_config.concurrent_execution)
		kiki_run_log_fprintf(stderr, "runtime.log",
			"[scheduler] Spike 2 serialized execution diagnostic enabled\n");
#if KIKI_ENABLE_DYNARMIC
	/* dynarmic reports BLOCK events per observed instruction, so the serial
	 * scheduler's block-quota hook would trap every instruction. Bound its
	 * serial slices by the instructions translated code already counts. */
	if (!linux_config.concurrent_execution &&
	    runtime->selected_cpu_backend == kiki_cpu_dynarmic_backend()) {
		unsigned long slice = 8192ul;
		const char *slice_text = kiki_diagnostic_getenv("KIKI_DYNARMIC_SLICE_INSTRUCTIONS");
		if (slice_text && slice_text[0]) {
			char *end = NULL;
			unsigned long parsed = strtoul(slice_text, &end, 10);
			if (end && !*end && parsed && parsed <= UINT32_MAX)
				slice = parsed;
		}
		linux_config.slice_instructions = (uint32_t)slice;
		kiki_run_log_fprintf(stderr, "runtime.log",
			"[scheduler] dynarmic serial slice=%lu instructions\n", slice);
	}
#endif
	linux_config.spike2_uart = &runtime->uart;
	linux_config.spike2_spi = &runtime->spi;
	linux_config.spike2_i2c = &runtime->i2c;
	linux_config.spike2_boot_partition_view = 1;
	linux_config.spike2_game_sd_access_compat = 1;
	linux_config.spike2_network_monitor = 1;
	linux_config.pcm_user = runtime;
	linux_config.pcm_write = runtime_write_pcm;
	linux_config.cabinet_pcm_write = runtime_write_cabinet_pcm;
	linux_config.mixer_write = runtime_write_mixer;
	linux_config.video_user = runtime;
	linux_config.video_submit = runtime->video_manager
		? runtime_submit_video : NULL;
	linux_config.video_exchange = runtime->video_manager
		? runtime_exchange_video : NULL;
	linux_config.video_open_file = runtime->video_manager
		? runtime_open_video_file : NULL;
	linux_config.gl_user = runtime;
	linux_config.gl_submit = runtime_submit_owned_gl;
	linux_config.http_user = runtime;
	linux_config.http_exchange = runtime_ic_http_exchange;
	linux_config.local_service_user = runtime;
	linux_config.local_service_exchange = runtime_conagent_exchange;
	linux_config.local_service_response_capacity =
		KIKI_CONAGENT_RESPONSE_CAPACITY;
	const machine_frame_timer_profile_t *frame_timer =
		runtime->profile->frame_timer;
	linux_config.discover_frame_timer =
		(runtime->flags & KIKI_RUNTIME_FLAG_PROFILE_FREE) != 0;
	if (frame_timer && frame_timer->verified) {
		machine_frame_timer_profile_t resolved;
		if (kiki_runtime_profile_resolve_frame_timer(
		        frame_timer, runtime->platform,
		        runtime->image.load_bias, &resolved) != 0) {
			teardown_execution(runtime);
			return kiki_internal_fail(runtime, KIKI_STATUS_UNSUPPORTED_GUEST,
			            "Spike 2 frame-timer profile RVA exceeds the ARM32 address space");
		}
		linux_config.frame_timer_callback_address =
			(uint32_t)resolved.callback_va;
		linux_config.frame_timer_callback_argument =
			(uint32_t)resolved.callback_argument_va;
		linux_config.proc_dispatch_address =
			(uint32_t)resolved.proc_dispatch_va;
		linux_config.debug_guest_call_address =
			(uint32_t)resolved.callback_va;
	}
	if (runtime_configure_arm32_display_text(runtime, &linux_config) != 0) {
		teardown_execution(runtime);
		return kiki_internal_fail(runtime, KIKI_STATUS_UNSUPPORTED_GUEST,
		            "Spike 2 display-text profile RVA exceeds the ARM32 address space");
	}
	const machine_switch_anchors_t *switch_anchors =
		runtime->profile->switch_anchors;
	if (switch_anchors) {
		machine_switch_anchors_t resolved;
		if (kiki_runtime_profile_resolve_switch_anchors(
		        switch_anchors, runtime->platform,
		        runtime->image.load_bias, &resolved) != 0) {
			teardown_execution(runtime);
			return kiki_internal_fail(runtime, KIKI_STATUS_UNSUPPORTED_GUEST,
			            "Spike 2 switch profile RVA exceeds the ARM32 address space");
		}
		linux_config.switch_translate_address =
			(uint32_t)resolved.translate_switch_va;
		linux_config.switch_channel_state_base =
			(uint32_t)resolved.channel_idle_base_va;
		linux_config.switch_channel_state_stride =
			(uint32_t)resolved.channel_idle_stride;
		linux_config.switch_channel_state_bytes = 8u;
		linux_config.switch_event_enqueue_address =
			(uint32_t)resolved.switch_event_enqueue_va;
		linux_config.switch_event_dispatch_address =
			(uint32_t)resolved.switch_event_dispatch_va;
		linux_config.switch_event_schedule_address =
			(uint32_t)resolved.switch_event_schedule_va;
	}
	const machine_nodebus_profile_t *nodebus = runtime->profile->nodebus;
	if (nodebus &&
	    ((nodebus->switch_channel_alias_count != 0) !=
	     (nodebus->switch_channel_aliases != NULL))) {
		teardown_execution(runtime);
		return kiki_internal_fail(
			runtime, KIKI_STATUS_UNSUPPORTED_GUEST,
			"invalid Spike 2 switch-channel alias table");
	}
	if (nodebus && nodebus->switch_channel_aliases) {
		if (nodebus->switch_channel_alias_count >
		    ARM32_LINUX_SWITCH_CHANNEL_ALIAS_CAPACITY) {
			teardown_execution(runtime);
			return kiki_internal_fail(
				runtime, KIKI_STATUS_UNSUPPORTED_GUEST,
				"too many Spike 2 switch-channel aliases");
		}
		linux_config.switch_channel_alias_count =
			(uint32_t)nodebus->switch_channel_alias_count;
		for (uint32_t index = 0;
		     index < linux_config.switch_channel_alias_count; index++) {
			linux_config.switch_channel_alias_guest[index] =
				nodebus->switch_channel_aliases[index].switch_channel;
			linux_config.switch_channel_alias_wire[index] =
				nodebus->switch_channel_aliases[index].wire_slot;
		}
	}
	if (runtime_configure_arm32_ball_diagnostics(runtime, &linux_config) != 0 ||
	    runtime_configure_arm32_guest_trace(runtime, &linux_config) != 0) {
		teardown_execution(runtime);
		return kiki_internal_fail(runtime, KIKI_STATUS_UNSUPPORTED_GUEST,
		            "Spike 2 profile RVA exceeds the ARM32 address space");
	}
    runtime_configure_startup(runtime, &linux_config);
	linux_config.continue_on_unknown_syscall =
		(runtime->flags & KIKI_RUNTIME_FLAG_UNKNOWN_SYSCALL_ENOSYS) != 0;
	arm32_linux_region_t fixed_regions[] = {
		{ &runtime->game_memory, KIKI_CPU_READ | KIKI_CPU_WRITE | KIKI_CPU_EXEC },
		{ &runtime->interpreter_memory, KIKI_CPU_READ | KIKI_CPU_WRITE | KIKI_CPU_EXEC },
		{ &runtime->stack_memory, KIKI_CPU_READ | KIKI_CPU_WRITE },
	};
	linux_config.fixed_regions = fixed_regions;
	linux_config.fixed_region_count =
		sizeof(fixed_regions) / sizeof(fixed_regions[0]);
	if (arm32_linux_init_cpu(&runtime->linux, &linux_config, &setup_error) != 0) {
		teardown_execution(runtime);
		return kiki_internal_fail(runtime, KIKI_STATUS_INTERNAL_ERROR,
		            setup_error ? setup_error : "could not initialize ARM32 Linux services");
	}
	int32_t guest_trace_status =
		runtime_enable_arm32_guest_trace_on_start(runtime);
	if (guest_trace_status != KIKI_STATUS_OK)
		return guest_trace_status;
	if (kiki_gl_renderer_start(runtime->gl_renderer) != 0) {
		const char *renderer_error =
			kiki_gl_renderer_last_error(runtime->gl_renderer);
		teardown_execution(runtime);
		return kiki_internal_fail(
			runtime, KIKI_STATUS_MISSING_RUNTIME,
			renderer_error && renderer_error[0]
				? renderer_error : "could not start the in-process GLES renderer");
	}
	runtime->gl_renderer_started = 1;
	if (runtime->video_manager) {
		kiki_video_status_t video_status = kiki_video_manager_start(
			runtime->video_manager);
		if (video_status < 0) {
			kiki_gl_renderer_stop(runtime->gl_renderer);
			runtime->gl_renderer_started = 0;
			teardown_execution(runtime);
			return kiki_internal_fail(runtime, KIKI_STATUS_INTERNAL_ERROR,
			            "could not start the in-process video decoder");
		}
	}
	kiki_node_bridge_seal(runtime->node_bridge);
	runtime_reset_spike2_devices(runtime);
	runtime_reset_display(runtime);
	runtime_reset_display_text(runtime);

	runtime_lock(runtime);
	runtime->error[0] = '\0';
	runtime->stop_requested = 0;
	runtime->power_off_requested = 0;
	runtime->execution_queries_closing = 0;
	set_state_locked(runtime, KIKI_RUNTIME_RUNNING);
	runtime_unlock(runtime);
	runtime_prepare_worker(
		runtime, &runtime->linux, runtime->interpreter.entry);
	runtime_i2c_begin(runtime);
	host_thread_t *worker = host_thread_create(
		kiki_runtime_arm32_worker, &runtime->worker_context);
	if (!worker) {
		runtime_i2c_finish(runtime);
		runtime_lock(runtime);
		runtime->execution_queries_closing = 1;
		runtime_unlock(runtime);
		(void)kiki_internal_fail(
			runtime, KIKI_STATUS_INTERNAL_ERROR,
			"could not create the in-process ARM32 emulation worker");
		runtime_drain_execution_queries(runtime);
		kiki_video_manager_stop(runtime->video_manager);
		kiki_gl_renderer_stop(runtime->gl_renderer);
		runtime->gl_renderer_started = 0;
		teardown_execution(runtime);
		runtime_lock(runtime);
		runtime->execution_queries_closing = 0;
		runtime_unlock(runtime);
		return KIKI_STATUS_INTERNAL_ERROR;
	}
	runtime_lock(runtime);
	runtime->worker = worker;
	runtime_unlock(runtime);
	runtime_start_host_services(runtime);
	return KIKI_STATUS_OK;
#endif
}

int32_t KIKI_CALL kiki_runtime_configure_node_board(
	kiki_runtime_t *runtime, const kiki_node_board_config_t *config)
{
	if (!runtime || !config ||
	    config->struct_size < sizeof(*config))
		return KIKI_STATUS_INVALID_ARGUMENT;
	kiki_runtime_state_t state = read_state(runtime);
	if (state != KIKI_RUNTIME_CREATED && state != KIKI_RUNTIME_LOADED)
		return runtime_nonfatal_error(
			runtime, KIKI_STATUS_INVALID_STATE,
			"custom node boards must be configured before runtime start");
	if (runtime->platform != KIKI_RUNTIME_PLATFORM_SPIKE2_ARMHF)
		return runtime_nonfatal_error(
			runtime, KIKI_STATUS_UNSUPPORTED_GUEST,
			"custom node-board transport is available only for Spike 2");
#ifdef KIKI_MACHINE_ONLY
	return KIKI_STATUS_UNSUPPORTED_GUEST;
#else
	if (!runtime->node_bridge) {
		runtime->node_bridge =
			kiki_node_bridge_create(runtime->profile);
		if (!runtime->node_bridge)
			return runtime_nonfatal_error(
				runtime, KIKI_STATUS_INTERNAL_ERROR,
				"cannot allocate custom node-board transport");
	}
	const char *node_error = NULL;
	int32_t status = kiki_node_bridge_configure_board(
		runtime->node_bridge, config, &node_error);
	if (status != KIKI_STATUS_OK) {
		if (!kiki_node_bridge_has_claims(runtime->node_bridge)) {
			kiki_node_bridge_destroy(runtime->node_bridge);
			runtime->node_bridge = NULL;
		}
		return runtime_nonfatal_error(
			runtime, status,
			node_error ? node_error
			           : "invalid custom node-board configuration");
	}
	kiki_node_bridge_bind_uart(
		runtime->node_bridge, &runtime->uart.config);
	return KIKI_STATUS_OK;
#endif
}

int32_t KIKI_CALL kiki_runtime_configure_uart_reply_trace(
	kiki_runtime_t *runtime, uint32_t node, uint32_t command)
{
	if (!runtime || node == 0 || node > 127 || command > 0xff)
		return KIKI_STATUS_INVALID_ARGUMENT;
	kiki_runtime_state_t state = read_state(runtime);
	if (state != KIKI_RUNTIME_CREATED && state != KIKI_RUNTIME_LOADED)
		return runtime_nonfatal_error(
			runtime, KIKI_STATUS_INVALID_STATE,
			"UART reply tracing must be configured before runtime start");
	if (runtime->platform != KIKI_RUNTIME_PLATFORM_SPIKE2_ARMHF)
		return runtime_nonfatal_error(
			runtime, KIKI_STATUS_UNSUPPORTED_GUEST,
			"UART reply tracing is available only for Spike 2");
#ifdef KIKI_MACHINE_ONLY
	return KIKI_STATUS_UNSUPPORTED_GUEST;
#else
	runtime->uart_reply_trace_enabled = 1;
	runtime->uart_reply_trace_node = (uint8_t)node;
	runtime->uart_reply_trace_command = (uint8_t)command;
	runtime->uart.config.reply_trace_enabled = 1;
	runtime->uart.config.reply_trace_node = (uint8_t)node;
	runtime->uart.config.reply_trace_command = (uint8_t)command;
	return KIKI_STATUS_OK;
#endif
}

int32_t KIKI_CALL kiki_runtime_configure_uart_read_trace(
	kiki_runtime_t *runtime,
	uint32_t requested_length_min,
	uint32_t requested_length_max)
{
	if (!runtime || requested_length_min == 0 ||
	    requested_length_min > requested_length_max ||
	    requested_length_max > KIKI_UART_READ_PROVENANCE_CAPTURE)
		return KIKI_STATUS_INVALID_ARGUMENT;
	kiki_runtime_state_t state = read_state(runtime);
	if (state != KIKI_RUNTIME_CREATED && state != KIKI_RUNTIME_LOADED)
		return runtime_nonfatal_error(
			runtime, KIKI_STATUS_INVALID_STATE,
			"UART read tracing must be configured before runtime start");
	if (runtime->platform != KIKI_RUNTIME_PLATFORM_SPIKE2_ARMHF)
		return runtime_nonfatal_error(
			runtime, KIKI_STATUS_UNSUPPORTED_GUEST,
			"UART read tracing is available only for Spike 2");
#ifdef KIKI_MACHINE_ONLY
	return KIKI_STATUS_UNSUPPORTED_GUEST;
#else
	runtime->uart_read_trace_enabled = 1;
	runtime->uart_read_trace_requested_length_min = requested_length_min;
	runtime->uart_read_trace_requested_length_max = requested_length_max;
	runtime->uart.config.read_trace_enabled = 1;
	runtime->uart.config.read_trace_requested_length_min =
		requested_length_min;
	runtime->uart.config.read_trace_requested_length_max =
		requested_length_max;
	return KIKI_STATUS_OK;
#endif
}

int32_t KIKI_CALL kiki_runtime_configure_uart_read_trace_destination(
	kiki_runtime_t *runtime, uint32_t destination_address)
{
	if (!runtime || destination_address == 0)
		return KIKI_STATUS_INVALID_ARGUMENT;
	kiki_runtime_state_t state = read_state(runtime);
	if (state != KIKI_RUNTIME_CREATED && state != KIKI_RUNTIME_LOADED)
		return runtime_nonfatal_error(
			runtime, KIKI_STATUS_INVALID_STATE,
			"UART read destination tracing must be configured before runtime start");
	if (runtime->platform != KIKI_RUNTIME_PLATFORM_SPIKE2_ARMHF)
		return runtime_nonfatal_error(
			runtime, KIKI_STATUS_UNSUPPORTED_GUEST,
			"UART read destination tracing is available only for Spike 2");
#ifdef KIKI_MACHINE_ONLY
	return KIKI_STATUS_UNSUPPORTED_GUEST;
#else
	runtime->uart_read_trace_destination_enabled = 1;
	runtime->uart_read_trace_destination_address = destination_address;
	runtime->uart.config.read_trace_destination_enabled = 1;
	runtime->uart.config.read_trace_destination_address = destination_address;
	return KIKI_STATUS_OK;
#endif
}

int32_t KIKI_CALL kiki_runtime_clear_uart_read_provenance(
	kiki_runtime_t *runtime)
{
	if (!runtime)
		return KIKI_STATUS_INVALID_ARGUMENT;
#ifdef KIKI_MACHINE_ONLY
	return KIKI_STATUS_UNSUPPORTED_GUEST;
#else
	int lease_started = 0;
	int32_t query_status = runtime_begin_execution_query(runtime, &lease_started);
	if (query_status != KIKI_STATUS_OK)
		return query_status;
	int result = arm32_linux_clear_uart_read_provenance(&runtime->linux);
	runtime_end_execution_query(runtime, lease_started);
	return result == 0 ? KIKI_STATUS_OK : KIKI_STATUS_INVALID_STATE;
#endif
}

int32_t KIKI_CALL kiki_runtime_configure_guest_trace(
	kiki_runtime_t *runtime, const char *tag_utf8)
{
	if (!runtime || !tag_utf8 || !tag_utf8[0] ||
	    kiki_utf8_validate(tag_utf8) != 0 ||
	    strlen(tag_utf8) >= KIKI_GUEST_TRACE_TAG_CAPACITY)
		return KIKI_STATUS_INVALID_ARGUMENT;
	if (read_state(runtime) != KIKI_RUNTIME_CREATED)
		return runtime_nonfatal_error(
			runtime, KIKI_STATUS_INVALID_STATE,
			"guest trace selection must be configured before runtime load");
	if (runtime->platform != KIKI_RUNTIME_PLATFORM_SPIKE2_ARMHF)
		return runtime_nonfatal_error(
			runtime, KIKI_STATUS_UNSUPPORTED_GUEST,
			"guest trace selection is available only for ARM32 guests");
	if (!runtime_has_guest_trace_profile(runtime))
		return runtime_nonfatal_error(
			runtime, KIKI_STATUS_UNSUPPORTED_GUEST,
			"guest trace selection requires an exact verified profile");
	const machine_guest_trace_profile_t *profile = runtime->profile->guest_trace;
	for (size_t index = 0; index < profile->point_count; index++) {
		if (strcmp(profile->points[index].tag, tag_utf8) != 0)
			continue;
		uint32_t point_mask = UINT32_C(1) << index;
		if (runtime->guest_trace_point_mask & point_mask)
			return runtime_nonfatal_error(
				runtime, KIKI_STATUS_INVALID_ARGUMENT,
				"guest trace tag is already configured");
		runtime->guest_trace_point_mask |= point_mask;
		runtime->guest_trace_enable_on_start = 1;
		return KIKI_STATUS_OK;
	}
	return runtime_nonfatal_error(
		runtime, KIKI_STATUS_INVALID_ARGUMENT,
		"guest trace tag is not present in the verified profile");
}

int32_t KIKI_CALL kiki_runtime_configure_node_response_rule(
	kiki_runtime_t *runtime, const kiki_node_response_rule_t *rule,
	uint32_t *rule_id)
{
	if (!runtime || !rule || !rule_id ||
	    rule->struct_size < sizeof(*rule))
		return KIKI_STATUS_INVALID_ARGUMENT;
	*rule_id = 0;
	kiki_runtime_state_t state = read_state(runtime);
	if (state != KIKI_RUNTIME_CREATED && state != KIKI_RUNTIME_LOADED)
		return runtime_nonfatal_error(
			runtime, KIKI_STATUS_INVALID_STATE,
			"custom node response rules must be configured before runtime start");
#ifdef KIKI_MACHINE_ONLY
	return KIKI_STATUS_INVALID_STATE;
#else
	if (!runtime->node_bridge)
		return runtime_nonfatal_error(
			runtime, KIKI_STATUS_INVALID_STATE,
			"custom node response requires a configured node board");
	const char *node_error = NULL;
	int32_t status = kiki_node_bridge_configure_response_rule(
		runtime->node_bridge, rule, rule_id, &node_error);
	return status == KIKI_STATUS_OK
		? KIKI_STATUS_OK
		: runtime_nonfatal_error(
			runtime, status,
			node_error ? node_error
			           : "invalid custom node response rule");
#endif
}

int32_t KIKI_CALL kiki_runtime_set_node_response(
	kiki_runtime_t *runtime, const kiki_node_response_t *response)
{
	if (!runtime || !response ||
	    response->struct_size < sizeof(*response))
		return KIKI_STATUS_INVALID_ARGUMENT;
#ifdef KIKI_MACHINE_ONLY
	return KIKI_STATUS_INVALID_STATE;
#else
	if (!runtime->node_bridge)
		return runtime_nonfatal_error(
			runtime, KIKI_STATUS_INVALID_STATE,
			"custom node response requires a configured response rule");
	if (read_state(runtime) == KIKI_RUNTIME_FAILED)
		return runtime_nonfatal_error(
			runtime, KIKI_STATUS_INVALID_STATE,
			"failed runtime cannot accept custom node responses");
	runtime_begin_device_access(runtime);
	const char *node_error = NULL;
	int32_t status = kiki_node_bridge_set_response(
		runtime->node_bridge, response, &node_error);
	runtime_end_device_access(runtime);
	return status == KIKI_STATUS_OK
		? KIKI_STATUS_OK
		: runtime_nonfatal_error(
			runtime, status,
			node_error ? node_error
			           : "invalid custom node response snapshot");
#endif
}

int32_t KIKI_CALL kiki_runtime_poll_node_requests(
	kiki_runtime_t *runtime,
	kiki_node_request_t *requests,
	size_t request_capacity,
	uint8_t *request_bytes,
	size_t request_byte_capacity,
	size_t *request_count,
	size_t *request_bytes_written)
{
	if (!runtime || !requests || request_capacity == 0 ||
	    !request_bytes || !request_count || !request_bytes_written)
		return KIKI_STATUS_INVALID_ARGUMENT;
	*request_count = 0;
	*request_bytes_written = 0;
#ifdef KIKI_MACHINE_ONLY
	return KIKI_STATUS_OK;
#else
	if (request_byte_capacity < SPIKE2_UART_REQUEST_CAPACITY)
		return KIKI_STATUS_BUFFER_TOO_SMALL;
	if (!runtime->node_bridge)
		return KIKI_STATUS_OK;
	runtime_begin_device_access(runtime);
	int external_requests_drained = 0;
	int32_t status = kiki_node_bridge_poll(
		runtime->node_bridge, requests, request_capacity,
		request_bytes, request_byte_capacity,
		request_count, request_bytes_written,
		&external_requests_drained);
	runtime_end_device_access(runtime);
#ifndef KIKI_MACHINE_ONLY
	if (external_requests_drained)
		arm32_linux_notify_node_request_space(&runtime->linux);
#endif
	return status;
#endif
}

int32_t KIKI_CALL kiki_runtime_get_node_io_stats(
	const kiki_runtime_t *runtime, kiki_node_io_stats_t *stats)
{
	if (!runtime || !stats || stats->struct_size < sizeof(*stats))
		return KIKI_STATUS_INVALID_ARGUMENT;
#ifdef KIKI_MACHINE_ONLY
	uint32_t size = stats->struct_size;
	memset(stats, 0, sizeof(*stats));
	stats->struct_size = size;
	stats->stats_version = KIKI_NODE_IO_STATS_VERSION;
	return KIKI_STATUS_OK;
#else
	kiki_runtime_t *mutable_runtime = (kiki_runtime_t *)runtime;
	runtime_begin_device_access(mutable_runtime);
	kiki_node_bridge_get_stats(runtime->node_bridge, stats);
	runtime_end_device_access(mutable_runtime);
	return KIKI_STATUS_OK;
#endif
}

int32_t KIKI_CALL kiki_runtime_get_node_firmware_diagnostics(
	const kiki_runtime_t *runtime,
	uint8_t node,
	kiki_node_firmware_diagnostics_t *diagnostics)
{
	if (!runtime || !diagnostics ||
	    diagnostics->struct_size < sizeof(*diagnostics))
		return KIKI_STATUS_INVALID_ARGUMENT;
	kiki_runtime_t *mutable_runtime = (kiki_runtime_t *)runtime;
	runtime_begin_device_access(mutable_runtime);
	runtime_node_firmware_diagnostics(runtime, node, diagnostics);
	runtime_end_device_access(mutable_runtime);
	return KIKI_STATUS_OK;
}

#ifndef KIKI_MACHINE_ONLY
typedef struct {
	kiki_runtime_t *runtime;
	kiki_runtime_checkpoint_t *checkpoint;
	kiki_conagent_t *prepared_conagent;
	const char *capture_error;
} runtime_checkpoint_extension_context_t;

static int runtime_checkpoint_extension(void *user, int restoring)
{
	runtime_checkpoint_extension_context_t *context =
		(runtime_checkpoint_extension_context_t *)user;
	kiki_runtime_t *runtime = context ? context->runtime : NULL;
	kiki_runtime_checkpoint_t *checkpoint =
		context ? context->checkpoint : NULL;
	if (!runtime || !checkpoint)
		return -1;
	runtime_begin_device_checkpoint(runtime);
	if (!restoring) {
		checkpoint->captured_at_ms = runtime_device_now_ms(runtime);
		checkpoint->captured_at_ns = runtime_device_now_ns(runtime);
		checkpoint->captured_host_ms = host_now_ms();
		/* Restore crosses an irreversible kernel boundary before this hook.
		 * Normalize lighting here, where incomplete work can safely refuse. */
		if (!nodebus_output_capture_lamps(&checkpoint->output_sink,
		        &runtime->output_sink, checkpoint->captured_at_ms)) {
			context->capture_error = "lighting catch-up is incomplete; retry checkpoint capture";
			runtime_end_device_checkpoint(runtime);
			return -1;
		}
		checkpoint->devbus = kiki_devbus_checkpoint_create(runtime->devbus);
		if (!checkpoint->devbus) {
			runtime_end_device_checkpoint(runtime);
			return -1;
		}
		memcpy(&checkpoint->inputs, &runtime->inputs,
		       sizeof(checkpoint->inputs));
		memcpy(&checkpoint->uart, &runtime->uart,
		       sizeof(checkpoint->uart));
		memcpy(&checkpoint->spi, &runtime->spi,
		       sizeof(checkpoint->spi));
		memcpy(&checkpoint->i2c, &runtime->i2c,
		       sizeof(checkpoint->i2c));
		spike_audio_gain_save(&runtime->audio_gain, &checkpoint->audio_gain);
		if (kiki_conagent_clone(
		        &checkpoint->conagent, &runtime->conagent) != 0) {
			runtime_end_device_checkpoint(runtime);
			return -1;
		}
		runtime_lock(runtime);
		memcpy(checkpoint->qr_scan, runtime->qr_scan,
		       sizeof(checkpoint->qr_scan));
		checkpoint->qr_scan_length = runtime->qr_scan_length;
		checkpoint->qr_scan_consumed = runtime->qr_scan_consumed;
		checkpoint->qr_scan_status = runtime->qr_scan_status;
		checkpoint->qr_scan_announced = runtime->qr_scan_announced;
		checkpoint->qr_scan_chunks_complete =
			runtime->qr_scan_chunks_complete;
		runtime_unlock(runtime);
		memcpy(&checkpoint->outputs, &runtime->outputs,
		       sizeof(checkpoint->outputs));
		memcpy(&checkpoint->coil_outputs, &runtime->coil_outputs,
		       sizeof(checkpoint->coil_outputs));
		memcpy(
			checkpoint->coil_expiries, runtime->coil_expiries,
			sizeof(checkpoint->coil_expiries));
		checkpoint->next_coil_delivery_sequence =
			runtime->next_coil_delivery_sequence;
		runtime_end_device_checkpoint(runtime);
		return 0;
	}
	if (kiki_devbus_checkpoint_restore(
	        runtime->devbus, checkpoint->devbus) != 0) {
		runtime_end_device_checkpoint(runtime);
		return -1;
	}
	memcpy(&runtime->inputs, &checkpoint->inputs,
	       sizeof(runtime->inputs));
	nodebus_output_sink_copy(&runtime->output_sink, &checkpoint->output_sink);
	spike2_uart_motor_slot_t previous_motor_slots[SPIKE2_UART_MOTOR_SLOT_COUNT];
	memcpy(previous_motor_slots, runtime->uart.motor_slots,
	       sizeof(previous_motor_slots));
	memcpy(&runtime->uart, &checkpoint->uart,
	       sizeof(runtime->uart));
	memcpy(&runtime->spi, &checkpoint->spi,
	       sizeof(runtime->spi));
	memcpy(&runtime->i2c, &checkpoint->i2c,
	       sizeof(runtime->i2c));
	spike_audio_gain_restore(&runtime->audio_gain, &checkpoint->audio_gain);
	/* Queued cabinet frames are not checkpoint state; the next cabinet write
	 * after resume selects the two-card mix again. */
#ifndef KIKI_MACHINE_ONLY
	spike_cabinet_audio_reset(&runtime->cabinet_audio);
#endif
	if (!context->prepared_conagent) {
		runtime_end_device_checkpoint(runtime);
		return -1;
	}
	kiki_conagent_destroy(&runtime->conagent);
	runtime->conagent = *context->prepared_conagent;
	memset(
		context->prepared_conagent, 0,
		sizeof(*context->prepared_conagent));
	runtime_lock(runtime);
	memcpy(runtime->qr_scan, checkpoint->qr_scan,
	       sizeof(runtime->qr_scan));
	runtime->qr_scan_length = checkpoint->qr_scan_length;
	runtime->qr_linked_uuid[0] = 0;
	runtime->qr_scan_consumed = checkpoint->qr_scan_consumed;
	runtime->qr_scan_status = checkpoint->qr_scan_status;
	runtime->qr_scan_announced = checkpoint->qr_scan_announced;
	runtime->qr_scan_chunks_complete = checkpoint->qr_scan_chunks_complete;
	/* Receipt correlation is session diagnostics, not rewindable game state. */
	++runtime->qr_scan_sequence;
	runtime_unlock(runtime);
	memcpy(&runtime->outputs, &checkpoint->outputs,
	       sizeof(runtime->outputs));
	memcpy(&runtime->coil_outputs, &checkpoint->coil_outputs,
	       sizeof(runtime->coil_outputs));
	memcpy(
		runtime->coil_expiries, checkpoint->coil_expiries,
		sizeof(runtime->coil_expiries));
	uint64_t restored_at_ms = runtime_device_now_ms(runtime);
	uint64_t restored_at_ns = runtime_device_now_ns(runtime);
	uint64_t restored_host_ms = host_now_ms();
	nodebus_output_rebase_lamps(&runtime->output_sink, checkpoint->captured_at_ms, restored_at_ms);
	nodebus_coil_program_rebase(&runtime->output_sink.coil_program,
		checkpoint->captured_at_ms, restored_at_ms);
	for (size_t i = 0; i < runtime->output_sink.reflex.driver_count; ++i)
		nodebus_reflex_rebase_clock(&runtime->output_sink.reflex.drivers[i],
			checkpoint->captured_at_ms, restored_at_ms);
	kiki_output_ring_rebase_clock(
		&runtime->outputs, checkpoint->captured_at_ms, restored_at_ms);
	kiki_output_levels_reader_reset(&runtime->output_levels_reader);
	kiki_runtime_spike2_rebase_input_clock(
		&runtime->inputs, checkpoint->captured_at_ms, restored_at_ms);
	/* A switch-targeted motor's output is a drive direction the host holds,
	 * not a position, so re-publish it to match the restored slot. This runs
	 * after the output ring is restored, which would otherwise overwrite it,
	 * and after its motor dedup entries are forgotten: they were restored to
	 * the capture's values, which would drop the re-publish as a repeat. */
	kiki_output_ring_forget_motors(&runtime->outputs);
	spike2_uart_motor_resync(&runtime->uart, previous_motor_slots);
	spike2_uart_lcd_rebase(&runtime->uart, checkpoint->captured_at_ns,
		restored_at_ns);
	nodebus_bridge_lamp_rebase(&runtime->uart.bridge_lamp,
		checkpoint->captured_at_ns, restored_at_ns);
	runtime->active_coil_expiry_count = 0;
	for (size_t index = 0; index < KIKI_COIL_EXPIRY_CAPACITY; ++index) {
		kiki_coil_expiry_t *expiry = &runtime->coil_expiries[index];
		if (!expiry->active || !expiry->due_ms)
			continue;
		uint64_t remaining_ms = expiry->due_ms > checkpoint->captured_host_ms
			? expiry->due_ms - checkpoint->captured_host_ms : 0;
		expiry->due_ms = restored_host_ms <= UINT64_MAX - remaining_ms
			? restored_host_ms + remaining_ms : UINT64_MAX;
		++runtime->active_coil_expiry_count;
	}
	runtime->next_coil_delivery_sequence =
		checkpoint->next_coil_delivery_sequence;
	/* Presentation is intentionally discontinuous across a rules-state rewind.
	 * Keep output/input device state exact, but discard future media frames so
	 * consumers cannot mistake them for the restored moment. */
	kiki_audio_ring_reset(&runtime->audio_outputs);
	runtime_reset_display(runtime);
	runtime_reset_display_text(runtime);
	runtime_end_device_checkpoint(runtime);
	/* Video is presentation-only. A transient decoder recreation failure must
	 * not turn a completed guest restore into an irreversible runtime failure. */
	if (runtime->video_manager)
		(void)kiki_video_manager_reset(runtime->video_manager);
	return 0;
}
#endif

static int32_t runtime_checkpoint_availability(
	const kiki_runtime_t *runtime)
{
#ifndef KIKI_MACHINE_ONLY
	if (kiki_node_bridge_has_claims(runtime->node_bridge))
		return KIKI_STATUS_INVALID_STATE;
#endif
	if (runtime->platform != KIKI_RUNTIME_PLATFORM_SPIKE2_ARMHF)
		return KIKI_STATUS_NOT_IMPLEMENTED;
	return KIKI_STATUS_OK;
}

static int32_t runtime_require_checkpoint_availability(
	kiki_runtime_t *runtime)
{
	int32_t status = runtime_checkpoint_availability(runtime);
	if (status == KIKI_STATUS_OK)
		return status;
	if (status == KIKI_STATUS_INVALID_STATE)
		return runtime_nonfatal_error(
			runtime, KIKI_STATUS_INVALID_STATE,
			"live checkpoints are unavailable while custom node boards are claimed");
	return runtime_nonfatal_error(
		runtime, status,
		"live checkpoints are not implemented for this runtime platform");
}

int32_t KIKI_CALL kiki_runtime_get_checkpoint_support(
	const kiki_runtime_t *runtime, int32_t *supported)
{
	if (!runtime || !supported)
		return KIKI_STATUS_INVALID_ARGUMENT;
	*supported = runtime_checkpoint_availability(runtime) == KIKI_STATUS_OK;
	return KIKI_STATUS_OK;
}

int32_t KIKI_CALL kiki_runtime_checkpoint_create(
	kiki_runtime_t *runtime,
	kiki_runtime_checkpoint_t **out_checkpoint)
{
	if (!runtime || !out_checkpoint)
		return KIKI_STATUS_INVALID_ARGUMENT;
	*out_checkpoint = NULL;
	int32_t availability = runtime_require_checkpoint_availability(runtime);
	if (availability != KIKI_STATUS_OK)
		return availability;
#ifdef KIKI_MACHINE_ONLY
	return KIKI_STATUS_NOT_IMPLEMENTED;
#else
	if (read_state(runtime) != KIKI_RUNTIME_RUNNING)
		return runtime_nonfatal_error(
			runtime, KIKI_STATUS_INVALID_STATE,
			"runtime must be running to create a checkpoint");

	kiki_runtime_checkpoint_t *checkpoint =
		(kiki_runtime_checkpoint_t *)calloc(1, sizeof(*checkpoint));
	if (!checkpoint)
		return runtime_nonfatal_error(
			runtime, KIKI_STATUS_INTERNAL_ERROR,
			"cannot allocate runtime checkpoint");
	checkpoint->checkpoint_version = KIKI_CHECKPOINT_VERSION;
	checkpoint->capability_flags =
		KIKI_CHECKPOINT_CAP_SAME_RUNTIME |
		KIKI_CHECKPOINT_CAP_MEDIA_RESET_ON_RESTORE |
		KIKI_CHECKPOINT_CAP_GUEST_TOPOLOGY_RESTORED |
		KIKI_CHECKPOINT_CAP_EXTERNAL_FILE_CONTENTS_NOT_REWOUND;
	checkpoint->platform = (uint32_t)runtime->platform;
	checkpoint->runtime_instance_id = runtime->instance_id;
	checkpoint->session_generation = runtime->session_generation;
	if (copy_path(
	        checkpoint->profile_id, sizeof(checkpoint->profile_id),
	        runtime->profile_id) != 0) {
		free(checkpoint);
		return runtime_nonfatal_error(
			runtime, KIKI_STATUS_INVALID_ARGUMENT,
			"profile id is too long for checkpoint identity");
	}

	int lease_started;
	int32_t lease_status = runtime_begin_execution_query(
		runtime, &lease_started);
	if (lease_status != KIKI_STATUS_OK) {
		free(checkpoint);
		return lease_status;
	}
	runtime_checkpoint_extension_context_t context = {
		.runtime = runtime,
		.checkpoint = checkpoint,
	};
	const char *checkpoint_error_message = NULL;
	int checkpoint_result = arm32_linux_checkpoint_create(
		&runtime->linux, &checkpoint->arm32,
		runtime_checkpoint_extension, &context,
		&checkpoint_error_message);
	runtime_end_execution_query(runtime, lease_started);
	if (checkpoint_result != 0) {
		kiki_runtime_checkpoint_destroy(checkpoint);
		return runtime_nonfatal_error(
			runtime, KIKI_STATUS_INVALID_STATE,
			context.capture_error ? context.capture_error : checkpoint_error_message
				? checkpoint_error_message
				: "could not create live checkpoint");
	}
	checkpoint->payload_bytes =
		arm32_linux_checkpoint_payload_bytes(checkpoint->arm32) +
		sizeof(checkpoint->inputs) +
		sizeof(checkpoint->output_sink) +
		sizeof(checkpoint->uart) +
		sizeof(checkpoint->spi) +
		sizeof(checkpoint->i2c) +
		sizeof(checkpoint->audio_gain) +
		checkpoint->conagent.pending_capacity +
		sizeof(checkpoint->conagent) +
		sizeof(checkpoint->qr_scan) +
		sizeof(checkpoint->qr_scan_length) +
		sizeof(checkpoint->qr_scan_consumed) +
		sizeof(checkpoint->qr_scan_status) +
		sizeof(checkpoint->qr_scan_announced) +
		sizeof(checkpoint->qr_scan_chunks_complete) +
		sizeof(checkpoint->outputs) +
		sizeof(checkpoint->coil_outputs) +
		sizeof(checkpoint->coil_expiries) +
		kiki_devbus_checkpoint_payload_bytes(checkpoint->devbus);
	runtime_lock(runtime);
	runtime->error[0] = '\0';
	runtime_unlock(runtime);
	*out_checkpoint = checkpoint;
	return KIKI_STATUS_OK;
#endif
}

int32_t KIKI_CALL kiki_runtime_checkpoint_restore(
	kiki_runtime_t *runtime,
	const kiki_runtime_checkpoint_t *checkpoint)
{
	if (!runtime || !checkpoint)
		return KIKI_STATUS_INVALID_ARGUMENT;
	int32_t availability = runtime_require_checkpoint_availability(runtime);
	if (availability != KIKI_STATUS_OK)
		return availability;
#ifdef KIKI_MACHINE_ONLY
	return KIKI_STATUS_NOT_IMPLEMENTED;
#else
	if (checkpoint->checkpoint_version != KIKI_CHECKPOINT_VERSION ||
	    checkpoint->runtime_instance_id != runtime->instance_id ||
	    checkpoint->session_generation != runtime->session_generation ||
	    checkpoint->platform != (uint32_t)runtime->platform ||
	    strcmp(checkpoint->profile_id, runtime->profile_id) != 0)
		return runtime_nonfatal_error(
			runtime, KIKI_STATUS_INVALID_STATE,
			"checkpoint belongs to a different runtime session");
	if (read_state(runtime) != KIKI_RUNTIME_RUNNING)
		return runtime_nonfatal_error(
			runtime, KIKI_STATUS_INVALID_STATE,
			"runtime must be running to restore a checkpoint");

	int lease_started;
	int32_t lease_status = runtime_begin_execution_query(
		runtime, &lease_started);
	if (lease_status != KIKI_STATUS_OK)
		return lease_status;
	runtime_checkpoint_extension_context_t context = {
		.runtime = runtime,
		.checkpoint = (kiki_runtime_checkpoint_t *)checkpoint,
	};
	kiki_conagent_t prepared_conagent = {0};
	if (kiki_conagent_clone(
	        &prepared_conagent, &checkpoint->conagent) != 0) {
		runtime_end_execution_query(runtime, lease_started);
		return runtime_nonfatal_error(
			runtime, KIKI_STATUS_INTERNAL_ERROR,
			"cannot prepare checkpoint conagent state");
	}
	context.prepared_conagent = &prepared_conagent;
	const char *checkpoint_error_message = NULL;
	int restore_result = arm32_linux_checkpoint_restore(
		&runtime->linux, checkpoint->arm32,
		runtime_checkpoint_extension, &context,
		&checkpoint_error_message);
	runtime_end_execution_query(runtime, lease_started);
	kiki_conagent_destroy(&prepared_conagent);
	if (restore_result != 0) {
		const char *message = checkpoint_error_message
			? checkpoint_error_message
			: "could not restore live checkpoint";
		return restore_result < -1
			? kiki_internal_fail(runtime, KIKI_STATUS_INTERNAL_ERROR, message)
			: runtime_nonfatal_error(
				runtime, KIKI_STATUS_INVALID_STATE, message);
	}
	runtime_lock(runtime);
	runtime->error[0] = '\0';
	runtime_unlock(runtime);
	return KIKI_STATUS_OK;
#endif
}

int32_t KIKI_CALL kiki_runtime_checkpoint_get_info(
	const kiki_runtime_checkpoint_t *checkpoint,
	kiki_checkpoint_info_t *info)
{
	if (!checkpoint || !info ||
	    info->struct_size < sizeof(*info))
		return KIKI_STATUS_INVALID_ARGUMENT;
#ifdef KIKI_MACHINE_ONLY
	return KIKI_STATUS_NOT_IMPLEMENTED;
#else
	uint32_t struct_size = info->struct_size;
	memset(info, 0, sizeof(*info));
	info->struct_size = struct_size;
	info->checkpoint_version = checkpoint->checkpoint_version;
	info->capability_flags = checkpoint->capability_flags;
	info->platform = checkpoint->platform;
	info->thread_count = arm32_linux_checkpoint_thread_count(
		checkpoint->arm32);
	info->captured_page_count = arm32_linux_checkpoint_page_count(
		checkpoint->arm32);
	info->payload_bytes = checkpoint->payload_bytes;
	info->runtime_instance_id = checkpoint->runtime_instance_id;
	info->session_generation = checkpoint->session_generation;
	memcpy(
		info->profile_id_utf8, checkpoint->profile_id,
		sizeof(info->profile_id_utf8));
	return KIKI_STATUS_OK;
#endif
}

void KIKI_CALL kiki_runtime_checkpoint_destroy(
	kiki_runtime_checkpoint_t *checkpoint)
{
	if (!checkpoint)
		return;
#ifndef KIKI_MACHINE_ONLY
	arm32_linux_checkpoint_destroy(checkpoint->arm32);
	kiki_devbus_checkpoint_destroy(checkpoint->devbus);
	kiki_conagent_destroy(&checkpoint->conagent);
	free(checkpoint);
#endif
}

int32_t KIKI_CALL kiki_runtime_debug_event_sweep(
	kiki_runtime_t *runtime)
{
	if (!runtime)
		return KIKI_STATUS_INVALID_ARGUMENT;
	runtime_lock(runtime);
	int32_t result = KIKI_STATUS_INVALID_STATE;
	if (read_state_locked(runtime) == KIKI_RUNTIME_RUNNING)
		result = runtime->machine ? runtime->machine->sweep_locked(runtime)
		                          : KIKI_STATUS_UNSUPPORTED_GUEST;
	runtime_unlock(runtime);
	return result;
}

int32_t KIKI_CALL kiki_runtime_debug_signal(
	kiki_runtime_t *runtime, uint32_t signal_number, uint32_t target_tid)
{
	if (!runtime)
		return KIKI_STATUS_INVALID_ARGUMENT;
	runtime_lock(runtime);
	int running = read_state_locked(runtime) == KIKI_RUNTIME_RUNNING;
	runtime_unlock(runtime);
	if (!running)
		return KIKI_STATUS_INVALID_STATE;
	if (!runtime->machine)
		return KIKI_STATUS_UNSUPPORTED_GUEST;
	return runtime->machine->debug_signal(runtime, signal_number, target_tid);
}

#define KIKI_POWER_OFF_TIMEOUT_US 4000000u
#define KIKI_POWER_OFF_POLL_US 50000u
#define KIKI_POWER_OFF_SETTLE_US 400000u
#define KIKI_POWER_OFF_SIGNAL_TIMEOUT_MS 1000u
#define KIKI_GUEST_SIGPWR 30

static uint64_t runtime_nv_generation_sum(const kiki_runtime_t *runtime)
{
	if (!runtime->profile || !runtime->profile->game_dir_name)
		return 0;
	char root[KIKI_PATH_CAPACITY];
	if (snprintf(
	        root, sizeof(root), "%s/data/nv/%s", runtime->state_path,
	        runtime->profile->game_dir_name) >= (int)sizeof(root))
		return 0;
	kiki_path_directory_t *stores = NULL;
	if (kiki_path_directory_open(root, &stores) != 0)
		return 0;
	uint64_t total = 0;
	char store[KIKI_PATH_CAPACITY];
	uint8_t type = 0;
	while (kiki_path_directory_next(stores, store, sizeof(store), &type) == 1) {
		if (store[0] == '.')
			continue;
		char path[KIKI_PATH_CAPACITY];
		if (snprintf(path, sizeof(path), "%s/%s", root, store) >=
		    (int)sizeof(path))
			continue;
		kiki_path_directory_t *generations = NULL;
		if (kiki_path_directory_open(path, &generations) != 0)
			continue;
		char name[KIKI_PATH_CAPACITY];
		uint64_t newest = 0;
		while (kiki_path_directory_next(
		           generations, name, sizeof(name), &type) == 1) {
			char *end = NULL;
			unsigned long value = strtoul(name, &end, 10);
			if (end && *end == '\0' && end != name && value > newest)
				newest = (uint64_t)value;
		}
		kiki_path_directory_close(generations);
		total += newest;
	}
	kiki_path_directory_close(stores);
	return total;
}

/* Spike games commit gameplay state after observing power loss. Assert the
 * platform's stimulus while the guest is still schedulable, then give its
 * writer a bounded opportunity to publish a new generation. */
static void runtime_commit_nv_on_power_off(kiki_runtime_t *runtime)
{
	int spike2 = runtime &&
		runtime->platform == KIKI_RUNTIME_PLATFORM_SPIKE2_ARMHF;
	if (!spike2 && (!runtime || !runtime->machine))
		return;
	runtime_lock(runtime);
	int running = read_state_locked(runtime) == KIKI_RUNTIME_RUNNING && runtime->worker;
	/* SIGPWR can make the process exit before the save window ends. Record
	 * intent first, without stopping the services needed to commit NVRAM.
	 * Only a fault-free process exit is accepted by the worker publisher. */
	if (running)
		runtime->power_off_requested = 1;
	runtime_unlock(runtime);
	if (!running)
		return;
	uint64_t before = runtime_nv_generation_sum(runtime);
#ifdef KIKI_MACHINE_ONLY
	if (runtime->machine->power_off(runtime, KIKI_GUEST_SIGPWR,
	        KIKI_POWER_OFF_SIGNAL_TIMEOUT_MS) != 0)
		return;
#else
	if (spike2) {
		if (arm32_linux_begin_power_off(&runtime->linux, KIKI_GUEST_SIGPWR) != 0)
			return;
	} else if (runtime->machine->power_off(runtime, KIKI_GUEST_SIGPWR,
	                                      KIKI_POWER_OFF_SIGNAL_TIMEOUT_MS) != 0)
		return;
#endif
	for (unsigned waited = 0; waited < KIKI_POWER_OFF_TIMEOUT_US;
	     waited += KIKI_POWER_OFF_POLL_US) {
		host_sleep_us(KIKI_POWER_OFF_POLL_US);
#ifndef KIKI_MACHINE_ONLY
		if (spike2)
			(void)arm32_linux_deliver_signal(
				&runtime->linux, KIKI_GUEST_SIGPWR);
#endif
		uint64_t after = runtime_nv_generation_sum(runtime);
		if (after > before) {
			if (runtime->machine)
				kiki_run_log_fprintf(stderr, "runtime.log",
					"[runtime-power] NVRAM generation "
					"advanced: %llu -> %llu\n",
					(unsigned long long)before,
					(unsigned long long)after);
			host_sleep_us(KIKI_POWER_OFF_SETTLE_US);
			return;
		}
	}
	if (runtime->machine)
		kiki_run_log_fprintf(stderr, "runtime.log",
			"[runtime-power] SIGPWR completed without an NVRAM "
			"generation advance within %u ms\n",
			KIKI_POWER_OFF_TIMEOUT_US / 1000u);
}

void runtime_join_and_flush(kiki_runtime_t *runtime, host_thread_t *worker)
{
	if (worker)
		host_thread_join(worker);
	if (!runtime->diagnostic_recorder && !runtime->diagnostics_finished &&
	    runtime->run_log_acquired) {
		/* Capture a terminal failure snapshot even when the periodic 1 Hz
		 * recorder was not opted in. Take runtime->mutex directly so a
		 * concurrent query cannot cause trylock to drop first_error. */
		kiki_diagnostic_sample_t sample = {0};
		sample.state = -1;
		sample.query_status = KIKI_STATUS_INVALID_STATE;
		runtime_lock(runtime);
		sample.state = runtime->state;
		memcpy(sample.first_error, runtime->first_error,
			sizeof(sample.first_error));
		runtime_unlock(runtime);
		if (sample.first_error[0]) {
			uint64_t begin = host_now_ns();
			sample.monotonic_ms = host_now_ms();
			sample.scheduler.struct_size = sizeof(sample.scheduler);
			sample.query_status = runtime_read_scheduler(
				runtime, &sample.scheduler, 1, sample.contexts);
			sample.capture_us = (host_now_ns() - begin) / 1000;
			runtime->diagnostic_recorder =
				kiki_diagnostic_recorder_create(runtime->run_dir);
			kiki_diagnostic_recorder_record(
				runtime->diagnostic_recorder, &sample);
		}
	}
	if (runtime->diagnostic_recorder) runtime->diagnostics_finished = 1;
	kiki_diagnostic_recorder_stop(runtime->diagnostic_recorder);
	runtime->diagnostic_recorder = NULL;
	kiki_ic_profile_cache_flush(runtime->ic_profile_cache);
}

void KIKI_CALL kiki_runtime_stop(kiki_runtime_t *runtime)
{
	if (!runtime)
		return;
	kiki_control_server_stop(runtime->control_server);
	runtime->control_server = NULL;
	runtime_commit_nv_on_power_off(runtime);
	runtime_lock(runtime);
	host_thread_t *worker = runtime->worker;
	host_thread_t *scan_request_worker = runtime->scan_request_worker;
	if (worker) {
		runtime->execution_queries_closing = 1;
		if (read_state_locked(runtime) == KIKI_RUNTIME_RUNNING)
			runtime->stop_requested = 1;
	}
#ifdef KIKI_MACHINE_ONLY
	runtime->machine->stop_locked(runtime, worker, scan_request_worker);
#else
	if (runtime->machine) {
		runtime->machine->stop_locked(runtime, worker, scan_request_worker);
	} else {
		runtime_unlock(runtime);
		if (worker)
			arm32_linux_request_stop(&runtime->linux);
		if (scan_request_worker)
			host_thread_join(scan_request_worker);
		runtime_join_and_flush(runtime, worker);
		runtime_lock(runtime);
	}
#endif
	if (runtime->scan_request_worker == scan_request_worker)
		runtime->scan_request_worker = NULL;
	if (runtime->worker == worker)
		runtime->worker = NULL;
	if (worker)
		set_state_locked(runtime, KIKI_RUNTIME_STOPPED);
	runtime_clear_qr_scan_locked(runtime);
	runtime_unlock(runtime);
	/* The STOPPED transition prevents new execution queries. Drain leases
	 * before arm32_linux_destroy releases the BQL and guest mappings. */
	if (worker)
		runtime_drain_execution_queries(runtime);
    host_mutex_lock(&runtime->startup_mutex);
    kiki_startup_reset(&runtime->startup, 0, KIKI_STARTUP_REASON_NOT_RUNNING);
    host_mutex_unlock(&runtime->startup_mutex);
	if (worker)
		teardown_execution(runtime);
	kiki_video_manager_stop(runtime->video_manager);
	host_mutex_lock(&runtime->display_share_mutex);
	runtime_release_display_sharing_locked(runtime);
	kiki_gl_renderer_stop(runtime->gl_renderer);
	runtime->gl_renderer_started = 0;
	host_mutex_unlock(&runtime->display_share_mutex);
	runtime_reset_display(runtime);
	runtime_reset_display_text(runtime);
#ifndef KIKI_MACHINE_ONLY
	if (!runtime->machine) {
		/* Guest writers are quiescent and the state root is still owned. */
		int failed = spike2_i2c_save(&runtime->i2c) != SPIKE2_I2C_OK;
		if (runtime_i2c_finish(runtime) || failed)
			(void)kiki_internal_fail(runtime, KIKI_STATUS_IO_ERROR,
				"Failed to save Spike 2 EEPROM. Recent progress may be missing.");
	}
#endif
	if (runtime->run_log_acquired)
		kiki_run_log_drain(runtime);
}

void KIKI_CALL kiki_runtime_destroy(kiki_runtime_t *runtime)
{
	if (!runtime)
		return;
	host_time_precision_end();
	kiki_runtime_stop(runtime);
	teardown_execution(runtime);
#ifndef KIKI_MACHINE_ONLY
	kiki_runtime_spike2_feedback_destroy(&runtime->driver_feedback);
#endif
	runtime_destroy_cpu(runtime);
	if (runtime->game_file)
		fclose(runtime->game_file);
	kiki_ic_profile_cache_destroy(runtime->ic_profile_cache);
	kiki_host_fs_unlock(&runtime->state_lock);
	guest_mem_destroy(&runtime->game_memory);
	runtime_release_display_sharing(runtime);
	kiki_gl_renderer_destroy(runtime->gl_renderer);
	kiki_video_manager_destroy(runtime->video_manager);
	kiki_display_frame_destroy(&runtime->display_frames);
	kiki_display_frame_destroy(&runtime->secondary_frames);
	kiki_node_lcd_display_destroy(&runtime->node_lcd_display);
	kiki_node_lcd_bank_destroy(runtime->node_lcd_bank);
	if (runtime->machine)
		runtime->machine->destroy(runtime);
	kiki_devbus_destroy(runtime->devbus);
	kiki_host_fs_root_destroy(&runtime->state_fs);
	kiki_host_fs_root_destroy(&runtime->sysroot_fs);
	kiki_host_fs_root_destroy(&runtime->game_root_fs);
#ifndef KIKI_MACHINE_ONLY
	kiki_node_bridge_destroy(runtime->node_bridge);
#endif
	if (runtime->query_sync_initialized)
		host_cond_destroy(&runtime->query_idle);
	if (runtime->mutex_initialized) {
		host_mutex_destroy(&runtime->display_share_mutex);
		host_mutex_destroy(&runtime->startup_mutex);
		host_mutex_destroy(&runtime->mutex);
	}
	kiki_conagent_destroy(&runtime->conagent);
	if (runtime->run_log_acquired)
		kiki_run_log_release_directory(runtime);
	free(runtime->machine_state);
	free(runtime);
}

typedef struct {
	kiki_led_decode_event_t *events;
	size_t capacity;
	size_t count;
} kiki_led_decode_capture_t;

static void capture_led_lamp(
	uint8_t slot, uint16_t index, uint8_t active, uint8_t level,
	uint8_t fade, uint8_t fade_time, const char *source, void *user)
{
	/* The offline LED-decode query answers what a frame selects and drives; its
	 * event struct is a separate versioned ABI with no fade fields. */
	(void)fade;
	(void)fade_time;
	kiki_led_decode_capture_t *capture = (kiki_led_decode_capture_t *)user;
	if (capture->count < capture->capacity) {
		kiki_led_decode_event_t *event = &capture->events[capture->count];
		memset(event, 0, sizeof(*event));
		event->struct_size = sizeof(*event);
		event->event_version = KIKI_LED_DECODE_EVENT_VERSION;
		event->kind = KIKI_LED_DECODE_EVENT_LAMP;
		event->slot = slot;
		event->index = index;
		event->active = active != 0;
		event->level = active ? level : 0;
		(void)snprintf(event->source, sizeof(event->source), "%s",
			source ? source : "");
	}
	capture->count++;
}

static void capture_led_topper_letter(
	uint8_t slot, uint8_t index, const char *letter, uint8_t active,
	uint8_t level, const char *source, void *user)
{
	kiki_led_decode_capture_t *capture = (kiki_led_decode_capture_t *)user;
	if (capture->count < capture->capacity) {
		kiki_led_decode_event_t *event = &capture->events[capture->count];
		memset(event, 0, sizeof(*event));
		event->struct_size = sizeof(*event);
		event->event_version = KIKI_LED_DECODE_EVENT_VERSION;
		event->kind = KIKI_LED_DECODE_EVENT_TOPPER_LETTER;
		event->slot = slot;
		event->index = index;
		event->active = active != 0;
		event->level = active ? level : 0;
		(void)snprintf(event->letter, sizeof(event->letter), "%s",
			letter ? letter : "");
		(void)snprintf(event->source, sizeof(event->source), "%s",
			source ? source : "");
	}
	capture->count++;
}

int32_t KIKI_CALL kiki_runtime_decode_led_packet(
	const char *profile_id_utf8, uint8_t slot, uint8_t command,
	const uint8_t *payload, size_t payload_length,
	kiki_led_decode_event_t *events, size_t event_capacity,
	size_t *event_count)
{
	if (!profile_id_utf8 || !profile_id_utf8[0] || !event_count ||
	    (payload_length && !payload) ||
	    payload_length > KIKI_LED_DECODE_MAX_PAYLOAD ||
	    (event_capacity && !events) ||
	    event_capacity > KIKI_LED_DECODE_MAX_EVENTS)
		return KIKI_STATUS_INVALID_ARGUMENT;
	const machine_profile_t *profile =
		shim_machine_profile_by_key(profile_id_utf8);
	if (!profile)
		return KIKI_STATUS_UNSUPPORTED_GUEST;
	uint8_t request[KIKI_LED_DECODE_MAX_PAYLOAD + 5u];
	request[0] = (uint8_t)(0x80u | (slot & 0x7fu));
	request[1] = (uint8_t)(payload_length + 2u);
	request[2] = command;
	if (payload_length)
		memcpy(&request[3], payload, payload_length);
	request[3u + payload_length] = 0;
	request[4u + payload_length] = 0;

	/* Native board banks exceed small consumer-thread stack budgets. */
	nodebus_output_sink_t *sink = malloc(sizeof(*sink));
	if (!sink) return KIKI_STATUS_INTERNAL_ERROR;
	nodebus_output_sink_init(sink, profile, NULL, NULL);
	sink->lamp_observer_only = 1u;
	kiki_led_decode_capture_t capture = {events, event_capacity, 0};
	nodebus_output_set_lamp_observer(sink, capture_led_lamp, &capture);
	nodebus_output_set_topper_letter_observer(
		sink, capture_led_topper_letter, &capture);
	int decoded = nodebus_output_decode_request(
		sink, request, payload_length + 5u);
	free(sink);
	if (decoded < 0)
		return KIKI_STATUS_INVALID_ARGUMENT;
	*event_count = capture.count;
	return capture.count > event_capacity
		? KIKI_STATUS_BUFFER_TOO_SMALL : KIKI_STATUS_OK;
}

struct kiki_nodebus_decoder {
	nodebus_output_sink_t sink;
};

typedef struct {
	kiki_nodebus_decode_event_t *events;
	size_t count;
} nodebus_decode_capture_t;

static void capture_nodebus_lamp(uint8_t slot, uint16_t index, uint8_t active,
	uint8_t level, uint8_t fade, uint8_t fade_time, const char *source, void *user)
{
	nodebus_decode_capture_t *capture = user;
	if (capture->count >= KIKI_NODEBUS_DECODE_MAX_EVENTS)
		return;
	kiki_nodebus_decode_event_t *event = &capture->events[capture->count++];
	kiki_led_decode_capture_t target = {&event->target, 1, 0};
	capture_led_lamp(slot, index, active, level, fade, fade_time, source, &target);
	event->fade = fade;
	event->fade_time = fade_time;
}

int32_t KIKI_CALL kiki_nodebus_decoder_create(
	const char *profile_id_utf8, kiki_nodebus_decoder_t **decoder)
{
	if (!decoder)
		return KIKI_STATUS_INVALID_ARGUMENT;
	*decoder = NULL;
	if (!profile_id_utf8 || !profile_id_utf8[0])
		return KIKI_STATUS_INVALID_ARGUMENT;
	const machine_profile_t *profile = shim_machine_profile_by_key(profile_id_utf8);
	if (!profile || kiki_runtime_profile_platform(profile) == KIKI_RUNTIME_PLATFORM_UNKNOWN)
		return KIKI_STATUS_UNSUPPORTED_GUEST;
	kiki_nodebus_decoder_t *created = calloc(1, sizeof(*created));
	if (!created)
		return KIKI_STATUS_INTERNAL_ERROR;
	nodebus_output_sink_init(&created->sink, profile, NULL, NULL);
	created->sink.lamp_observer_only = 1u;
	*decoder = created;
	return KIKI_STATUS_OK;
}

int32_t KIKI_CALL kiki_nodebus_decoder_decode(
	kiki_nodebus_decoder_t *decoder, uint8_t slot, uint8_t command,
	const uint8_t *payload, size_t payload_length,
	uint32_t optional_mask_valid, uint64_t optional_mask,
	kiki_nodebus_decode_event_t *events, size_t event_capacity,
	size_t *event_count)
{
	if (event_count)
		*event_count = 0;
	if (!decoder || !event_count || slot > 127 || optional_mask_valid > 1 ||
	    (payload_length && !payload) || payload_length > KIKI_NODEBUS_DECODE_MAX_PAYLOAD ||
	    (event_capacity && !events))
		return KIKI_STATUS_INVALID_ARGUMENT;
	if (event_capacity < KIKI_NODEBUS_DECODE_MAX_EVENTS) {
		*event_count = KIKI_NODEBUS_DECODE_MAX_EVENTS;
		return KIKI_STATUS_BUFFER_TOO_SMALL;
	}
	uint8_t request[KIKI_NODEBUS_DECODE_MAX_PAYLOAD + 5u];
	request[0] = (uint8_t)(0x80u | slot);
	request[1] = (uint8_t)(payload_length + 2u);
	request[2] = command;
	if (payload_length)
		memcpy(request + 3, payload, payload_length);
	request[payload_length + 3u] = 0;
	request[payload_length + 4u] = 0;
	if (!nodebus_output_sink_set_optional_context(&decoder->sink,
		(uint8_t)optional_mask_valid, optional_mask)) return KIKI_STATUS_INVALID_STATE;
	nodebus_decode_capture_t capture = {events, 0};
	nodebus_output_set_lamp_observer(&decoder->sink, capture_nodebus_lamp, &capture);
	int result = nodebus_output_decode_request(&decoder->sink, request, payload_length + 5u);

	nodebus_output_set_lamp_observer(&decoder->sink, NULL, NULL);
	*event_count = capture.count;
	return result < 0 ? KIKI_STATUS_INVALID_ARGUMENT : KIKI_STATUS_OK;
}

void KIKI_CALL kiki_nodebus_decoder_destroy(kiki_nodebus_decoder_t *decoder)
{
	free(decoder);
}

int32_t KIKI_CALL kiki_runtime_read_ic_events(
	const kiki_runtime_t *runtime, uint64_t after_sequence,
	kiki_ic_event_t *events, size_t event_capacity, size_t *event_count,
	uint64_t *latest_sequence, uint64_t *dropped_before_sequence)
{
	if (!runtime || !event_count || !latest_sequence ||
	    !dropped_before_sequence || (event_capacity && !events))
		return KIKI_STATUS_INVALID_ARGUMENT;
	kiki_runtime_t *mutable_runtime = (kiki_runtime_t *)runtime;
	runtime_lock(mutable_runtime);
	uint64_t latest = atomic_load_explicit(
		&mutable_runtime->ic_event_sequence,
		memory_order_acquire);
	uint64_t oldest = latest >= KIKI_IC_EVENT_RING_CAPACITY
		? latest - KIKI_IC_EVENT_RING_CAPACITY + 1u : 1u;
	uint64_t first = after_sequence == UINT64_MAX
		? UINT64_MAX : after_sequence + 1u;
	if (first < oldest)
		first = oldest;
	*latest_sequence = latest;
	*dropped_before_sequence = oldest > 1u ? oldest : 0u;
	*event_count = 0;
	for (uint64_t sequence = first;
	     sequence != UINT64_MAX && sequence <= latest;
	     ++sequence) {
		if (*event_count >= event_capacity) {
			runtime_unlock(mutable_runtime);
			return KIKI_STATUS_BUFFER_TOO_SMALL;
		}
		const kiki_ic_event_slot_t *slot = &runtime->ic_events[
			(sequence - 1u) % KIKI_IC_EVENT_RING_CAPACITY];
		uint64_t published = atomic_load_explicit(
			&slot->published_sequence, memory_order_acquire);
		if (published != sequence)
			continue;
		events[*event_count] = slot->event;
		(*event_count)++;
	}
	runtime_unlock(mutable_runtime);
	return KIKI_STATUS_OK;
}

int32_t KIKI_CALL kiki_runtime_state(const kiki_runtime_t *runtime)
{
	if (!runtime)
		return KIKI_RUNTIME_FAILED;
	kiki_runtime_state_t state = read_state(runtime);
	if (state == KIKI_RUNTIME_RUNNING &&
	    kiki_gl_renderer_error_count(runtime->gl_renderer) != 0)
		return KIKI_RUNTIME_FAILED;
	return (int32_t)state;
}

const char *KIKI_CALL kiki_runtime_last_error(const kiki_runtime_t *runtime)
{
	if (!runtime)
		return "";
	kiki_runtime_t *mutable_runtime = (kiki_runtime_t *)runtime;
	runtime_lock(mutable_runtime);
	snprintf(kiki_error_snapshot, sizeof(kiki_error_snapshot), "%s",
	         runtime->error);
	runtime_unlock(mutable_runtime);
	if (!kiki_error_snapshot[0]) {
		if (kiki_gl_renderer_error_count(runtime->gl_renderer) != 0) {
			const char *renderer_error =
				kiki_gl_renderer_last_error(runtime->gl_renderer);
			snprintf(kiki_error_snapshot, sizeof(kiki_error_snapshot), "%s",
			         renderer_error ? renderer_error : "");
		}
	}
	return kiki_error_snapshot;
}

int32_t KIKI_CALL kiki_runtime_get_image_info(
	const kiki_runtime_t *runtime, kiki_runtime_image_info_t *info)
{
	if (!runtime || !info || info->struct_size < sizeof(*info))
		return KIKI_STATUS_INVALID_ARGUMENT;
	kiki_runtime_state_t state = read_state(runtime);
	if (state != KIKI_RUNTIME_LOADED && state != KIKI_RUNTIME_RUNNING &&
	    state != KIKI_RUNTIME_STOPPED)
		return KIKI_STATUS_INVALID_STATE;

	if (runtime->machine) {
		return runtime->machine->image_info(runtime, info);
	}
#ifdef KIKI_MACHINE_ONLY
	return KIKI_STATUS_UNSUPPORTED_GUEST;
#else
	info->entry = runtime->image.entry;
	info->phdr_addr = runtime->image.phdr_addr;
	info->phent = runtime->image.phent;
	info->phnum = runtime->image.phnum;
	info->min_vaddr = runtime->image.min_vaddr;
	info->load_end = runtime->image.load_end;
	info->elf_flags = runtime->image.flags;
	memcpy(info->interpreter, runtime->image.interp, sizeof(info->interpreter));
	return KIKI_STATUS_OK;
#endif
}

int32_t KIKI_CALL kiki_runtime_get_progress(
	const kiki_runtime_t *runtime, kiki_runtime_progress_t *progress)
{
	if (!runtime || !progress || progress->struct_size < sizeof(*progress))
		return KIKI_STATUS_INVALID_ARGUMENT;
	kiki_runtime_t *mutable_runtime = (kiki_runtime_t *)runtime;
	int lease_started;
	int32_t query_status = runtime_begin_execution_query(
		mutable_runtime, &lease_started);
	if (query_status != KIKI_STATUS_OK)
		return query_status;
	uint32_t struct_size = progress->struct_size;
	memset(progress, 0, sizeof(*progress));
	progress->struct_size = struct_size;
#ifdef KIKI_MACHINE_ONLY
	runtime->machine->progress(runtime, progress);
#else
	if (runtime->machine) {
		runtime->machine->progress(runtime, progress);
		runtime_end_execution_query(mutable_runtime, lease_started);
		return KIKI_STATUS_OK;
	}
	progress->successful_clones = arm32_linux_clone_count(&runtime->linux);
	progress->guest_threads = arm32_linux_thread_count(&runtime->linux);
	progress->syscalls = arm32_linux_syscall_count(&runtime->linux);
	uint32_t madvise_address = 0, madvise_length = 0;
	(void)arm32_linux_last_madvise(
		&runtime->linux, &madvise_address,
		&madvise_length, &progress->last_madvise_advice,
		&progress->madvise_count);
	progress->last_madvise_address = madvise_address;
	progress->last_madvise_length = madvise_length;
	(void)arm32_linux_last_missing_open(
		&runtime->linux, progress->last_missing_open,
		sizeof(progress->last_missing_open));
#endif
	runtime_end_execution_query(mutable_runtime, lease_started);
	return KIKI_STATUS_OK;
}

int32_t KIKI_CALL kiki_runtime_get_allocator_diagnostics(
	const kiki_runtime_t *runtime,
	kiki_runtime_allocator_diagnostics_t *diagnostics)
{
	if (!runtime || !diagnostics || diagnostics->struct_size < sizeof(*diagnostics))
		return KIKI_STATUS_INVALID_ARGUMENT;
	kiki_runtime_t *mutable_runtime = (kiki_runtime_t *)runtime;
	int lease_started;
	int32_t query_status = runtime_begin_execution_query(
		mutable_runtime, &lease_started);
	if (query_status != KIKI_STATUS_OK)
		return query_status;

	if (runtime->machine) {
		return runtime->machine->get_allocator(runtime, diagnostics, lease_started);
	}
#ifdef KIKI_MACHINE_ONLY
	return KIKI_STATUS_UNSUPPORTED_GUEST;
#else
	arm32_linux_allocator_diagnostics_t observed;
	if (arm32_linux_allocator_diagnostics(&runtime->linux, &observed) != 0) {
		runtime_end_execution_query(mutable_runtime, lease_started);
		return KIKI_STATUS_INTERNAL_ERROR;
	}
	runtime_end_execution_query(mutable_runtime, lease_started);
	uint32_t struct_size = diagnostics->struct_size;
	memset(diagnostics, 0, sizeof(*diagnostics));
	diagnostics->struct_size = struct_size;
	diagnostics->brk_rejection_count = observed.brk_rejection_count;
	diagnostics->last_failed_brk_requested = observed.last_failed_brk_requested;
	diagnostics->last_failed_brk_current = observed.last_failed_brk_current;
	diagnostics->last_failed_brk_limit = observed.last_failed_brk_limit;
	diagnostics->mmap_failure_count = observed.mmap_failure_count;
	diagnostics->last_failed_mmap_requested = observed.last_failed_mmap_requested;
	diagnostics->last_failed_mmap_length = observed.last_failed_mmap_length;
	diagnostics->last_failed_mmap_protection = observed.last_failed_mmap_protection;
	diagnostics->last_failed_mmap_flags = observed.last_failed_mmap_flags;
	diagnostics->last_failed_mmap_active_maps = observed.last_failed_mmap_active_maps;
	diagnostics->mmap_capacity = observed.mmap_capacity;
	diagnostics->last_failed_mmap_cursor = observed.last_failed_mmap_cursor;
	diagnostics->mmap_limit = observed.mmap_limit;
	diagnostics->last_failed_mmap_reason = observed.last_failed_mmap_reason;
	return KIKI_STATUS_OK;
#endif
}

int32_t KIKI_CALL kiki_runtime_get_clone_diagnostics(
	const kiki_runtime_t *runtime,
	kiki_runtime_clone_diagnostics_t *diagnostics)
{
	if (!runtime || !diagnostics || diagnostics->struct_size < sizeof(*diagnostics))
		return KIKI_STATUS_INVALID_ARGUMENT;
	kiki_runtime_t *mutable_runtime = (kiki_runtime_t *)runtime;
	int lease_started;
	int32_t query_status = runtime_begin_execution_query(
		mutable_runtime, &lease_started);
	if (query_status != KIKI_STATUS_OK)
		return query_status;
	uint32_t struct_size = diagnostics->struct_size;

	if (runtime->machine) {
		return runtime->machine->get_clone(runtime, diagnostics, lease_started);
	}
#ifdef KIKI_MACHINE_ONLY
	return KIKI_STATUS_UNSUPPORTED_GUEST;
#else
	arm32_linux_clone_diagnostics_t observed;
	if (arm32_linux_clone_diagnostics(&runtime->linux, &observed) != 0) {
		runtime_end_execution_query(mutable_runtime, lease_started);
		return KIKI_STATUS_INTERNAL_ERROR;
	}
	runtime_end_execution_query(mutable_runtime, lease_started);
	memset(diagnostics, 0, sizeof(*diagnostics));
	diagnostics->struct_size = struct_size;
	diagnostics->diagnostics_version = KIKI_CLONE_DIAGNOSTICS_VERSION;
	diagnostics->attempts = observed.attempts;
	diagnostics->failures = observed.failures;
	memcpy(diagnostics->failure_counts, observed.failure_counts,
	       sizeof(diagnostics->failure_counts));
	diagnostics->last_failure_sequence = observed.last_failure_sequence;
	diagnostics->last_syscall_sequence = observed.last_syscall_sequence;
	diagnostics->successful_clones = observed.successful_clones;
	diagnostics->thread_capacity = observed.thread_capacity;
	diagnostics->thread_count = observed.thread_count;
	diagnostics->thread_high_water = observed.thread_high_water;
	diagnostics->last_parent_tid = observed.last_parent_tid;
	diagnostics->last_pc = observed.last_pc;
	diagnostics->last_stage = observed.last_stage;
	diagnostics->last_guest_errno = observed.last_guest_errno;
	diagnostics->last_host_error = observed.last_host_error;
	diagnostics->last_native_error = observed.last_native_error;
	diagnostics->last_thread_count = observed.last_thread_count;
	for (size_t index = 0;
	     index < sizeof(observed.last_arguments) /
	             sizeof(observed.last_arguments[0]);
	     index++)
		diagnostics->last_arguments[index] = observed.last_arguments[index];
	return KIKI_STATUS_OK;
#endif
}

static int32_t runtime_read_scheduler(
	const kiki_runtime_t *runtime,
	kiki_runtime_scheduler_diagnostics_t *diagnostics, int nonblocking,
	kiki_diagnostic_thread_context_t *contexts)
{
	uint32_t struct_size = diagnostics->struct_size;

	if (runtime->machine) {
		return runtime->machine->get_scheduler(runtime, diagnostics, nonblocking, contexts);
	}
#ifdef KIKI_MACHINE_ONLY
	return KIKI_STATUS_UNSUPPORTED_GUEST;
#else
	arm32_linux_scheduler_diagnostics_t observed;
	if ((nonblocking ? arm32_linux_try_scheduler_diagnostics :
	     arm32_linux_scheduler_diagnostics)(&runtime->linux, &observed) != 0) {
		return KIKI_STATUS_INTERNAL_ERROR;
	}
	memset(diagnostics, 0, sizeof(*diagnostics));
	diagnostics->struct_size = struct_size;
	diagnostics->diagnostics_version = KIKI_SCHEDULER_DIAGNOSTICS_VERSION;
	diagnostics->thread_capacity = KIKI_SCHEDULER_THREAD_CAPACITY;
	diagnostics->thread_count = observed.thread_count;
	diagnostics->thread_high_water = observed.thread_high_water;
	diagnostics->runnable_threads = observed.runnable_threads;
	diagnostics->waiting_threads = observed.waiting_threads;
	diagnostics->done_threads = observed.done_threads;
	diagnostics->runnable_high_water = observed.runnable_high_water;
	diagnostics->waiting_high_water = observed.waiting_high_water;
	diagnostics->done_high_water = observed.done_high_water;
	diagnostics->uptime_ms = observed.uptime_ms;
	diagnostics->total_syscalls = observed.total_syscalls;
	diagnostics->total_slices = observed.total_slices;
	for (size_t index = 0;
	     index < observed.thread_count &&
	     index < KIKI_SCHEDULER_THREAD_CAPACITY;
	     index++) {
		const arm32_linux_thread_diagnostics_t *source =
			&observed.threads[index];
		kiki_runtime_thread_diagnostics_t *destination =
			&diagnostics->threads[index];
		destination->struct_size = sizeof(*destination);
		destination->tid = source->tid;
		destination->state = source->state;
		destination->wait_reason = source->wait_reason;
		destination->last_syscall = source->last_syscall;
		if (contexts) {
			contexts[index].syscall_pc = source->last_syscall_pc;
			memcpy(contexts[index].arguments, source->last_arguments, sizeof(contexts[index].arguments));
			contexts[index].result = source->last_result;
			contexts[index].result_valid = source->last_result_valid;
			contexts[index].exit_lr = source->exit_lr;
			contexts[index].exit_sp = source->exit_sp;
		}
		destination->current_pc = source->current_pc;
		destination->last_pc = source->last_pc;
		destination->syscall_count = source->syscall_count;
		destination->slice_count = source->slice_count;
		destination->futex_wait_count = source->futex_wait_count;
		destination->futex_wake_count = source->futex_wake_count;
		destination->futex_other_count = source->futex_other_count;
		destination->futex_cmp_requeue_count = source->futex_cmp_requeue_count;
		destination->futex_wake_op_count = source->futex_wake_op_count;
		destination->futex_wait_bitset_count = source->futex_wait_bitset_count;
		destination->bql_wait_total_us = source->bql_wait_total_us;
		destination->bql_wait_current_us = source->bql_wait_current_us;
		destination->bql_wait_max_us = source->bql_wait_max_us;
		destination->first_run_ms = source->first_run_ms;
		destination->last_run_ms = source->last_run_ms;
		destination->last_slice_us = source->last_slice_us;
		destination->max_slice_us = source->max_slice_us;
		memcpy(destination->name, source->name, sizeof(destination->name));
	}
	return KIKI_STATUS_OK;
#endif
}

int32_t KIKI_CALL kiki_runtime_get_scheduler_diagnostics(
	const kiki_runtime_t *runtime,
	kiki_runtime_scheduler_diagnostics_t *diagnostics)
{
	if (!runtime || !diagnostics || diagnostics->struct_size < sizeof(*diagnostics))
		return KIKI_STATUS_INVALID_ARGUMENT;
	kiki_runtime_t *mutable_runtime = (kiki_runtime_t *)runtime;
	int lease_started;
	int32_t status = runtime_begin_execution_query(mutable_runtime, &lease_started);
	if (status != KIKI_STATUS_OK) return status;
	status = runtime_read_scheduler(runtime, diagnostics, 0, NULL);
	runtime_end_execution_query(mutable_runtime, lease_started);
	return status;
}

static void runtime_sample_diagnostics(void *user, kiki_diagnostic_sample_t *sample)
{
	kiki_runtime_t *runtime = user;
	if (!host_mutex_trylock(&runtime->mutex)) return;
	sample->state = read_state_locked(runtime);
	memcpy(sample->first_error, runtime->first_error, sizeof(sample->first_error));
	host_mutex_unlock(&runtime->mutex);
	/* The recorder is joined before teardown_execution. No BQL, CPU
	 * register reads or execution-query lease is needed for these mirrors. */
	sample->scheduler.struct_size = sizeof(sample->scheduler);
	sample->query_status = runtime_read_scheduler(runtime, &sample->scheduler, 1, sample->contexts);
}

static const char *guest_memory_region_name(uint32_t kind, uint32_t flags)
{
	switch (kind) {
	case KIKI_GUEST_MEMORY_REGION_IMAGE: return "game image";
	case KIKI_GUEST_MEMORY_REGION_INTERPRETER: return "interpreter";
	case KIKI_GUEST_MEMORY_REGION_STACK: return "main stack";
	case KIKI_GUEST_MEMORY_REGION_HEAP: return "heap";
	case KIKI_GUEST_MEMORY_REGION_MMAP:
		return (flags & KIKI_GUEST_MEMORY_REGION_FILE_BACKED)
			? "file mapping" : "anonymous mapping";
	default: return "runtime mapping";
	}
}

void publish_guest_memory_region(
	kiki_runtime_guest_memory_region_t *destination, uint64_t base,
	uint64_t size, uint64_t present_bytes, uint64_t backing_offset,
	uint32_t protection, uint32_t kind, uint32_t flags)
{
	memset(destination, 0, sizeof(*destination));
	destination->struct_size = sizeof(*destination);
	destination->region_version = KIKI_GUEST_MEMORY_REGION_VERSION;
	destination->base = base;
	destination->size = size;
	destination->present_bytes = present_bytes;
	destination->backing_offset = backing_offset;
	destination->protection = protection;
	destination->kind = kind;
	destination->flags = flags;
	(void)snprintf(
		destination->name, sizeof(destination->name), "%s",
		guest_memory_region_name(kind, flags));
}

int32_t KIKI_CALL kiki_runtime_get_guest_memory_regions(
	const kiki_runtime_t *runtime,
	kiki_runtime_guest_memory_region_t *regions, size_t region_capacity,
	size_t *region_count, uint64_t *topology_generation)
{
	if (!runtime || !region_count || !topology_generation ||
	    (!regions && region_capacity))
		return KIKI_STATUS_INVALID_ARGUMENT;
	kiki_runtime_t *mutable_runtime = (kiki_runtime_t *)runtime;
	int lease_started;
	int32_t query_status = runtime_begin_execution_query(
		mutable_runtime, &lease_started);
	if (query_status != KIKI_STATUS_OK)
		return query_status;
	int result;
#ifdef KIKI_MACHINE_ONLY
	result = runtime->machine->regions(mutable_runtime, regions, region_capacity,
		region_count, topology_generation);
#else
	if (runtime->machine) {
		result = runtime->machine->regions(mutable_runtime, regions, region_capacity,
			region_count, topology_generation);
	} else {
		arm32_linux_memory_region_t *observed = region_capacity
			? (arm32_linux_memory_region_t *)calloc(
				region_capacity, sizeof(*observed)) : NULL;
		if (region_capacity && !observed) {
			runtime_end_execution_query(mutable_runtime, lease_started);
			return KIKI_STATUS_INTERNAL_ERROR;
		}
		result = arm32_linux_memory_regions(
			&mutable_runtime->linux, observed, region_capacity,
			region_count, topology_generation);
		if (regions && result >= 0)
			for (size_t index = 0;
			     index < *region_count && index < region_capacity; index++)
				publish_guest_memory_region(
					&regions[index], observed[index].base,
					observed[index].size, observed[index].present_bytes,
					observed[index].backing_offset,
					observed[index].protection, observed[index].kind,
					observed[index].flags);
		free(observed);
	}
#endif
	runtime_end_execution_query(mutable_runtime, lease_started);
	if (result < 0)
		return KIKI_STATUS_INTERNAL_ERROR;
	return result > 0 ? KIKI_STATUS_BUFFER_TOO_SMALL : KIKI_STATUS_OK;
}

#ifndef KIKI_MACHINE_ONLY
typedef struct {
	void *destination;
	uint64_t address;
	size_t length;
} guest_memory_read_request_t;

static int read_arm32_guest_memory_snapshot(
	void *snapshot_user, arm32_linux_snapshot_read_fn read_memory,
	void *read_user)
{
	guest_memory_read_request_t *request =
		(guest_memory_read_request_t *)snapshot_user;
	return read_memory(
		read_user, (uint32_t)request->address,
		request->destination, request->length);
}
#endif

int32_t KIKI_CALL kiki_runtime_read_guest_memory(
	const kiki_runtime_t *runtime, uint64_t address,
	void *destination, size_t length)
{
	if (!runtime || !destination || !length ||
	    length > KIKI_GUEST_MEMORY_READ_MAX || address + length < address)
		return KIKI_STATUS_INVALID_ARGUMENT;
	if (!runtime->machine &&
	    address + length > (uint64_t)UINT32_MAX + 1u)
		return KIKI_STATUS_INVALID_ARGUMENT;
	kiki_runtime_t *mutable_runtime = (kiki_runtime_t *)runtime;
	int lease_started;
	int32_t query_status = runtime_begin_execution_query(
		mutable_runtime, &lease_started);
	if (query_status != KIKI_STATUS_OK)
		return query_status;
	int result;
#ifdef KIKI_MACHINE_ONLY
	result = runtime->machine->read_memory(mutable_runtime, address, destination, length);
#else
	if (runtime->machine)
		result = runtime->machine->read_memory(mutable_runtime, address, destination, length);
	else {
		guest_memory_read_request_t request = {
			.destination = destination,
			.address = address,
			.length = length,
		};
		result = arm32_linux_guest_snapshot(
			&mutable_runtime->linux, read_arm32_guest_memory_snapshot,
			&request);
	}
#endif
	runtime_end_execution_query(mutable_runtime, lease_started);
	return result == 0 ? KIKI_STATUS_OK : KIKI_STATUS_IO_ERROR;
}

int32_t KIKI_CALL kiki_runtime_compare_and_write_guest_memory(
	kiki_runtime_t *runtime, uint64_t address,
	const void *expected_bytes, const void *replacement_bytes, size_t length,
	uint64_t expected_topology_generation, uint32_t flags,
	uint64_t *observed_topology_generation)
{
	if (!runtime || !expected_bytes || !replacement_bytes || !length ||
	    length > KIKI_GUEST_MEMORY_WRITE_MAX || address + length < address ||
	    !expected_topology_generation || !observed_topology_generation ||
	    (flags & ~KIKI_GUEST_MEMORY_WRITE_ALLOW_PROTECTION_OVERRIDE))
		return KIKI_STATUS_INVALID_ARGUMENT;
	if (!runtime->machine &&
	    address + length > (uint64_t)UINT32_MAX + 1u)
		return KIKI_STATUS_INVALID_ARGUMENT;
	int lease_started;
	int32_t query_status = runtime_begin_execution_query(runtime, &lease_started);
	if (query_status != KIKI_STATUS_OK)
		return query_status;
	int result =
#ifdef KIKI_MACHINE_ONLY
			runtime->machine->compare_write(runtime, address, expected_bytes,
				replacement_bytes, length, expected_topology_generation, flags,
				observed_topology_generation);
#else
		runtime->machine
			? runtime->machine->compare_write(runtime, address, expected_bytes,
				replacement_bytes, length, expected_topology_generation, flags,
				observed_topology_generation)
			:
		arm32_linux_guest_compare_and_write(
			&runtime->linux, (uint32_t)address, expected_bytes,
			replacement_bytes, length, expected_topology_generation,
			(flags & KIKI_GUEST_MEMORY_WRITE_ALLOW_PROTECTION_OVERRIDE) != 0,
			observed_topology_generation);
#endif
	runtime_end_execution_query(runtime, lease_started);
	if (result == 0)
		return KIKI_STATUS_OK;
	if (result == -2)
		return KIKI_STATUS_INVALID_STATE;
	if (result == -3)
		return KIKI_STATUS_INVALID_ARGUMENT;
	return KIKI_STATUS_IO_ERROR;
}

int32_t KIKI_CALL kiki_runtime_get_crash_diagnostics(
	const kiki_runtime_t *runtime,
	kiki_runtime_crash_diagnostics_t *diagnostics)
{
	if (!runtime || !diagnostics ||
	    diagnostics->struct_size < sizeof(*diagnostics))
		return KIKI_STATUS_INVALID_ARGUMENT;
	if (runtime->machine)
		return runtime->machine->get_crash(runtime, diagnostics);
	return KIKI_STATUS_UNSUPPORTED_GUEST;
}

int32_t KIKI_CALL kiki_runtime_get_exit_diagnostics(
	const kiki_runtime_t *runtime,
	kiki_runtime_exit_diagnostics_t *diagnostics)
{
	if (!runtime || !diagnostics ||
	    diagnostics->struct_size < sizeof(*diagnostics))
		return KIKI_STATUS_INVALID_ARGUMENT;
	kiki_runtime_t *mutable_runtime = (kiki_runtime_t *)runtime;
	runtime_lock(mutable_runtime);
	int supported = runtime->machine && runtime->machine->reports_exit;
	int valid = runtime->guest_exit_valid;
	int32_t status = runtime->guest_exit_status;
	uint32_t tid = runtime->guest_exit_tid;
	uint32_t exit_group = runtime->guest_exit_group;
	uint32_t process_exit = runtime->guest_process_exit;
	uint64_t sequence = runtime->guest_exit_sequence;
	uint64_t pc = runtime->guest_exit_pc;
	runtime_unlock(mutable_runtime);
	if (!supported)
		return KIKI_STATUS_UNSUPPORTED_GUEST;
	if (!valid)
		return KIKI_STATUS_INVALID_STATE;
	uint32_t struct_size = diagnostics->struct_size;
	memset(diagnostics, 0, sizeof(*diagnostics));
	diagnostics->struct_size = struct_size;
	diagnostics->diagnostics_version = KIKI_EXIT_DIAGNOSTICS_VERSION;
	diagnostics->sequence = sequence;
	diagnostics->status = status;
	diagnostics->tid = tid;
	diagnostics->exit_group = exit_group;
	diagnostics->process_exit = process_exit;
	diagnostics->pc = pc;
	return KIKI_STATUS_OK;
}

int32_t KIKI_CALL kiki_runtime_get_unknown_syscall_diagnostics(
	const kiki_runtime_t *runtime,
	kiki_runtime_unknown_syscall_diagnostics_t *diagnostics)
{
	if (!runtime || !diagnostics ||
	    diagnostics->struct_size < sizeof(*diagnostics))
		return KIKI_STATUS_INVALID_ARGUMENT;
	kiki_runtime_t *mutable_runtime = (kiki_runtime_t *)runtime;
	int lease_started;
	int32_t query_status = runtime_begin_execution_query(
		mutable_runtime, &lease_started);
	if (query_status != KIKI_STATUS_OK)
		return query_status;
	uint32_t struct_size = diagnostics->struct_size;

	if (runtime->machine) {
		return runtime->machine->get_unknown_syscall(runtime, diagnostics, lease_started);
	}
#ifdef KIKI_MACHINE_ONLY
	return KIKI_STATUS_UNSUPPORTED_GUEST;
#else
	arm32_linux_unknown_syscall_diagnostics_t observed;
	if (arm32_linux_unknown_syscall_diagnostics(
	        &runtime->linux, &observed) != 0) {
		runtime_end_execution_query(mutable_runtime, lease_started);
		return KIKI_STATUS_INVALID_STATE;
	}
	runtime_end_execution_query(mutable_runtime, lease_started);
	memset(diagnostics, 0, sizeof(*diagnostics));
	diagnostics->struct_size = struct_size;
	diagnostics->diagnostics_version =
		KIKI_UNKNOWN_SYSCALL_DIAGNOSTICS_VERSION;
	diagnostics->entry_capacity = KIKI_UNKNOWN_SYSCALL_CAPACITY;
	diagnostics->entry_count = observed.entry_count;
	diagnostics->total_events = observed.total_events;
	diagnostics->overwritten_events = observed.overwritten_events;
	for (uint32_t index = 0; index < observed.entry_count; index++) {
		const arm32_linux_unknown_syscall_entry_t *source =
			&observed.entries[index];
		kiki_runtime_unknown_syscall_entry_t *destination =
			&diagnostics->entries[index];
		destination->struct_size = sizeof(*destination);
		destination->tid = source->tid;
		destination->number = source->number;
		destination->pc = source->pc;
		for (size_t argument = 0; argument < 7; argument++)
			destination->arguments[argument] = source->arguments[argument];
		destination->sequence = source->sequence;
	}
	return KIKI_STATUS_OK;
#endif
}

int32_t KIKI_CALL kiki_runtime_get_recent_syscall_diagnostics(
	const kiki_runtime_t *runtime,
	kiki_runtime_recent_syscall_diagnostics_t *diagnostics)
{
	if (!runtime || !diagnostics ||
	    diagnostics->struct_size < sizeof(*diagnostics))
		return KIKI_STATUS_INVALID_ARGUMENT;
	kiki_runtime_t *mutable_runtime = (kiki_runtime_t *)runtime;
	int lease_started;
	int32_t query_status = runtime_begin_execution_query(
		mutable_runtime, &lease_started);
	if (query_status != KIKI_STATUS_OK)
		return query_status;
	uint32_t struct_size = diagnostics->struct_size;

	if (runtime->machine) {
		return runtime->machine->get_recent_syscall(runtime, diagnostics, lease_started);
	}
#ifdef KIKI_MACHINE_ONLY
	return KIKI_STATUS_UNSUPPORTED_GUEST;
#else
	arm32_linux_recent_syscall_diagnostics_t observed;
	if (arm32_linux_recent_syscall_diagnostics(
	        &runtime->linux, &observed) != 0) {
		runtime_end_execution_query(mutable_runtime, lease_started);
		return KIKI_STATUS_INVALID_STATE;
	}
	runtime_end_execution_query(mutable_runtime, lease_started);
	memset(diagnostics, 0, sizeof(*diagnostics));
	diagnostics->struct_size = struct_size;
	diagnostics->diagnostics_version =
		KIKI_RECENT_SYSCALL_DIAGNOSTICS_VERSION;
	diagnostics->entry_capacity = KIKI_RECENT_SYSCALL_CAPACITY;
	diagnostics->entry_count = observed.entry_count;
	diagnostics->total_events = observed.total_events;
	diagnostics->overwritten_events = observed.overwritten_events;
	for (uint32_t index = 0; index < observed.entry_count; index++) {
		const arm32_linux_unknown_syscall_entry_t *source =
			&observed.entries[index];
		kiki_runtime_unknown_syscall_entry_t *destination =
			&diagnostics->entries[index];
		destination->struct_size = sizeof(*destination);
		destination->tid = source->tid;
		destination->number = source->number;
		destination->pc = source->pc;
		for (size_t argument = 0; argument < 7; argument++)
			destination->arguments[argument] = source->arguments[argument];
		destination->sequence = source->sequence;
	}
	return KIKI_STATUS_OK;
#endif
}

int32_t KIKI_CALL kiki_runtime_get_driver_command_diagnostics(
	const kiki_runtime_t *runtime,
	kiki_runtime_driver_command_diagnostics_t *diagnostics)
{
	if (!runtime || !diagnostics ||
	    diagnostics->struct_size < sizeof(*diagnostics))
		return KIKI_STATUS_INVALID_ARGUMENT;
	kiki_runtime_t *mutable_runtime = (kiki_runtime_t *)runtime;
	int lease_started;
	int32_t query_status = runtime_begin_execution_query(
		mutable_runtime, &lease_started);
	if (query_status != KIKI_STATUS_OK)
		return query_status;

	if (runtime->machine) {
		return runtime->machine->get_driver_command(runtime, diagnostics, lease_started);
	}
#ifdef KIKI_MACHINE_ONLY
	return KIKI_STATUS_UNSUPPORTED_GUEST;
#else
	spike2_uart_driver_command_diagnostics_t observed;
	if (arm32_linux_driver_command_diagnostics(
	        &runtime->linux, &observed) != 0) {
		runtime_end_execution_query(mutable_runtime, lease_started);
		return KIKI_STATUS_INVALID_STATE;
	}
	runtime_end_execution_query(mutable_runtime, lease_started);
	if (observed.entry_count > KIKI_DRIVER_COMMAND_CAPACITY)
		return KIKI_STATUS_INTERNAL_ERROR;
	for (uint32_t index = 0; index < observed.entry_count; index++)
		if (observed.entries[index].captured_length >
		    KIKI_DRIVER_REQUEST_CAPTURE)
			return KIKI_STATUS_INTERNAL_ERROR;
	uint32_t struct_size = diagnostics->struct_size;
	memset(diagnostics, 0, sizeof(*diagnostics));
	diagnostics->struct_size = struct_size;
	diagnostics->diagnostics_version =
		KIKI_DRIVER_COMMAND_DIAGNOSTICS_VERSION;
	diagnostics->entry_capacity = KIKI_DRIVER_COMMAND_CAPACITY;
	diagnostics->entry_count = observed.entry_count;
	diagnostics->total_commands = observed.total_commands;
	diagnostics->overwritten_commands = observed.overwritten_commands;
	diagnostics->total_uart_writes = observed.total_uart_writes;
	for (uint32_t index = 0; index < observed.entry_count; index++) {
		const spike2_uart_driver_command_entry_t *source =
			&observed.entries[index];
		kiki_runtime_driver_command_entry_t *destination =
			&diagnostics->entries[index];
		destination->struct_size = sizeof(*destination);
		destination->tid = source->tid;
		destination->syscall_number = source->syscall_number;
		destination->pc = source->pc;
		destination->node = source->node;
		destination->command = source->command;
		destination->request_length = source->request_length;
		destination->captured_length = source->captured_length;
		destination->decode_result = source->decode_result;
		destination->sequence = source->sequence;
		destination->write_sequence = source->write_sequence;
		destination->syscall_sequence = source->syscall_sequence;
		destination->request_hash = source->request_hash;
		memcpy(
			destination->request, source->request,
			source->captured_length);
	}
	return KIKI_STATUS_OK;
#endif
}

int32_t KIKI_CALL kiki_runtime_get_uart_input_response_diagnostics(
	const kiki_runtime_t *runtime,
	kiki_runtime_uart_input_response_diagnostics_t *diagnostics)
{
	if (!runtime || !diagnostics ||
	    diagnostics->struct_size < sizeof(*diagnostics))
		return KIKI_STATUS_INVALID_ARGUMENT;
#ifdef KIKI_MACHINE_ONLY
	return KIKI_STATUS_UNSUPPORTED_GUEST;
#else
	kiki_runtime_t *mutable_runtime = (kiki_runtime_t *)runtime;
	int lease_started;
	int32_t query_status = runtime_begin_execution_query(
		mutable_runtime, &lease_started);
	if (query_status != KIKI_STATUS_OK)
		return query_status;
	spike2_uart_input_response_diagnostics_t observed;
	if (arm32_linux_input_response_diagnostics(
	        &runtime->linux, &observed) != 0) {
		runtime_end_execution_query(mutable_runtime, lease_started);
		return KIKI_STATUS_INVALID_STATE;
	}
	runtime_end_execution_query(mutable_runtime, lease_started);
	if (observed.entry_count > KIKI_UART_INPUT_RESPONSE_CAPACITY)
		return KIKI_STATUS_INTERNAL_ERROR;

	uint32_t struct_size = diagnostics->struct_size;
	memset(diagnostics, 0, sizeof(*diagnostics));
	diagnostics->struct_size = struct_size;
	diagnostics->diagnostics_version =
		KIKI_UART_INPUT_RESPONSE_DIAGNOSTICS_VERSION;
	diagnostics->entry_capacity = KIKI_UART_INPUT_RESPONSE_CAPACITY;
	diagnostics->entry_count = observed.entry_count;
	diagnostics->total_responses = observed.total_responses;
	diagnostics->overwritten_responses = observed.overwritten_responses;
	diagnostics->dropped_uart_responses = observed.dropped_responses;
	diagnostics->total_uart_reads = observed.total_uart_reads;
	diagnostics->total_uart_discards = observed.total_uart_discards;
	diagnostics->untracked_consumed_bytes =
		observed.untracked_consumed_bytes;
	diagnostics->pending_uart_bytes = observed.pending_uart_bytes;
	diagnostics->pending_input_bytes = observed.pending_input_bytes;
	for (uint32_t index = 0; index < observed.entry_count; index++) {
		const spike2_uart_input_response_entry_t *source =
			&observed.entries[index];
		kiki_runtime_uart_input_response_entry_t *destination =
			&diagnostics->entries[index];
		destination->struct_size = sizeof(*destination);
		destination->node = source->node;
		destination->command = source->command;
		destination->queue_result = source->queue_result;
		destination->write_tid = source->write_tid;
		destination->write_syscall_number = source->write_syscall_number;
		destination->write_pc = source->write_pc;
		destination->request_length = source->request_length;
		destination->response_length = source->response_length;
		destination->captured_length = source->captured_length <
			KIKI_UART_INPUT_RESPONSE_CAPTURE
			? source->captured_length
			: KIKI_UART_INPUT_RESPONSE_CAPTURE;
		destination->pending_before = source->pending_before;
		destination->pending_after = source->pending_after;
		destination->bytes_consumed = source->bytes_consumed;
		destination->bytes_discarded = source->bytes_discarded;
		destination->read_calls = source->read_calls;
		destination->coalesced_read_calls =
			source->coalesced_read_calls;
		destination->first_read_tid = source->first_read_tid;
		destination->first_read_pc = source->first_read_pc;
		destination->first_read_destination_address =
			source->first_read_destination_address;
		destination->first_read_requested = source->first_read_requested;
		destination->first_read_returned = source->first_read_returned;
		destination->last_read_tid = source->last_read_tid;
		destination->last_read_pc = source->last_read_pc;
		destination->last_read_destination_address =
			source->last_read_destination_address;
		destination->last_read_requested = source->last_read_requested;
		destination->last_read_returned = source->last_read_returned;
		destination->discard_calls = source->discard_calls;
		destination->last_discard_tid = source->last_discard_tid;
		destination->last_discard_pc = source->last_discard_pc;
		destination->sequence = source->sequence;
		destination->write_sequence = source->write_sequence;
		destination->input_scan_sequence = source->input_scan_sequence;
		destination->write_syscall_sequence =
			source->write_syscall_sequence;
		destination->request_hash = source->request_hash;
		destination->first_read_sequence = source->first_read_sequence;
		destination->last_read_sequence = source->last_read_sequence;
		destination->first_read_syscall_sequence =
			source->first_read_syscall_sequence;
		destination->last_read_syscall_sequence =
			source->last_read_syscall_sequence;
		destination->last_discard_syscall_sequence =
			source->last_discard_syscall_sequence;
		memcpy(
			destination->response, source->response,
			destination->captured_length);
	}
	return KIKI_STATUS_OK;
#endif
}

int32_t KIKI_CALL kiki_runtime_get_uart_read_provenance_diagnostics(
	const kiki_runtime_t *runtime,
	kiki_runtime_uart_read_provenance_diagnostics_t *diagnostics)
{
	if (!runtime || !diagnostics ||
	    diagnostics->struct_size < sizeof(*diagnostics))
		return KIKI_STATUS_INVALID_ARGUMENT;
#ifdef KIKI_MACHINE_ONLY
	return KIKI_STATUS_UNSUPPORTED_GUEST;
#else
	if (runtime->machine)
		return KIKI_STATUS_UNSUPPORTED_GUEST;
	kiki_runtime_t *mutable_runtime = (kiki_runtime_t *)runtime;
	int lease_started;
	int32_t query_status = runtime_begin_execution_query(
		mutable_runtime, &lease_started);
	if (query_status != KIKI_STATUS_OK)
		return query_status;
	spike2_uart_read_provenance_diagnostics_t observed;
	if (arm32_linux_uart_read_provenance_diagnostics(
	        &runtime->linux, &observed) != 0) {
		runtime_end_execution_query(mutable_runtime, lease_started);
		return KIKI_STATUS_INVALID_STATE;
	}
	runtime_end_execution_query(mutable_runtime, lease_started);
	if (observed.entry_count > KIKI_UART_READ_PROVENANCE_CAPACITY)
		return KIKI_STATUS_INTERNAL_ERROR;

	uint32_t struct_size = diagnostics->struct_size;
	memset(diagnostics, 0, sizeof(*diagnostics));
	diagnostics->struct_size = struct_size;
	diagnostics->diagnostics_version =
		KIKI_UART_READ_PROVENANCE_DIAGNOSTICS_VERSION;
	diagnostics->entry_capacity = KIKI_UART_READ_PROVENANCE_CAPACITY;
	diagnostics->entry_count = observed.entry_count;
	diagnostics->total_records = observed.total_records;
	diagnostics->overwritten_records = observed.overwritten_records;
	diagnostics->total_uart_reads = observed.total_uart_reads;
	diagnostics->window_generation = observed.window_generation;
	diagnostics->cleared_window_records = observed.cleared_window_records;
	diagnostics->requested_length_min = observed.requested_length_min;
	diagnostics->requested_length_max = observed.requested_length_max;
	diagnostics->destination_enabled = observed.destination_enabled;
	diagnostics->destination_address = observed.destination_address;
	for (uint32_t index = 0; index < observed.entry_count; index++) {
		const spike2_uart_read_provenance_entry_t *source =
			&observed.entries[index];
		if (source->captured_length > KIKI_UART_READ_PROVENANCE_CAPTURE ||
		    source->tag_run_count > KIKI_UART_READ_TAG_RUN_CAPACITY)
			return KIKI_STATUS_INTERNAL_ERROR;
		kiki_runtime_uart_read_provenance_entry_t *destination =
			&diagnostics->entries[index];
		destination->struct_size = sizeof(*destination);
		destination->tid = source->tid;
		destination->syscall_number = source->syscall_number;
		destination->requested_length = source->requested_length;
		destination->returned_length = source->returned_length;
		destination->captured_length = source->captured_length;
		destination->tag_run_count = source->tag_run_count;
		destination->tag_run_overflow = source->tag_run_overflow;
		destination->pc = source->pc;
		destination->link_register = source->link_register;
		destination->destination_address = source->destination_address;
		destination->sequence = source->sequence;
		destination->uart_read_sequence = source->uart_read_sequence;
		destination->syscall_sequence = source->syscall_sequence;
		memcpy(destination->bytes, source->bytes, source->captured_length);
		for (uint32_t run = 0; run < source->tag_run_count; run++) {
			destination->tag_runs[run].response_sequence =
				source->tag_runs[run].response_sequence;
			destination->tag_runs[run].byte_count =
				source->tag_runs[run].byte_count;
			destination->tag_runs[run].source_identity =
				source->tag_runs[run].source_identity;
		}
	}
	return KIKI_STATUS_OK;
#endif
}

int32_t KIKI_CALL kiki_runtime_get_switch_translation_diagnostics(
	const kiki_runtime_t *runtime,
	kiki_runtime_switch_translation_diagnostics_t *diagnostics)
{
	if (!runtime || !diagnostics ||
	    diagnostics->struct_size < sizeof(*diagnostics))
		return KIKI_STATUS_INVALID_ARGUMENT;
#ifdef KIKI_MACHINE_ONLY
	return KIKI_STATUS_UNSUPPORTED_GUEST;
#else
	kiki_runtime_t *mutable_runtime = (kiki_runtime_t *)runtime;
	int lease_started;
	int32_t query_status = runtime_begin_execution_query(
		mutable_runtime, &lease_started);
	if (query_status != KIKI_STATUS_OK)
		return query_status;
	arm32_linux_switch_translation_diagnostics_t observed;
	if (arm32_linux_switch_translation_diagnostics(
	        &runtime->linux, &observed) != 0) {
		runtime_end_execution_query(mutable_runtime, lease_started);
		return KIKI_STATUS_INVALID_STATE;
	}
	runtime_end_execution_query(mutable_runtime, lease_started);

	uint32_t struct_size = diagnostics->struct_size;
	memset(diagnostics, 0, sizeof(*diagnostics));
	diagnostics->struct_size = struct_size;
	diagnostics->diagnostics_version =
		KIKI_SWITCH_TRANSLATION_DIAGNOSTICS_VERSION;
	diagnostics->entry_capacity = KIKI_SWITCH_TRANSLATION_CAPACITY;
	diagnostics->entry_count = observed.entry_count;
	diagnostics->tracing_enabled = observed.tracing_enabled;
	diagnostics->translate_address = observed.translate_address;
	diagnostics->channel_state_base = observed.channel_state_base;
	diagnostics->channel_state_stride = observed.channel_state_stride;
	diagnostics->channel_state_bytes = observed.channel_state_bytes;
	diagnostics->total_calls = observed.total_calls;
	diagnostics->overwritten_calls = observed.overwritten_calls;
	for (uint32_t index = 0; index < observed.entry_count; index++) {
		const arm32_linux_switch_translation_entry_t *source =
			&observed.entries[index];
		kiki_runtime_switch_translation_entry_t *destination =
			&diagnostics->entries[index];
		destination->struct_size = sizeof(*destination);
		destination->tid = source->tid;
		destination->channel = source->channel;
		destination->source_address = source->source_address;
		destination->previous_address = source->previous_address;
		destination->link_register = source->link_register;
		destination->source_valid = source->source_valid;
		destination->previous_valid = source->previous_valid;
		destination->sequence = source->sequence;
		destination->uptime_us = source->uptime_us;
		memcpy(destination->source, source->source,
		       sizeof(destination->source));
		memcpy(destination->previous, source->previous,
		       sizeof(destination->previous));
	}
	return KIKI_STATUS_OK;
#endif
}

int32_t KIKI_CALL kiki_runtime_get_switch_event_diagnostics(
	const kiki_runtime_t *runtime,
	kiki_runtime_switch_event_diagnostics_t *diagnostics)
{
	if (!runtime || !diagnostics ||
	    diagnostics->struct_size < sizeof(*diagnostics))
		return KIKI_STATUS_INVALID_ARGUMENT;
#ifdef KIKI_MACHINE_ONLY
	return KIKI_STATUS_UNSUPPORTED_GUEST;
#else
	kiki_runtime_t *mutable_runtime = (kiki_runtime_t *)runtime;
	int lease_started;
	int32_t query_status = runtime_begin_execution_query(
		mutable_runtime, &lease_started);
	if (query_status != KIKI_STATUS_OK)
		return query_status;
	arm32_linux_switch_event_diagnostics_t observed;
	if (arm32_linux_switch_event_diagnostics(
	        &runtime->linux, &observed) != 0) {
		runtime_end_execution_query(mutable_runtime, lease_started);
		return KIKI_STATUS_INVALID_STATE;
	}
	runtime_end_execution_query(mutable_runtime, lease_started);

	uint32_t struct_size = diagnostics->struct_size;
	memset(diagnostics, 0, sizeof(*diagnostics));
	diagnostics->struct_size = struct_size;
	diagnostics->diagnostics_version = KIKI_SWITCH_EVENT_DIAGNOSTICS_VERSION;
	diagnostics->entry_capacity = KIKI_SWITCH_EVENT_CAPACITY;
	diagnostics->entry_count = observed.entry_count;
	diagnostics->tracing_enabled = observed.tracing_enabled;
	diagnostics->enqueue_address = observed.enqueue_address;
	diagnostics->dispatch_address = observed.dispatch_address;
	diagnostics->schedule_address = observed.schedule_address;
	diagnostics->total_events = observed.total_events;
	diagnostics->overwritten_events = observed.overwritten_events;
	for (uint32_t index = 0; index < observed.entry_count; index++) {
		const arm32_linux_switch_event_entry_t *source =
			&observed.entries[index];
		kiki_runtime_switch_event_entry_t *destination =
			&diagnostics->entries[index];
		destination->struct_size = sizeof(*destination);
		destination->tid = source->tid;
		destination->kind = source->kind;
		destination->instruction_address = source->instruction_address;
		destination->entry_address = source->entry_address;
		destination->runtime_switch_id = source->runtime_switch_id;
		destination->edge_count = source->edge_count;
		destination->reconstructed_state = source->reconstructed_state;
		destination->entry_state = source->entry_state;
		destination->entry_state_valid = source->entry_state_valid;
		destination->link_register = source->link_register;
		destination->event_id = source->event_id;
		destination->handler_address = source->handler_address;
		destination->handler_flags = source->handler_flags;
		destination->sequence = source->sequence;
		destination->uptime_us = source->uptime_us;
	}
	return KIKI_STATUS_OK;
#endif
}

int32_t KIKI_CALL kiki_runtime_get_ball_device_event_diagnostics(
	const kiki_runtime_t *runtime,
	kiki_runtime_ball_device_event_diagnostics_t *diagnostics)
{
	if (!runtime || !diagnostics ||
	    diagnostics->struct_size < sizeof(*diagnostics))
		return KIKI_STATUS_INVALID_ARGUMENT;
#ifdef KIKI_MACHINE_ONLY
	return KIKI_STATUS_UNSUPPORTED_GUEST;
#else
	kiki_runtime_t *mutable_runtime = (kiki_runtime_t *)runtime;
	int lease_started;
	int32_t query_status = runtime_begin_execution_query(
		mutable_runtime, &lease_started);
	if (query_status != KIKI_STATUS_OK)
		return query_status;
	arm32_linux_ball_device_event_diagnostics_t observed;
	if (arm32_linux_ball_device_event_diagnostics(
	        &runtime->linux, &observed) != 0) {
		runtime_end_execution_query(mutable_runtime, lease_started);
		return KIKI_STATUS_INVALID_STATE;
	}
	runtime_end_execution_query(mutable_runtime, lease_started);

	uint32_t struct_size = diagnostics->struct_size;
	memset(diagnostics, 0, sizeof(*diagnostics));
	diagnostics->struct_size = struct_size;
	diagnostics->diagnostics_version =
		KIKI_BALL_DEVICE_EVENT_DIAGNOSTICS_VERSION;
	diagnostics->entry_capacity = KIKI_BALL_DEVICE_EVENT_CAPACITY;
	diagnostics->entry_count = observed.entry_count;
	diagnostics->tracing_enabled = observed.tracing_enabled;
	diagnostics->update_address = observed.update_address;
	diagnostics->increment_address = observed.increment_address;
	diagnostics->decrement_address = observed.decrement_address;
	diagnostics->total_events = observed.total_events;
	diagnostics->overwritten_events = observed.overwritten_events;
	for (uint32_t index = 0; index < observed.entry_count; index++) {
		const arm32_linux_ball_device_event_entry_t *source =
			&observed.entries[index];
		kiki_runtime_ball_device_event_entry_t *destination =
			&diagnostics->entries[index];
		destination->struct_size = sizeof(*destination);
		destination->tid = source->tid;
		destination->kind = source->kind;
		destination->instruction_address = source->instruction_address;
		destination->link_register = source->link_register;
		destination->device_index = source->device_index;
		destination->switch_id = source->switch_id;
		destination->switch_state = source->switch_state;
		destination->object_address = source->object_address;
		destination->callback_address = source->callback_address;
		destination->event_code = source->event_code;
		destination->count_before = source->count_before;
		destination->count_after = source->count_after;
		destination->count_valid = source->count_valid;
		destination->sequence = source->sequence;
		destination->uptime_us = source->uptime_us;
	}
	return KIKI_STATUS_OK;
#endif
}

int32_t KIKI_CALL kiki_runtime_set_switch_translation_tracing(
	kiki_runtime_t *runtime, int32_t enabled)
{
	if (!runtime || (enabled != 0 && enabled != 1))
		return KIKI_STATUS_INVALID_ARGUMENT;
#ifdef KIKI_MACHINE_ONLY
	return KIKI_STATUS_UNSUPPORTED_GUEST;
#else
	int lease_started;
	int32_t query_status = runtime_begin_execution_query(
		runtime, &lease_started);
	if (query_status != KIKI_STATUS_OK)
		return query_status;
	int result = arm32_linux_set_switch_translation_tracing(
		&runtime->linux, enabled);
	runtime_end_execution_query(runtime, lease_started);
	return result == 0 ? KIKI_STATUS_OK : KIKI_STATUS_INTERNAL_ERROR;
#endif
}

#ifndef KIKI_MACHINE_ONLY
typedef struct {
	const machine_start_diag_profile_t *profile;
	kiki_runtime_start_diagnostics_t *diagnostics;
} runtime_start_diagnostics_context_t;

static int runtime_start_diagnostics_snapshot(
	void *snapshot_user, arm32_linux_snapshot_read_fn read_memory,
	void *read_user)
{
	runtime_start_diagnostics_context_t *context =
		(runtime_start_diagnostics_context_t *)snapshot_user;
	return kiki_start_diagnostics_snapshot(
		context->profile, read_memory, read_user, context->diagnostics);
}
#endif

int32_t KIKI_CALL kiki_runtime_get_start_diagnostics(
	const kiki_runtime_t *runtime,
	kiki_runtime_start_diagnostics_t *diagnostics)
{
	if (!runtime || !diagnostics ||
	    diagnostics->struct_size < sizeof(*diagnostics))
		return KIKI_STATUS_INVALID_ARGUMENT;
	kiki_runtime_t *mutable_runtime = (kiki_runtime_t *)runtime;
	int lease_started;
	int32_t query_status = runtime_begin_execution_query(
		mutable_runtime, &lease_started);
	if (query_status != KIKI_STATUS_OK)
		return query_status;
	const machine_start_diag_profile_t *profile =
		runtime->profile ? runtime->profile->start_diag : NULL;
#ifndef KIKI_MACHINE_ONLY
	machine_start_diag_profile_t resolved_profile;
	if (profile && profile->verified && !runtime->machine) {
		if (kiki_start_diagnostics_resolve_profile(
		        profile, runtime->platform, runtime->image.load_bias,
		        &resolved_profile) != 0) {
			runtime_end_execution_query(mutable_runtime, lease_started);
			return KIKI_STATUS_UNSUPPORTED_GUEST;
		}
		profile = &resolved_profile;
	}
#endif
	int snapshot_result;
	if (!profile || !profile->verified) {
		snapshot_result = kiki_start_diagnostics_snapshot(
			profile, NULL, NULL, diagnostics);
#ifdef KIKI_MACHINE_ONLY
	} else {
		snapshot_result = runtime->machine->start_diagnostics(
			mutable_runtime, profile, diagnostics);
	}
#else
	} else if (runtime->machine) {
		snapshot_result = runtime->machine->start_diagnostics(
			mutable_runtime, profile, diagnostics);
	} else {
		runtime_start_diagnostics_context_t context = {profile, diagnostics};
		snapshot_result = arm32_linux_guest_snapshot(
			&runtime->linux, runtime_start_diagnostics_snapshot, &context);
	}
#endif
	runtime_end_execution_query(mutable_runtime, lease_started);
	return snapshot_result == 0
		? KIKI_STATUS_OK : KIKI_STATUS_INTERNAL_ERROR;
}

typedef struct {
	const machine_event_queue_profile_t *profile;
	kiki_runtime_event_queue_diagnostics_t *diagnostics;
} runtime_event_queue_diagnostics_context_t;

_Static_assert(sizeof(kiki_runtime_startup_status_t) == 56 &&
    offsetof(kiki_runtime_startup_status_t, runtime_instance_id) == 16 &&
    offsetof(kiki_runtime_startup_status_t, reinitialization_generation) == 32,
    "startup status optional ABI layout");
#ifndef KIKI_MACHINE_ONLY
_Static_assert((int)KIKI_STARTUP_HOOK_FAILURE == (int)ARM32_STARTUP_HOOK_FAILURE &&
    (int)KIKI_STARTUP_RESTORE == (int)ARM32_STARTUP_RESTORE &&
    (int)KIKI_STARTUP_READ_FAILURE == (int)ARM32_STARTUP_READ_FAILURE,
    "startup hook event contract");
typedef struct { kiki_runtime_t *runtime; kiki_runtime_startup_status_t *status; } runtime_startup_context_t;
static int runtime_startup_snapshot(void *user, arm32_linux_snapshot_read_fn read, void *read_user)
{
    runtime_startup_context_t *context = user;
    kiki_runtime_t *runtime = context->runtime;
    /* BQL + execution quiescence are already held. Only this private observer
     * mutex is acquired; no recursive runtime/queue public API calls. */
    host_mutex_lock(&runtime->startup_mutex);
    kiki_startup_snapshot(&runtime->startup, &runtime->startup_profile,
        &runtime->startup_queue, read, read_user, context->status);
    host_mutex_unlock(&runtime->startup_mutex);
    return 0;
}
#endif

int32_t KIKI_CALL kiki_runtime_get_startup_status(const kiki_runtime_t *runtime,
    kiki_runtime_startup_status_t *status)
{
    if (!runtime || !status || status->struct_size < sizeof(*status)) return KIKI_STATUS_INVALID_ARGUMENT;
    uint32_t size = status->struct_size;
    memset(status, 0, sizeof(*status)); status->struct_size = size;
    status->status_version = KIKI_STARTUP_STATUS_VERSION;
    kiki_runtime_t *mutable_runtime = (kiki_runtime_t *)runtime;
    runtime_lock(mutable_runtime);
    status->runtime_instance_id = runtime->instance_id;
    status->session_generation = runtime->session_generation;
    kiki_runtime_state_t state = read_state_locked(runtime);
    runtime_unlock(mutable_runtime);
    if (state != KIKI_RUNTIME_RUNNING) {
        status->status = state == KIKI_RUNTIME_FAILED ? KIKI_STARTUP_UNKNOWN : KIKI_STARTUP_UNAVAILABLE;
        status->reason_flags = KIKI_STARTUP_REASON_NOT_RUNNING;
        host_mutex_lock(&mutable_runtime->startup_mutex);
        status->reinitialization_generation = runtime->startup.generation;
        host_mutex_unlock(&mutable_runtime->startup_mutex);
        return KIKI_STATUS_OK;
    }
    int lease_started = 0;
    int32_t query = runtime_begin_execution_query(mutable_runtime, &lease_started);
    if (query != KIKI_STATUS_OK) {
        status->status = KIKI_STARTUP_UNKNOWN; status->reason_flags = KIKI_STARTUP_REASON_NOT_RUNNING;
        return KIKI_STATUS_OK;
    }
    /* The initial state check was only a fast path. A lease can also admit
     * FAILED diagnostics; capture authoritative identity/state after acquiring
     * it, so stop/restart cannot pair new memory with the old session key. */
    runtime_lock(mutable_runtime);
    status->runtime_instance_id = runtime->instance_id;
    status->session_generation = runtime->session_generation;
    state = read_state_locked(runtime);
    runtime_unlock(mutable_runtime);
    if (state != KIKI_RUNTIME_RUNNING) {
        status->status = KIKI_STARTUP_UNKNOWN;
        status->reason_flags = KIKI_STARTUP_REASON_NOT_RUNNING;
        runtime_end_execution_query(mutable_runtime, lease_started);
        return KIKI_STATUS_OK;
    }
    host_mutex_lock(&mutable_runtime->startup_mutex);
    int supported = runtime->startup.supported;
    status->reason_flags = runtime->startup.reason;
    status->reinitialization_generation = runtime->startup.generation;
    host_mutex_unlock(&mutable_runtime->startup_mutex);
    if (supported) {
#ifdef KIKI_MACHINE_ONLY
		int result = runtime->machine->startup_status(mutable_runtime, status);
#else
        runtime_startup_context_t context = {mutable_runtime, status};
        int result =
            runtime->machine
            ? runtime->machine->startup_status(mutable_runtime, status)
            :
            arm32_linux_guest_snapshot(&runtime->linux, runtime_startup_snapshot, &context);
#endif
        if (result) {
            status->status = KIKI_STARTUP_UNKNOWN; status->reason_flags = KIKI_STARTUP_REASON_UNREADABLE;
        }
#ifndef KIKI_MACHINE_ONLY
        else if (!runtime->machine && status->status == KIKI_STARTUP_COMPLETE) {
            arm32_linux_disarm_boot_fast_forward(
                &mutable_runtime->linux, "startup_complete_polled");
        }
#endif
    } else status->status = status->reason_flags & (KIKI_STARTUP_REASON_HOOKS |
        KIKI_STARTUP_REASON_UNREADABLE | KIKI_STARTUP_REASON_LINEAGE | KIKI_STARTUP_REASON_RESTORED)
        ? KIKI_STARTUP_UNKNOWN : KIKI_STARTUP_UNAVAILABLE;
    /* Execution leases exclude teardown, not a concurrent fail-fast state
     * transition. The publication point must still describe a running epoch. */
    runtime_lock(mutable_runtime);
    if (read_state_locked(runtime) != KIKI_RUNTIME_RUNNING || runtime->session_generation != status->session_generation) {
        status->status = KIKI_STARTUP_UNKNOWN;
        status->reason_flags |= KIKI_STARTUP_REASON_NOT_RUNNING;
    }
    runtime_unlock(mutable_runtime);
    runtime_end_execution_query(mutable_runtime, lease_started);
    return KIKI_STATUS_OK;
}

#ifndef KIKI_MACHINE_ONLY
static int runtime_event_queue_diagnostics_snapshot(
	void *snapshot_user, arm32_linux_snapshot_read_fn read_memory,
	void *read_user)
{
	runtime_event_queue_diagnostics_context_t *context =
		(runtime_event_queue_diagnostics_context_t *)snapshot_user;
	return kiki_event_queue_diagnostics_snapshot(
		context->profile, read_memory, read_user, context->diagnostics);
}
#endif

int32_t KIKI_CALL kiki_runtime_get_event_queue_diagnostics(
	const kiki_runtime_t *runtime,
	kiki_runtime_event_queue_diagnostics_t *diagnostics)
{
	if (!runtime || !diagnostics ||
	    diagnostics->struct_size < sizeof(*diagnostics))
		return KIKI_STATUS_INVALID_ARGUMENT;
	kiki_runtime_t *mutable_runtime = (kiki_runtime_t *)runtime;
	int lease_started;
	int32_t query_status = runtime_begin_execution_query(
		mutable_runtime, &lease_started);
	if (query_status != KIKI_STATUS_OK)
		return query_status;
#ifdef KIKI_MACHINE_ONLY
	int snapshot_result = kiki_event_queue_diagnostics_snapshot(NULL, NULL, NULL, diagnostics);
#else
	const machine_event_queue_profile_t *profile =
		runtime->profile ? runtime->profile->event_queue : NULL;
	/* The v9 event queue structure represents only 32-bit addresses. */
	if (runtime->machine) profile = NULL;
	machine_event_queue_profile_t resolved_profile;
	if (profile && profile->verified) {
		if (kiki_event_queue_diagnostics_resolve_profile(
		        profile, runtime->platform, runtime->image.load_bias,
		        &resolved_profile) != 0) {
			runtime_end_execution_query(mutable_runtime, lease_started);
			return KIKI_STATUS_UNSUPPORTED_GUEST;
		}
		profile = &resolved_profile;
	}
	int snapshot_result;
	if (!profile || !profile->verified) {
		snapshot_result = kiki_event_queue_diagnostics_snapshot(
			profile, NULL, NULL, diagnostics);
	} else {
		runtime_event_queue_diagnostics_context_t context = {
			.profile = profile,
			.diagnostics = diagnostics,
		};
		snapshot_result = arm32_linux_guest_snapshot(
			&runtime->linux, runtime_event_queue_diagnostics_snapshot,
			&context);
	}
#endif
	runtime_end_execution_query(mutable_runtime, lease_started);
	return snapshot_result == 0
		? KIKI_STATUS_OK : KIKI_STATUS_INTERNAL_ERROR;
}

#ifndef KIKI_MACHINE_ONLY
typedef struct {
	const machine_profile_probe_profile_t *profile;
	kiki_runtime_profile_probe_diagnostics_t *diagnostics;
} runtime_profile_probe_context_t;

static int runtime_profile_probe_snapshot(
	void *snapshot_user, arm32_linux_snapshot_read_fn read_memory,
	void *read_user)
{
	runtime_profile_probe_context_t *context =
		(runtime_profile_probe_context_t *)snapshot_user;
	return kiki_profile_probes_snapshot(
		context->profile, read_memory, read_user, context->diagnostics);
}
#endif

int32_t KIKI_CALL kiki_runtime_get_profile_probes(
	const kiki_runtime_t *runtime,
	kiki_runtime_profile_probe_diagnostics_t *diagnostics)
{
	if (!runtime || !diagnostics ||
	    diagnostics->struct_size < sizeof(*diagnostics))
		return KIKI_STATUS_INVALID_ARGUMENT;
	kiki_runtime_t *mutable_runtime = (kiki_runtime_t *)runtime;
	int lease_started;
	int32_t query_status = runtime_begin_execution_query(
		mutable_runtime, &lease_started);
	if (query_status != KIKI_STATUS_OK)
		return query_status;
#ifdef KIKI_MACHINE_ONLY
	int snapshot_result = kiki_profile_probes_snapshot(NULL, NULL, NULL, diagnostics);
#else
	const machine_profile_probe_profile_t *profile =
		shim_machine_profile_has_profile_probes(runtime->profile)
			? runtime->profile->profile_probes : NULL;
	machine_profile_probe_profile_t resolved_profile;
	machine_profile_probe_t resolved_probes[KIKI_PROFILE_PROBE_CAPACITY];
	if (profile && profile->verified) {
		if (kiki_profile_probes_resolve_profile(
		        profile, runtime->platform, runtime->image.load_bias,
		        &resolved_profile, resolved_probes,
		        KIKI_PROFILE_PROBE_CAPACITY) != 0) {
			runtime_end_execution_query(mutable_runtime, lease_started);
			return KIKI_STATUS_UNSUPPORTED_GUEST;
		}
		profile = &resolved_profile;
	}
	int snapshot_result;
	if (!profile || !profile->verified) {
		snapshot_result = kiki_profile_probes_snapshot(
			profile, NULL, NULL, diagnostics);
	} else {
		runtime_profile_probe_context_t context = {
			.profile = profile,
			.diagnostics = diagnostics,
		};
		snapshot_result = arm32_linux_guest_snapshot(
			&runtime->linux, runtime_profile_probe_snapshot, &context);
	}
#endif
	runtime_end_execution_query(mutable_runtime, lease_started);
	return snapshot_result == 0
		? KIKI_STATUS_OK : KIKI_STATUS_INTERNAL_ERROR;
}

int32_t KIKI_CALL kiki_runtime_get_guest_trace_diagnostics(
	const kiki_runtime_t *runtime,
	kiki_runtime_guest_trace_diagnostics_t *diagnostics)
{
	if (!runtime || !diagnostics ||
	    diagnostics->struct_size < sizeof(*diagnostics))
		return KIKI_STATUS_INVALID_ARGUMENT;
#ifdef KIKI_MACHINE_ONLY
	return KIKI_STATUS_UNSUPPORTED_GUEST;
#else
	kiki_runtime_t *mutable_runtime = (kiki_runtime_t *)runtime;
	int lease_started;
	int32_t query_status = runtime_begin_execution_query(
		mutable_runtime, &lease_started);
	if (query_status != KIKI_STATUS_OK)
		return query_status;

	arm32_linux_guest_trace_diagnostics_t observed;
	if (arm32_linux_guest_trace_diagnostics(
	        &runtime->linux, &observed) != 0) {
		runtime_end_execution_query(mutable_runtime, lease_started);
		return KIKI_STATUS_INVALID_STATE;
	}
	runtime_end_execution_query(mutable_runtime, lease_started);

	uint32_t struct_size = diagnostics->struct_size;
	memset(diagnostics, 0, sizeof(*diagnostics));
	diagnostics->struct_size = struct_size;
	diagnostics->diagnostics_version =
		KIKI_GUEST_TRACE_DIAGNOSTICS_VERSION;
	diagnostics->point_capacity = KIKI_GUEST_TRACE_POINT_CAPACITY;
	diagnostics->entry_capacity = KIKI_GUEST_TRACE_EVENT_CAPACITY;
	diagnostics->tracing_enabled = observed.tracing_enabled;
	diagnostics->entry_count = observed.entry_count;
	diagnostics->total_events = observed.total_events;
	diagnostics->overwritten_events = observed.overwritten_events;
	if (runtime_has_guest_trace_profile(runtime)) {
		const machine_guest_trace_profile_t *profile =
			runtime->profile->guest_trace;
		diagnostics->profile_verified = 1;
		diagnostics->point_count = (uint32_t)profile->point_count;
		for (size_t index = 0; index < profile->point_count; index++) {
			const machine_guest_trace_point_t *source =
				&profile->points[index];
			kiki_guest_trace_point_t *destination =
				&diagnostics->points[index];
			destination->struct_size = sizeof(*destination);
			destination->point_index = (uint32_t)index;
			uint32_t resolved_address;
			if (kiki_runtime_profile_resolve_arm32_rva(
				runtime->platform, runtime->image.load_bias,
				source->address, &resolved_address) != 0)
				return KIKI_STATUS_UNSUPPORTED_GUEST;
			destination->address = resolved_address;
			destination->tag_bytes = (uint32_t)strlen(source->tag);
			destination->hit_count = observed.point_hits[index];
			memcpy(destination->tag_utf8, source->tag,
			       destination->tag_bytes + 1u);
		}
	}
	uint32_t entry_count = observed.entry_count;
	if (entry_count > KIKI_GUEST_TRACE_EVENT_CAPACITY)
		entry_count = KIKI_GUEST_TRACE_EVENT_CAPACITY;
	for (uint32_t index = 0; index < entry_count; index++) {
		const arm32_linux_guest_trace_entry_t *source =
			&observed.entries[index];
		kiki_guest_trace_entry_t *destination =
			&diagnostics->entries[index];
		destination->struct_size = sizeof(*destination);
		destination->point_index = source->point_index;
		destination->sequence = source->sequence;
		destination->uptime_us = source->uptime_us;
		destination->tid = source->tid;
		destination->instruction_address = source->instruction_address;
		destination->link_register = source->link_register;
		memcpy(destination->registers, source->registers,
		       sizeof(destination->registers));
	}
	return KIKI_STATUS_OK;
#endif
}

int32_t KIKI_CALL kiki_runtime_debug_rescan_ball_device(
	kiki_runtime_t *runtime, uint32_t device_index)
{
	if (!runtime)
		return KIKI_STATUS_INVALID_ARGUMENT;
#ifdef KIKI_MACHINE_ONLY
	return KIKI_STATUS_UNSUPPORTED_GUEST;
#else
	int lease_started;
	int32_t query_status = runtime_begin_execution_query(
		runtime, &lease_started);
	if (query_status != KIKI_STATUS_OK)
		return query_status;
	const machine_start_diag_profile_t *profile =
		runtime->profile ? runtime->profile->start_diag : NULL;
	const machine_frame_timer_profile_t *frame_timer =
		runtime->profile ? runtime->profile->frame_timer : NULL;
	uint32_t device_tick_address = 0;
	uint32_t frame_callback_address = 0;
	if (!profile || !profile->verified || !profile->device_tick_va ||
	    kiki_runtime_profile_resolve_arm32_rva(
	        runtime->platform, runtime->image.load_bias,
	        profile->device_tick_va, &device_tick_address) != 0 ||
	    device_index < profile->device_first ||
	    device_index > profile->device_last ||
	    !frame_timer || !frame_timer->verified ||
	    !frame_timer->callback_va ||
	    kiki_runtime_profile_resolve_arm32_rva(
	        runtime->platform, runtime->image.load_bias,
	        frame_timer->callback_va, &frame_callback_address) != 0) {
		runtime_end_execution_query(runtime, lease_started);
		return KIKI_STATUS_UNSUPPORTED_GUEST;
	}
	int request_result = arm32_linux_debug_request_guest_call(
		&runtime->linux, device_tick_address, device_index);
	runtime_end_execution_query(runtime, lease_started);
	if (request_result == -2)
		return KIKI_STATUS_INVALID_STATE;
	return request_result == 0
		? KIKI_STATUS_OK : KIKI_STATUS_INTERNAL_ERROR;
#endif
}

#ifndef KIKI_MACHINE_ONLY
typedef struct {
	const machine_start_diag_profile_t *profile;
	uint32_t device_index;
	uint8_t ball_count;
	uint8_t previous_count;
} runtime_device_count_mutation_context_t;

static int runtime_device_count_mutation(
	void *mutation_user, arm32_linux_snapshot_read_fn read_memory,
	arm32_linux_mutation_write_fn write_memory, void *memory_user)
{
	runtime_device_count_mutation_context_t *context =
		(runtime_device_count_mutation_context_t *)mutation_user;
	return kiki_start_diagnostics_set_device_count(
		context->profile, read_memory, write_memory, memory_user,
		context->device_index, context->ball_count,
		&context->previous_count);
}
#endif

int32_t KIKI_CALL kiki_runtime_debug_set_ball_device_count(
	kiki_runtime_t *runtime, uint32_t device_index, uint32_t ball_count,
	uint32_t *previous_count)
{
	if (!runtime || !previous_count || ball_count > UINT8_MAX)
		return KIKI_STATUS_INVALID_ARGUMENT;
#ifdef KIKI_MACHINE_ONLY
	return KIKI_STATUS_UNSUPPORTED_GUEST;
#else
	int lease_started;
	int32_t query_status = runtime_begin_execution_query(
		runtime, &lease_started);
	if (query_status != KIKI_STATUS_OK)
		return query_status;
	const machine_start_diag_profile_t *profile =
		runtime->profile ? runtime->profile->start_diag : NULL;
	if (!profile || !profile->verified) {
		runtime_end_execution_query(runtime, lease_started);
		return KIKI_STATUS_UNSUPPORTED_GUEST;
	}
	machine_start_diag_profile_t resolved_profile;
	if (kiki_start_diagnostics_resolve_profile(
	        profile, runtime->platform, runtime->image.load_bias,
	        &resolved_profile) != 0) {
		runtime_end_execution_query(runtime, lease_started);
		return KIKI_STATUS_UNSUPPORTED_GUEST;
	}
	runtime_device_count_mutation_context_t context = {
		.profile = &resolved_profile,
		.device_index = device_index,
		.ball_count = (uint8_t)ball_count,
		.previous_count = 0,
	};
	int mutation_result = arm32_linux_guest_mutation(
		&runtime->linux, runtime_device_count_mutation, &context);
	runtime_end_execution_query(runtime, lease_started);
	if (mutation_result != 0)
		return KIKI_STATUS_INVALID_ARGUMENT;
	*previous_count = context.previous_count;
	return KIKI_STATUS_OK;
#endif
}

int32_t KIKI_CALL kiki_runtime_read_bridge_lighting(
	kiki_runtime_t *runtime, kiki_bridge_lighting_t *lighting)
{
	if (!runtime || !lighting || lighting->struct_size < sizeof(*lighting))
		return KIKI_STATUS_INVALID_ARGUMENT;
	int lease_started;
	int32_t status = runtime_begin_execution_query(runtime, &lease_started);
	if (status != KIKI_STATUS_OK)
		return status;
	if (!lease_started)
		return KIKI_STATUS_INVALID_STATE;
#ifdef KIKI_MACHINE_ONLY
	status = runtime->machine->read_bridge(runtime, lighting);
	runtime_end_execution_query(runtime, lease_started);
	return status;
#else
	uint32_t model = kiki_bridge_lighting_model(runtime->profile);
	uint64_t sample_ns = 0;
	nodebus_bridge_lamp_t bridge;
	if (model == KIKI_BRIDGE_LIGHTING_SPIKE2_050) {
		runtime_begin_device_access(runtime);
		int result = arm32_linux_bridge_lighting_snapshot(
			&runtime->linux, &bridge, &sample_ns);
		runtime_end_device_access(runtime);
		if (result != 0)
			status = KIKI_STATUS_INVALID_STATE;
	}
	else if (runtime->machine) {
		status = runtime->machine->read_bridge(runtime, lighting);
	}
	else {
		status = KIKI_STATUS_UNSUPPORTED_GUEST;
	}
	runtime_end_execution_query(runtime, lease_started);
	if (status != KIKI_STATUS_OK)
		return status;
	if (model == KIKI_BRIDGE_LIGHTING_SPIKE2_050)
		kiki_bridge_lighting_sample_spike2(bridge, sample_ns, lighting);
	return KIKI_STATUS_OK;
#endif
}

int32_t KIKI_CALL kiki_runtime_read_bridge_lcd_backlight(
	kiki_runtime_t *runtime, kiki_bridge_lcd_backlight_t *lighting)
{
	if (!runtime || !lighting || lighting->struct_size < sizeof(*lighting))
		return KIKI_STATUS_INVALID_ARGUMENT;
	int lease_started;
	int32_t status = runtime_begin_execution_query(runtime, &lease_started);
	if (status != KIKI_STATUS_OK) return status;
	if (!lease_started) return KIKI_STATUS_INVALID_STATE;
	status = runtime->machine ? runtime->machine->read_lcd(runtime, lighting)
	                          : KIKI_STATUS_UNSUPPORTED_GUEST;
	runtime_end_execution_query(runtime, lease_started);
	return status;
}

int32_t KIKI_CALL kiki_runtime_read_bridge_strip(
	kiki_runtime_t *runtime, uint32_t chain, uint16_t *channels, size_t capacity,
	kiki_bridge_strip_t *strip)
{
	if (!runtime || !strip || strip->struct_size < sizeof(*strip) ||
	    chain >= KIKI_BRIDGE_STRIP_CHAINS || (capacity && !channels))
		return KIKI_STATUS_INVALID_ARGUMENT;
	int lease_started;
	int32_t status = runtime_begin_execution_query(runtime, &lease_started);
	if (status != KIKI_STATUS_OK) return status;
	if (!lease_started) return KIKI_STATUS_INVALID_STATE;
	status = runtime->machine ? runtime->machine->read_strip(runtime, chain, channels, capacity, strip)
	                          : KIKI_STATUS_UNSUPPORTED_GUEST;
	runtime_end_execution_query(runtime, lease_started);
	return status;
}

size_t KIKI_CALL kiki_runtime_poll_outputs(
	kiki_runtime_t *runtime, kiki_output_event_t *events, size_t capacity)
{
	if (!runtime)
		return 0;
	/* The serialized tick borrows the kernel's UART lock. Keep that kernel
	 * alive while stop drains concurrent execution queries, just as the
	 * UART diagnostic getters do. The ring can still be drained after stop. */
	int lease_started = 0;
	(void)runtime_begin_execution_query(runtime, &lease_started);
	runtime_begin_device_access(runtime);
#ifndef KIKI_MACHINE_ONLY
	/* Advances any in-progress Spike 2 motor slot (e.g. Black Knight: Sword
	 * of Rage LE's flail) by real elapsed time and fires motor_event for any
	 * that moved. This is what lets a mech keep visibly moving between the
	 * game's own Status polls -- some titles poll only once per Home/Away
	 * (spike2_uart.h's motor-block note), matching how a real DC motor needs
	 * no further commands to keep running. Called every host poll (host
	 * adapters call kiki_runtime_poll_outputs roughly once per frame), so a
	 * no-op here (no configured motor slots) is cheap. */
	if (lease_started && !arm32_linux_tick_spike2_devices(&runtime->linux))
		(void)kiki_runtime_spike2_service_driver_feedback(
			&runtime->driver_feedback);
#endif
	size_t count = kiki_output_ring_poll(
		&runtime->outputs, events, capacity);
	runtime_end_device_access(runtime);
	runtime_end_execution_query(runtime, lease_started);
	return count;
}

int32_t KIKI_CALL kiki_runtime_read_output_levels(
	kiki_runtime_t *runtime, uint64_t after_sequence,
	uint8_t *lamps, size_t lamp_capacity,
	uint8_t *gi, size_t gi_capacity,
	kiki_output_levels_t *levels)
{
	if (!runtime || !levels ||
	    levels->struct_size < sizeof(*levels))
		return KIKI_STATUS_INVALID_ARGUMENT;
	runtime_begin_device_access(runtime);
	if (runtime->output_sink.output_ring == &runtime->outputs)
		kiki_output_levels_reader_sample(&runtime->output_levels_reader,
			nodebus_output_read_levels, &runtime->output_sink, runtime_device_now_ms(runtime), after_sequence,
			lamps, lamp_capacity, gi, gi_capacity, levels);
	else
		kiki_output_levels_reader_read(&runtime->output_levels_reader,
			&runtime->outputs, runtime_device_now_ms(runtime), after_sequence,
			lamps, lamp_capacity, gi, gi_capacity, levels);
	runtime_end_device_access(runtime);
	return KIKI_STATUS_OK;
}

static kiki_coil_expiry_t *runtime_coil_expiry(
	kiki_runtime_t *runtime, uint32_t manual_id)
{
	kiki_coil_expiry_t *empty = NULL;
	for (size_t index = 0; index < KIKI_COIL_EXPIRY_CAPACITY; ++index) {
		kiki_coil_expiry_t *expiry = &runtime->coil_expiries[index];
		if (expiry->occupied && expiry->manual_id == manual_id)
			return expiry;
		if (!expiry->occupied && !empty)
			empty = expiry;
	}
	if (empty) {
		empty->occupied = 1;
		empty->manual_id = manual_id;
	}
	return empty;
}

int32_t KIKI_CALL kiki_runtime_read_switch_rule(
	kiki_runtime_t *runtime, uint32_t switch_id, uint32_t driver_id, uint32_t *armed)
{
	if (!runtime || !armed) return KIKI_STATUS_INVALID_ARGUMENT;
	if (!runtime->profile || kiki_runtime_state(runtime) != KIKI_RUNTIME_RUNNING)
		return KIKI_STATUS_INVALID_STATE;
	char switch_name[16], driver_name[16];
	snprintf(switch_name, sizeof(switch_name), "%u", switch_id);
	snprintf(driver_name, sizeof(driver_name), "%u", driver_id);
	const machine_switch_t *sw = machine_switch_lookup_by_manual_id(runtime->profile, switch_name);
	const machine_driver_t *driver = NULL;
	if (runtime->profile->drivers) {
		for (size_t driver_index = 0; driver_index < runtime->profile->driver_count; ++driver_index) {
			const machine_driver_t *candidate = &runtime->profile->drivers[driver_index];
			if (candidate->kind == MACHINE_DRIVER_COIL &&
			    candidate->manual_id &&
			    !strcmp(candidate->manual_id, driver_name)) {
				driver = candidate;
				break;
			}
		}
	}
	if (!sw || !driver || sw->channel != driver->slot)
		return KIKI_STATUS_NOT_IMPLEMENTED;
	runtime_begin_device_access(runtime);
	int result = nodebus_output_switch_rule(&runtime->output_sink, driver->slot,
		sw->bit_idx, driver->dr_idx, runtime_device_now_ms(runtime));
	runtime_end_device_access(runtime);
	if (result < 0) return KIKI_STATUS_NOT_IMPLEMENTED;
	*armed = (uint32_t)result;
	return KIKI_STATUS_OK;
}

int32_t KIKI_CALL kiki_runtime_set_paused(
	kiki_runtime_t *runtime, uint32_t paused)
{
	if (!runtime) return KIKI_STATUS_INVALID_ARGUMENT;
	if (kiki_runtime_state(runtime) != KIKI_RUNTIME_RUNNING)
		return KIKI_STATUS_INVALID_STATE;
	if (runtime->platform != KIKI_RUNTIME_PLATFORM_SPIKE2_ARMHF)
		return KIKI_STATUS_NOT_IMPLEMENTED;
#ifdef KIKI_MACHINE_ONLY
	return KIKI_STATUS_NOT_IMPLEMENTED;
#else
	return arm32_linux_set_paused(&runtime->linux, paused != 0u) == 0
		? KIKI_STATUS_OK : KIKI_STATUS_INVALID_STATE;
#endif
}

size_t KIKI_CALL kiki_runtime_poll_coils(
	kiki_runtime_t *runtime, kiki_coil_event_t *events, size_t capacity)
{
	if (!runtime || !events || capacity == 0)
		return 0;
	runtime_begin_device_access(runtime);
	/* Every returned event can generate one feedback record. Reserve before
	 * any ring is consumed; keep the scope through sequence/expiry publication.
	 * A blocked old input may still drain coils to free native service space. */
#ifndef KIKI_MACHINE_ONLY
	capacity = kiki_runtime_spike2_begin_coil_delivery(&runtime->driver_feedback, capacity);
#endif
	/* Reservation can wait behind another producer. Host pulse duration starts
	 * when this batch is delivered and tracks real host monotonic time, while
	 * simulated reflex polling runs on the unified device clock. */
	uint64_t device_now_ms = runtime_device_now_ms(runtime);
	uint64_t host_ms = host_now_ms();
	size_t count = nodebus_output_poll_reflex(
		&runtime->output_sink, events, capacity, device_now_ms);
	count += kiki_coil_ring_poll(
		&runtime->coil_outputs, events + count, capacity - count);
	for (size_t index = 0; index < count; ++index) {
		kiki_coil_event_t *event = &events[index];
		kiki_coil_expiry_t *expiry =
			runtime_coil_expiry(runtime, event->manual_id);
		if (expiry) {
			int was_armed = expiry->active && expiry->due_ms != 0;
			expiry->value = event->value;
			expiry->active = event->value != 0;
			expiry->due_ms = event->value && event->duration_ms
				? host_ms + event->duration_ms : 0;
			int is_armed = expiry->active && expiry->due_ms != 0;
			if (!was_armed && is_armed)
				++runtime->active_coil_expiry_count;
			else if (was_armed && !is_armed && runtime->active_coil_expiry_count)
				--runtime->active_coil_expiry_count;
		}
		event->sequence = runtime->next_coil_delivery_sequence++;
		nodebus_output_note_coil_delivery(&runtime->output_sink, event);
		/* Host-delivery trace pairing nodebus_output's "[coil_ring] push"
		 * lines: what the ring actually handed the polling host. */
		if (runtime->log_nodebus)
			runtime_shim_log_always(
				"[coil_ring] deliver manual=%u value=%u duration=%u",
				event->manual_id, event->value, event->duration_ms);
	}
	if (runtime->active_coil_expiry_count) {
		for (size_t index = 0;
		     index < KIKI_COIL_EXPIRY_CAPACITY && count < capacity;
		     ++index) {
			kiki_coil_expiry_t *expiry = &runtime->coil_expiries[index];
			if (!expiry->occupied || !expiry->active || !expiry->due_ms ||
			    host_ms < expiry->due_ms)
				continue;
			kiki_coil_event_t *event = &events[count++];
			event->struct_size = (uint32_t)sizeof(*event);
			event->manual_id = expiry->manual_id;
			event->value = 0;
			event->duration_ms = 0;
			event->sequence = runtime->next_coil_delivery_sequence++;
			expiry->value = 0;
			expiry->active = 0;
			expiry->due_ms = 0;
			if (runtime->active_coil_expiry_count)
				--runtime->active_coil_expiry_count;
			nodebus_output_note_coil_delivery(&runtime->output_sink, event);
			if (runtime->log_nodebus)
				runtime_shim_log_always(
					"[coil_ring] deliver-expiry manual=%u", event->manual_id);
		}
	}
#ifndef KIKI_MACHINE_ONLY
	kiki_runtime_spike2_end_coil_delivery(&runtime->driver_feedback);
#endif
	runtime_end_device_access(runtime);
	return count;
}

size_t KIKI_CALL kiki_runtime_poll_devbus(
	kiki_runtime_t *runtime, kiki_devbus_event_t *events, size_t capacity)
{
	if (!runtime)
		return 0;
	runtime_begin_device_access(runtime);
	size_t count = kiki_devbus_poll(runtime->devbus, events, capacity);
	runtime_end_device_access(runtime);
	return count;
}

static void runtime_fill_devbus_switch(
	const machine_switch_t *sw, int closed, uint64_t sequence,
	uint64_t timestamp_ns, kiki_devbus_event_t *event)
{
	memset(event, 0, sizeof(*event));
	event->struct_size = (uint32_t)sizeof(*event);
	event->event_version = KIKI_DEVBUS_VERSION;
	event->kind = KIKI_DEVBUS_SWITCH;
	event->slot = sw->channel;
	event->index = sw->bit_idx;
	event->state = closed != 0;
	event->logical = event->state;
	event->profiled = 1;
	event->sequence = sequence;
	event->timestamp_ns = timestamp_ns;
	snprintf(event->wire_label, sizeof(event->wire_label), "SW%u:%u",
		(unsigned)sw->channel, (unsigned)sw->bit_idx);
	snprintf(event->address, sizeof(event->address), "%s",
		sw->address ? sw->address : "");
	snprintf(event->manual_id, sizeof(event->manual_id), "%s",
		sw->manual_id ? sw->manual_id : "");
	snprintf(event->name, sizeof(event->name), "%s",
		sw->name ? sw->name : "");
	snprintf(event->source, sizeof(event->source), "snapshot");
}

static int runtime_switch_closed(
	const kiki_runtime_t *runtime, const machine_switch_t *sw)
{

	if (runtime->machine) {
		return runtime->machine->switch_closed(runtime, sw);
	}
#ifdef KIKI_MACHINE_ONLY
	return 0;
#else
	spike2_input_diagnostics_t diagnostics;
	return spike2_input_get_diagnostics_id(
		&runtime->inputs, sw->manual_id, &diagnostics) == 0
		? diagnostics.desired_closed != 0 : 0;
#endif
}

int32_t KIKI_CALL kiki_runtime_get_devbus_snapshot(
	const kiki_runtime_t *runtime, kiki_devbus_snapshot_t *snapshot,
	kiki_devbus_event_t *entries)
{
	if (!runtime || !snapshot ||
	    snapshot->struct_size < sizeof(*snapshot) ||
	    (snapshot->entry_capacity && !entries))
		return KIKI_STATUS_INVALID_ARGUMENT;
	kiki_runtime_t *mutable_runtime = (kiki_runtime_t *)runtime;
	runtime_begin_device_access(mutable_runtime);
	uint32_t capacity = snapshot->entry_capacity;
	uint64_t timestamp_ns = host_now_ns();
	uint64_t sequence = kiki_devbus_sequence(runtime->devbus);
	memset(snapshot, 0, sizeof(*snapshot));
	snapshot->struct_size = (uint32_t)sizeof(*snapshot);
	snapshot->snapshot_version = KIKI_DEVBUS_VERSION;
	snapshot->channel_count = KIKI_DEVBUS_CHANNEL_COUNT;
	snapshot->channel_bytes = KIKI_DEVBUS_CHANNEL_BYTES;
	snapshot->entry_capacity = capacity;
	snapshot->sequence = sequence;
	snapshot->timestamp_ns = timestamp_ns;
	snapshot->total_events = kiki_devbus_total_events(runtime->devbus);
	snapshot->dropped_events = kiki_devbus_dropped_events(runtime->devbus);
	memset(snapshot->channels, 0xff, sizeof(snapshot->channels));
	uint32_t authoritative_channels = runtime->machine
		? runtime->machine->switch_channels((kiki_runtime_t *)runtime, snapshot->channels)
		: 0;

	size_t switch_count = runtime->profile ? runtime->profile->switch_count : 0;
	size_t copied = 0;
	for (size_t item = 0; item < switch_count; ++item) {
		const machine_switch_t *sw = &runtime->profile->switches[item];
		int live_channel =
			runtime->machine &&
			sw->channel < KIKI_DEVBUS_CHANNEL_COUNT &&
			sw->bit_idx < KIKI_DEVBUS_CHANNEL_BYTES * 8u &&
			(authoritative_channels &
			 (UINT32_C(1) << sw->channel));
		int closed = live_channel &&
		             sw->bit_idx < KIKI_DEVBUS_CHANNEL_BYTES * 8u
			? (snapshot->channels[sw->channel][sw->bit_idx >> 3] &
			   (uint8_t)(1u << (sw->bit_idx & 7u))) == 0
			: runtime_switch_closed(runtime, sw);
		if (sw->channel < KIKI_DEVBUS_CHANNEL_COUNT &&
		    sw->bit_idx < KIKI_DEVBUS_CHANNEL_BYTES * 8u &&
		    !live_channel) {
			uint8_t *byte =
				&snapshot->channels[sw->channel][sw->bit_idx >> 3];
			uint8_t mask = (uint8_t)(1u << (sw->bit_idx & 7u));
			if (closed)
				*byte &= (uint8_t)~mask;
			else
				*byte |= mask;
		}
		if (copied < capacity)
			runtime_fill_devbus_switch(
				sw, closed, sequence, timestamp_ns, &entries[copied++]);
	}
	size_t output_total = 0;
	size_t output_capacity = copied < capacity ? capacity - copied : 0;
	size_t output_copied = kiki_devbus_snapshot_outputs(
		runtime->devbus,
		output_capacity ? entries + copied : NULL,
		output_capacity, &output_total);
	copied += output_copied;
	size_t total = switch_count + output_total;
	snapshot->entry_count = copied > UINT32_MAX ? UINT32_MAX : (uint32_t)copied;
	snapshot->total_entries = total > UINT32_MAX ? UINT32_MAX : (uint32_t)total;
	int32_t status = total > capacity
		? KIKI_STATUS_BUFFER_TOO_SMALL : KIKI_STATUS_OK;
	runtime_end_device_access(mutable_runtime);
	return status;
}

int32_t KIKI_CALL kiki_runtime_get_io_stats(
	const kiki_runtime_t *runtime, kiki_io_stats_t *stats)
{
	if (!runtime || !stats || stats->struct_size < sizeof(*stats))
		return KIKI_STATUS_INVALID_ARGUMENT;
	kiki_runtime_t *mutable_runtime = (kiki_runtime_t *)runtime;
	runtime_begin_device_access(mutable_runtime);
	stats->stats_version = KIKI_IO_STATS_VERSION;
	stats->pending_output_events = (uint32_t)kiki_output_ring_pending(
		&mutable_runtime->outputs);
	size_t pending_coils = kiki_coil_ring_pending(
		&mutable_runtime->coil_outputs) +
		nodebus_output_pending_reflex(&runtime->output_sink);
	stats->pending_coil_events = pending_coils > UINT32_MAX
		? UINT32_MAX : (uint32_t)pending_coils;
#ifdef KIKI_MACHINE_ONLY
	/* The provider has no ARMHF transition queue. */
	stats->dropped_input_transitions = 0;
#else
	stats->dropped_input_transitions =
		spike2_input_dropped_transitions(&runtime->inputs);
#endif
	stats->dropped_output_events = kiki_output_ring_dropped(
		&mutable_runtime->outputs);
	stats->dropped_lamp_events = kiki_output_ring_dropped_kind(
		&mutable_runtime->outputs, KIKI_OUTPUT_LAMP);
	stats->dropped_gi_events = kiki_output_ring_dropped_kind(
		&mutable_runtime->outputs, KIKI_OUTPUT_GI);
	stats->dropped_coil_events = kiki_coil_ring_dropped(
		&mutable_runtime->coil_outputs) +
		nodebus_output_dropped_reflex(&runtime->output_sink);
	runtime_end_device_access(mutable_runtime);
	return KIKI_STATUS_OK;
}

static size_t runtime_switch_ordinal(
	const kiki_runtime_t *runtime, const machine_switch_t *sw)
{
	if (!runtime || !runtime->profile || !runtime->profile->switches || !sw)
		return SIZE_MAX;
	size_t ordinal = (size_t)(sw - runtime->profile->switches);
	return ordinal < runtime->profile->switch_count ? ordinal : SIZE_MAX;
}

/* Host acceptance timestamps share the Nodebus run clock; they do not claim
 * when the guest consumed an edge. Recording needs no devbus subscriber. */
static void runtime_publish_switch_change(
	kiki_runtime_t *runtime, const machine_switch_t *sw, int closed)
{
	kiki_devbus_note_switch(runtime->devbus, sw, closed, "host_switch");
	if (sw && runtime->log_nodebus)
		kiki_switch_input_record_always(runtime->profile->platform, runtime->profile_id,
			sw->address, sw->manual_id, sw->name, sw->channel, sw->bit_idx, closed);
}

#ifndef KIKI_MACHINE_ONLY
void runtime_publish_spike2_switch_change(
	kiki_runtime_t *runtime, uint8_t channel, uint8_t bit_index, int closed,
	uint64_t now_ms)
{
	nodebus_output_observe_admitted_switch(
		&runtime->output_sink, channel, bit_index, closed, now_ms);
	const machine_switch_t *sw = machine_switch_lookup_by_channel_bit(
		runtime->profile, channel, bit_index);
	runtime_publish_switch_change(runtime, sw, closed);
	runtime_log_volume_switch(sw, closed, "host_switch");
	if (!sw && runtime->log_nodebus)
		kiki_switch_input_record_always(runtime->profile->platform, runtime->profile_id,
			NULL, NULL, NULL, channel, bit_index, closed);
}
#endif

static int32_t runtime_apply_switch_id(
	kiki_runtime_t *runtime, const char *manual_id_utf8, int32_t closed)
{

	if (runtime->machine) {
		return runtime->machine->set_switch(runtime, manual_id_utf8, closed);
	}
#ifdef KIKI_MACHINE_ONLY
	return KIKI_STATUS_UNSUPPORTED_GUEST;
#else
	runtime_begin_device_access(runtime);
	spike2_input_set_result_t result;
	int set_status = spike2_input_set_switch_id_with_result(
		&runtime->inputs, manual_id_utf8, closed != 0, &result);
	if (set_status != 0) {
		runtime_end_device_access(runtime);
		return set_status == SPIKE2_INPUT_RETRY ? KIKI_STATUS_INVALID_STATE : KIKI_STATUS_INVALID_ARGUMENT;
	}
	if (result.changed) {
		if (kiki_runtime_state(runtime) == KIKI_RUNTIME_RUNNING)
			atomic_store_explicit(
				&runtime->boot_ff_disarm_requested, 2, memory_order_seq_cst);
		runtime_publish_spike2_switch_change(
			runtime, result.channel, result.bit_index, closed != 0,
			runtime_device_now_ms(runtime));
	}
	runtime_end_device_access(runtime);
	return KIKI_STATUS_OK;
#endif
}

static int32_t runtime_apply_switch_numeric(
	kiki_runtime_t *runtime, uint32_t manual_id, int32_t closed)
{

	if (runtime->machine) {
		char manual_text[16];
		snprintf(manual_text, sizeof(manual_text), "%u", manual_id);
		return runtime_apply_switch_id(runtime, manual_text, closed);
	}
#ifdef KIKI_MACHINE_ONLY
	return KIKI_STATUS_UNSUPPORTED_GUEST;
#else
	runtime_begin_device_access(runtime);
	spike2_input_set_result_t result;
	int set_status = spike2_input_set_switch_with_result(
		&runtime->inputs, manual_id, closed != 0, &result);
	if (set_status != 0) {
		runtime_end_device_access(runtime);
		return set_status == SPIKE2_INPUT_RETRY ? KIKI_STATUS_INVALID_STATE : KIKI_STATUS_INVALID_ARGUMENT;
	}
	if (result.changed) {
		if (kiki_runtime_state(runtime) == KIKI_RUNTIME_RUNNING)
			atomic_store_explicit(
				&runtime->boot_ff_disarm_requested, 2, memory_order_seq_cst);
		runtime_publish_spike2_switch_change(
			runtime, result.channel, result.bit_index, closed != 0,
			runtime_device_now_ms(runtime));
	}
	runtime_end_device_access(runtime);
	return KIKI_STATUS_OK;
#endif
}

void runtime_format_encoded_manual_id(
	uint32_t manual_id, char *text, size_t capacity)
{
	if ((manual_id & UINT32_C(0x80000000)) != 0)
		snprintf(text, capacity, "C%u",
			(unsigned)(manual_id & UINT32_C(0x7fffffff)));
	else
		snprintf(text, capacity, "%u", (unsigned)manual_id);
}

static int runtime_control_tracking_enabled(const kiki_runtime_t *runtime)
{
	return runtime && runtime->control_port && runtime->profile &&
		runtime->profile->switch_count <= KIKI_CONTROL_SWITCH_CAPACITY;
}

static void runtime_record_embedder_switch(
	kiki_runtime_t *runtime, size_t ordinal, int32_t closed, uint64_t generation)
{
	if (ordinal >= KIKI_CONTROL_SWITCH_CAPACITY)
		return;
	atomic_store_explicit(
		&runtime->control_switches[ordinal].embedder_closed,
		closed != 0, memory_order_relaxed);
	atomic_store_explicit(
		&runtime->control_switches[ordinal].embedder_generation,
		generation, memory_order_release);
}

static int32_t runtime_embedder_set_switch_id(
	kiki_runtime_t *runtime, const char *manual_id_utf8, int32_t closed)
{
	const machine_switch_t *sw = machine_switch_lookup_by_manual_id(
		runtime->profile, manual_id_utf8);
	size_t ordinal = runtime_switch_ordinal(runtime, sw);
	if (ordinal == SIZE_MAX)
		return KIKI_STATUS_INVALID_ARGUMENT;
	if (!runtime_control_tracking_enabled(runtime))
		return runtime_apply_switch_id(runtime, manual_id_utf8, closed);

	atomic_fetch_add_explicit(
		&runtime->active_embedder_setters, 1u, memory_order_acq_rel);
	unsigned owner = atomic_load_explicit(
		&runtime->switch_input_owner, memory_order_acquire);
	uint64_t generation = atomic_fetch_add_explicit(
		&runtime->embedder_switch_generation, 1u, memory_order_acq_rel) + 1u;
	int32_t status = KIKI_STATUS_OK;
	if (owner == KIKI_SWITCH_OWNER_EMBEDDER ||
	    owner == KIKI_SWITCH_OWNER_ACQUIRING)
		status = runtime_apply_switch_id(runtime, manual_id_utf8, closed);
	if (status == KIKI_STATUS_OK)
		runtime_record_embedder_switch(
			runtime, ordinal, closed, generation);
	if (owner == KIKI_SWITCH_OWNER_RELEASING)
		atomic_fetch_add_explicit(
			&runtime->release_waiting_setters, 1u, memory_order_acq_rel);
	atomic_fetch_sub_explicit(
		&runtime->active_embedder_setters, 1u, memory_order_acq_rel);
	if (owner == KIKI_SWITCH_OWNER_RELEASING) {
		while (atomic_load_explicit(
			       &runtime->switch_input_owner, memory_order_acquire) ==
		       KIKI_SWITCH_OWNER_RELEASING)
			host_thread_yield();
		if (atomic_load_explicit(
			    &runtime->switch_input_owner, memory_order_acquire) ==
		    KIKI_SWITCH_OWNER_EMBEDDER) {
			closed = atomic_load_explicit(
				&runtime->control_switches[ordinal].embedder_closed,
				memory_order_relaxed);
			status = runtime_apply_switch_id(
				runtime, manual_id_utf8, closed);
		}
		atomic_fetch_sub_explicit(
			&runtime->release_waiting_setters, 1u, memory_order_acq_rel);
	}
	return status;
}

int32_t KIKI_CALL kiki_runtime_set_switch(
	kiki_runtime_t *runtime, uint32_t manual_id, int32_t closed)
{
	if (!runtime)
		return KIKI_STATUS_INVALID_ARGUMENT;
	/* This is called directly by the host's 1 kHz simulation thread. Do not take the
	 * runtime mutex, allocate, or wait for the emulation worker. The input device
	 * is valid for the runtime's entire lifetime and publishes through atomics. */
	if (!runtime_control_tracking_enabled(runtime))
		return runtime_apply_switch_numeric(runtime, manual_id, closed);
	char manual_text[16];
	runtime_format_encoded_manual_id(
		manual_id, manual_text, sizeof(manual_text));
	return runtime_embedder_set_switch_id(runtime, manual_text, closed);
}

static int32_t runtime_apply_switch_batch(
	kiki_runtime_t *runtime, const kiki_switch_state_t *states, size_t count)
{
	if (!runtime || !states || count == 0 || count > KIKI_SWITCH_BATCH_MAX)
		return KIKI_STATUS_INVALID_ARGUMENT;

	if (runtime->machine) {
		return runtime->machine->set_switch_batch(runtime, states, count);
	}
#ifdef KIKI_MACHINE_ONLY
	return KIKI_STATUS_UNSUPPORTED_GUEST;
#else

	spike2_input_switch_state_t input_states[SPIKE2_INPUT_BATCH_MAX];
	spike2_input_set_result_t results[SPIKE2_INPUT_BATCH_MAX];
	for (size_t index = 0; index < count; ++index) {
		if (states[index].closed != 0 && states[index].closed != 1)
			return KIKI_STATUS_INVALID_ARGUMENT;
		input_states[index].encoded_manual_id = states[index].manual_id;
		input_states[index].closed = states[index].closed;
	}

	runtime_begin_device_access(runtime);
	int set_status = spike2_input_set_switch_batch(&runtime->inputs, input_states, count, results);
	if (set_status != 0) {
		runtime_end_device_access(runtime);
		return set_status == SPIKE2_INPUT_RETRY ? KIKI_STATUS_INVALID_STATE : KIKI_STATUS_INVALID_ARGUMENT;
	}
	int any_changed = 0;
	for (size_t index = 0; index < count; ++index)
		if (results[index].changed) { any_changed = 1; break; }
	if (any_changed && kiki_runtime_state(runtime) == KIKI_RUNTIME_RUNNING)
		atomic_store_explicit(
			&runtime->boot_ff_disarm_requested, 2, memory_order_seq_cst);
	uint64_t now_ms = runtime_device_now_ms(runtime);
	for (size_t index = 0; index < count; ++index) {
		if (results[index].changed) {
			runtime_publish_spike2_switch_change(
				runtime, results[index].channel, results[index].bit_index,
				states[index].closed != 0, now_ms);
		}
	}
	runtime_end_device_access(runtime);
	return KIKI_STATUS_OK;
#endif
}

int32_t KIKI_CALL kiki_runtime_set_switch_batch(
	kiki_runtime_t *runtime, const kiki_switch_state_t *states, size_t count)
{
	if (!runtime || !states || count == 0 || count > KIKI_SWITCH_BATCH_MAX)
		return KIKI_STATUS_INVALID_ARGUMENT;
	if (!runtime_control_tracking_enabled(runtime))
		return runtime_apply_switch_batch(runtime, states, count);
	size_t ordinals[KIKI_SWITCH_BATCH_MAX];
	const machine_switch_t *switches[KIKI_SWITCH_BATCH_MAX];
	for (size_t index = 0; index < count; ++index) {
		if (states[index].closed != 0 && states[index].closed != 1)
			return KIKI_STATUS_INVALID_ARGUMENT;
		char manual_text[16];
		runtime_format_encoded_manual_id(
			states[index].manual_id, manual_text, sizeof(manual_text));
		switches[index] = machine_switch_lookup_by_manual_id(
			runtime->profile, manual_text);
		ordinals[index] = runtime_switch_ordinal(runtime, switches[index]);
		if (ordinals[index] == SIZE_MAX)
			return KIKI_STATUS_INVALID_ARGUMENT;
		if (index != 0 && switches[index]->channel != switches[0]->channel)
			return KIKI_STATUS_INVALID_ARGUMENT;
		for (size_t previous = 0; previous < index; ++previous)
			if (switches[previous]->channel == switches[index]->channel &&
			    switches[previous]->bit_idx == switches[index]->bit_idx)
				return KIKI_STATUS_INVALID_ARGUMENT;
	}

	atomic_fetch_add_explicit(
		&runtime->active_embedder_setters, 1u, memory_order_acq_rel);
	unsigned owner = atomic_load_explicit(
		&runtime->switch_input_owner, memory_order_acquire);
	int32_t status = KIKI_STATUS_OK;
	if (owner == KIKI_SWITCH_OWNER_EMBEDDER ||
	    owner == KIKI_SWITCH_OWNER_ACQUIRING)
		status = runtime_apply_switch_batch(runtime, states, count);
	if (status == KIKI_STATUS_OK) {
		for (size_t index = 0; index < count; ++index) {
			uint64_t generation = atomic_fetch_add_explicit(
				&runtime->embedder_switch_generation, 1u,
				memory_order_acq_rel) + 1u;
			runtime_record_embedder_switch(
				runtime, ordinals[index], states[index].closed, generation);
		}
	}
	if (owner == KIKI_SWITCH_OWNER_RELEASING)
		atomic_fetch_add_explicit(
			&runtime->release_waiting_setters, 1u, memory_order_acq_rel);
	atomic_fetch_sub_explicit(
		&runtime->active_embedder_setters, 1u, memory_order_acq_rel);
	if (owner == KIKI_SWITCH_OWNER_RELEASING) {
		while (atomic_load_explicit(
			       &runtime->switch_input_owner, memory_order_acquire) ==
		       KIKI_SWITCH_OWNER_RELEASING)
			host_thread_yield();
		if (atomic_load_explicit(
			    &runtime->switch_input_owner, memory_order_acquire) ==
		    KIKI_SWITCH_OWNER_EMBEDDER)
			status = runtime_apply_switch_batch(runtime, states, count);
		atomic_fetch_sub_explicit(
			&runtime->release_waiting_setters, 1u, memory_order_acq_rel);
	}
	return status;
}

static int32_t runtime_validate_player_identity(
	kiki_runtime_t *runtime, const char *player_uuid_utf8,
	const char *player_name_utf8)
{
	if (!runtime)
		return KIKI_STATUS_INVALID_ARGUMENT;
	if ((player_uuid_utf8 && kiki_utf8_validate(player_uuid_utf8) != 0) ||
	    (player_name_utf8 && kiki_utf8_validate(player_name_utf8) != 0))
		return runtime_nonfatal_error(
			runtime, KIKI_STATUS_INVALID_UTF8,
			"player identity is not valid UTF-8");
	if (player_uuid_utf8 && player_uuid_utf8[0] &&
	    !runtime_uuid_is_canonical(player_uuid_utf8))
		return runtime_nonfatal_error(
			runtime, KIKI_STATUS_INVALID_ARGUMENT,
			"player UUID must be canonical 8-4-4-4-12 hexadecimal text");
	if (player_name_utf8 &&
	    strlen(player_name_utf8) >= KIKI_PLAYER_NAME_CAPACITY)
		return runtime_nonfatal_error(
			runtime, KIKI_STATUS_INVALID_ARGUMENT,
			"player name is too long");
	return KIKI_STATUS_OK;
}

static void runtime_store_player_identity_locked(
	kiki_runtime_t *runtime, const char *player_uuid_utf8,
	const char *player_name_utf8)
{
	snprintf(
		runtime->player1_uuid, sizeof(runtime->player1_uuid), "%s",
		player_uuid_utf8 ? player_uuid_utf8 : "");
	snprintf(
		runtime->player1_name, sizeof(runtime->player1_name), "%s",
		player_name_utf8 ? player_name_utf8 : "");
}

int32_t KIKI_CALL kiki_runtime_set_player_identity(
	kiki_runtime_t *runtime, const char *player_uuid_utf8,
	const char *player_name_utf8)
{
	int32_t status = runtime_validate_player_identity(
		runtime, player_uuid_utf8, player_name_utf8);
	if (status != KIKI_STATUS_OK)
		return status;
	/* The IC exchange and the QR token expansion snapshot these under the
	 * runtime lock, so a switch is atomic from the guest's point of view and
	 * safe against a concurrent kiki_runtime_queue_qr_scan. */
	runtime_lock(runtime);
	runtime_store_player_identity_locked(
		runtime, player_uuid_utf8, player_name_utf8);
	runtime_unlock(runtime);
	return KIKI_STATUS_OK;
}

static int32_t runtime_queue_qr_scan_with_identity(
	kiki_runtime_t *runtime, const char *player_uuid_utf8,
	const char *player_name_utf8, const char *payload_utf8,
	const char **reason, uint64_t *sequence)
{
	const char *unused_reason;
	if (!reason) reason = &unused_reason;
	*reason = "invalid_request";
	if (!runtime || !payload_utf8)
		return KIKI_STATUS_INVALID_ARGUMENT;
	/* A game points to a host-managed player store, never to a fixed player.
	 * Resolve each scan afresh; explicit login requests still name their own
	 * player so switching the active selection cannot relabel a pending scan. */
	char shared_uuid[KIKI_PLAYER_UUID_CAPACITY];
	char shared_name[KIKI_PLAYER_NAME_CAPACITY];
	char local_ic_dir[KIKI_PATH_CAPACITY];
	int directory_length = snprintf(local_ic_dir, sizeof(local_ic_dir),
		"%s/local_ic", runtime->state_path);
	if (directory_length < 0 || (size_t)directory_length >= sizeof(local_ic_dir))
		return KIKI_STATUS_INVALID_ARGUMENT;
	const int linked_scan = !player_uuid_utf8 && kiki_ic_service_linked_uuid(runtime->ic_profile_cache, payload_utf8);
	/* Run ROM and editor launches may simulate local players, but cannot
	 * log in a web identity, including via the hardware shortcut. */
	const int account = linked_scan || (player_uuid_utf8 &&
		kiki_ic_service_linked_uuid(runtime->ic_profile_cache, player_uuid_utf8));
	if (account && !runtime_connected_players(runtime)) {
		*reason = "local_players_only";
		return KIKI_STATUS_INVALID_STATE;
	}
	if (account && !(runtime->flags & KIKI_RUNTIME_FLAG_IC_ONLINE)) {
		*reason = "login_not_available";
		return KIKI_STATUS_INVALID_STATE;
	}
	if (account && !(runtime->flags & KIKI_RUNTIME_FLAG_RECORD_SCORES)) {
		*reason = "testing_only";
		return KIKI_STATUS_INVALID_STATE;
	}
	/* An explicit local UUID selects that player without changing the
	 * cabinet default. Nine-digit tokens still resolve the active player. */
	uint8_t scan_uuid[16];
	const char *requested = !player_uuid_utf8 && runtime_qr_parse_uuid(payload_utf8, scan_uuid)
		? payload_utf8 : player_uuid_utf8;
	int shared = kiki_ic_service_resolve_player(runtime->ic_profile_cache, local_ic_dir,
		requested,
		shared_uuid, sizeof(shared_uuid), shared_name, sizeof(shared_name));
	if (shared < 0 || (linked_scan && !shared)) {
		*reason = "player_unavailable";
		return runtime_nonfatal_error(runtime, KIKI_STATUS_INVALID_STATE,
			"shared player selection is unavailable; select a player before scanning");
	}
	if (shared > 0) {
		player_uuid_utf8 = shared_uuid;
		player_name_utf8 = shared_name;
	}
	if (player_uuid_utf8 || player_name_utf8) {
		int32_t identity_status = runtime_validate_player_identity(
			runtime, player_uuid_utf8, player_name_utf8);
		if (identity_status != KIKI_STATUS_OK)
			return identity_status;
	}
	if (!runtime_has_qr_reader(runtime)) {
		*reason = "qr_reader_unsupported";
		return runtime_nonfatal_error(
			runtime, KIKI_STATUS_UNSUPPORTED_GUEST,
			"QR scans require a machine profile with a QR reader");
	}
	if (runtime->machine &&
	    !runtime->machine->qr_supported(runtime)) {
		*reason = "qr_notification_unsupported";
		return runtime_nonfatal_error(
			runtime, KIKI_STATUS_UNSUPPORTED_GUEST,
			"QR scans require verified guest notification offsets");
	}
	runtime_lock(runtime);
	kiki_runtime_state_t qr_state = read_state_locked(runtime);
	if (qr_state != KIKI_RUNTIME_LOADED &&
	    qr_state != KIKI_RUNTIME_RUNNING) {
		*reason = "runtime_not_ready";
		snprintf(
			runtime->error, sizeof(runtime->error), "%s",
			"runtime must be loaded before queuing a QR scan");
		runtime_unlock(runtime);
		return KIKI_STATUS_INVALID_STATE;
	}
	/* A deferred scan is pending until the worker records completion. */
	if (runtime->qr_scan_chunks_complete && !runtime->machine)
		runtime_clear_qr_scan_locked(runtime);
	if (runtime->qr_scan_length) {
		*reason = "scan_pending";
		snprintf(
			runtime->error, sizeof(runtime->error), "%s",
			"a QR scan is already pending");
		runtime_unlock(runtime);
		return KIKI_STATUS_INVALID_STATE;
	}
	uint8_t prepared[KIKI_QR_SCAN_PAYLOAD_CAPACITY];
	uint16_t prepared_length = 0;
	const char *scan_player_uuid =
		player_uuid_utf8 && player_uuid_utf8[0]
			? player_uuid_utf8
			: runtime->player1_uuid;
	int32_t prepare_status = runtime_prepare_qr_scan(
		scan_player_uuid, payload_utf8, prepared, &prepared_length);
	if (prepare_status != KIKI_STATUS_OK) {
		runtime_unlock(runtime);
		return runtime_nonfatal_error(
			runtime, prepare_status,
			prepare_status == KIKI_STATUS_INVALID_UTF8
				? "QR payload is not valid UTF-8"
				: "QR payload is empty or too long");
	}
	if (linked_scan && !kiki_ic_service_accept_scan(runtime->ic_profile_cache, shared_uuid)) {
		*reason = "login_not_available";
		runtime_unlock(runtime);
		return KIKI_STATUS_INVALID_STATE;
	}
	if (player_uuid_utf8 || player_name_utf8)
		runtime_store_player_identity_locked(
			runtime, player_uuid_utf8, player_name_utf8);
	++runtime->qr_scan_sequence;
	if (sequence) *sequence = runtime->qr_scan_sequence;
	*reason = "scan_accepted";
	runtime->qr_linked_uuid[0] = 0;
	if (linked_scan)
		memcpy(runtime->qr_linked_uuid, shared_uuid, strlen(shared_uuid) + 1);
	memcpy(runtime->qr_scan, prepared, prepared_length);
	runtime->qr_scan_length = prepared_length;
	runtime->qr_scan_consumed = 0;
	runtime->qr_scan_status = 0;
	runtime->qr_scan_announced = 0;
	runtime->qr_scan_chunks_complete = 0;
	if (runtime->machine)
		atomic_store_explicit(
			&runtime->qr_guest_notification_state,
			KIKI_QR_GUEST_NOTIFICATION_ARM_REQUIRED,
			memory_order_release);
	atomic_store_explicit(
		&runtime->qr_guest_notification_failures, 0u,
		memory_order_relaxed);
	runtime->error[0] = '\0';
	runtime_unlock(runtime);
	return KIKI_STATUS_OK;
}

int kiki_spike_offer_guest(kiki_runtime_t *runtime, const char *owner, const char *data, const char *grant)
{
	return runtime && runtime_connected_players(runtime) &&
	       (runtime->flags & KIKI_RUNTIME_FLAG_IC_ONLINE) &&
	       (runtime->flags & KIKI_RUNTIME_FLAG_RECORD_SCORES) &&
	       kiki_ic_offer_guest(runtime->ic_profile_cache, owner, data, grant);
}

int32_t KIKI_CALL kiki_runtime_queue_qr_scan(
	kiki_runtime_t *runtime, const char *payload_utf8)
{
	return runtime_queue_qr_scan_with_identity(
		runtime, NULL, NULL, payload_utf8, NULL, NULL);
}

#ifndef KIKI_MACHINE_ONLY
static void fill_switch_diagnostics(
	kiki_switch_diagnostics_t *diagnostics,
	const spike2_input_diagnostics_t *snapshot)
{
	diagnostics->diagnostics_version = KIKI_SWITCH_DIAGNOSTICS_VERSION;
	diagnostics->manual_id = snapshot->encoded_manual_id;
	diagnostics->channel = snapshot->channel;
	diagnostics->bit_index = snapshot->bit_index;
	diagnostics->desired_closed = snapshot->desired_closed;
	diagnostics->visible_closed = snapshot->visible_closed;
	diagnostics->pending_transitions = snapshot->pending_transitions;
	diagnostics->setter_calls = snapshot->setter_calls;
	diagnostics->changed_setter_calls = snapshot->changed_setter_calls;
	diagnostics->serialized_scans = snapshot->serialized_scans;
	diagnostics->serialized_closed_scans = snapshot->serialized_closed_scans;
	diagnostics->serialized_transitions = snapshot->serialized_transitions;
	diagnostics->serialized_closed_runs = snapshot->serialized_closed_runs;
	diagnostics->last_transition_scan = snapshot->last_transition_scan;
	diagnostics->last_closed_scan = snapshot->last_closed_scan;
}
#endif

int32_t KIKI_CALL kiki_runtime_get_switch_diagnostics(
	const kiki_runtime_t *runtime, uint32_t manual_id,
	kiki_switch_diagnostics_t *diagnostics)
{
	if (!runtime || !diagnostics ||
	    diagnostics->struct_size < sizeof(*diagnostics))
		return KIKI_STATUS_INVALID_ARGUMENT;

	if (runtime->machine) {
		char manual_text[16];
		snprintf(manual_text, sizeof(manual_text), "%u", manual_id);
		return runtime->machine->switch_diagnostics(
			runtime,
			machine_switch_lookup_by_manual_id(
				runtime->profile, manual_text),
				diagnostics);
	}
#ifdef KIKI_MACHINE_ONLY
	return KIKI_STATUS_UNSUPPORTED_GUEST;
#else
	kiki_runtime_t *mutable_runtime = (kiki_runtime_t *)runtime;
	runtime_begin_device_access(mutable_runtime);
	spike2_input_diagnostics_t snapshot;
	if (spike2_input_get_diagnostics(
		&runtime->inputs, manual_id, &snapshot) != 0) {
		runtime_end_device_access(mutable_runtime);
		return KIKI_STATUS_INVALID_ARGUMENT;
	}
	fill_switch_diagnostics(diagnostics, &snapshot);
	runtime_end_device_access(mutable_runtime);
	return KIKI_STATUS_OK;
#endif
}

int32_t KIKI_CALL kiki_runtime_get_switch_diagnostics_id(
	const kiki_runtime_t *runtime, const char *manual_id_utf8,
	kiki_switch_diagnostics_t *diagnostics)
{
	if (!runtime || !manual_id_utf8 || !diagnostics ||
	    diagnostics->struct_size < sizeof(*diagnostics))
		return KIKI_STATUS_INVALID_ARGUMENT;

	if (runtime->machine) {
		return runtime->machine->switch_diagnostics(
			runtime,
			machine_switch_lookup_by_manual_id(
				runtime->profile, manual_id_utf8),
			diagnostics);
	}
#ifdef KIKI_MACHINE_ONLY
	return KIKI_STATUS_UNSUPPORTED_GUEST;
#else
	kiki_runtime_t *mutable_runtime = (kiki_runtime_t *)runtime;
	runtime_begin_device_access(mutable_runtime);
	spike2_input_diagnostics_t snapshot;
	if (spike2_input_get_diagnostics_id(
		&runtime->inputs, manual_id_utf8, &snapshot) != 0) {
		runtime_end_device_access(mutable_runtime);
		return KIKI_STATUS_INVALID_ARGUMENT;
	}
	fill_switch_diagnostics(diagnostics, &snapshot);
	runtime_end_device_access(mutable_runtime);
	return KIKI_STATUS_OK;
#endif
}

/* Reserved ABI 9 export: Spike 1 implementation has been removed. */
int32_t KIKI_CALL kiki_runtime_get_spike1_motor_diagnostics(
	const kiki_runtime_t *runtime, uint32_t slot_index,
	kiki_spike1_motor_diagnostics_t *diagnostics)
{
	(void)slot_index;
	if (!runtime || !diagnostics ||
	    diagnostics->struct_size < sizeof(*diagnostics))
		return KIKI_STATUS_INVALID_ARGUMENT;
	return KIKI_STATUS_UNSUPPORTED_GUEST;
}

/* Reserved ABI 9 export: Spike 1 implementation has been removed. */
int32_t KIKI_CALL kiki_runtime_get_spike1_node_diagnostics(
	const kiki_runtime_t *runtime, uint32_t node,
	kiki_spike1_node_diagnostics_t *diagnostics)
{
	if (!runtime || !diagnostics ||
	    diagnostics->struct_size < sizeof(*diagnostics) || node >= 128u)
		return KIKI_STATUS_INVALID_ARGUMENT;
	return KIKI_STATUS_UNSUPPORTED_GUEST;
}

int32_t KIKI_CALL kiki_runtime_set_switch_id(
	kiki_runtime_t *runtime, const char *manual_id_utf8, int32_t closed)
{
	if (!runtime || !manual_id_utf8)
		return KIKI_STATUS_INVALID_ARGUMENT;
	if (!runtime_control_tracking_enabled(runtime))
		return runtime_apply_switch_id(runtime, manual_id_utf8, closed);
	return runtime_embedder_set_switch_id(
		runtime, manual_id_utf8, closed);
}

int32_t kiki_runtime_control_owns_switches(const kiki_runtime_t *runtime)
{
	return runtime && atomic_load_explicit(
		&runtime->switch_input_owner, memory_order_acquire) ==
			KIKI_SWITCH_OWNER_ATTACHMENT;
}

int32_t kiki_runtime_control_acquire_switches(kiki_runtime_t *runtime)
{
	if (!runtime || !runtime_control_tracking_enabled(runtime))
		return KIKI_STATUS_INVALID_ARGUMENT;
	if (atomic_load_explicit(
		    &runtime->release_in_progress, memory_order_acquire) != 0u)
		return KIKI_STATUS_INVALID_STATE;
	unsigned expected = KIKI_SWITCH_OWNER_EMBEDDER;
	if (!atomic_compare_exchange_strong_explicit(
		    &runtime->switch_input_owner, &expected,
		    KIKI_SWITCH_OWNER_ACQUIRING,
		    memory_order_acq_rel, memory_order_acquire))
		return KIKI_STATUS_INVALID_STATE;

	uint64_t cutoff = atomic_load_explicit(
		&runtime->embedder_switch_generation, memory_order_acquire);
	atomic_store_explicit(
		&runtime->switch_input_owner, KIKI_SWITCH_OWNER_ATTACHMENT,
		memory_order_release);
	while (atomic_load_explicit(
		       &runtime->active_embedder_setters, memory_order_acquire) != 0u)
		host_thread_yield();

	for (size_t item = 0; item < runtime->profile->switch_count; ++item) {
		const machine_switch_t *sw = &runtime->profile->switches[item];
		kiki_control_switch_t *slot = &runtime->control_switches[item];
		slot->takeover_valid = 0;
		if (!sw->manual_id || !sw->manual_id[0])
			continue;
		kiki_switch_diagnostics_t diagnostics;
		memset(&diagnostics, 0, sizeof(diagnostics));
		diagnostics.struct_size = sizeof(diagnostics);
		if (kiki_runtime_get_switch_diagnostics_id(
			    runtime, sw->manual_id, &diagnostics) != KIKI_STATUS_OK) {
			(void)kiki_runtime_control_release_switches(runtime);
			return KIKI_STATUS_INVALID_STATE;
		}
		slot->takeover_cutoff = cutoff;
		slot->takeover_closed = diagnostics.visible_closed != 0;
		slot->attachment_closed = slot->takeover_closed;
		slot->takeover_valid = 1;
		slot->attachment_dirty = 0;
	}
	return KIKI_STATUS_OK;
}

int32_t kiki_runtime_control_set_switch_id(
	kiki_runtime_t *runtime, const char *manual_id_utf8, int32_t closed)
{
	if (!runtime || !manual_id_utf8 ||
	    !kiki_runtime_control_owns_switches(runtime))
		return KIKI_STATUS_INVALID_STATE;
	const machine_switch_t *sw = machine_switch_lookup_by_manual_id(
		runtime->profile, manual_id_utf8);
	size_t ordinal = runtime_switch_ordinal(runtime, sw);
	if (ordinal == SIZE_MAX || ordinal >= KIKI_CONTROL_SWITCH_CAPACITY ||
	    !runtime->control_switches[ordinal].takeover_valid)
		return KIKI_STATUS_INVALID_ARGUMENT;
	int32_t status = runtime_apply_switch_id(
		runtime, manual_id_utf8, closed);
	if (status == KIKI_STATUS_OK)
		runtime->control_switches[ordinal].attachment_closed = closed != 0;
	if (status == KIKI_STATUS_OK)
		runtime->control_switches[ordinal].attachment_dirty = 1;
	return status;
}

int32_t kiki_runtime_control_set_switch_batch(
	kiki_runtime_t *runtime, const char *const *manual_ids_utf8,
	const int32_t *closed, size_t count)
{
	if (!runtime || !manual_ids_utf8 || !closed || count == 0 ||
	    count > KIKI_SWITCH_BATCH_MAX ||
	    !kiki_runtime_control_owns_switches(runtime))
		return KIKI_STATUS_INVALID_STATE;
	kiki_switch_state_t states[KIKI_SWITCH_BATCH_MAX];
	size_t ordinals[KIKI_SWITCH_BATCH_MAX];
	const machine_switch_t *first = NULL;
	for (size_t index = 0; index < count; ++index) {
		if (!manual_ids_utf8[index] ||
		    (closed[index] != 0 && closed[index] != 1))
			return KIKI_STATUS_INVALID_ARGUMENT;
		const machine_switch_t *sw = machine_switch_lookup_by_manual_id(
			runtime->profile, manual_ids_utf8[index]);
		ordinals[index] = runtime_switch_ordinal(runtime, sw);
		if (ordinals[index] == SIZE_MAX ||
		    !runtime->control_switches[ordinals[index]].takeover_valid ||
		    (first && sw->channel != first->channel))
			return KIKI_STATUS_INVALID_ARGUMENT;
		for (size_t previous = 0; previous < index; ++previous)
			if (ordinals[previous] == ordinals[index])
				return KIKI_STATUS_INVALID_ARGUMENT;
		first = first ? first : sw;
		const char *digits = manual_ids_utf8[index];
		int cabinet = digits[0] == 'C' || digits[0] == 'c';
		if (cabinet) ++digits;
		char *end = NULL;
		unsigned long value = strtoul(digits, &end, 10);
		if (!digits[0] || !end || *end != '\0' || value == 0 ||
		    value >= UINT32_C(0x80000000))
			return KIKI_STATUS_INVALID_ARGUMENT;
		states[index].manual_id = (uint32_t)value |
			(cabinet ? UINT32_C(0x80000000) : 0u);
		states[index].closed = closed[index];
	}
	int32_t status = runtime_apply_switch_batch(runtime, states, count);
	if (status == KIKI_STATUS_OK) {
		for (size_t index = 0; index < count; ++index) {
			runtime->control_switches[ordinals[index]].attachment_closed =
				closed[index] != 0;
			runtime->control_switches[ordinals[index]].attachment_dirty = 1;
		}
	}
	return status;
}

int32_t kiki_runtime_control_release_switches(kiki_runtime_t *runtime)
{
	if (!runtime || !runtime_control_tracking_enabled(runtime))
		return KIKI_STATUS_INVALID_ARGUMENT;
	unsigned expected = KIKI_SWITCH_OWNER_ATTACHMENT;
	if (!atomic_compare_exchange_strong_explicit(
		    &runtime->switch_input_owner, &expected,
		    KIKI_SWITCH_OWNER_RELEASING,
		    memory_order_acq_rel, memory_order_acquire))
		return expected == KIKI_SWITCH_OWNER_EMBEDDER
			? KIKI_STATUS_OK : KIKI_STATUS_INVALID_STATE;
	atomic_store_explicit(
		&runtime->release_in_progress, 1u, memory_order_release);
	/* Drain setters that sampled ATTACHMENT before the transition. Setters that
	 * sample RELEASING record their desired state, then wait to apply it after
	 * this handoff publishes EMBEDDER. */
	while (atomic_load_explicit(
		       &runtime->active_embedder_setters, memory_order_acquire) != 0u)
		host_thread_yield();

	/* Restore one physical input channel at a time so a table's same-node batch
	 * remains an indivisible guest-visible transition across the handoff. */
	for (unsigned channel = 0; channel <= UINT8_MAX; ++channel) {
		kiki_switch_state_t states[KIKI_SWITCH_BATCH_MAX];
		size_t state_count = 0;
		for (size_t item = 0; item < runtime->profile->switch_count; ++item) {
			const machine_switch_t *sw = &runtime->profile->switches[item];
			kiki_control_switch_t *slot = &runtime->control_switches[item];
			if (!slot->takeover_valid || sw->channel != channel ||
			    !sw->manual_id || !sw->manual_id[0])
				continue;
			uint64_t generation = atomic_load_explicit(
				&slot->embedder_generation, memory_order_acquire);
			if (!slot->attachment_dirty && generation <= slot->takeover_cutoff)
				continue;
			const char *digits = sw->manual_id;
			int cabinet = digits[0] == 'C' || digits[0] == 'c';
			if (cabinet) ++digits;
			char *end = NULL;
			unsigned long manual_id = strtoul(digits, &end, 10);
			int closed = generation != 0
				? atomic_load_explicit(
					&slot->embedder_closed, memory_order_relaxed)
				: slot->takeover_closed;
			if (digits[0] && end && *end == '\0' &&
			    manual_id > 0 && manual_id < UINT32_C(0x80000000) &&
			    state_count < KIKI_SWITCH_BATCH_MAX) {
				states[state_count].manual_id = (uint32_t)manual_id |
					(cabinet ? UINT32_C(0x80000000) : 0u);
				states[state_count].closed = closed;
				++state_count;
			} else {
				(void)runtime_apply_switch_id(
					runtime, sw->manual_id, closed);
			}
		}
		if (state_count != 0)
			(void)runtime_apply_switch_batch(runtime, states, state_count);
	}
	for (size_t item = 0; item < runtime->profile->switch_count; ++item) {
		runtime->control_switches[item].takeover_valid = 0;
		runtime->control_switches[item].attachment_dirty = 0;
	}

	atomic_store_explicit(
		&runtime->switch_input_owner, KIKI_SWITCH_OWNER_EMBEDDER,
		memory_order_release);
	while (atomic_load_explicit(
		       &runtime->active_embedder_setters, memory_order_acquire) != 0u ||
	       atomic_load_explicit(
		       &runtime->release_waiting_setters, memory_order_acquire) != 0u)
		host_thread_yield();
	atomic_store_explicit(
		&runtime->release_in_progress, 0u, memory_order_release);
	return KIKI_STATUS_OK;
}

int32_t KIKI_CALL kiki_runtime_get_audio_info(
	const kiki_runtime_t *runtime, kiki_audio_info_t *info)
{
	if (!runtime || !info || info->struct_size < sizeof(*info))
		return KIKI_STATUS_INVALID_ARGUMENT;
	info->format = KIKI_AUDIO_S16_LE;
	info->sample_rate = KIKI_AUDIO_RING_SAMPLE_RATE;
	info->channels = KIKI_AUDIO_RING_CHANNELS;
	info->frame_bytes = KIKI_AUDIO_RING_FRAME_BYTES;
	info->capacity_frames = KIKI_AUDIO_RING_CAPACITY;
	return KIKI_STATUS_OK;
}

size_t KIKI_CALL kiki_runtime_read_audio_s16(
	kiki_runtime_t *runtime, int16_t *interleaved_samples,
	size_t frame_capacity)
{
	return runtime ? kiki_audio_ring_read(
		&runtime->audio_outputs, interleaved_samples, frame_capacity) : 0;
}

int32_t KIKI_CALL kiki_runtime_get_audio_stats(
	const kiki_runtime_t *runtime, kiki_audio_stats_t *stats)
{
	if (!runtime || !stats || stats->struct_size < sizeof(*stats))
		return KIKI_STATUS_INVALID_ARGUMENT;
	kiki_audio_ring_stats_t ring_stats;
	kiki_audio_ring_get_stats(
		&((kiki_runtime_t *)runtime)->audio_outputs, &ring_stats);
	stats->queued_frames = ring_stats.queued_frames;
	stats->high_water_frames = ring_stats.high_water_frames;
	stats->capacity_frames = ring_stats.capacity_frames;
	stats->write_calls = ring_stats.write_calls;
	stats->read_calls = ring_stats.read_calls;
	stats->produced_frames = ring_stats.produced_frames;
	stats->consumed_frames = ring_stats.consumed_frames;
	stats->overrun_frames = ring_stats.overrun_frames;
	stats->underrun_frames = ring_stats.underrun_frames;
	return KIKI_STATUS_OK;
}

void KIKI_CALL kiki_runtime_flush_audio(kiki_runtime_t *runtime)
{
	if (runtime)
		kiki_audio_ring_reset(&runtime->audio_outputs);
}

static kiki_display_frame_store_t *runtime_display_store(
	kiki_runtime_t *runtime, uint32_t index)
{
	if (!runtime)
		return NULL;
	if (index == 0u)
		return &runtime->display_frames;
	if (index == 1u && runtime->secondary_display_available)
		return &runtime->secondary_frames;
	if (index == 1u && runtime->node_lcd_display_available)
		return &runtime->node_lcd_display.frames;
	return NULL;
}

int32_t KIKI_CALL kiki_runtime_get_display_count(
	const kiki_runtime_t *runtime, uint32_t *count)
{
	if (!runtime || !count)
		return KIKI_STATUS_INVALID_ARGUMENT;
	*count = runtime->secondary_display_available ||
		runtime->node_lcd_display_available ? 2u : 1u;
	return KIKI_STATUS_OK;
}

int32_t KIKI_CALL kiki_runtime_get_display_info(
	const kiki_runtime_t *runtime, uint32_t index,
	kiki_display_info_t *info)
{
	if (!runtime || !info ||
	    info->struct_size < sizeof(*info))
		return KIKI_STATUS_INVALID_ARGUMENT;
	kiki_display_frame_store_t *store = runtime_display_store(
		(kiki_runtime_t *)runtime, index);
	if (!store)
		return KIKI_STATUS_INVALID_ARGUMENT;
	kiki_display_frame_info_t frame_info;
	kiki_display_frame_get_info(store, &frame_info);
	if (frame_info.frame_bytes > UINT32_MAX)
		return KIKI_STATUS_INTERNAL_ERROR;
	info->display_index = index;
	info->pixel_format = frame_info.bytes_per_pixel == 4u
		? KIKI_DISPLAY_RGBA32 : KIKI_DISPLAY_RGB24;
	info->technology = KIKI_DISPLAY_TECHNOLOGY_LCD;
	info->origin = frame_info.bytes_per_pixel == 4u
		? KIKI_DISPLAY_ORIGIN_BOTTOM_LEFT : KIKI_DISPLAY_ORIGIN_TOP_LEFT;
	info->width = frame_info.width;
	info->height = frame_info.height;
	info->row_bytes = frame_info.stride_bytes;
	info->frame_bytes = (uint32_t)frame_info.frame_bytes;
	info->reserved = 0;
	uint32_t gen_slot = index < KIKI_RUNTIME_SHARED_DISPLAY_CAPACITY ? index : 0u;
	info->generation = (uint64_t)atomic_load_explicit(
		&runtime->display_generation[gen_slot], memory_order_acquire);
	return KIKI_STATUS_OK;
}

int32_t KIKI_CALL kiki_runtime_read_display_frame(
	kiki_runtime_t *runtime, uint32_t index, uint64_t after_sequence,
	void *destination, size_t capacity, kiki_display_frame_t *frame)
{
	if (!runtime || !destination || !frame ||
	    frame->struct_size < sizeof(*frame))
		return KIKI_STATUS_INVALID_ARGUMENT;
	kiki_display_frame_store_t *store = runtime_display_store(runtime, index);
	if (!store)
		return KIKI_STATUS_INVALID_ARGUMENT;
	kiki_display_frame_info_t info;
	kiki_display_frame_get_info(store, &info);
	frame->display_index = index;
	frame->pixel_format = info.bytes_per_pixel == 4u
		? KIKI_DISPLAY_RGBA32 : KIKI_DISPLAY_RGB24;
	frame->origin = info.bytes_per_pixel == 4u
		? KIKI_DISPLAY_ORIGIN_BOTTOM_LEFT : KIKI_DISPLAY_ORIGIN_TOP_LEFT;
	frame->width = info.width;
	frame->height = info.height;
	frame->row_bytes = info.stride_bytes;
	frame->bytes_written = 0;
	uint32_t gen_slot = index < KIKI_RUNTIME_SHARED_DISPLAY_CAPACITY ? index : 0u;
	frame->generation = (uint64_t)atomic_load_explicit(
		&runtime->display_generation[gen_slot], memory_order_acquire);
	frame->sequence = after_sequence;
	frame->presented_us = 0;
	uint64_t sequence = 0;
	uint64_t presented_us = 0;
	int result = kiki_display_frame_read(
		store, after_sequence,
		(uint8_t *)destination, capacity, &sequence, &presented_us);
	if (result < 0)
		return KIKI_STATUS_BUFFER_TOO_SMALL;
	if (result > 0) {
		frame->bytes_written = (uint32_t)info.frame_bytes;
		frame->sequence = sequence;
		frame->presented_us = presented_us;
	}
	return KIKI_STATUS_OK;
}

int32_t KIKI_CALL kiki_runtime_read_display_rgb24(
	kiki_runtime_t *runtime, uint32_t index, uint64_t after_sequence,
	void *destination, size_t capacity, kiki_display_frame_t *frame)
{
	if (!runtime || !destination || !frame ||
	    frame->struct_size < sizeof(*frame))
		return KIKI_STATUS_INVALID_ARGUMENT;
	kiki_display_frame_store_t *store = runtime_display_store(runtime, index);
	if (!store)
		return KIKI_STATUS_INVALID_ARGUMENT;
	kiki_display_frame_info_t info;
	kiki_display_frame_get_info(store, &info);
	if (info.bytes_per_pixel != KIKI_DISPLAY_FRAME_BYTES_PER_PIXEL)
		return KIKI_STATUS_INVALID_STATE;
	return kiki_runtime_read_display_frame(
		runtime, index, after_sequence, destination, capacity, frame);
}

int32_t KIKI_CALL kiki_runtime_get_display_stats(
	const kiki_runtime_t *runtime, uint32_t index,
	kiki_display_stats_t *stats)
{
	if (!runtime || !stats ||
	    stats->struct_size <
		    offsetof(kiki_display_stats_t, renderer_submitted_batches))
		return KIKI_STATUS_INVALID_ARGUMENT;
	kiki_display_frame_store_t *store = runtime_display_store(
		(kiki_runtime_t *)runtime, index);
	if (!store)
		return KIKI_STATUS_INVALID_ARGUMENT;
	uint32_t struct_size = stats->struct_size;
	size_t writable_size = struct_size < sizeof(*stats)
		? struct_size : sizeof(*stats);
	memset(stats, 0, writable_size);
	stats->struct_size = struct_size;
	kiki_display_frame_stats_t frame_stats;
	kiki_display_frame_get_stats(store, &frame_stats);
	stats->display_index = index;
	stats->ready_frames = frame_stats.ready_frames;
	stats->reserved = 0;
	stats->published_frames = frame_stats.published_frames;
	stats->read_frames = frame_stats.read_frames;
	stats->dropped_frames = frame_stats.dropped_frames;
	stats->superseded_frames = frame_stats.superseded_frames;
	stats->latest_sequence = frame_stats.latest_sequence;
	if (index < KIKI_RUNTIME_SHARED_DISPLAY_CAPACITY) {
		kiki_display_d3d11_t *shared = NULL;
		runtime_lock((kiki_runtime_t *)runtime);
		shared = runtime->display_shared[index];
		if (shared)
			kiki_display_d3d11_retain(shared);
		runtime_unlock((kiki_runtime_t *)runtime);
		if (shared) {
			uint64_t sh_pub = 0, sh_read = 0, sh_seq = 0;
			kiki_display_d3d11_get_stats(shared, &sh_pub, &sh_read, &sh_seq);
			stats->published_frames += sh_pub;
			stats->read_frames += sh_read;
			if (sh_seq > stats->latest_sequence)
				stats->latest_sequence = sh_seq;
			kiki_display_d3d11_release(shared);
		}
	}
	if (index == 0u) {
		kiki_gl_renderer_stats_t renderer_stats;
		kiki_gl_renderer_get_stats(runtime->gl_renderer, &renderer_stats);
		stats->renderer_commands = renderer_stats.processed_commands;
		stats->renderer_presents = renderer_stats.presents;
		stats->renderer_captures = renderer_stats.captured_frames;
		stats->renderer_errors = renderer_stats.gl_errors;
		if (struct_size >=
		    offsetof(kiki_display_stats_t, drm_page_flip_ioctls)) {
			stats->renderer_submitted_batches =
				renderer_stats.submitted_batches;
			stats->renderer_submitted_presents =
				renderer_stats.submitted_presents;
			stats->renderer_dropped_submissions =
				renderer_stats.dropped_submissions;
		}
	}
	if (index == 0u && struct_size >= sizeof(*stats) && runtime->machine)
		runtime->machine->display_stats(runtime, stats);
	return KIKI_STATUS_OK;
}

int32_t KIKI_CALL kiki_runtime_read_display_text(
	kiki_runtime_t *runtime, uint32_t index, uint64_t after_sequence,
	kiki_display_text_frame_t *frame)
{
	if (!runtime || index != 0 || !frame ||
	    frame->struct_size < sizeof(*frame))
		return KIKI_STATUS_INVALID_ARGUMENT;
	uint32_t struct_size = frame->struct_size;
	runtime_lock(runtime);
	if (!runtime->display_text_supported) {
		runtime_unlock(runtime);
		return KIKI_STATUS_UNSUPPORTED_GUEST;
	}
	if (runtime->display_text_frame.sequence > after_sequence) {
		*frame = runtime->display_text_frame;
		frame->struct_size = struct_size;
		runtime_unlock(runtime);
		return KIKI_STATUS_OK;
	}
	memset(frame, 0, sizeof(*frame));
	frame->struct_size = struct_size;
	frame->frame_version = KIKI_DISPLAY_TEXT_FRAME_VERSION;
	frame->display_index = 0;
	frame->flags = runtime->display_text_frame.flags;
	frame->captured_sources =
		runtime->display_text_frame.captured_sources;
	frame->item_capacity = KIKI_DISPLAY_TEXT_ITEM_CAPACITY;
	frame->generation = runtime->display_text_generation;
	frame->sequence = runtime->display_text_frame.sequence;
	runtime_unlock(runtime);
	return KIKI_STATUS_OK;
}

int32_t KIKI_CALL kiki_runtime_enable_display_sharing(
	kiki_runtime_t *runtime, uint32_t index, uint32_t share_kind,
	uint32_t flags, uintptr_t host_graphics_handle,
	kiki_display_shared_info_t *info_out)
{
	if (!runtime || index >= KIKI_RUNTIME_SHARED_DISPLAY_CAPACITY || !info_out ||
	    info_out->struct_size < sizeof(*info_out))
		return KIKI_STATUS_INVALID_ARGUMENT;
	if (share_kind != KIKI_DISPLAY_SHARE_D3D11_SHARED_HANDLE &&
	    share_kind != KIKI_DISPLAY_SHARE_D3D11_SRV &&
	    share_kind != KIKI_DISPLAY_SHARE_D3D12_RESOURCE)
		return KIKI_STATUS_INVALID_ARGUMENT;
	if ((flags & ~(KIKI_DISPLAY_SHARE_FLAG_SRGB |
	               KIKI_DISPLAY_SHARE_FLAG_HOST_HANDLE_IS_DEVICE_CHILD |
	               KIKI_DISPLAY_SHARE_FLAG_BOTTOM_LEFT_ORIGIN)) != 0u)
		return KIKI_STATUS_INVALID_ARGUMENT;
	if ((share_kind == KIKI_DISPLAY_SHARE_D3D11_SRV ||
	     share_kind == KIKI_DISPLAY_SHARE_D3D12_RESOURCE) &&
	    host_graphics_handle == 0u)
		return KIKI_STATUS_INVALID_ARGUMENT;

	if (index == 1u && !runtime->secondary_display_available)
		return runtime->node_lcd_display_available
			? KIKI_STATUS_NOT_IMPLEMENTED
			: KIKI_STATUS_INVALID_ARGUMENT;

	host_mutex_lock(&runtime->display_share_mutex);
	if (!runtime->gl_renderer || !runtime->gl_renderer_started ||
	    read_state(runtime) != KIKI_RUNTIME_RUNNING) {
		host_mutex_unlock(&runtime->display_share_mutex);
		return KIKI_STATUS_INVALID_STATE;
	}
	void *angle_d3d11_device =
		kiki_gl_renderer_get_d3d11_device(runtime->gl_renderer);
	if (!angle_d3d11_device) {
		host_mutex_unlock(&runtime->display_share_mutex);
		return KIKI_STATUS_NOT_IMPLEMENTED;
	}

	kiki_display_frame_store_t *store =
		index == 0u ? &runtime->display_frames : &runtime->secondary_frames;
	kiki_display_frame_info_t frame_info;
	kiki_display_frame_get_info(store, &frame_info);
	if (frame_info.width == 0u || frame_info.height == 0u) {
		kiki_display_d3d11_release_device(angle_d3d11_device);
		host_mutex_unlock(&runtime->display_share_mutex);
		return KIKI_STATUS_INVALID_STATE;
	}

	uint64_t generation = atomic_load_explicit(
		&runtime->display_generation[index], memory_order_acquire) + 1u;
	kiki_display_d3d11_t *shared = kiki_display_d3d11_create(
		angle_d3d11_device, frame_info.width, frame_info.height,
		share_kind, flags, host_graphics_handle, generation);
	kiki_display_d3d11_release_device(angle_d3d11_device);
	if (!shared) {
		host_mutex_unlock(&runtime->display_share_mutex);
		return KIKI_STATUS_NOT_IMPLEMENTED;
	}

	if (kiki_gl_renderer_set_display_shared_for_index(
	        runtime->gl_renderer, index, shared) != 0) {
		kiki_display_d3d11_release(shared);
		host_mutex_unlock(&runtime->display_share_mutex);
		return KIKI_STATUS_NOT_IMPLEMENTED;
	}

	uintptr_t initial_resource = kiki_display_d3d11_initial_resource(shared);
	runtime_lock(runtime);
	kiki_display_d3d11_t *previous = runtime->display_shared[index];
	runtime->display_shared[index] = shared;
	atomic_store_explicit(
		&runtime->display_generation[index], generation, memory_order_release);
	runtime_unlock(runtime);
	host_mutex_unlock(&runtime->display_share_mutex);
	if (previous)
		kiki_display_d3d11_release(previous);

	uint32_t struct_size = info_out->struct_size;
	memset(info_out, 0, sizeof(*info_out));
	info_out->struct_size = struct_size;
	info_out->display_index = index;
	info_out->share_kind = share_kind;
	info_out->flags = flags;
	info_out->width = frame_info.width;
	info_out->height = frame_info.height;
	info_out->slot_count = KIKI_DISPLAY_D3D11_SLOT_COUNT;
	info_out->origin = (flags & KIKI_DISPLAY_SHARE_FLAG_BOTTOM_LEFT_ORIGIN)
		? KIKI_DISPLAY_ORIGIN_BOTTOM_LEFT
		: KIKI_DISPLAY_ORIGIN_TOP_LEFT;
	info_out->generation = generation;
	info_out->initial_resource = initial_resource;
	return KIKI_STATUS_OK;
}

int32_t KIKI_CALL kiki_runtime_acquire_shared_display_frame(
	kiki_runtime_t *runtime, uint32_t index, uint64_t after_sequence,
	uint32_t release_slot_mask, kiki_display_shared_frame_t *frame_out)
{
	if (!runtime || index >= KIKI_RUNTIME_SHARED_DISPLAY_CAPACITY || !frame_out ||
	    frame_out->struct_size < sizeof(*frame_out))
		return KIKI_STATUS_INVALID_ARGUMENT;

	runtime_lock(runtime);
	kiki_display_d3d11_t *shared = runtime->display_shared[index];
	if (shared)
		kiki_display_d3d11_retain(shared);
	runtime_unlock(runtime);
	if (!shared)
		return KIKI_STATUS_INVALID_STATE;

	uint32_t slot = 0u;
	uint64_t seq = after_sequence;
	uint64_t presented_us = 0u;
	uintptr_t resource = 0u;
	uint64_t generation = 0u;
	int got = kiki_display_d3d11_acquire_frame(
		shared, after_sequence, release_slot_mask, &slot, &seq,
		&presented_us, &resource, &generation);

	uint32_t struct_size = frame_out->struct_size;
	memset(frame_out, 0, sizeof(*frame_out));
	frame_out->struct_size = struct_size;
	frame_out->display_index = index;
	frame_out->share_kind = kiki_display_d3d11_share_kind(shared);
	frame_out->slot_index = got ? slot : 0u;
	frame_out->width = kiki_display_d3d11_width(shared);
	frame_out->height = kiki_display_d3d11_height(shared);
	frame_out->generation = generation;
	frame_out->sequence = got ? seq : after_sequence;
	frame_out->presented_us = got ? presented_us : 0u;
	frame_out->resource = got ? resource : 0u;
	kiki_display_d3d11_release(shared);
	return KIKI_STATUS_OK;
}

int32_t KIKI_CALL kiki_runtime_disable_display_sharing(
	kiki_runtime_t *runtime, uint32_t index)
{
	if (!runtime || index >= KIKI_RUNTIME_SHARED_DISPLAY_CAPACITY)
		return KIKI_STATUS_INVALID_ARGUMENT;
	runtime_release_display_sharing_index(runtime, index);
	return KIKI_STATUS_OK;
}

int32_t KIKI_CALL kiki_runtime_get_video_stats(
	const kiki_runtime_t *runtime, kiki_video_stats_t *stats)
{
	if (!runtime || !stats ||
		stats->struct_size < offsetof(kiki_video_stats_t, backend_mask))
		return KIKI_STATUS_INVALID_ARGUMENT;
	uint32_t struct_size = stats->struct_size;
	size_t writable_size = struct_size < sizeof(*stats)
		? struct_size : sizeof(*stats);
	memset(stats, 0, writable_size);
	stats->struct_size = struct_size;
	stats->enabled = runtime->video_manager != NULL;
	if (runtime->video_manager) {
		kiki_video_manager_stats_t video;
		kiki_video_manager_get_stats(runtime->video_manager, &video);
		stats->backend_available = video.backend_available;
		stats->session_count = video.session_count;
		stats->queued_jobs = video.queued_jobs;
		stats->submitted_configs = video.submitted_configs;
		stats->submitted_packets = video.submitted_packets;
		stats->submitted_resets = video.submitted_resets;
		stats->decoded_frames = video.decoded_frames;
		stats->dropped_queue = video.dropped_queue;
		stats->dropped_backend = video.dropped_backend;
		stats->dropped_tokens = video.dropped_tokens;
		stats->decode_errors = video.decode_errors;
		stats->frame_hits = video.frame_hits;
		stats->frame_misses = video.frame_misses;
		if (struct_size >= sizeof(*stats)) {
			stats->backend_mask = video.backend_mask;
			stats->preferred_backend = video.preferred_backend;
			stats->hardware_decoded_frames = video.hardware_decoded_frames;
			stats->software_decoded_frames = video.software_decoded_frames;
			stats->hardware_fallbacks = video.hardware_fallbacks;
		}
	}
	kiki_gl_renderer_stats_t renderer;
	kiki_gl_renderer_get_stats(runtime->gl_renderer, &renderer);
	stats->renderer_uploads = renderer.video_uploads;
	stats->renderer_misses = renderer.video_misses;
	return KIKI_STATUS_OK;
}
