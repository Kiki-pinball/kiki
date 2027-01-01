/* Included by harness.c. Only the transport is fake. */
#include "video/kiki_video_protocol.h"
#include "platforms/spike2/guest/headless/spike2_media_protocol.h"

enum { clip_size = 65539, frame_ns = 1000000 };

static struct {
	unsigned opened, closed, seeks, appended, acquired, released, frame;
	int decode_error;
} host;

static int transfer_video_message(uint16_t op, const void *payload, uint32_t bytes,
	const void *trailing, uint32_t count, void *response, uint32_t capacity)
{
	if (op == KIKI_VIDEO_OP_RELEASE_FRAME) {
		const kiki_video_release_payload_t *release = payload;
		check(bytes == sizeof(*release) && release->sentinel);
		__atomic_add_fetch(&host.released, 1, __ATOMIC_RELAXED);
		return 0;
	}
	const kiki_media_request_t *request = payload;
	check(bytes == sizeof(*request) && request->cookie);
	if (op == KIKI_MEDIA_NEXT) {
		kiki_video_acquire_response_t *frame = response;
		check(capacity == sizeof(*frame));
		*frame = (kiki_video_acquire_response_t){0};
		if (host.decode_error) frame->status = KIKI_VIDEO_FRAME_RESPONSE_ERROR;
		else if (host.frame == 3) frame->status = KIKI_VIDEO_FRAME_RESPONSE_EOF;
		else {
			frame->width = 64;
			frame->height = 48;
			frame->sentinel = ++host.acquired;
			frame->pts = frame_ns * host.frame++;
		}
		return 0;
	}
	kiki_media_info_t *info = response;
	check(capacity == sizeof(*info));
	*info = (kiki_media_info_t){0, 64, 48, 3 * frame_ns};
	switch (op) {
	case KIKI_MEDIA_BEGIN:
		check(request->value == clip_size);
		host.appended = 0;
		break;
	case KIKI_MEDIA_APPEND:
		check(request->value == host.appended && count <= 65536 && count);
		for (unsigned i = 0; i < count; i++)
			check(((const uint8_t *)trailing)[i] == (uint8_t)(host.appended + i));
		host.appended += count;
		break;
	case KIKI_MEDIA_OPEN:
	case KIKI_MEDIA_OPEN_FD:
		check(op == KIKI_MEDIA_OPEN ? host.appended == clip_size : request->value >= 0);
		host.opened++;
		host.frame = 0;
		break;
	case KIKI_MEDIA_SEEK:
		check(request->value == frame_ns);
		host.frame = 1;
		host.seeks++;
		break;
	case KIKI_MEDIA_CLOSE:
		host.closed++;
		break;
	default:
		check(0);
	}
	return 0;
}

static int exchange_video_message(uint16_t op, const void *payload, uint32_t bytes,
	void *response, uint32_t capacity)
{
	return transfer_video_message(op, payload, bytes, NULL, 0, response, capacity);
}
