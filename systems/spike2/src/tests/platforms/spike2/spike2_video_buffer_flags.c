#include "platforms/spike2/guest/headless/spike2_video_buffer_flags.h"

#include <stdint.h>
#include <stdio.h>

#define CHECK(condition) do { \
	if (!(condition)) { \
		fprintf(stderr, "CHECK failed at line %d: %s\n", \
			__LINE__, #condition); \
		return 1; \
	} \
} while (0)

int main(void)
{
	/* H.264 B-frames can carry presentation timestamps in this order while
	 * their encoded buffers remain one continuous decode stream. Continuity
	 * comes only from GstBuffer flags, never timestamp ordering. */
	const uint64_t b_frame_pts[] = {
		UINT64_C(0), UINT64_C(66666666), UINT64_C(33333333),
		UINT64_C(133333333), UINT64_C(100000000),
	};

	for (size_t index = 0; index < sizeof(b_frame_pts) / sizeof(b_frame_pts[0]);
	     ++index) {
		(void)b_frame_pts[index];
		CHECK(!kiki_spike2_video_buffer_is_discontinuous(0));
	}
	CHECK(kiki_spike2_video_buffer_is_discontinuous(
		KIKI_GST_BUFFER_FLAG_DISCONT));
	CHECK(kiki_spike2_video_buffer_is_discontinuous(UINT32_MAX));
	CHECK(!kiki_spike2_video_buffer_is_discontinuous(UINT32_C(0x100)));

	puts("spike2 video buffer flags: ok");
	return 0;
}
