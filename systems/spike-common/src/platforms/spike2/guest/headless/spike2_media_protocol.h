#ifndef KIKI_SPIKE2_MEDIA_PROTOCOL_H
#define KIKI_SPIKE2_MEDIA_PROTOCOL_H
#include <stdint.h>

/* Additive commands carried by the existing video device. Each stream has one
 * request owner; CLOSE is required before reusing a cookie for another clip. */
enum {
	KIKI_MEDIA_BEGIN = 100,
	KIKI_MEDIA_APPEND,
	KIKI_MEDIA_OPEN,
	KIKI_MEDIA_NEXT,
	KIKI_MEDIA_SEEK,
	KIKI_MEDIA_CLOSE,
	/* Guest fd, resolved by the kernel; never a host pathname or pointer. */
	KIKI_MEDIA_OPEN_FD
};
/* Memory inputs have a 32-bit GstBuffer size. File inputs use signed 64-bit
 * offsets and do not use this limit. The host bounds in-memory staging. */
#define KIKI_MEDIA_MAX_BYTES UINT32_MAX
#pragma pack(push, 1)
typedef struct kiki_media_request {
	uint32_t cookie;
	uint32_t reserved;
	int64_t value;
} kiki_media_request_t;
typedef struct kiki_media_info {
	int32_t status;
	uint16_t width, height; /* OPEN metadata, formerly reserved. */
	int64_t duration_ns;
} kiki_media_info_t;
#pragma pack(pop)
#endif
