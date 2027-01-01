#!/usr/bin/env bash
# Build the public projects side by side, including current working changes.
set -eo pipefail
cd "$(dirname "$0")"
home=$PWD
plugin="$home/../kiki-vpx-plugin"
gadget="$home/../kiki-gadget"
sdk="$home/build/local/sdk"
case "$*" in
  ""|--sources-only) ;;
  *) echo "Usage: bash develop.sh [--sources-only]" >&2; exit 2 ;;
esac
for repo in "$plugin" "$gadget"; do
  if [[ ! -e "$repo" ]]; then
    git clone --branch main "https://github.com/Kiki-pinball/${repo##*/}.git" "$repo"
  elif [[ ! -e "$repo/.git" ]]; then
    echo "Expected a Git checkout in $repo" >&2
    exit 1
  fi
done
[[ "$*" != --sources-only ]] || exit 0

mkdir -p build/local
{
  for repo in "$home" "$plugin" "$gadget"; do
    revision=$(git -C "$repo" rev-parse HEAD)
    changes=$(git -C "$repo" status --porcelain --untracked-files=normal)
    printf '%s %s%s\n' "${repo##*/}" "$revision" "${changes:+ (modified)}"
  done
} > build/local/BUILD.txt
cat build/local/BUILD.txt

bash "$home/build.sh" --local
export KIKI_LOCAL_PREVIEW=1
jobs=${KIKI_BUILD_JOBS:-4}
common=(-G Ninja -DCMAKE_BUILD_TYPE=Release -DBUILD_TESTING=ON "-DKIKI_HOST_BUILD_DIR=$sdk")
if [[ "$(uname -s)" == Darwin ]]; then
  case "$(uname -m)" in
    arm64) platform=macos-arm64 ;;
    x86_64) platform=macos-x64 ;;
    *) echo "Unsupported Mac architecture" >&2; exit 2 ;;
  esac
  (cd "$plugin"; source platforms/compose.sh)
  cmake -S "$plugin" -B "$plugin/build/local" "${common[@]}"
  cmake --build "$plugin/build/local" --target kiki_preview --parallel "$jobs"
  common+=("-DOPENSSL_ROOT_DIR=$(brew --prefix openssl@3)")
else
  bash "$plugin/build.sh" --local --sdk "$sdk"
fi
case "$(uname -s)" in
  MINGW*|MSYS*) bash "$gadget/build.sh" --local --sdk "$sdk" ;;
  *)
    lite="$gadget/build/local/lite"
    cmake -S "$gadget/lite" -B "$lite" "${common[@]}"
    cmake --build "$lite" --parallel "$jobs"
    ctest --test-dir "$lite" --output-on-failure --no-tests=error
    ;;
esac
