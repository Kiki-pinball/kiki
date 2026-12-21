# Third-party components

This inventory describes the public SPIKE 2 runtime built from this repository: the A32
CPU frontend, the shared Spike code in `systems/spike-common` and `systems/spike2`. It does
not assign a blanket license or certify that a particular distribution is compatible.
Paths are relative to the repository root.

| Component | Location / acquisition | Notice and remaining action |
| --- | --- | --- |
| Dynarmic (Kiki-pinball fork) | `systems/spike-common/src/cmake/KikiDynarmicDependency.cmake` | Production A32 CPU on x86-64. [Source](https://github.com/Kiki-pinball/dynarmic) at the `A32` revision in `systems.lock.json` (`a5566d60f5f71982cf2d4b7a265f2d62bc2429fa`). 0BSD. Retains azahar-emu ancestry; VPMUnleashed carries the Boost removal (credited to a tester), flag-folding fix, A32 NEON narrowing arithmetic, x64 float-to-integer conversion that records invalid and inexact flags, and an option to send memory writes through callbacks while reads use the page table. Every frontend selector uses this one revision. Fetched submodules: fmt (MIT), mcl (MIT), robin-map (MIT), xbyak (BSD-3-Clause), zycore and zydis (MIT). Boost is no longer required. Deliveries must stage and verify this dependency and its configured submodule notices |
| OpenH264 test-oracle declarations | `systems/spike-common/src/third_party/openh264/` | Optional developer comparisons only; excluded from production runtime. Cisco 2.6.0 headers and LICENSE match commit `652bdb7719f30b52b08e506645a7322ff1b2cc6f`; [verification](../systems/spike-common/src/third_party/openh264/SOURCE-PROVENANCE.md). No binary is bundled |
| FFmpeg 8.1.1 | `systems/spike-common/src/cmake/KikiFFmpeg.cmake`, `systems/spike-common/src/cmake/build_ffmpeg.sh` | Runtime video, media services and VPX topper. Preserve the LGPL text, source license inventory and JPEG attribution (`systems/spike-common/src/third_party/ffmpeg/IJG-ATTRIBUTION.txt`). Verify the matching source and both Windows relink kits using the [rebuild guide](../tools/REBUILD.md). |
| ANGLE / CEF | Pinned archive fetched by `build.sh` | The runtime tests load the pinned ANGLE pair next to the runtime. The plugin distribution owns shipped binaries and their notices |
| Compiler runtimes | Build toolchain | The MinGW package stages GCC, CRT and winpthreads notices from the producing MSYS2 prefix. Check the toolchain notices against each distributed build. |

The runtime and its relink kits have no Unicorn dependency.

Production runtime and plugin topper decoding no longer load or package
OpenH264. Optional comparison targets retain its headers, source license and
provenance and use a separately acquired reference binary.

The VPX plugin maintains its SDK and packaged-media inventory separately.
The runtime includes project guest shims and synthetic fixtures.

Required notices may contain upstream authors' names. Those notices are
preserved; project presentation cleanup does not alter them.
