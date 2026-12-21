#ifndef KIKI_SPIKE2_VIDEO_BUFFER_FLAGS_H
#define KIKI_SPIKE2_VIDEO_BUFFER_FLAGS_H

#include <stdint.h>

/* GStreamer 0.10 places DISCONT at bit 5 of GstMiniObject::flags. */
#define KIKI_GST_BUFFER_FLAG_DISCONT UINT32_C(0x20)

static inline int kiki_spike2_video_buffer_is_discontinuous(
	uint32_t mini_object_flags)
{
	return (mini_object_flags & KIKI_GST_BUFFER_FLAG_DISCONT) != 0;
}

#endif
