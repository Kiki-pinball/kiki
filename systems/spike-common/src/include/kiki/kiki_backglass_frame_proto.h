#ifndef KIKI_BACKGLASS_FRAME_PROTO_SHIM_H
#define KIKI_BACKGLASS_FRAME_PROTO_SHIM_H

/* Host-support shim for the backglass/secondary frame wire protocol
 * (versioned by KIKI_BACKGLASS_PROTO_VERSION in the target header).
 *
 * The protocol header keeps its physical location under src/graphics/
 * because consumers of that path outside this repository cannot be ruled
 * out from here (sibling repositories are referenced as pointers only);
 * relocating it is a coordinated change with any such consumer's next
 * pin advance. Hosts in this repository include <kiki/...>; the relative
 * include keeps the internal graphics/ directory off host include
 * paths. Not part of the runtime C ABI. */
#include "../../graphics/backglass_frame_proto.h"

#endif /* KIKI_BACKGLASS_FRAME_PROTO_SHIM_H */
