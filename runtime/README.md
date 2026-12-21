# Kiki host runtime

The current Windows prototype builds a single library from the systems selected by the owning root. Use CMake 3.24 or newer, Ninja, MSYS2 UCRT64 and a separate build directory for each composition. The application selects the edition at build time. It never supplies an emulator path in a session request.

The build directory records the compiler path to prevent reuse with a different compiler.
The SDK compatibility ID uses the toolchain version, target, build configuration, system
selection, lock, host headers and adapter registry. Installing the same toolchain in a
different directory leaves that ID unchanged. When the ID changes, rebuild the runtime,
VPX plugin and Gadget together from the same SDK.

## Public Spike 2 composition

The Kiki root selects `systems/spike2` with the shared `systems/spike-common`. From the Kiki root run the following commands.

~~~powershell
cmake -S . -B build/spike2 -G Ninja -DCMAKE_BUILD_TYPE=Release
cmake --build build/spike2 --parallel 4
ctest --test-dir build/spike2 --output-on-failure
~~~

The outputs include the runtime DLL, its import library and the generated headers. Hosts use the SDK staged from one build. `bash build.sh --local` builds this checkout in `build/local/runtime` and stages its SDK in `build/local/sdk`. Use the native C header `generated/kiki_host_catalog.h` and the exact build identity from the same SDK. Never substitute an SDK from another edition.

The SDK carries its own check, `cmake/KikiSdk.cmake` (from `runtime/cmake/`). A host includes it from the SDK folder it is given and calls `kiki_sdk_check(<sdk> <library> <frontends> <approved revision>)`, naming only the runtime library and the exact CPU selections it takes. Release tools run the same file in script mode through `tools/sdk_check.py`. It refuses an SDK whose inventory does not cover exactly its files, a missing or malformed `generated/identity.txt`, another library or CPU selection, a runtime that does not carry the identity's build ID, and, in a candidate, a preview SDK or a revision other than the approved one.

The checker inside an SDK is not trusted by itself: a permissive or older copy could admit what the current rules refuse. Before including or running it, every host and tool compares it, with CRs removed, to a trusted copy: this checkout's `runtime/cmake/KikiSdk.cmake` where Kiki is at hand (`tools/sdk_check.py`, the release workflow, the members build), otherwise the digest the host pins. `tools/RELEASE.md` describes how a checker change lands.

## Session ownership

1. Initialize the size and ABI fields of each record. Check the library and
   build with `get_identity` before querying the catalog.
2. Use `profile_at` for enumeration and `find_profile` for exact resolution.
   Only stable IDs belong in saved settings. Catalog positions may change.
3. Pass the selected installation and required capabilities to `open`.
   Check the returned status before starting. Call `get_status` to distinguish
   asynchronous startup, readiness and failure. Copy diagnostics before
   destroying the session.
4. Keep one consumer for each real-time channel. Retry busy inputs in order.
   Return every GPU lease, including the initial resource from enable, before
   disabling sharing. Display and audio buffers belong to the caller.
5. Quiesce callers before shutdown. Retry a busy stop after outstanding work
   drains, then destroy the stopped session. Unload only after destruction.

The device tools extension is available in builds with linked Spike machines.
It provides hardware inventories, board configuration, diagnostic snapshots,
lighting replay and checkpoints. Live checkpoint support depends on the
selected machine and its configuration. The engine owns the device throughout.

## Diagnostics in the environment

Release builds read only the options hosts set on purpose from the environment, such as `KIKI_RUNTIME_OPTIONS`, `KIKI_RUN_DIR` and `KIKI_LOG_NODEBUS`; `runtime/tests/environment_options.py` lists them. Developer traces, profiles, pacing and backend overrides take effect only when the process also has `KIKI_DIAGNOSTICS=1`, so a variable left in a user's environment cannot slow the engine or change its timing. Set both for a diagnostic run, for example `KIKI_DIAGNOSTICS=1` and `KIKI_VIDEO_TIMING=1`. Any other value of `KIKI_DIAGNOSTICS` leaves them off.

## Composition fixtures

Run `python -B runtime/tests/composition.py` from the Kiki root to compose synthetic adapters through `runtime/cmake/Composition.cmake` and check the resulting runtime and its expected rejections. The fixtures are test-only and add no interface to the runtime.
