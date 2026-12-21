#ifndef KIKI_VIDEO_PROTOCOL_H
#define KIKI_VIDEO_PROTOCOL_H

#include <stdint.h>

#ifdef __cplusplus
extern "C" {
#endif

#define KIKI_VIDEO_PROTOCOL_MAGIC UINT32_C(0x4b564944)
#define KIKI_VIDEO_PROTOCOL_VERSION UINT16_C(1)

#define KIKI_VIDEO_MAX_EXTRADATA_BYTES (UINT32_C(1024) * UINT32_C(1024))
#define KIKI_VIDEO_MAX_PACKET_BYTES \
	(UINT32_C(4) * UINT32_C(1024) * UINT32_C(1024))

enum kiki_video_protocol_op {
	KIKI_VIDEO_OP_CONFIG = 1,
	KIKI_VIDEO_OP_PACKET = 2,
	KIKI_VIDEO_OP_RESET = 3,
	KIKI_VIDEO_OP_ACQUIRE_FRAME = 4,
	KIKI_VIDEO_OP_RELEASE_FRAME = 5,
	/* Release the stream and its retained frames. The ARM32 transport
	 * also uses the synchronous reset payload for this operation. */
	KIKI_VIDEO_OP_CLOSE_STREAM = 7,
	/* Legacy packet payload; complete this packet and acquire its stream's
	 * next available frame in one exchange. Returns acquire_response.
	 * EAGAIN means the packet was consumed but the codec needs more input. */
	KIKI_VIDEO_OP_PACKET_ACQUIRE = 10
};

enum kiki_video_codec_id {
	KIKI_VIDEO_CODEC_H264 = 27,
	KIKI_VIDEO_CODEC_HEVC = 173
};

enum kiki_video_packet_flags {
	KIKI_VIDEO_PACKET_FLAG_NONE = 0,
	KIKI_VIDEO_PACKET_FLAG_DISCONTINUITY = 1u << 0,
	/* avcodec_send_packet(context, NULL): drain delayed frames, then EOF. */
	KIKI_VIDEO_PACKET_FLAG_NULL = UINT32_C(0x80000000)
};

#pragma pack(push, 1)

typedef struct kiki_video_message_header {
	uint32_t magic;
	uint16_t version;
	uint16_t op;
	uint32_t payload_bytes;
} kiki_video_message_header_t;

typedef struct kiki_video_config_payload {
	uint32_t stream_cookie;
	uint32_t extradata_bytes;
} kiki_video_config_payload_t;

typedef struct kiki_video_packet_payload {
	uint32_t stream_cookie;
	uint32_t token;
	uint64_t timestamp_ns;
	uint32_t flags;
	uint32_t encoded_bytes;
} kiki_video_packet_payload_t;

typedef struct kiki_video_reset_payload {
	uint32_t stream_cookie;
} kiki_video_reset_payload_t;

enum kiki_video_frame_response_status {
	KIKI_VIDEO_FRAME_RESPONSE_READY = 0,
	KIKI_VIDEO_FRAME_RESPONSE_EAGAIN = 1,
	KIKI_VIDEO_FRAME_RESPONSE_EOF = 2,
	KIKI_VIDEO_FRAME_RESPONSE_ERROR = 3
};

/* token: 0 = the next frame in presentation order, a sentinel = that exact
 * frame, KIKI_VIDEO_ACQUIRE_TOKEN_PEEK = acquire nothing, only report the
 * stream's counts (status EAGAIN). */
#define KIKI_VIDEO_ACQUIRE_TOKEN_PEEK 0xffffffffu
/* Complete work already submitted before acquiring the next frame. Does not
 * wait for future input: EAGAIN still means the codec needs another packet.
 * Existing token 0 and PEEK retain their nonblocking behavior. */
#define KIKI_VIDEO_ACQUIRE_TOKEN_SYNC 0xfffffffeu

typedef struct kiki_video_acquire_payload {
	uint32_t stream_cookie;
	uint32_t token;
} kiki_video_acquire_payload_t;

typedef struct kiki_video_acquire_response {
	int32_t status;
	uint32_t sentinel;
	uint32_t width;
	uint32_t height;
	uint32_t stride_bytes;
	uint32_t format;
	int64_t pts;
	/* Flow control for the guest's packet gate, valid for every status:
	 * decoded frames of this stream waiting in the host store (not yet
	 * acquired), and packets of this stream still queued for the decoder. */
	uint32_t pending_frames;
	uint32_t queued_packets;
} kiki_video_acquire_response_t;

typedef struct kiki_video_release_payload {
	uint32_t sentinel;
} kiki_video_release_payload_t;

#pragma pack(pop)

#if defined(__cplusplus)
static_assert(sizeof(kiki_video_message_header_t) == 12,
	"video message header must remain packed");
static_assert(sizeof(kiki_video_config_payload_t) == 8,
	"video config payload must remain packed");
static_assert(sizeof(kiki_video_packet_payload_t) == 24,
	"video packet payload must remain packed");
static_assert(sizeof(kiki_video_reset_payload_t) == 4,
	"video reset payload must remain packed");
static_assert(sizeof(kiki_video_acquire_payload_t) == 8,
	"video acquire payload must remain packed");
static_assert(sizeof(kiki_video_acquire_response_t) == 40,
	"video acquire response must remain packed");
static_assert(sizeof(kiki_video_release_payload_t) == 4,
	"video release payload must remain packed");
#elif defined(__STDC_VERSION__) && __STDC_VERSION__ >= 201112L
_Static_assert(sizeof(kiki_video_message_header_t) == 12,
	"video message header must remain packed");
_Static_assert(sizeof(kiki_video_config_payload_t) == 8,
	"video config payload must remain packed");
_Static_assert(sizeof(kiki_video_packet_payload_t) == 24,
	"video packet payload must remain packed");
_Static_assert(sizeof(kiki_video_reset_payload_t) == 4,
	"video reset payload must remain packed");
_Static_assert(sizeof(kiki_video_acquire_payload_t) == 8,
	"video acquire payload must remain packed");
_Static_assert(sizeof(kiki_video_acquire_response_t) == 40,
	"video acquire response must remain packed");
_Static_assert(sizeof(kiki_video_release_payload_t) == 4,
	"video release payload must remain packed");
#endif

#ifdef __cplusplus
}
#endif

#endif /* KIKI_VIDEO_PROTOCOL_H */
