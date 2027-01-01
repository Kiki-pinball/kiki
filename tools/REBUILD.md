# Rebuilding Kiki on Windows x64

Extract the `kiki-developer-sources-<tag>.zip` linked in the release notes
into a short, empty directory. From there,
use MSYS2 UCRT64 with the packages listed in the project README. The release
notes link each project at the exact commit recorded in `versions.json`.
The following commands fetch those revisions without changing any pins.

```bash
set -eo pipefail
checkout() {
  local revision
  revision=$(python -c 'import json,sys; print(json.load(open("versions.json"))[sys.argv[1]])' "$1")
  git init -q "$3"
  git -C "$3" remote add origin "https://github.com/Kiki-pinball/$2.git"
  git -C "$3" fetch --no-tags origin "$revision"
  git -C "$3" -c core.autocrlf=false checkout --detach FETCH_HEAD
  test "$(git -C "$3" rev-parse HEAD)" = "$revision"
}
checkout home kiki kiki
checkout plugin kiki-vpx-plugin kiki-vpx-plugin
bash kiki/build.sh --local
bash kiki-vpx-plugin/build.sh --local --sdk "$PWD/kiki/build/local/sdk"
```

The `kiki` checkout contains the runtime, SPIKE Common and SPIKE 2 sources. Its `release.lock.json` names the plugin commit released with it, and `versions.json` records both commits. The first build stages the SDK in `kiki/build/local/sdk/`, and the plugin builds against it. The runtime and the SDK name the commit's runtime revision, the newest commit that changed a runtime input, recorded as `runtime_revision` in `versions.json` (`python -B kiki/tools/runtime_revision.py --repo kiki` prints it); its runtime inputs are those of the released commit. Fetch the full plugin history so its generated revision matches the build in the release workflow. CMake writes the revision and abbreviated commit into the build directory. The output is in `kiki-vpx-plugin/build/local/stage/`. The build fetches pinned dependencies and requires no signing key, desktop application or account.

The dependency archive contains the FFmpeg release, the VPX SDK
headers and license, and the Dynarmic source plus all six configured submodule
archives. `KikiDynarmic.cmake` selects the A32 revision and loads
`KikiDynarmicDependency.cmake` for the source and gitlink checks.
`versions.json` records the Git revisions and SHA-256 of each engine archive.
Extract the engine tar, then the six `upstream/dynarmic/externals/*.tar` files
from the same root to populate its dependencies. Keep the notices
in the plugin ZIP with the binaries. Retain the exact project commits and
their license files alongside the dependency materials.

For a combined release only, the separate desktop application is optional.
To also build it on Windows, run `checkout gadget kiki-gadget kiki-gadget` in the same shell and then `bash kiki-gadget/build.sh --local --sdk "$PWD/kiki/build/local/sdk"`.

## Modify FFmpeg and relink

Use the FFmpeg archive in `upstream/`. Its exact version and SHA-256 are
in `versions.json`. The configuration and build commands are in
`kiki/systems/spike-common/src/cmake/KikiFFmpeg.cmake` and `build_ffmpeg.sh` beside it.

The two relocatable kits in `relink/` contain the exact original object
files, archives and compiler identity for each DLL. The runtime kit records
the original link output in `original_dll_sha256`. Match that value to
`unstripped_sha256` in `kiki/runtime-source.json`. The `files` entry for
`kiki_runtime.dll` identifies the stripped, signed DLL in the player ZIP.
The plugin kit records the original unsigned `kiki-plugin.dll` link output.
Match it to `versions.json` under `authenticode` → `kiki-plugin.dll` →
`unsigned_sha256`. The runtime's corresponding entry describes the stripped
image before signing. Each entry also records the original byte length and
PE checksum for independent verification by `tools/authenticode.py`.
The shipped DLL hashes are in `kiki/SHA256SUMS`. Local rebuilding and
relinking require no signing credentials. Read
`relink/WINDOWS_RELINK.md` for the required MinGW compiler and instructions.
To substitute a compatible FFmpeg build, use a clean extraction of the kits
and point both commands to your rebuilt static libraries.

```powershell
python relink/runtime/relink.py relink --compiler C:/msys64/ucrt64/bin/c++.exe --ffmpeg-directory C:/modified-ffmpeg/install/lib
python relink/plugin/relink.py relink --compiler C:/msys64/ucrt64/bin/c++.exe --ffmpeg-directory C:/modified-ffmpeg/install/lib
```

Each kit writes to its own `output/` directory. Keep locally relinked
binaries separate from the verified original package.

## Rebuild both projects with modified FFmpeg

For a local modification, unpack the archive, edit the library, and repack
its top-level directory as a tar.xz file. Keep the release version and
compatible API. Put your replacement archive at the path below **before**
the first build, after extracting the projects. Substitute your archive
path and version in these commands.

```bash
archive=/path/to/ffmpeg-VERSION.tar.xz
dest=kiki/build/local/runtime/_deps/kiki_ffmpeg/project/src
mkdir -p "$dest"
cp "$archive" "$dest/"
sum=$(sha256sum "$archive" | cut -d' ' -f1)
sed -i "s/URL_HASH SHA256=.*/URL_HASH SHA256=$sum/" kiki/systems/spike-common/src/cmake/KikiFFmpeg.cmake
bash kiki/build.sh --local
bash kiki-vpx-plugin/build.sh --local --sdk "$PWD/kiki/build/local/sdk"
```

CMake checks the pre-positioned archive against your new digest. The runtime build compiles it and stages it in the SDK, and the plugin takes the same codec and utility libraries from the SDK for the topper. Use a fresh build directory for each change. The rebuilt runtime and plugin are together in `kiki-vpx-plugin/build/local/stage/`.
