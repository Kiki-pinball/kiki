#include "video/kiki_video_ff.h"
#include "video/kiki_video_protocol.h"
#include "tests/video/h264_bframes.h"
#include "tests/video/hevc_single_idr.h"

#include <limits.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include "media_guard.h"

#ifdef _WIN32
#define WIN32_LEAN_AND_MEAN
#include <windows.h>
#endif

enum { CLIP_FRAMES = 9, FRAME_BYTES = 16 * 16 * 4 };
static const uint8_t *const slices[CLIP_FRAMES] = {
	bframe_nal_0, bframe_nal_1, bframe_nal_2, bframe_nal_3,
	bframe_nal_4, bframe_nal_5, bframe_nal_6, bframe_nal_7, bframe_nal_8
};
static const size_t slice_sizes[CLIP_FRAMES] = {
	sizeof(bframe_nal_0), sizeof(bframe_nal_1), sizeof(bframe_nal_2),
	sizeof(bframe_nal_3), sizeof(bframe_nal_4), sizeof(bframe_nal_5),
	sizeof(bframe_nal_6), sizeof(bframe_nal_7), sizeof(bframe_nal_8)
};
static const unsigned display_positions[CLIP_FRAMES] = {0, 3, 1, 2, 6, 4, 5, 8, 7};
static unsigned failures;

static int check_result(int passed, const char *expression, int line)
{
	if (!passed) {
		fprintf(stderr, "FAIL %s:%d: %s\n", __FILE__, line, expression);
		++failures;
	}
	return passed;
}
#define CHECK(expression) check_result((expression) != 0, #expression, __LINE__)

typedef struct caller_input {
	uint8_t *allocation;
	uint8_t *data;
	size_t allocation_bytes;
	size_t data_bytes;
} caller_input_t;

static int create_caller_input(caller_input_t *input,
	const uint8_t *data, size_t data_bytes)
{
	memset(input, 0, sizeof(*input));
#ifdef _WIN32
	SYSTEM_INFO system_information;
	GetSystemInfo(&system_information);
	size_t page_bytes = system_information.dwPageSize;
	if (!CHECK(data_bytes > 0 && data_bytes <= page_bytes)) {
		return 0;
	}
	input->allocation_bytes = 2 * page_bytes;
	input->allocation = VirtualAlloc(NULL, input->allocation_bytes,
		MEM_RESERVE | MEM_COMMIT, PAGE_READWRITE);
	if (!CHECK(input->allocation != NULL)) {
		return 0;
	}
	DWORD previous_protection;
	if (!CHECK(VirtualProtect(input->allocation + page_bytes, page_bytes,
		PAGE_NOACCESS, &previous_protection))) {
		VirtualFree(input->allocation, 0, MEM_RELEASE);
		memset(input, 0, sizeof(*input));
		return 0;
	}
	/* There is no decoder padding in the caller's readable allocation. */
	input->data = input->allocation + page_bytes - data_bytes;
#else
	input->allocation = (uint8_t *)malloc(data_bytes);
	if (!CHECK(input->allocation != NULL)) {
		return 0;
	}
	input->allocation_bytes = data_bytes;
	input->data = input->allocation;
#endif
	input->data_bytes = data_bytes;
	memcpy(input->data, data, data_bytes);
	return 1;
}

static int withdraw_caller_input(caller_input_t *input)
{
#ifdef _WIN32
	/* Revoke access immediately after submission. Keep the address reserved
	 * until decoder destruction so allocator reuse cannot hide stale reads. */
	DWORD previous_protection;
	if (!CHECK(VirtualProtect(input->allocation, input->allocation_bytes,
		PAGE_NOACCESS, &previous_protection))) {
		return 0;
	}
#else
	memset(input->data, 0xa5, input->data_bytes);
	free(input->allocation);
	input->allocation = NULL;
#endif
	input->data = NULL;
	return 1;
}

static void release_caller_input(caller_input_t *input)
{
#ifdef _WIN32
	if (input->allocation) {
		CHECK(VirtualFree(input->allocation, 0, MEM_RELEASE));
	}
#else
	free(input->allocation);
#endif
	memset(input, 0, sizeof(*input));
}

static size_t write_configuration(uint8_t *configuration)
{
	static const uint8_t start_code[4] = {0, 0, 0, 1};
	size_t configuration_bytes = 0;
	memcpy(configuration, start_code, sizeof(start_code));
	configuration_bytes += sizeof(start_code);
	memcpy(configuration + configuration_bytes, bframe_sps, sizeof(bframe_sps));
	configuration_bytes += sizeof(bframe_sps);
	memcpy(configuration + configuration_bytes, start_code, sizeof(start_code));
	configuration_bytes += sizeof(start_code);
	memcpy(configuration + configuration_bytes, bframe_pps, sizeof(bframe_pps));
	return configuration_bytes + sizeof(bframe_pps);
}

static size_t write_packet(uint8_t *packet, unsigned packet_index)
{
	packet[0] = packet[1] = packet[2] = 0;
	packet[3] = 1;
	memcpy(packet + 4, slices[packet_index], slice_sizes[packet_index]);
	return 4 + slice_sizes[packet_index];
}

static void release_frames(kiki_video_ff_frame_t *frames, uint32_t frame_count)
{
	for (uint32_t frame_index = 0; frame_index < frame_count; ++frame_index) {
		kiki_video_ff_frame_release(&frames[frame_index]);
		CHECK(frames[frame_index].rgba == NULL);
		CHECK(frames[frame_index].rgba_bytes == 0);
	}
}

static void collect_frames(kiki_video_ff_frame_t *frames, uint32_t frame_count,
	unsigned *received_frames, kiki_video_ff_frame_t *retained_frame,
	uint8_t *retained_pixels)
{
	if (retained_frame && retained_frame->rgba) {
		CHECK(memcmp(retained_pixels, retained_frame->rgba, FRAME_BYTES) == 0);
	}
	for (uint32_t frame_index = 0; frame_index < frame_count; ++frame_index) {
		kiki_video_ff_frame_t *frame = &frames[frame_index];
		CHECK(*received_frames < CLIP_FRAMES);
		CHECK(frame->packet_timestamp == 713 + (int64_t)*received_frames * 1000);
		CHECK(frame->width == 16 && frame->height == 16);
		CHECK(frame->rgba != NULL && frame->rgba_bytes == FRAME_BYTES);
		if (frame->rgba && frame->rgba_bytes == FRAME_BYTES) {
			for (size_t pixel_offset = 3; pixel_offset < FRAME_BYTES; pixel_offset += 4) {
				CHECK(frame->rgba[pixel_offset] == 255);
			}
			if (retained_frame && !retained_frame->rgba) {
				*retained_frame = *frame;
				memcpy(retained_pixels, frame->rgba, FRAME_BYTES);
				frame->rgba = NULL;
			}
		}
		++*received_frames;
	}
	release_frames(frames, frame_count);
}

static void test_single_idr_has_no_added_frame_delay(void)
{
	/* Reuse the synthetic red 16x16 Constrained Baseline fixture from
	 * spike2_video_decoder.c:test_optional_decode. This stream has no B-frame
	 * reordering: one complete SPS/PPS/IDR packet is enough to display a frame. */
	static const uint8_t packet[] = {
		0, 0, 0, 1, 0x67, 0x42, 0xc0, 0x0a, 0xdd, 0xec, 0x04, 0x40,
		0, 0, 3, 0, 0x40, 0, 0, 3, 0, 0xa3, 0xc4, 0x89, 0xe0,
		0, 0, 0, 1, 0x68, 0xce, 0x0f, 0x2c, 0x80,
		0, 0, 0, 1, 0x65, 0x88, 0x84, 0x04, 0xbc, 0x46, 0x28, 0,
		0x0a, 0x8b, 0xc7, 0, 1, 0x28, 0xd8, 0xe0, 0, 0x2f, 0xad, 0x80
	};
	kiki_video_ff_session_t *session = NULL;
	kiki_video_ff_frame_t frames[KIKI_VIDEO_FF_MAX_OUTPUT_FRAMES] = {{0}};
	uint32_t frame_count = 0;
	char error[256] = "";
	if (!CHECK(kiki_video_ff_session_create(KIKI_VIDEO_CODEC_H264, NULL, 0,
		&session, error, sizeof(error)) == 0)) {
		goto cleanup;
	}
	if (!CHECK(kiki_video_ff_session_decode(session, packet, sizeof(packet),
		81000, 911, 911, 1, 1, 90000, frames,
		KIKI_VIDEO_FF_MAX_OUTPUT_FRAMES, &frame_count, error, sizeof(error)) == 0)) {
		goto cleanup;
	}
	/* Do not feed a future packet or drain to satisfy this assertion. */
	if (CHECK(frame_count == 1)) {
		CHECK(frames[0].packet_timestamp == 911);
		CHECK(frames[0].timestamp_ns == 81000);
		CHECK(frames[0].width == 16 && frames[0].height == 16);
		CHECK(frames[0].rgba != NULL && frames[0].rgba_bytes == FRAME_BYTES);
	}

cleanup:
	release_frames(frames, frame_count);
	kiki_video_ff_session_destroy(session);
}

static void test_hevc_single_idr_has_no_added_frame_delay(void)
{
	enum { HEVC_FRAME_BYTES = 64 * 64 * 4, PLAYBACK_COUNT = 2 };
	caller_input_t inputs[PLAYBACK_COUNT] = {{0}};
	kiki_video_ff_session_t *session = NULL;
	kiki_video_ff_frame_t frames[KIKI_VIDEO_FF_MAX_OUTPUT_FRAMES] = {{0}};
	kiki_video_ff_frame_t retained_frame = {0};
	uint8_t first_playback_pixels[HEVC_FRAME_BYTES];
	uint32_t frame_count = 0;
	char error[256] = "";
	if (!CHECK(kiki_video_ff_session_create(KIKI_VIDEO_CODEC_HEVC, NULL, 0,
		&session, error, sizeof(error)) == 0)) {
		goto cleanup;
	}
	for (unsigned playback_index = 0; playback_index < PLAYBACK_COUNT; ++playback_index) {
		caller_input_t *input = &inputs[playback_index];
		if (!create_caller_input(input, hevc_single_idr_packet, sizeof(hevc_single_idr_packet))) {
			goto cleanup;
		}
		uint64_t expected_timestamp = UINT64_C(81000) + playback_index;
		int64_t expected_packet_timestamp = 911 + (int64_t)playback_index * 1000;
		int result = kiki_video_ff_session_decode(session, input->data, input->data_bytes,
			expected_timestamp, expected_packet_timestamp, expected_packet_timestamp, 1, 1, 30,
			frames, KIKI_VIDEO_FF_MAX_OUTPUT_FRAMES, &frame_count, error, sizeof(error));
		if (!withdraw_caller_input(input) || !CHECK(result == 0)) {
			fprintf(stderr, "single-frame HEVC decoding: %s\n", error);
			goto cleanup;
		}
		/* This stream has no reorder delay. Future packets or draining must not
		 * be necessary, including after a flush and reuse of the same session. */
		if (!CHECK(frame_count == 1)) {
			goto cleanup;
		}
		kiki_video_ff_frame_t *frame = &frames[0];
		if (!CHECK(frame->packet_timestamp == expected_packet_timestamp &&
			frame->timestamp_ns == expected_timestamp && frame->width == 64 && frame->height == 64 &&
			frame->rgba != NULL && frame->rgba_bytes == HEVC_FRAME_BYTES)) {
			goto cleanup;
		}
		if (playback_index == 0) {
			memcpy(first_playback_pixels, frame->rgba, sizeof(first_playback_pixels));
			retained_frame = *frame;
			memset(frame, 0, sizeof(*frame));
		} else {
			CHECK(memcmp(first_playback_pixels, frame->rgba, sizeof(first_playback_pixels)) == 0);
		}
		release_frames(frames, frame_count);
		frame_count = 0;
		kiki_video_ff_session_flush(session);
		CHECK(memcmp(first_playback_pixels, retained_frame.rgba, sizeof(first_playback_pixels)) == 0);
	}

cleanup:
	release_frames(frames, frame_count);
	kiki_video_ff_session_destroy(session);
	if (retained_frame.rgba) {
		CHECK(memcmp(first_playback_pixels, retained_frame.rgba, sizeof(first_playback_pixels)) == 0);
	}
	kiki_video_ff_frame_release(&retained_frame);
	for (unsigned playback_index = 0; playback_index < PLAYBACK_COUNT; ++playback_index) {
		release_caller_input(&inputs[playback_index]);
	}
}

static int decode_packet(kiki_video_ff_session_t *session,
	const uint8_t *packet, size_t packet_bytes, unsigned packet_index,
	kiki_video_ff_frame_t *frames, uint32_t *frame_count)
{
	char error[256] = "";
	int result = kiki_video_ff_session_decode(session, packet, packet_bytes,
		UINT64_C(9000000) + display_positions[packet_index],
		713 + (int64_t)display_positions[packet_index] * 1000,
		(int64_t)packet_index * 1000, packet_index == 0 ? 1u : 0u, 1, 25000,
		frames, KIKI_VIDEO_FF_MAX_OUTPUT_FRAMES, frame_count, error, sizeof(error));
	if (result != 0) {
		fprintf(stderr, "packet %u failed: %s\n", packet_index, error);
	}
	return CHECK(result == 0);
}

static uint32_t test_guarded_inputs_and_output_ownership(void)
{
	caller_input_t inputs[1 + CLIP_FRAMES] = {{0}};
	kiki_video_ff_session_t *session = NULL;
	kiki_video_ff_frame_t frames[KIKI_VIDEO_FF_MAX_OUTPUT_FRAMES] = {{0}};
	kiki_video_ff_frame_t retained_frame = {0};
	uint8_t configuration[64];
	uint8_t retained_pixels[FRAME_BYTES];
	char error[256] = "";
	unsigned received_frames = 0;
	uint32_t frame_count = 0;
	uint32_t drain_burst = 0;
	size_t configuration_bytes = write_configuration(configuration);
	if (!create_caller_input(&inputs[0], configuration, configuration_bytes)) {
		goto cleanup;
	}
	int result = kiki_video_ff_session_create(KIKI_VIDEO_CODEC_H264,
		inputs[0].data, configuration_bytes, &session, error, sizeof(error));
	if (!withdraw_caller_input(&inputs[0]) || !CHECK(result == 0)) {
		fprintf(stderr, "session creation: %s\n", error);
		goto cleanup;
	}
	for (unsigned packet_index = 0; packet_index < CLIP_FRAMES; ++packet_index) {
		uint8_t packet[64];
		size_t packet_bytes = write_packet(packet, packet_index);
		caller_input_t *input = &inputs[1 + packet_index];
		if (!create_caller_input(input, packet, packet_bytes)) {
			goto cleanup;
		}
		int decoded = decode_packet(session, input->data, packet_bytes,
			packet_index, frames, &frame_count);
		int withdrawn = withdraw_caller_input(input);
		if (!decoded || !withdrawn) {
			goto cleanup;
		}
		collect_frames(frames, frame_count, &received_frames, &retained_frame,
			retained_pixels);
		frame_count = 0;
	}
	if (!CHECK(kiki_video_ff_session_drain(session, frames,
		KIKI_VIDEO_FF_MAX_OUTPUT_FRAMES, &frame_count, error, sizeof(error)) == 0)) {
		goto cleanup;
	}
	drain_burst = frame_count;
	collect_frames(frames, frame_count, &received_frames, &retained_frame,
		retained_pixels);
	frame_count = 0;
	CHECK(received_frames == CLIP_FRAMES);
	CHECK(kiki_video_ff_session_drain(session, frames,
		KIKI_VIDEO_FF_MAX_OUTPUT_FRAMES, &frame_count, error, sizeof(error)) == 0);
	CHECK(frame_count == 0);
	if (!CHECK(retained_frame.rgba != NULL)) {
		goto cleanup;
	}
	CHECK(memcmp(retained_pixels, retained_frame.rgba, sizeof(retained_pixels)) == 0);
	kiki_video_ff_session_flush(session);
	kiki_video_ff_session_destroy(session);
	session = NULL;
	CHECK(memcmp(retained_pixels, retained_frame.rgba, sizeof(retained_pixels)) == 0);

cleanup:
	release_frames(frames, frame_count);
	kiki_video_ff_session_destroy(session);
	kiki_video_ff_frame_release(&retained_frame);
	for (size_t input_index = 0; input_index < sizeof(inputs) / sizeof(inputs[0]); ++input_index) {
		release_caller_input(&inputs[input_index]);
	}
	return drain_burst;
}

static kiki_video_ff_session_t *create_session(void)
{
	uint8_t configuration[64];
	size_t configuration_bytes = write_configuration(configuration);
	kiki_video_ff_session_t *session = NULL;
	char error[256];
	CHECK(kiki_video_ff_session_create(KIKI_VIDEO_CODEC_H264, configuration,
		configuration_bytes, &session, error, sizeof(error)) == 0);
	return session;
}

static void test_capacity_and_flush(uint32_t expected_drain_burst)
{
	kiki_video_ff_session_t *session = create_session();
	kiki_video_ff_frame_t frames[KIKI_VIDEO_FF_MAX_OUTPUT_FRAMES] = {{0}};
	uint32_t frame_count = 0;
	char error[256] = "";
	if (!session) {
		return;
	}
	for (unsigned packet_index = 0; packet_index < CLIP_FRAMES; ++packet_index) {
		uint8_t packet[64];
		size_t packet_bytes = write_packet(packet, packet_index);
		if (!decode_packet(session, packet, packet_bytes, packet_index,
			frames, &frame_count)) {
			goto cleanup;
		}
		release_frames(frames, frame_count);
		frame_count = 0;
	}
	/* Invalid capacity must not consume pending frames. */
	frame_count = 99;
	CHECK(kiki_video_ff_session_drain(session, frames, 0, &frame_count,
		error, sizeof(error)) != 0);
	CHECK(frame_count == 0 && error[0] != '\0');
	if (expected_drain_burst > 1) {
		/* Automatic frame threading can retain several frames. Replaying the
		 * measured burst with one slot exercises release of an already exported
		 * frame when the next output exceeds capacity. No thread count is forced. */
		if (!CHECK(kiki_video_ff_session_drain(session, frames, 1, &frame_count,
			error, sizeof(error)) != 0)) {
			goto cleanup;
		}
		CHECK(frame_count == 0 && frames[0].rgba == NULL);
		CHECK(frames[0].rgba_bytes == 0 && error[0] != '\0');
		printf("video_ff_packet: overflow cleanup exercised (%u delayed frames)\n",
			expected_drain_burst);
	} else {
		CHECK(kiki_video_ff_session_drain(session, frames,
			KIKI_VIDEO_FF_MAX_OUTPUT_FRAMES, &frame_count, error, sizeof(error)) == 0);
		CHECK(frame_count == expected_drain_burst);
		release_frames(frames, frame_count);
		frame_count = 0;
		printf("video_ff_packet: no multi-frame drain burst; zero-capacity rejection tested\n");
	}
	/* Both successful drain and failed drain leave the decoder reusable. */
	CHECK(kiki_video_ff_session_drain(session, frames,
		KIKI_VIDEO_FF_MAX_OUTPUT_FRAMES, &frame_count, error, sizeof(error)) == 0);
	CHECK(frame_count == 0);
	uint8_t packet[64];
	size_t packet_bytes = write_packet(packet, 0);
	if (!decode_packet(session, packet, packet_bytes, 0, frames, &frame_count)) {
		goto cleanup;
	}
	release_frames(frames, frame_count);
	frame_count = 0;
	kiki_video_ff_session_flush(session);
	CHECK(kiki_video_ff_session_drain(session, frames,
		KIKI_VIDEO_FF_MAX_OUTPUT_FRAMES, &frame_count, error, sizeof(error)) == 0);
	CHECK(frame_count == 0);
	unsigned received_frames = 0;
	if (!decode_packet(session, packet, packet_bytes, 0, frames, &frame_count)) {
		goto cleanup;
	}
	collect_frames(frames, frame_count, &received_frames, NULL, NULL);
	frame_count = 0;
	CHECK(kiki_video_ff_session_drain(session, frames,
		KIKI_VIDEO_FF_MAX_OUTPUT_FRAMES, &frame_count, error, sizeof(error)) == 0);
	collect_frames(frames, frame_count, &received_frames, NULL, NULL);
	frame_count = 0;
	CHECK(received_frames == 1);

cleanup:
	release_frames(frames, frame_count);
	kiki_video_ff_session_destroy(session);
}

static void test_invalid_arguments(void)
{
	static const uint8_t readable_byte = 0x67;
	kiki_video_ff_session_t *session = NULL;
	char error[256] = "";
	CHECK(kiki_video_ff_session_create(KIKI_VIDEO_CODEC_H264, &readable_byte,
		SIZE_MAX, &session, error, sizeof(error)) != 0);
	CHECK(session == NULL && error[0] != '\0');
	CHECK(kiki_video_ff_session_create(KIKI_VIDEO_CODEC_H264, &readable_byte,
		(size_t)INT_MAX + 1, &session, error, sizeof(error)) != 0);
	CHECK(session == NULL);
	CHECK(kiki_video_ff_session_create(KIKI_VIDEO_CODEC_H264, NULL,
		4, &session, error, sizeof(error)) != 0);
	CHECK(kiki_video_ff_session_create(999, NULL, 0, &session,
		error, sizeof(error)) != 0);
	CHECK(kiki_video_ff_session_create(KIKI_VIDEO_CODEC_H264, NULL,
		0, NULL, error, sizeof(error)) != 0);
	session = create_session();
	if (!session) {
		return;
	}
	struct invalid_decode {
		const uint8_t *data;
		size_t bytes;
		uint32_t time_base_num;
		uint32_t time_base_den;
		uint32_t capacity;
	} cases[] = {
		{NULL, 1, 1, 25, 1}, {&readable_byte, 0, 1, 25, 1},
		{&readable_byte, SIZE_MAX, 1, 25, 1},
		{&readable_byte, (size_t)INT_MAX, 1, 25, 1},
		{&readable_byte, 1, 0, 25, 1},
		{&readable_byte, 1, 1, UINT32_MAX, 1},
		{&readable_byte, 1, 1, 25, 0}
	};
	for (size_t case_index = 0; case_index < sizeof(cases) / sizeof(cases[0]); ++case_index) {
		kiki_video_ff_frame_t output = {0};
		uint32_t frame_count = 99;
		CHECK(kiki_video_ff_session_decode(session, cases[case_index].data,
			cases[case_index].bytes, 0, 0, 0, 0,
			cases[case_index].time_base_num, cases[case_index].time_base_den,
			&output, cases[case_index].capacity, &frame_count,
			error, sizeof(error)) != 0);
		CHECK(frame_count == 0 && output.rgba == NULL && error[0] != '\0');
	}
	kiki_video_ff_frame_t output = {0};
	uint32_t frame_count = 99;
	CHECK(kiki_video_ff_session_decode(NULL, &readable_byte, 1, 0, 0, 0,
		0, 1, 25, &output, 1, &frame_count, error, sizeof(error)) != 0);
	CHECK(frame_count == 0);
	CHECK(kiki_video_ff_session_decode(session, &readable_byte, 1, 0, 0, 0,
		0, 1, 25, NULL, 1, &frame_count, error, sizeof(error)) != 0);
	CHECK(kiki_video_ff_session_decode(session, &readable_byte, 1, 0, 0, 0,
		0, 1, 25, &output, 1, NULL, error, sizeof(error)) != 0);
	CHECK(kiki_video_ff_session_drain(NULL, &output, 1, &frame_count,
		error, sizeof(error)) != 0);
	CHECK(kiki_video_ff_session_drain(session, NULL, 1, &frame_count,
		error, sizeof(error)) != 0);
	CHECK(kiki_video_ff_session_drain(session, &output, 1, NULL,
		error, sizeof(error)) != 0);
	kiki_video_ff_session_destroy(session);
	kiki_video_ff_session_destroy(NULL);
	kiki_video_ff_session_flush(NULL);
	kiki_video_ff_frame_release(NULL);
}

static void test_malformed_packets_recover(void)
{
	uint8_t h264[1024];
	size_t h264_bytes = write_configuration(h264);
	h264_bytes += write_packet(h264 + h264_bytes, 0);
	const uint8_t *clips[] = {h264, hevc_single_idr_packet};
	const size_t sizes[] = {h264_bytes, sizeof(hevc_single_idr_packet)};
	const uint32_t codecs[] = {KIKI_VIDEO_CODEC_H264, KIKI_VIDEO_CODEC_HEVC};
	const size_t cuts[] = {1, 3, 4, 5, 12, 23};
	for (unsigned codec = 0; codec < 2; ++codec) {
		kiki_video_ff_session_t *session = NULL;
		char error[256] = "";
		if (!CHECK(kiki_video_ff_session_create(codecs[codec], NULL, 0,
			&session, error, sizeof(error)) == 0)) continue;
		for (size_t cut = 0; cut < sizeof(cuts) / sizeof(cuts[0]); ++cut) {
			media_guard_t input, outputs;
			if (!CHECK(media_guard_create(&input, cuts[cut]) == 0)) break;
			if (!CHECK(media_guard_create(&outputs, 4 * sizeof(kiki_video_ff_frame_t)) == 0)) {
				media_guard_destroy(&input); break;
			}
			memcpy(input.data, clips[codec], input.bytes);
			kiki_video_ff_frame_t *frames = (void *)outputs.data;
			uint32_t count = 99;
			int result = kiki_video_ff_session_decode(session, input.data, input.bytes,
				0, 0, 0, 0, 1, 30, frames, 4, &count, error, sizeof(error));
			CHECK(count <= 4 && (result == 0 || count == 0));
			release_frames(frames, count);
			/* The adapter must own every byte before the caller revokes input. */
			media_guard_destroy(&input);
			kiki_video_ff_session_flush(session);
			count = 0;
			CHECK(kiki_video_ff_session_decode(session, clips[codec], sizes[codec],
				0, 0, 0, 1, 1, 30, frames, 4, &count, error, sizeof(error)) == 0);
			uint32_t received = count;
			release_frames(frames, count);
			count = 0;
			CHECK(kiki_video_ff_session_drain(session, frames, 4, &count, error, sizeof(error)) == 0);
			received += count;
			release_frames(frames, count);
			CHECK(received == 1);
			kiki_video_ff_session_flush(session);
			media_guard_destroy(&outputs);
		}
		kiki_video_ff_session_destroy(session);
	}
}

int main(void)
{
	char error[256];
	if (!CHECK(kiki_video_ff_load(error, sizeof(error)) == 0)) {
		fprintf(stderr, "%s\n", error);
		return 1;
	}
	test_invalid_arguments();
	test_malformed_packets_recover();
	test_single_idr_has_no_added_frame_delay();
	test_hevc_single_idr_has_no_added_frame_delay();
	uint32_t drain_burst = test_guarded_inputs_and_output_ownership();
	test_capacity_and_flush(drain_burst);
	if (failures) {
		fprintf(stderr, "%u packet adapter test(s) failed\n", failures);
		return 1;
	}
	puts("video_ff_packet: PASS");
	return 0;
}
