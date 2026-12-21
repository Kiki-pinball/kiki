#!/usr/bin/env bash
# Build one complete Public Lite kit from the three locked sibling checkouts.
# Both the private rehearsal and the optional release jobs use this path.
set -euo pipefail
target=${1:?expected linux-x64, macos-x64 or macos-arm64}
case "$target:$(uname -s):$(uname -m)" in
  linux-x64:Linux:x86_64) arch=x86_64 ;;
  macos-x64:Darwin:x86_64) arch=x86_64 ;;
  macos-arm64:Darwin:arm64) arch=arm64 ;;
  *) echo "Unexpected target or runner" >&2; exit 1 ;;
esac
root="$PWD"
home="$root/kiki"
gadget="$root/kiki-gadget"
plugin="$root/kiki-vpx-plugin"
work="$home/build/native-lite"
kit="$work/kiki-gadget-lite-$target"
out="$work/output"
verify_checkout() {
  test "$(git -C "$1" rev-parse HEAD)" = "$2"
  test -z "$(git -C "$1" status --porcelain --untracked-files=all)"
}
verify_sources() {
  verify_checkout "$home" "$RELEASE_COMMIT"
  verify_checkout "$gadget" "$GADGET"
  verify_checkout "$plugin" "$PLUGIN"
}
python3 -B "$home/tools/check_launch.py" --reviewed "home=$RELEASE_COMMIT" "plugin=$PLUGIN" "gadget=$GADGET"
version=$(cat "$gadget/VERSION")
tag=${RELEASE_TAG:-v$version}
python3 -B - "$target" "$tag" <<'PY'
import sys
sys.path.insert(0, "kiki-gadget/lite/tools")
import native_release
native_release.preflight(native_release.GADGET, *sys.argv[1:])
PY
revision=$(python3 -B "$home/tools/runtime_revision.py" --repo "$home")
mkdir -p "$out"
common=(-G Ninja -DCMAKE_BUILD_TYPE=Release -DBUILD_TESTING=ON)
if [[ $target == linux-x64 ]]; then
  runtime_build="$home/build/runtime"
  sdk="$home/build/sdk"
  bash "$home/build.sh"
  PROJECT_HOME="$revision" bash "$plugin/build.sh" --sdk "$sdk"
  python3 -B "$plugin/tools/compose_bundle.py" "$plugin/build" "$sdk" "$kit" "$target"
else
  runtime_build="$work/runtime"
  sdk="$work/sdk"
  common+=("-DCMAKE_OSX_ARCHITECTURES=$arch")
  cpu=$(python3 -c 'import json; print(json.load(open("kiki/systems.lock.json"))["dynarmic"]["A32"])')
  [[ "$cpu" =~ ^[0-9a-f]{40}$ ]]
  git init -q "$work/dynarmic"
  git -C "$work/dynarmic" remote add origin https://github.com/Kiki-pinball/dynarmic.git
  git -C "$work/dynarmic" fetch --depth 1 origin "$cpu"
  git -C "$work/dynarmic" checkout --detach "$cpu"
  deps=(fmt mcl robin-map xbyak zycore zydis)
  if [[ $arch == arm64 ]]; then deps+=(oaknut); fi
  git -C "$work/dynarmic" submodule update --init --jobs 4 -- "${deps[@]/#/externals/}"
  # Both SDKs carry the pinned CPU notices, including x86-only dependencies.
  ext="$work/dynarmic/externals"
  cmake -S "$home" -B "$work/runtime" "${common[@]}" \
    -DFETCHCONTENT_SOURCE_DIR_DYNARMIC="$work/dynarmic" -DKIKI_FFMPEG_JOBS=3 \
    -Dxbyak_SOURCE_DIR="$ext/xbyak" -DZycore_SOURCE_DIR="$ext/zycore" -DZydis_SOURCE_DIR="$ext/zydis"
  cmake --build "$work/runtime" --target kiki_runtime host_session --parallel 3
  ctest --test-dir "$work/runtime" -R '^host_session$' --no-tests=error --output-on-failure
  # The SDK inventory uses the POSIX .so spelling. Keep the Mach-O install
  # name and bytes unchanged, and restore the .dylib spelling in the package.
  runtime="$work/runtime/kiki_runtime.dylib"
  lipo "$runtime" -verify_arch "$arch"
  otool -D "$runtime" | grep -Fx '@rpath/kiki_runtime.dylib'
  cp "$runtime" "$work/runtime/kiki_runtime.so"
  python3 -B "$home/tools/stage_sdk.py" --build "$work/runtime" --output "$sdk"
  cmp "$runtime" "$sdk/kiki_runtime.so"
fi
common+=("-DKIKI_HOST_BUILD_DIR=$sdk" "-Dexpected_sdk_revision=$revision" "-DKIKI_TRUSTED_SDK_CHECK=$home/runtime/cmake/KikiSdk.cmake")
if [[ $target == macos-* ]]; then
  (cd "$plugin"; BUILD_TYPE=Release; platform=$target; source platforms/compose.sh)
  cmake -S "$plugin" -B "$work/plugin" "${common[@]}"
  cmake --build "$work/plugin" --target kiki_preview --parallel 3
  common+=(-DOPENSSL_USE_STATIC_LIBS=TRUE "-DOPENSSL_ROOT_DIR=$OPENSSL_ROOT_DIR")
fi
# Exercise the same checks as Lite's folder picker without opening a window.
cat > "$work/check_package.cpp" <<'CPP'
#include "Platform.h"
#include <iostream>
int main(int argc, char **argv) {
    if (argc != 2) return 2;
    kiki::lite::Installation host;
    host.plugins = argv[1];
    std::wstring error;
    if (!kiki::lite::verifySupport(host.plugins / "kiki", error)) {
        std::wcerr << error << std::endl;
        return 1;
    }
    return kiki::lite::platform::hasKiki(host) ? 0 : 1;
}
CPP
cat > "$work/check_package.cmake" <<'CMAKE'
# FLTK's macOS sources need these languages in the parent directory
# before add_subdirectory(fltk), even when the app enables them later.
if(APPLE)
  enable_language(OBJC OBJCXX)
endif()
add_executable(check_package "${CMAKE_CURRENT_LIST_DIR}/check_package.cpp")
target_link_libraries(check_package PRIVATE lite_ui)
CMAKE
cmake -S "$gadget/lite" -B "$work/lite" "${common[@]}" -DKIKI_LITE_PUBLIC_RELEASES=ON \
  -DCMAKE_PROJECT_kiki_gadget_lite_INCLUDE="$work/check_package.cmake"
cmake --build "$work/lite" --target kiki-gadget-lite lite_desktop_session_test lite_kit_update_test check_package --parallel 3
ctest --test-dir "$work/lite" --no-tests=error --output-on-failure
cmake --install "$work/lite" --component Lite --prefix "$kit"
pair="$kit/kiki"
if [[ $target == linux-x64 ]]; then
  exe="$kit/kiki-gadget-lite"
  player=kiki-plugin.so
  library=kiki_runtime.so
  for bin in "$exe" "$pair/$player" "$pair/$library"; do
    file -b "$bin" | grep -F x86-64
    deps=$(ldd "$bin")
    echo "$deps"
    [[ $deps != *"not found"* ]] || { echo "Unresolved library in $bin" >&2; exit 1; }
  done
else
  app="$kit/kiki-gadget-lite.app"
  player=kiki-plugin.dylib
  library=kiki_runtime.dylib
  mkdir -p "$pair/assets"
  cp "$work/plugin/stage/kiki-plugin.so" "$pair/kiki-plugin.dylib"
  cp "$runtime" "$pair/"
  cp "$plugin/assets/kikicontroller.vbs" "$pair/assets/"
  cp "$plugin/VPX_VERSION" "$pair/"
  printf 'public\n' > "$pair/KIKI_CHANNEL"
  sed '/^\[libraries\]/,$d' "$plugin/src/plugin.cfg" > "$pair/plugin.cfg"
  printf '[libraries]\nmacos.%s = "kiki-plugin.dylib"\n' "${target#macos-}" >> "$pair/plugin.cfg"
  install_name_tool -add_rpath '@loader_path' "$pair/kiki-plugin.dylib"
  for item in "$pair"/*.dylib "$app"; do
    codesign --force --sign - "$item"
    codesign --verify --strict --deep "$item"
  done
  exe="$app/Contents/MacOS/kiki-gadget-lite"
  for bin in "$exe" "$pair"/*.dylib; do
    lipo "$bin" -verify_arch "$arch"
    otool -L "$bin"
    if otool -L "$bin" | tail -n +2 | grep -E '^[[:space:]]+/' | grep -Ev '^[[:space:]]+(/usr/lib/|/System/Library/)'; then
      echo "Non-portable library in $bin" >&2; exit 1
    fi
  done
  (cd "$pair"; shasum -a 256 *.dylib plugin.cfg assets/kikicontroller.vbs VPX_VERSION KIKI_CHANNEL > SHA256SUMS)
  cp -R "$sdk/notices" "$kit/"
  cp "$plugin/licenses/GPL-3.0.txt" "$kit/notices/"
  cp "$plugin/licenses/README.md" "$kit/notices/KIKI-VPX-LICENSE-SCOPE.md"
  cp "$plugin/LICENSES.txt" "$kit/notices/KIKI-VPX-LICENSES.txt"
  cp "$plugin/third-party/runtime-libs/$target/VPX-SDK-LICENSE.txt" "$kit/notices/"
  if [[ $arch == arm64 ]]; then cp "$ext/oaknut/LICENSE"* "$kit/notices/OAKNUT-LICENSE.txt"; fi
fi
test "$("$exe" --release-identity)" = "$version public kiki_runtime"
(cd "$pair"; python3 -c 'import ctypes,sys; ctypes.CDLL("./"+sys.argv[1])' "$player"
 shasum -a 256 -c SHA256SUMS)
python3 -B - "$runtime_build" "$sdk/generated/identity.txt" "$exe" "$pair/$player" "$pair/$library" <<'PY'
import sys
from pathlib import Path
sys.path.insert(0, "kiki/tools")
import check_launch
profiles = check_launch.compiled_profiles(Path(sys.argv[1]), composed=True)
library, identity, frontend, count = Path(sys.argv[2]).read_text().splitlines()
if int(count) != len(profiles):
    raise SystemExit("The SDK count differs from the approved SPIKE 2 catalog")
print(f"Verified {count} SPIKE 2 profiles")
if (library, frontend) != ("kiki_runtime", "A32"):
    raise SystemExit("Expected the Public A32 engine")
for binary in sys.argv[3:]:
    if identity.encode() not in Path(binary).read_bytes():
        raise SystemExit(f"Wrong engine identity in {binary}")
PY
verify_sources
printf 'Public %s %s\nHome %s\nGadget %s\nPlugin %s\nRuntime %s\n' \
  "$version" "$target" "$RELEASE_COMMIT" "$GADGET" "$PLUGIN" "$revision" > "$kit/BUILD.txt"
cp "$home/tools/lite-${target%%-*}.txt" "$kit/README.txt"
cd "$work"
name=${kit##*/}
if [[ $target == linux-x64 ]]; then
  asset="$name.tar.gz"
  tar -czf "$out/$asset" "$name"
  mkdir unpacked
  tar -xzf "$out/$asset" -C unpacked
  extracted="unpacked/$name/kiki-gadget-lite"
else
  asset="$name.zip"
  ditto -c -k --norsrc --keepParent "$kit" "$out/$asset"
  ditto -x -k "$out/$asset" unpacked
  codesign --verify --strict --deep "unpacked/$name/kiki-gadget-lite.app"
  extracted="unpacked/$name/kiki-gadget-lite.app/Contents/MacOS/kiki-gadget-lite"
fi
python3 -B - "$home/tools" "$target" "$work/unpacked/$name/kiki" <<'PY'
import sys
from pathlib import Path
sys.path.insert(0, sys.argv[1])
import lite_assets
lite_assets.check_plugin(sys.argv[2], Path(sys.argv[3]))
PY
test "$("$extracted" --release-identity)" = "$version public kiki_runtime"
"$extracted" --check-kit "$version" "$target"
"$work/lite/check_package" "$work/unpacked/$name"
digest=$(shasum -a 256 "$out/$asset" | cut -d' ' -f1)
echo "$digest  $asset"
echo "sha256=$digest" >> "$GITHUB_OUTPUT"
