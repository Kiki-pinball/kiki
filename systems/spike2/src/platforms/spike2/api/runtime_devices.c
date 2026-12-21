#include "api/kiki_runtime_internal.h"

static uint32_t runtime_read_send_counter(void *user, uint8_t node)
{
	kiki_runtime_t *runtime = (kiki_runtime_t *)user;
	return runtime ? kiki_runtime_spike2_read_send_counter(
		runtime->profile, runtime->image.load_bias,
		&runtime->game_memory, node) : 0;
}

static int runtime_read_firmware_version(
	void *user, uint8_t node, uint8_t *v1, uint8_t *v2, uint8_t *v3,
	uint8_t *v0)
{
	kiki_runtime_t *runtime = (kiki_runtime_t *)user;
	return runtime ? kiki_runtime_spike2_read_firmware_version(
		runtime->profile, runtime->image.load_bias,
		&runtime->game_memory, node, v1, v2, v3, v0) : 0;
}

static void runtime_fill_inputs(void *user, uint8_t node, uint8_t bytes[16])
{
	kiki_runtime_t *runtime = (kiki_runtime_t *)user;
	if (runtime) {
		(void)kiki_runtime_spike2_service_driver_feedback(
			&runtime->driver_feedback);
		spike2_input_fill_node(&runtime->inputs, node, bytes);
	}
}

static uint64_t runtime_fill_uart_inputs(
	void *user, uint8_t node, uint8_t bytes[16])
{
	kiki_runtime_t *runtime = (kiki_runtime_t *)user;
	if (!runtime)
		return 0;
	(void)kiki_runtime_spike2_service_driver_feedback(
		&runtime->driver_feedback);
	/* Reel-style steppers report completion a settle time after their
	 * command; the guest's own switch polls are the clock that reports it,
	 * so a host that never polls still sees the mechanism finish. */
	/* A ramped stepper (JP's T-Rex) streams its running position on the same
	 * clock, so a host follows the node's trapezoid step by step. */
	kiki_runtime_spike2_stepper_publish(&runtime->inputs,
		&runtime->output_sink, runtime_device_now_ms(runtime));
	return spike2_input_fill_node_with_sequence(
		&runtime->inputs, node, bytes);
}

static uint64_t runtime_peek_uart_inputs(void *user, uint8_t node, uint8_t bytes[16])
{
	kiki_runtime_t *runtime = (kiki_runtime_t *)user;
	if (!runtime) return 0;
	/* Mechanism completion must still progress when no board currently wants
	 * service, but polling cannot drain its retained press/release transitions. */
	(void)kiki_runtime_spike2_service_driver_feedback(&runtime->driver_feedback);
	kiki_runtime_spike2_stepper_publish(&runtime->inputs,
		&runtime->output_sink, runtime_device_now_ms(runtime));
	return spike2_input_peek_node(&runtime->inputs, node, bytes);
}

static void runtime_observe_uart_inputs(void *user, uint8_t node, uint8_t bytes[16])
{
	kiki_runtime_t *runtime = (kiki_runtime_t *)user;
	if (runtime) spike2_input_observe_node(&runtime->inputs, node, bytes);
}

static uint16_t runtime_observe_sensor(void *user, uint8_t node, uint8_t base)
{
	kiki_runtime_t *runtime = (kiki_runtime_t *)user;
	return runtime ? spike2_input_observe_sensor(&runtime->inputs, node, base) : 0x800;
}

static int runtime_uart_switch_closed(void *user, uint8_t node, uint8_t bit)
{
	kiki_runtime_t *runtime = (kiki_runtime_t *)user;
	if (!runtime)
		return -1;
	return spike2_input_wire_visible_closed(&runtime->inputs, node, bit);
}

/* A spinner motor's runtime-owned position optos (spike2_uart.c). Only the
 * host motor tick calls this: kiki_runtime_poll_outputs holds device access
 * and the kernel's UART lock, as guest switch scans hold that lock too. */
static int runtime_uart_set_switch(
	void *user, uint8_t node, uint8_t bit, int closed)
{
	kiki_runtime_t *runtime = (kiki_runtime_t *)user;
	if (!runtime || !runtime->profile)
		return -1;
	const machine_switch_t *sw =
		machine_switch_lookup_by_channel_bit(runtime->profile, node, bit);
	if (!sw || !sw->manual_id || !sw->manual_id[0])
		return -1;
	spike2_input_set_result_t result;
	int status = spike2_input_set_switch_id_with_result(
		&runtime->inputs, sw->manual_id, closed != 0, &result);
	if (status == SPIKE2_INPUT_RETRY)
		return 1;
	if (status != 0)
		return -1;
	if (result.changed)
		runtime_publish_spike2_switch_change(runtime, result.channel,
			result.bit_index, closed != 0, runtime_device_now_ms(runtime));
	return 0;
}

static uint16_t runtime_sample_sensor(void *user, uint8_t node, uint8_t base)
{
	kiki_runtime_t *runtime = (kiki_runtime_t *)user;
	return spike2_input_sample_sensor(&runtime->inputs, node, base);
}

/* Stepper-block callbacks: kiki_runtime_spike2.c owns the logic so its tests
 * call the same code. */
static void runtime_stepper_home(
	void *user, uint8_t node, uint8_t stepper_index)
{
	kiki_runtime_t *runtime = (kiki_runtime_t *)user;
	if (!runtime)
		return;
	kiki_runtime_spike2_stepper_home(&runtime->inputs,
		&runtime->output_sink, runtime_device_now_ms(runtime), node, stepper_index);
}

static void runtime_stepper_move(
	void *user, uint8_t node, uint8_t stepper_index, int16_t step_delta)
{
	kiki_runtime_t *runtime = (kiki_runtime_t *)user;
	if (!runtime)
		return;
	kiki_runtime_spike2_stepper_move(&runtime->inputs,
		&runtime->output_sink, runtime_device_now_ms(runtime), node, stepper_index,
		step_delta);
}

static void runtime_stepper_move_ramp(void *user, uint8_t node,
	uint8_t stepper_index, int16_t step_delta,
	uint32_t speed, uint32_t accel, uint32_t decel)
{
	kiki_runtime_t *runtime = (kiki_runtime_t *)user;
	if (!runtime)
		return;
	kiki_runtime_spike2_stepper_move_ramp(&runtime->inputs,
		&runtime->output_sink, runtime_device_now_ms(runtime), node, stepper_index,
		step_delta, speed, accel, decel);
}

/* Host poll (kiki_runtime_poll_outputs -> spike2_uart_motor_tick, under the
 * UART lock): a ramped stepper's running position on the host's clock. */
static void runtime_stepper_service(void *user, uint64_t now_ms)
{
	kiki_runtime_t *runtime = (kiki_runtime_t *)user;
	if (!runtime)
		return;
	kiki_runtime_spike2_stepper_publish(&runtime->inputs,
		&runtime->output_sink, now_ms);
}

static void runtime_stepper_stop(void *user, uint8_t node, uint8_t index)
{
	kiki_runtime_t *runtime = (kiki_runtime_t *)user;
	if (!runtime)
		return;
	kiki_runtime_spike2_stepper_stop(&runtime->inputs,
		&runtime->output_sink, runtime_device_now_ms(runtime), node, index);
}

static int runtime_stepper_status(void *user, uint8_t node,
	uint8_t index, uint8_t body[5])
{
	kiki_runtime_t *runtime = (kiki_runtime_t *)user;
	if (!runtime)
		return 0;
	return kiki_runtime_spike2_stepper_status(&runtime->inputs,
		runtime_device_now_ms(runtime), node, index, body);
}

static int runtime_observe_stepper_status(void *user, uint8_t node,
	uint8_t index, uint8_t body[5])
{
	kiki_runtime_t *runtime = (kiki_runtime_t *)user;
	return runtime ? spike2_input_stepper_observe_status(&runtime->inputs,
		runtime_device_now_ms(runtime), node, index, body) : 0;
}

static int runtime_stepper_home_active(
	void *user, uint8_t node, uint8_t stepper_index)
{
	kiki_runtime_t *runtime = (kiki_runtime_t *)user;
	return runtime ? spike2_input_stepper_home_active(
		&runtime->inputs, node, stepper_index) : 0;
}

int runtime_driver_observer(
	uint8_t slot, uint8_t index, const machine_driver_t *driver,
	uint8_t level, uint16_t duration_ms, const char *source, void *user)
{
	kiki_runtime_t *runtime = (kiki_runtime_t *)user;
	if (!runtime)
		return 1;
	/* A CoilConfig frame carries the driver's configured kick/hold PWM, not a
	 * drive level, and the game refreshes it periodically across every coil.
	 * Feeding it to mech feedback acknowledges moves no coil ever made. */
	if (strcmp(devbus_driver_op_from_source(source), "config") == 0)
		return 1;
	/* Releases reach the adapter too: a cam-switch motor stops turning when
	 * its driver is released. The name-keyed mechs below answer fires only. */
	return kiki_runtime_spike2_feedback_driver_observer(
		slot, index, driver, level, duration_ms, source,
		&runtime->driver_feedback);
}

/* Spike 2 motor-position sink: a node-bus motor block runs its closed loop
 * on the node board. Device kind disambiguates a mech from a coil sharing
 * the same (slot,dr_idx) address. This is
 * a separate mechanism from the stepper path (runtime_stepper_home/move,
 * LED-opcode-driven mechs) -- the two opcode ranges never overlap. No output
 * lock here: guest UART writes and host motor ticks are serialized by the
 * kernel's UART lock. Reset/restore exclude guest execution and host device
 * access before publishing. These callers serialize the ring's producers. */
static void runtime_spike2_motor_event(
	void *user, uint8_t node, uint8_t motor, int16_t position)
{
	kiki_runtime_t *runtime = (kiki_runtime_t *)user;
	if (!runtime || !runtime->profile)
		return;
	const machine_profile_t *profile = runtime->profile;
	const machine_driver_t *mech = NULL;
	for (size_t index = 0; index < profile->driver_count; index++) {
		const machine_driver_t *candidate = &profile->drivers[index];
		if (candidate->slot != node || candidate->dr_idx != motor)
			continue;
		if (candidate->kind != MACHINE_DRIVER_MOTOR &&
		    candidate->kind != MACHINE_DRIVER_SERVO)
			continue;
		mech = candidate;
		break;
	}
	if (!mech || !mech->manual_id || !mech->manual_id[0])
		return;
	uint32_t manual_id = (uint32_t)strtoul(mech->manual_id, NULL, 10);
	(void)kiki_output_ring_push(&runtime->outputs, KIKI_OUTPUT_MOTOR,
		manual_id, (uint32_t)(int32_t)position, 0, 0, runtime_device_now_ms(runtime));
	if (runtime->devbus)
		kiki_devbus_note_servo(runtime->devbus, node, motor, 1u,
			(uint16_t)position, 0u, "spike2_motor");
}

static void runtime_node_lcd_log_frame(kiki_runtime_t *runtime, uint8_t panel,
	uint32_t frame, uint8_t brightness, uint64_t now_ns)
{
	const kiki_node_lcd_display_t *d = &runtime->node_lcd_display;
	const uint8_t *px = d->rgb24;
	if (panel >= 4u)
		return;
	struct runtime_node_lcd_log *l = &runtime->node_lcd_log[panel];
	/* Report a burst's rate-limited lines, and the frame it settled on, on the
	 * first publish of any kind after its window closes (the ROM re-selects its
	 * resting frame every few seconds), so the final frame is never lost. */
	if (l->suppressed && (now_ns - l->window_ns >= UINT64_C(1000000000) ||
	    now_ns < l->window_ns)) {
		kiki_run_log_printf("nodebus_bridge.log",
			"[node-lcd] panel=%u %u frame lines rate-limited; last frame=%u\n",
			(unsigned)panel, l->suppressed, l->last_suppressed);
		l->suppressed = 0;
	}
	int frame_changed = !l->seen || l->frame != frame;
	if (!frame_changed) {
		if (l->brightness == brightness ||
		    now_ns - l->bright_ns < UINT64_C(100000000))
			return;
		l->bright_ns = now_ns;
		l->brightness = brightness;
		kiki_run_log_printf("nodebus_bridge.log",
			"[node-lcd] t=%.3f panel=%u frame=%u brightness=%u"
			" content=%d rgb0=%02x%02x%02x\n",
			(double)now_ns / 1e9, (unsigned)panel, frame,
			(unsigned)brightness, d->content_available, px[0], px[1], px[2]);
		return;
	}
	l->seen = 1;
	l->frame = frame;
	l->brightness = brightness;
	l->bright_ns = now_ns;
	if (now_ns - l->window_ns >= UINT64_C(1000000000) ||
	    now_ns < l->window_ns) {
		l->window_ns = now_ns;
		l->in_window = 0;
	}
	if (l->in_window >= 20u) {
		++l->suppressed;
		l->last_suppressed = frame;
		return;
	}
	++l->in_window;
	kiki_run_log_printf("nodebus_bridge.log",
		"[node-lcd] t=%.3f panel=%u frame=%u brightness=%u"
		" content=%d rgb0=%02x%02x%02x\n",
		(double)now_ns / 1e9, (unsigned)panel, frame, (unsigned)brightness,
		d->content_available, px[0], px[1], px[2]);
}

static void runtime_node_lcd_frame(void *user, uint8_t node, uint8_t panel,
	uint32_t frame, uint8_t brightness, uint64_t now_ns)
{
	kiki_runtime_t *runtime = user;
	const machine_node_lcd_display_t *display = runtime->profile
		? runtime->profile->node_lcd_display : NULL;
	if (!runtime->node_lcd_display_available || !display ||
	    display->node != node || display->panel != panel)
		return;
	kiki_node_lcd_display_publish(&runtime->node_lcd_display,
		frame, brightness, now_ns);
	/* Logged after publishing so the line shows what the panel now holds. */
	if (runtime_node_lcd_log_enabled())
		runtime_node_lcd_log_frame(runtime, panel, frame, brightness, now_ns);
}

int runtime_initialize_spike2_devices(
	kiki_runtime_t *runtime, int report_feedback_diagnostics)
{
	kiki_runtime_spike2_feedback_destroy(&runtime->driver_feedback);
	spike2_input_init(&runtime->inputs, runtime->profile);
	runtime_initialize_outputs(runtime);
	size_t invalid_feedback = kiki_runtime_spike2_feedback_init(
		&runtime->driver_feedback, &runtime->inputs,
		&runtime->output_sink, runtime_feedback_clock, runtime);
	if (!kiki_runtime_spike2_feedback_preallocate(
		&runtime->driver_feedback, 2048u)) {
		kiki_runtime_spike2_feedback_destroy(&runtime->driver_feedback);
		return 0;
	}
	if (invalid_feedback && report_feedback_diagnostics)
		kiki_run_log_fprintf(stderr, "runtime.log",
			"[kiki] ignored %zu invalid Spike-2 driver-feedback mapping(s) "
			"in profile %s\n",
			invalid_feedback,
			runtime->profile_id[0] ? runtime->profile_id : "(unknown)");
	spike2_uart_config_t uart_config = {
		.profile = runtime->profile,
		.optional_feature_mask = runtime->optional_node_features,
		.optional_feature_mask_valid = 1,
		.output_sink = &runtime->output_sink,
		.callback_user = runtime,
		.read_send_counter = runtime_read_send_counter,
		.read_firmware_version = runtime_read_firmware_version,
		.fill_inputs = runtime_fill_uart_inputs,
		.peek_inputs = runtime_peek_uart_inputs,
		.sample_sensor = runtime_sample_sensor,
		.observe_inputs = runtime_observe_uart_inputs,
		.observe_sensor = runtime_observe_sensor,
		.monotonic_ns = runtime_uart_monotonic_ns,
		.qr_pending = runtime_qr_pending,
		.qr_chunk = runtime_qr_chunk,
		.observe_qr_pending = runtime_observe_qr_pending,
		.observe_qr_chunk = runtime_observe_qr_chunk,
		.qr_reader_disconnected =
			(runtime->flags &
			 KIKI_RUNTIME_FLAG_QR_READER_DISCONNECTED) != 0,
		.stepper_home = runtime_stepper_home,
		.stepper_stop = runtime_stepper_stop,
		.stepper_move = runtime_stepper_move,
		.stepper_move_ramp = runtime_stepper_move_ramp,
		.stepper_service = runtime_stepper_service,
		.stepper_home_active = runtime_stepper_home_active,
		.stepper_status = runtime_stepper_status,
		.observe_stepper_status = runtime_observe_stepper_status,
		.motor_event = runtime_spike2_motor_event,
		.switch_closed = runtime_uart_switch_closed,
		.set_switch = runtime_uart_set_switch,
		.lcd_frame = runtime_node_lcd_frame,
		.reply_trace_enabled = runtime->uart_reply_trace_enabled,
		.reply_trace_node = runtime->uart_reply_trace_node,
		.reply_trace_command = runtime->uart_reply_trace_command,
		.read_trace_enabled = runtime->uart_read_trace_enabled,
		.read_trace_requested_length_min =
			runtime->uart_read_trace_requested_length_min,
		.read_trace_requested_length_max =
			runtime->uart_read_trace_requested_length_max,
		.read_trace_destination_enabled =
			runtime->uart_read_trace_destination_enabled,
		.read_trace_destination_address =
			runtime->uart_read_trace_destination_address,
		/* Reference node-bus contract; KIKI_NODEBUS_CONTRACT=legacy restores
		 * the temporary reservation gate. See runtime_nodebus_contract_legacy. */
		.admit_without_sink_reservation =
			!runtime_nodebus_contract_legacy(),
	};
	kiki_node_bridge_bind_uart(runtime->node_bridge, &uart_config);
	spike2_uart_init(&runtime->uart, &uart_config);
	spike2_spi_init(&runtime->spi);
	spike2_spi_set_input_source(
		&runtime->spi, runtime, runtime_fill_inputs);
	spike2_i2c_persistence_t persistence =
		runtime_i2c_persistence(runtime);
	spike2_i2c_init(&runtime->i2c, &persistence);
	runtime->i2c.write_observer = spike_audio_gain_i2c;
	runtime->i2c.write_observer_user = &runtime->audio_gain;
	return 1;
}

void runtime_reset_spike2_devices(kiki_runtime_t *runtime)
{
	runtime_reset_outputs(runtime);
	spike2_input_reset(&runtime->inputs);
	spike2_uart_reset(&runtime->uart);
	arm32_linux_notify_node_request_space(&runtime->linux);
	spike2_spi_reset(&runtime->spi);
	spike2_i2c_reset(&runtime->i2c);
}
