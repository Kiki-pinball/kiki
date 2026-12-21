#!/usr/bin/env bash
set -euo pipefail
case "${OSTYPE:-}" in
    msys*) export PATH="/usr/bin:$PATH" ;;
esac

native_path() {
    if [[ "$1" == : ]]; then
        printf ':\n'
    elif command -v cygpath >/dev/null 2>&1; then
        cygpath -u "$1"
    else
        printf '%s\n' "$1"
    fi
}

# The launchers of a compiler cache, when the build uses one: found before the
# compiler of the same name, they answer a repeated compile from the cache.
launchers=
if [[ -n "${KIKI_FFMPEG_LAUNCHERS:-}" ]]; then
    launchers="$(native_path "$KIKI_FFMPEG_LAUNCHERS"):"
fi

# The compiler cache does not cover assembler files. With a cache in use and a
# folder for kept results, a stand-in named nasm goes first on PATH and keeps
# and reuses assembled objects (ffmpeg_nasm.sh says when). It lies beside the
# build directory, never in it.
assembler=
keep_assembled() {
    local tools=$1 helper="${BASH_SOURCE[0]%/*}/ffmpeg_nasm.sh" real folder stand identity
    [[ -n "$launchers" && -n "${KIKI_FFMPEG_CONFIGURED:-}" && -f "$helper" ]] || return 0
    # NASMENV adds arguments that no name here would reflect.
    [[ -z "${NASMENV:-}" ]] || return 0
    real=$(PATH=$tools command -v nasm) || return 0
    folder="$(native_path "$KIKI_FFMPEG_CONFIGURED")/nasm"
    stand="$(cd .. && pwd)/assembler" || return 0
    # Any failure here leaves the build with the plain assembler.
    { mkdir -p "$folder" "$stand" && printf '#!/bin/sh\nexec bash "%s" "$@"\n' "$helper" > "$stand/nasm" &&
        chmod +x "$stand/nasm" && [[ -x "$stand/nasm" ]] && identity=$(sha256sum < "$real"); } 2>/dev/null || return 0
    export KIKI_NASM="$real" KIKI_NASM_OBJECTS="$folder" KIKI_NASM_ID="${identity%% *}"
    assembler="$stand:"
}

# The installed libraries are kept beside the configure result (see below) under a
# name made of that result's name, the make program, the assembler stand-in and
# the make arguments without -j and install. Configure wrote the name of its
# result into the build directory; without that file nothing is kept or taken.
# The build step takes a kept installation instead of compiling, and the install
# step then has nothing to do. Only what make install writes, headers, static
# archives, pkg-config files and the example sources, is ever kept or taken, and
# only from an archive that still has the digest written beside it.
installed_name() {
    local configured argument
    [[ -n "${KIKI_FFMPEG_CONFIGURED:-}" && -s .kiki-configured ]] || return 0
    configured=$(< .kiki-configured)
    [[ "$configured" =~ ^[0-9a-f]{64}$ ]] || return 0
    local name
    name=$({
        printf '%s\n' "$configured"
        sha256sum < "$make_command"
        sha256sum < "${BASH_SOURCE[0]%/*}/ffmpeg_nasm.sh" 2>/dev/null || echo "no assembler stand-in"
        for argument in "$@"; do
            [[ "$argument" == -j* || "$argument" == install ]] || printf '%s\n' "$argument"
        done
    } | sha256sum)
    printf '%s\n' "$(native_path "$KIKI_FFMPEG_CONFIGURED")/installed-${name%% *}.tar"
}
install_prefix() {
    local prefix
    prefix=$(sed -n 's/^prefix=//p' ffbuild/config.mak 2>/dev/null)
    [[ -n "$prefix" && "$prefix" != *$'\n'* ]] || return 1
    native_path "$prefix"
}
installed_members() {
    local listing
    [[ -f "$1.sha256" ]] && [[ "$(sha256sum < "$1")" == "$(< "$1.sha256")" ]] || return 1
    listing=$(tar -tvf "$1") || return 1
    [[ -n "$listing" ]] || return 1
    none -Eqv '^[-d]' <<< "$listing" || return 1
    listing=$(tar -tf "$1" | sed 's|^\(\./\)*||') || return 1
    none -Ev '^$|^(include|lib|lib/pkgconfig|share|share/ffmpeg|share/ffmpeg/examples)/$|^include/lib[a-z]+/$|^include/lib[a-z]+/[A-Za-z0-9_.-]+\.h$|^lib/lib[a-z]+\.a$|^lib/pkgconfig/lib[a-z]+\.pc$|^share/ffmpeg/examples/[A-Za-z0-9_.-]+$' \
        <<< "$listing"
}
none() {
    # True when grep finds nothing; a grep that fails is not "nothing".
    local status=0
    grep "$@" || status=$?
    [[ $status -eq 1 ]]
}

action=$1
shift
if [[ "$action" == make ]]; then
    make_command=$(native_path "$1")
    compiler=$(native_path "$2")
    archiver=$(native_path "$3")
    shift 3
    tools="${compiler%/*}:${archiver%/*}:/usr/bin:$PATH"
    keep_assembled "$tools"
    export PATH="$assembler$launchers$tools"
    installed=$(installed_name "$@")
    if [[ " $* " != *" install "* ]]; then
        rm -f .kiki-installed
        if [[ -n "$installed" && -f "$installed" ]] && prefix=$(install_prefix) &&
                [[ -z "$(find "$prefix" -type f 2>/dev/null)" ]]; then
            # Unpacked with the time of now, so nothing looks older than the source.
            if installed_members "$installed" && mkdir -p "$prefix" && tar -xmf "$installed" -C "$prefix" &&
                    [[ -s "$prefix/include/libavutil/ffversion.h" ]]; then
                printf '%s\n' "${installed##*/}" > .kiki-installed
                echo "FFmpeg installation taken from ${installed##*/}"
                exit 0
            fi
            # A damaged archive counts as none: build from an empty installation.
            find "$prefix" -mindepth 1 -type f -delete
            rm -f -- "$installed" "$installed.sha256"
        fi
        exec "$make_command" "$@"
    fi
    if [[ -n "$installed" && -s .kiki-installed && "$(< .kiki-installed)" == "${installed##*/}" ]]; then
        echo "FFmpeg is installed from ${installed##*/}"
        exit 0
    fi
    "$make_command" "$@"
    if [[ -n "$installed" ]] && prefix=$(install_prefix); then
        fresh="$installed.$$.new"
        if tar -cf "$fresh" -C "$prefix" . && sha256sum < "$fresh" > "$fresh.sha256" && installed_members "$fresh"; then
            mv -f -- "$fresh.sha256" "$installed.sha256"
            mv -f -- "$fresh" "$installed"
            echo "FFmpeg installation kept as ${installed##*/}"
            ls -t "${installed%/*}"/installed-*.tar 2>/dev/null | tail -n +5 | while IFS= read -r old; do
                rm -f -- "$old" "$old.sha256"
            done
        else
            rm -f -- "$fresh" "$fresh.sha256"
        fi
    fi
    exit 0
fi
if [[ "$action" != configure ]]; then
    echo "Unknown FFmpeg build action: $action" >&2
    exit 1
fi
source_dir=$(native_path "$1")
install_dir=$(native_path "$2")
compiler=$(native_path "$3")
archiver=$(native_path "$4")
ranlib=$(native_path "$5")
shift 5
tools="${compiler%/*}:${archiver%/*}:/usr/bin:$PATH"
keep_assembled "$tools"
export PATH="$assembler$launchers$tools"

# The MinGW toolchain is already first on PATH. Keep its installation
# directory out of the configuration string embedded in each library.
if [[ " $* " == *" --target-os=mingw32 "* ]]; then
    compiler=${compiler##*/}
    archiver=${archiver##*/}
    ranlib=${ranlib##*/}
fi

# Disable autodetection so an installed SDK cannot introduce a shared dependency.
# I/O uses the runtime's bounded AVIO callbacks; FFmpeg needs no URL protocols.
arguments=(
    "--prefix=$install_dir" --enable-static --disable-shared --enable-pic
    --disable-autodetect --disable-programs --disable-doc --disable-debug
    --disable-network --disable-everything
    --disable-avdevice --disable-avfilter --disable-swresample
    --enable-avformat --enable-avcodec --enable-avutil --enable-swscale
    --enable-demuxer=mov,avi,matroska,mpegts,h264,hevc,m4v
    --enable-decoder=h264,hevc,mpeg4,mjpeg,vp8,vp9
    --enable-parser=h264,hevc,mpeg4video,mjpeg,vp8,vp9
    "--cc=$compiler" "--ar=$archiver" "--ranlib=$ranlib"
    "$@")

# KIKI_FFMPEG_CONFIGURED names a folder that outlives the build, such as one a
# CI cache restores. It keeps the files configure writes into an empty build
# directory, under a name made of everything configure reads: the verified
# source archive, this script, the arguments, both directories, the build
# variables of the environment, the compiler, archiver and assembler binaries
# and the installed toolchain packages. When an archive of that name exists
# its files are unpacked and configure, which takes minutes of small compiler
# probes, does not run again. Configure always runs without the folder,
# without the source archive beside the source directory, or when the build
# directory already holds files.
# What a configure of an earlier build wrote no longer names this one.
rm -f .kiki-configured .kiki-installed
kept=
if [[ -n "${KIKI_FFMPEG_CONFIGURED:-}" && -z "$(ls -A .)" ]]; then
    upstream=("$source_dir"/../project/src/ffmpeg-*.tar.*)
    if [[ ${#upstream[@]} -eq 1 && -f "${upstream[0]}" ]]; then
        folder=$(native_path "$KIKI_FFMPEG_CONFIGURED")
        mkdir -p "$folder"
        name=$({
            sha256sum < "${upstream[0]}"
            sha256sum < "${BASH_SOURCE[0]}"
            printf '%s\n' "${arguments[@]}" "$source_dir" "$PWD"
            for variable in CC CXX AS AR NM LD RANLIB STRIP CFLAGS CPPFLAGS CXXFLAGS LDFLAGS ASFLAGS \
                    PKG_CONFIG PKG_CONFIG_PATH PKG_CONFIG_LIBDIR CPATH C_INCLUDE_PATH LIBRARY_PATH \
                    INCLUDE LIB MAKEFLAGS TMPDIR LC_ALL LANG NASMENV MSYSTEM MSYSTEM_CARCH MSYSTEM_CHOST \
                    MINGW_CHOST MINGW_PREFIX; do
                printf '%s=%s\n' "$variable" "${!variable-unset}"
            done
            # The tools themselves, found without the cache's launchers.
            for tool in "$compiler" "$archiver" nasm; do
                found=$(PATH=$tools command -v "$tool" || true)
                if [[ -n "$found" ]]; then sha256sum < "$found"; else echo "no $tool"; fi
            done
            PATH=$tools "$compiler" -v 2>&1 || true
            uname -srm
            pacman -Q 2>/dev/null || true
        } | sha256sum)
        configured=${name%% *}
        kept="$folder/configured-$configured.tar"
    fi
fi
# Only what configure writes is ever kept or taken: plain files and folders
# below the build directory, and never an object file or a library. The
# archive is whole only if it still has the digest written beside it.
plain_members() {
    local listing
    [[ -f "$1.sha256" ]] && [[ "$(sha256sum < "$1")" == "$(< "$1.sha256")" ]] || return 1
    listing=$(tar -tvf "$1") || return 1
    [[ -n "$listing" ]] || return 1
    none -Eqv '^[-d]' <<< "$listing" || return 1
    listing=$(tar -tf "$1" | sed 's|^\(\./\)*||') || return 1
    none -Eiq '(^|/)\.\.(/|$)|^/|^[A-Za-z]:|\\|\.(o|a|obj|lib|exe|dll)$' <<< "$listing"
}
if [[ -n "$kept" && -f "$kept" ]]; then
    # Unpacked with the time of now, so nothing looks older than the source.
    if plain_members "$kept" && tar -xmf "$kept" &&
            [[ -s Makefile && -s config.h && -s ffbuild/config.mak ]]; then
        echo "FFmpeg configuration taken from ${kept##*/}"
        printf '%s\n' "$configured" > .kiki-configured
        exit 0
    fi
    # A damaged archive counts as none: start again from an empty directory.
    find . -mindepth 1 -delete
    rm -f -- "$kept" "$kept.sha256"
fi
"$source_dir/configure" "${arguments[@]}"
if [[ -n "$kept" ]]; then
    fresh="$kept.$$.new"
    if tar -cf "$fresh" . && sha256sum < "$fresh" > "$fresh.sha256" && plain_members "$fresh"; then
        mv -f -- "$fresh.sha256" "$kept.sha256"
        mv -f -- "$fresh" "$kept"
        echo "FFmpeg configuration kept as ${kept##*/}"
        printf '%s\n' "$configured" > .kiki-configured
        # A few configurations may share the folder; the oldest ones go.
        ls -t "${kept%/*}"/configured-*.tar 2>/dev/null | tail -n +9 | while IFS= read -r old; do
            rm -f -- "$old" "$old.sha256"
        done
    else
        rm -f -- "$fresh" "$fresh.sha256"
    fi
fi
