/* Wire protocol for the backglass frame stream on
 * 127.0.0.1:KIKI_BACKGLASS_FRAME_PORT. This repository holds only clients
 * (ProjectorWindow, the external VPX plugin via <kiki/>); the serving
 * gl_daemon_native retired to the frozen the archived reference tree (not included) repository,
 * where it remains the developer remote-adapter source of the stream.
 * Little-endian byte order (both ends are x86_64); one hello, then a stream of
 * header+payload frames, latest-frame-wins. Payload is tightly packed RGBA8,
 * top-down scanlines. */
/* Repository hosts include <kiki/kiki_backglass_frame_proto.h>; only
 * consumers outside this repository may use this graphics/ path. */
#pragma once

#include <stdint.h>

#define KIKI_BACKGLASS_FRAME_PORT 32324
/* Same wire format, second channel: a game's SECOND physical display (Stranger Things'
 * 848x480 projector), streamed to the Kiki app's secondary-display window. The hello
 * carries the size, so the client never has to know the game's geometry. */
#define KIKI_SECONDARY_FRAME_PORT 32325
#define KIKI_BACKGLASS_HELLO_MAGIC 0x4b424748u /* 'KBGH' */
#define KIKI_BACKGLASS_FRAME_MAGIC 0x4b424746u /* 'KBGF' */
#define KIKI_BACKGLASS_PROTO_VERSION 1u

#pragma pack(push, 1)
typedef struct {
    uint32_t magic;   /* KIKI_BACKGLASS_HELLO_MAGIC */
    uint32_t version; /* KIKI_BACKGLASS_PROTO_VERSION */
    uint16_t max_w;   /* capture width the server was configured with */
    uint16_t max_h;
} kiki_backglass_hello_t;

typedef struct {
    uint32_t magic; /* KIKI_BACKGLASS_FRAME_MAGIC */
    uint32_t seq;
    uint16_t w;
    uint16_t h;
    uint32_t len; /* w * h * 4 */
} kiki_backglass_frame_hdr_t;
#pragma pack(pop)
