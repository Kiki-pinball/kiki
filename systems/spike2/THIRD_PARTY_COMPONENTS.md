# Third-party components

This inventory describes the Spike runtime and its tools. It does not assign a blanket
license or certify that a particular distribution is compatible.

| Component | Location / acquisition | Notice and remaining action |
| --- | --- | --- |
| OpenH264 test-oracle declarations | `src/third_party/openh264/` | Optional developer comparisons only; excluded from production runtime. Cisco 2.6.0 headers and LICENSE match commit `652bdb7719f30b52b08e506645a7322ff1b2cc6f`; [verification](src/third_party/openh264/SOURCE-PROVENANCE.md). No binary is bundled |
| Dynarmic (Kiki-pinball fork) | `systems/spike-common/src/cmake/KikiDynarmicDependency.cmake` (path from the repository root) | Production A32 CPU on x86-64; the public build uses the A32 frontend of Dynarmic. [Source](https://github.com/Kiki-pinball/dynarmic) at the `A32` revision in `systems.lock.json` (`a5566d60f5f71982cf2d4b7a265f2d62bc2429fa`). 0BSD. Retains azahar-emu ancestry; VPMUnleashed carries the Boost removal (credited to a tester), flag-folding fix, A32 NEON narrowing arithmetic, x64 float-to-integer conversion that records invalid and inexact flags, and an option to send memory writes through callbacks while reads use the page table. Every frontend selector uses this one revision. Fetched submodules: fmt (MIT), mcl (MIT), robin-map (MIT), xbyak (BSD-3-Clause), zycore and zydis (MIT). Boost is no longer required. The [runtime inventory](../../runtime/THIRD_PARTY_COMPONENTS.md) is authoritative. Deliveries must stage and verify this dependency and its configured submodule notices |
| FFmpeg 8.1.1 | `src/cmake/KikiFFmpeg.cmake`, `src/cmake/build_ffmpeg.sh` | Runtime video, media services and VPX topper. Preserve the LGPL text, source license inventory and JPEG attribution. Verify the matching source and both Windows relink kits using the [rebuild guide](https://github.com/Kiki-pinball/kiki/blob/main/tools/REBUILD.md). |
| ANGLE / CEF | `tools/dependencies/cef-angle.sh` | Pinned acquisition and notice extraction; plugin distribution owns shipped binaries |
| Compiler runtimes | Build toolchain | The MinGW package stages GCC, CRT and winpthreads notices from the producing MSYS2 prefix. Check the toolchain notices against each distributed build. |

The public runtime uses the A32 frontend of Dynarmic. The native runtime and
relink kits have no Unicorn dependency. Standalone node-firmware experiments
can use the Python Unicorn package separately. See the [probe requirements](tools/node_firmware/README.md).

Production runtime and plugin topper decoding no longer load or package
OpenH264. Optional comparison targets retain its headers, source license and
provenance and use a separately acquired reference binary. The
[software decoder qualification](docs/SOFTWARE_VIDEO_QUALIFICATION.md) records
the engineering decision.

The VPX plugin maintains its SDK and packaged-media inventory separately.
The runtime includes project guest shims and synthetic fixtures. See
[guest-shim reproduction](docs/GUEST_SHIM_REPRODUCTION.md) for the build recipe.

Required notices may contain upstream authors' names. Those notices are
preserved; project presentation cleanup does not alter them.
