#!/usr/bin/env bash
# Build this engine checkout and stage its SDK. Keep every output under build/.
#   bash build.sh --local   this checkout as it is, in build/local; never promoted
#   bash build.sh           candidate from this clean official checkout, in build/
set -eo pipefail
cd "$(dirname "$0")"
home="$PWD"
case "$*" in
  "") mode=candidate; out="$home/build" ;;
  --local) mode=local; out="$home/build/local" ;;
  *) echo "Usage: bash build.sh [--local]" >&2; exit 2 ;;
esac
if [[ "$mode" == local ]]; then
  if [[ -n "${CI:-}" || -n "${GITHUB_ACTIONS:-}" ]]; then
    echo "Local previews are forbidden in CI." >&2
    exit 2
  fi
  export KIKI_LOCAL_PREVIEW=1
else
  # A candidate never inherits a preview from the environment.
  unset KIKI_LOCAL_PREVIEW
fi
head=$(git rev-parse --verify HEAD)
if [[ "$mode" == local ]]; then
  # The SDK records the revision and any edits of a preview.
  echo "kiki $head (local preview)"
else
  official='^(https://github\.com/Kiki-pinball/kiki(\.git)?|git@github\.com:Kiki-pinball/kiki\.git)$'
  [[ "$(git remote get-url origin)" =~ $official ]] \
    || { echo "Candidates require the official kiki checkout." >&2; exit 1; }
  changes="$(git status --porcelain --untracked-files=all)"
  [[ -z "$changes" ]] || { echo "Candidates require a clean kiki checkout." >&2; echo "$changes" | head -n 20 >&2; exit 1; }
  echo "kiki $head"
fi
case "$(uname -s)-$(uname -m)" in
  MINGW*-x86_64|MSYS*-x86_64)
    [[ "$MSYSTEM" == UCRT64 ]] || { echo "Use MSYS2 UCRT64." >&2; exit 2; }
    platform=windows-mingw-x64
    py=python
    ;;
  Linux-x86_64) platform=linux-x64; py=python3 ;;
  Linux-aarch64) platform=linux-arm64; py=python3 ;;
  Darwin-arm64) platform=macos-arm64; py=python3 ;;
  Darwin-x86_64) platform=macos-x64; py=python3 ;;
  *) echo "Unsupported host architecture." >&2; exit 2 ;;
esac
runtime_build="$out/runtime"
sdk="$out/sdk"
jobs="${KIKI_BUILD_JOBS:-4}"

export GIT_CONFIG_COUNT=1 GIT_CONFIG_KEY_0=core.autocrlf GIT_CONFIG_VALUE_0=false
cmake -S "$home" -B "$runtime_build" -G Ninja -DCMAKE_BUILD_TYPE=Release \
  -DBUILD_TESTING=ON -DCMAKE_EXPORT_COMPILE_COMMANDS=ON "-DKIKI_FFMPEG_JOBS=$jobs"
cmake --build "$runtime_build" --parallel "$jobs"
if [[ "$platform" == windows-* ]]; then
  # Runtime tests load the pinned ANGLE pair next to the runtime, as the VPX host does.
  cef=cef_binary_150.0.14+g7c1aa68+chromium-150.0.7871.129_windows64_minimal
  cef_url=https://cef-builds.spotifycdn.com/cef_binary_150.0.14%2Bg7c1aa68%2Bchromium-150.0.7871.129_windows64_minimal.tar.bz2
  cef_sha256=175964769178a4ac498db3cf39a4e56beff42dea9827acc5c6016e411b1a9cbf
  archive="$home/build/deps/$cef.tar.bz2"
  if ! sha256sum -c --status <<< "$cef_sha256  $archive" 2>/dev/null; then
    mkdir -p "$home/build/deps"
    curl --fail --silent --show-error --location --proto '=https' --proto-redir '=https' --retry 3 -o "$archive.part" "$cef_url"
    mv -f "$archive.part" "$archive"
    sha256sum -c --status <<< "$cef_sha256  $archive" || { echo "ANGLE archive hash mismatch" >&2; rm -f "$archive"; exit 1; }
  fi
  # Both members lie near the start of the verified archive. tar stops after them instead
  # of reading the whole stream, and the decompressor it leaves behind may then complain.
  { bzip2 -dc "$archive" 2>/dev/null || true; } |
    tar --occurrence=1 -xf - -C "$runtime_build" --strip-components=2 "$cef/Release/libEGL.dll" "$cef/Release/libGLESv2.dll"
fi
ctest --test-dir "$runtime_build" --no-tests=error --output-on-failure

if [[ "$platform" == macos-* ]]; then
  # The pinned SDK inventory uses the POSIX .so spelling while keeping the
  # Mach-O install name and bytes unchanged.
  cp "$runtime_build/kiki_runtime.dylib" "$runtime_build/kiki_runtime.so"
fi

stage=(--build "$runtime_build" --output "$sdk")
[[ "$mode" == local ]] && stage+=(--local)
rm -rf -- "$sdk"
"$py" -B tools/stage_sdk.py "${stage[@]}"
if [[ "$mode" == local ]]; then
  [[ -f "$sdk/preview.txt" ]] || { echo "A local SDK must be marked as a preview." >&2; exit 1; }
else
  [[ ! -e "$sdk/preview.txt" ]] || { echo "A candidate SDK cannot contain a preview." >&2; exit 1; }
  [[ "$(git rev-parse --verify HEAD)" == "$head" && -z "$(git status --porcelain --untracked-files=all)" ]] \
    || { echo "The kiki checkout changed during the build." >&2; exit 1; }
  # The SDK names the newest commit that changed a runtime input (tools/runtime_revision.py).
  runtime="$("$py" -B tools/runtime_revision.py)"
  [[ "$(cat "$sdk/revision.txt")" == "$runtime" ]] || { echo "The SDK records a different runtime revision." >&2; exit 1; }
fi
echo "Staged $mode SDK in $sdk"
