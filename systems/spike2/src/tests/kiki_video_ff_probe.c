#include "video/kiki_video_ff.h"
#include "video/kiki_video_ff_d3d11.h"
#include "video/kiki_video_protocol.h"

#include <stdio.h>
#include <string.h>

static int failures;

static void check_result(int passed, const char *expression, int line)
{
	if (!passed) {
		fprintf(stderr, "FAIL %s:%d: %s\n", __FILE__, line, expression);
		++failures;
	}
}

#define CHECK(expression) check_result((expression) != 0, #expression, __LINE__)

int main(void)
{
	static const uint8_t dummy_extradata[2] = { 0x01, 0x00 };
	char error[256] = "";
	kiki_video_ff_session_t *session = NULL;

	if (kiki_video_ff_load(error, sizeof(error)) != 0) {
		fprintf(stderr, "FAIL required FFmpeg decoder unavailable: %s\n",
			error[0] ? error : "not found");
		return 1;
	}
	CHECK(kiki_video_ff_load(NULL, 0) == 0);
	CHECK(kiki_video_ff_probe_decoder(KIKI_VIDEO_CODEC_HEVC));
	CHECK(kiki_video_ff_probe_decoder(KIKI_VIDEO_CODEC_H264));
	CHECK(!kiki_video_ff_probe_decoder(999));
	/* These inspect the pinned build's hardware configurations, not a GPU.
	 * The Windows default needs both gameplay HEVC and shared-menu H.264. */
	CHECK(kiki_video_ff_d3d11_probe_decoder(KIKI_VIDEO_CODEC_HEVC));
	CHECK(kiki_video_ff_d3d11_probe_decoder(KIKI_VIDEO_CODEC_H264));
	CHECK(!kiki_video_ff_d3d11_probe_decoder(999));
	CHECK(kiki_video_ff_session_create(KIKI_VIDEO_CODEC_HEVC,
		dummy_extradata, sizeof(dummy_extradata), &session, error,
		sizeof(error)) != 0);
	CHECK(session == NULL);
	CHECK(error[0] != '\0');
	kiki_video_ff_session_destroy(NULL);
	kiki_video_ff_session_flush(NULL);
	if (failures != 0) {
		fprintf(stderr, "%d FFmpeg probe test(s) failed\n", failures);
		return 1;
	}
	printf("kiki_video_ff_probe: PASS\n");
	return 0;
}
