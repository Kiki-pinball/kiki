#!/usr/bin/env bash
# Install the approved UCRT64 toolchain from exact, signature-checked packages.
# Run in the MSYS2 shell after setup-msys2 has installed the MSYS base tools.
# Optional extras: python-cryptography ccache
set -euo pipefail

REPO=https://repo.msys2.org/mingw/ucrt64
PREFIX=mingw-w64-ucrt-x86_64
packages=(gcc-16.1.0-7 gcc-libs-16.1.0-7 ninja-1.13.2-1 cmake-4.5.1-3 python-3.14.11-1 nasm-3.02-1)
for extra in "$@"; do
  case "$extra" in
    python-cryptography) packages+=(python-cryptography-51.0.1-1) ;;
    ccache) packages+=(ccache-4.14.4-1) ;;
    *) echo "Unknown toolchain extra: $extra" >&2; exit 1 ;;
  esac
done

# pacman-key verifies only with a keyring that never locks. MSYS2 does not set that option.
keyring=/etc/pacman.d/gnupg/gpg.conf
grep -qx 'lock-never' "$keyring" || echo lock-never >> "$keyring"

work="$(mktemp -d)"
trap 'rm -rf -- "$work"' EXIT
# KIKI_TOOLCHAIN_PACKAGES names a folder that outlives the job, such as one a CI
# cache restores. Package files found there are not downloaded again. Every
# file, kept or downloaded, passes the same signature check before it is used.
store="$work"
options=()
if [[ -n "${KIKI_TOOLCHAIN_PACKAGES:-}" ]]; then
  store="$(cygpath -u "$KIKI_TOOLCHAIN_PACKAGES")"
  mkdir -p "$store/dependencies"
  # The packages pacman adds on its own; it checks their signatures itself.
  options=(--cachedir "$store/dependencies")
fi
download() {
  curl --fail --silent --show-error --location --proto '=https' --proto-redir '=https' --retry 3 \
    -o "$work/$1" "$REPO/$1" -o "$work/$1.sig" "$REPO/$1.sig"
  [[ "$store" == "$work" ]] || mv -f "$work/$1" "$work/$1.sig" "$store/"
}
# A package file is used only when a key in the MSYS2 pacman keyring signed it
# and it is the pinned package itself, whatever the file is called.
genuine() {
  local name="${1%-*-*}"
  pacman-key --verify "$store/$2.sig" "$store/$2" &&
    [[ "$(pacman -Qp "$store/$2")" == "$PREFIX-$name ${1#"$name"-}" ]]
}
files=()
for package in "${packages[@]}"; do
  file="$PREFIX-$package-any.pkg.tar.zst"
  # A kept file that fails either check is replaced once by a fresh download.
  if [[ ! -s "$store/$file" || ! -s "$store/$file.sig" ]] || ! genuine "$package" "$file"; then
    download "$file"
    genuine "$package" "$file" || { echo "Unexpected package in $file" >&2; exit 1; }
  fi
  files+=("$store/$file")
done
# Drop package files of other versions, so the kept folder does not grow.
for kept in "$store"/*.pkg.tar.zst "$store"/*.pkg.tar.zst.sig; do
  [[ -e "$kept" ]] || continue
  name="${kept##*/}"; name="${name%.sig}"
  [[ " ${files[*]##*/} " == *" $name "* ]] || rm -f -- "$kept"
done
# Fetch and check the dependencies before anything is installed. A kept
# dependency that pacman rejects must not block every later run: fetch once
# more into a folder that holds nothing. The install itself runs once.
if ! pacman -Uw --noconfirm "${options[@]}" "${files[@]}"; then
  [[ ${#options[@]} -gt 0 ]] || exit 1
  rm -rf -- "$store/dependencies"
  mkdir -p "$store/dependencies"
  pacman -Uw --noconfirm "${options[@]}" "${files[@]}"
fi
pacman -U --noconfirm "${options[@]}" "${files[@]}"

# Confirm pacman kept the exact versions instead of newer repository builds.
for package in "${packages[@]}"; do
  name="${package%-*-*}"
  installed="$(pacman -Q "$PREFIX-$name")"
  if [[ "$installed" != "$PREFIX-$name ${package#"$name"-}" ]]; then
    echo "Unexpected toolchain package: $installed" >&2
    exit 1
  fi
  echo "$installed"
done
