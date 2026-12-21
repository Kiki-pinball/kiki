#!/usr/bin/env bash
# Stands in for nasm while FFmpeg builds with a compiler cache, which covers
# C but not assembler files. It answers a repeated assembly from a folder of
# kept objects and runs the real assembler for everything else.
#
# Only the one command FFmpeg's Makefile uses for an object is kept:
#   nasm -f FORMAT [-I..., -P..., -D...] -MD FILE.d -o FILE.o FILE.asm
# An object is reused when the assembler, these arguments, the source file and
# every file the assembler read for it (the list it wrote with -MD) are the
# same. Any other command line, and any doubt, goes to the real assembler.
#
# KIKI_NASM          the real assembler
# KIKI_NASM_ID       what identifies it (a digest of the program)
# KIKI_NASM_OBJECTS  the folder of kept objects; without it nothing is kept
set -u

real=${KIKI_NASM:?}
store=${KIKI_NASM_OBJECTS:-}
[[ -n "$store" && -n "${KIKI_NASM_ID:-}" && -d "$store" ]] || exec "$real" "$@"
# NASMENV adds arguments that no name here would reflect.
[[ -z "${NASMENV:-}" ]] || exec "$real" "$@"

format= output= listed= source=
shape=()
# Where the assembler looks for a file it is told to include: here, then each -I in order.
places=("")
arguments=("$@")
count=${#arguments[@]}
for ((index = 0; index < count; index++)); do
    argument=${arguments[index]}
    case "$argument" in
        -f|-o|-MD)
            ((index + 1 < count)) || exec "$real" "$@"
            value=${arguments[index + 1]}
            index=$((index + 1))
            case "$argument" in
                -f) [[ -z "$format" ]] || exec "$real" "$@"; format=$value ;;
                -o) [[ -z "$output" ]] || exec "$real" "$@"; output=$value ;;
                -MD) [[ -z "$listed" ]] || exec "$real" "$@"; listed=$value ;;
            esac
            ;;
        -I?*) shape+=("$argument"); places+=("${argument#-I}") ;;
        -P?*|-D?*) shape+=("$argument") ;;
        -*) exec "$real" "$@" ;;
        *.asm) [[ -z "$source" ]] || exec "$real" "$@"; source=$argument ;;
        *) exec "$real" "$@" ;;
    esac
done
[[ -n "$format" && -n "$output" && -n "$listed" && -n "$source" && -f "$source" ]] || exec "$real" "$@"

digest() { sha256sum | cut -c1-64; }
request=$({
    printf 'kiki nasm 1\n%s\n%s\n%s\n%s\n%s\n' "$KIKI_NASM_ID" "$format" "$output" "$listed" "$source"
    printf '%s\n' "${shape[@]}"
    sha256sum < "$source"
} | digest)
inputs="$store/$request.inputs"

# The files the assembler read last time, as it listed them.
read_inputs() {
    local -n into=$1
    local path
    into=()
    while IFS= read -r path; do
        [[ -n "$path" && -f "$path" ]] || return 1
        into+=("$path")
    done < "$inputs"
    ((${#into[@]} > 0))
}
entry_of() { { echo "$request"; sha256sum -- "$@"; } | digest; }
# False when a file that was read last time could now be taken from a place
# searched earlier: for every place a listed file may have come from, no
# earlier place may hold a file of the same name.
still_first() {
    local path place name earlier later
    for path in "$@"; do
        [[ "$path" == "$source" ]] && continue
        for ((later = 1; later < ${#places[@]}; later++)); do
            place=${places[later]}
            [[ "$path" == "$place"?* ]] || continue
            name=${path#"$place"}
            for ((earlier = 0; earlier < later; earlier++)); do
                [[ "${places[earlier]}$name" == "$path" ]] && continue
                [[ ! -e "${places[earlier]}$name" ]] || return 1
            done
        done
    done
    return 0
}

if [[ -f "$inputs" ]] && read_inputs files && still_first "${files[@]}"; then
    entry="$store/$(entry_of "${files[@]}")"
    if [[ -f "$entry.o" && -f "$entry.d" && -f "$entry.sum" ]] &&
            [[ "$(cat "$entry.o" "$entry.d" | digest)" == "$(< "$entry.sum")" ]]; then
        if cp -f -- "$entry.o" "$output.$$" && mv -f -- "$output.$$" "$output" &&
                cp -f -- "$entry.d" "$listed.$$" && mv -f -- "$listed.$$" "$listed"; then
            exit 0
        fi
        rm -f -- "$output.$$" "$listed.$$"
    fi
fi

"$real" "$@" || exit $?
[[ -f "$output" && -f "$listed" ]] || exit 0

# "target : file file \" lines. A backslash anywhere but at the end of a line
# escapes part of a name: such a list, and any unusual name, is not kept.
text=$(tr -d '\r' < "$listed")
[[ "$text" != *\\[!$'\n']* ]] || exit 0
text=${text//\\$'\n'/ }
text=${text//$'\n'/ }
[[ "$text" == *" : "* ]] || exit 0
files=()
set -f
for path in ${text#* : }; do
    [[ "$path" != *[:\*\?\[\]\"\<\>\|]* && -f "$path" ]] || exit 0
    files+=("$path")
done
set +f
((${#files[@]} > 0)) || exit 0
entry="$store/$(entry_of "${files[@]}")"
temporary="$store/.$$.$RANDOM"
if printf '%s\n' "${files[@]}" > "$temporary.inputs" && cp -f -- "$output" "$temporary.o" &&
        cp -f -- "$listed" "$temporary.d" && cat "$temporary.o" "$temporary.d" | digest > "$temporary.sum"; then
    mv -f -- "$temporary.o" "$entry.o" && mv -f -- "$temporary.d" "$entry.d" &&
        mv -f -- "$temporary.sum" "$entry.sum" && mv -f -- "$temporary.inputs" "$inputs"
fi
rm -f -- "$temporary.inputs" "$temporary.o" "$temporary.d" "$temporary.sum"
exit 0
