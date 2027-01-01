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

## Saving progress

For SPIKE sessions, leave `state_path` null or empty to use the current
user`s Kiki saves. An explicit path still selects a specific save folder.
The game and release determine the folder, independent of the table name
and frontend. For example, `DEADPOOL_LE/1.16.0` uses `deadpool_le-1.16.0`.

The root is `%LOCALAPPDATA%\Kiki\Saves` on Windows,
`~/Library/Application Support/Kiki/Saves` on macOS, and
`$XDG_STATE_HOME/kiki/saves` on Linux with `~/.local/state` as the fallback
for `XDG_STATE_HOME`. On first use, a newer numeric revision can inherit a
matching earlier save. Launching an earlier revision leaves later data alone.

## SPIKE 2 ROMs

Use `kiki_host_spike_resolve_rom` with a ZIP path and an optional profile hint
when the host needs the machine inventory before opening the session. For a
direct `kiki_host_open`, supply the ZIP as the game path. The system root
defaults to the same ZIP. A missing or unknown SPIKE 2 profile requests
inference. Existing callers can still select an exact profile explicitly.

An installation name such as `deadpool_le-1.16.0.zip` carries the machine
and version. For other ZIPs the resolver samples existing startup
instructions and, when needed, the cabinet directory in the executable.
Only the version digits of a VPMU name help choose the nearest revision.
Modified sets can run without a known short name or a ROM checksum.

The resolver shares `kiki-profiles.ini` in the ZIP's directory with Gadget
and VPX. Each section uses the ZIP filename. A valid `override` takes
priority over `detected`. The `modified` timestamp lets Kiki discard a
stale guess after a file changes. Automatic detection still works when
the directory is read-only. Pass a known profile directly to
`kiki_host_open` when the caller must control the choice.

### Rebuilding the ARM guest

The checked-in SPIKE 2 guest supplies the sound, graphics and media entry
points expected by the game. From `systems/spike2/src`, use an ARM hard-float
Linux toolchain with 32-bit time and file offsets to match the game ABI.

```sh
h=platforms/spike2/guest/headless
out=resources/platforms/spike2/armhf
arm-linux-gnueabihf-gcc -std=gnu11 -U_TIME_BITS -D_TIME_BITS=32 \
  -U_FILE_OFFSET_BITS -D_FILE_OFFSET_BITS=32 -O2 -Wall -Wextra -Werror \
  -ffreestanding -fno-stack-protector -fPIC -shared -nostdlib \
  -Wl,--hash-style=both,--build-id=none,-z,max-page-size=4096,-soname,libasound.so.2,--version-script=$h/spike2_headless.map \
  -s -I. -I../../spike-common/src "$h/spike2_headless.c" "$h/spike2_gl_guest.c" \
  -o "$out/kiki_spike2_headless.so"
(cd "$out" && sha256sum kiki_spike2_headless.so > kiki_spike2_headless.so.sha256)
```

## Diagnostics in the environment

Release builds read only the options hosts set on purpose from the environment, such as `KIKI_RUNTIME_OPTIONS`, `KIKI_RUN_DIR` and `KIKI_LOG_NODEBUS`; `runtime/tests/environment_options.py` lists them. Developer traces, profiles, pacing and backend overrides take effect only when the process also has `KIKI_DIAGNOSTICS=1`, so a variable left in a user's environment cannot slow the engine or change its timing. Set both for a diagnostic run, for example `KIKI_DIAGNOSTICS=1` and `KIKI_VIDEO_TIMING=1`. Any other value of `KIKI_DIAGNOSTICS` leaves them off.

## Composition fixtures

Run `python -B runtime/tests/composition.py` from the Kiki root to compose synthetic adapters through `runtime/cmake/Composition.cmake` and check the resulting runtime and its expected rejections. The fixtures are test-only and add no interface to the runtime.
