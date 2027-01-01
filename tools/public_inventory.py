"""The approved public inventory and the allow-list checks that compare against it.

Every check here states what the public build contains and refuses anything
else. None of them names content that the public build leaves out; a separate
pre-publication review covers that.
"""
import json
from pathlib import Path
import re
import struct
import subprocess
import tempfile

HOME = Path(__file__).resolve().parents[1]
CACHE_GUARD = HOME / "cmake/PublicCacheGuard.cmake"

# Spike hardware generations public sources and binaries may name. Generation 1
# appears only in Gadget's catalog of older, recognised installations.
GENERATIONS = frozenset({"1", "2"})
# Folders that may follow a "platforms" path segment: the shared and SPIKE 2
# adapters, the public Gadget platform and the plugin's host platforms.
PLATFORM_FOLDERS = frozenset({"spike", "spike2", "public", "linux-aarch64", "linux-x64", "macos-arm64",
                              "windows-mingw-x64"})
# Top-level folders below systems/ in the kiki repository.
SYSTEMS = frozenset({"spike-common", "spike2"})
# Dynarmic frontends the public runtime and Gadget may name.
FRONTENDS = frozenset({"a32"})
# Kiki DLLs a public Gadget may load or name.
DLLS = frozenset({"kiki_runtime.dll", "kiki-plugin.dll"})
# The runtime's exported host API: the public ABI as reviewed.
HOST_EXPORTS = frozenset("""
    kiki_host_acquire_gpu kiki_host_destroy kiki_host_disable_gpu kiki_host_enable_gpu
    kiki_host_find_profile kiki_host_get_audio_format kiki_host_get_display kiki_host_get_identity
    kiki_host_ic_pair kiki_host_get_inventory kiki_host_get_status kiki_host_open kiki_host_poll_signal kiki_host_prepare
    kiki_host_profile_at kiki_host_read_audio kiki_host_read_frame kiki_host_read_metadata
    kiki_host_read_signals kiki_host_release_gpu kiki_host_send_control kiki_host_set_paused
    kiki_host_set_switch kiki_host_set_switch_batch kiki_host_set_switch_id
    kiki_host_spike_audio_stats kiki_host_spike_coils kiki_host_spike_event_queue_diagnostics
    kiki_host_spike_levels kiki_host_spike_load kiki_host_spike_profile_probes
    kiki_host_spike_queue_qr kiki_host_spike_reload kiki_host_spike_resolve_rom kiki_host_spike_set_log
    kiki_host_spike_start_diagnostics kiki_host_spike_startup_status
    kiki_host_spike_switch_diagnostics kiki_host_spike_switch_role kiki_host_spike_tools
    kiki_host_start kiki_host_stop kiki_host_switch_rule
""".split())
# Offline game families the public Gadget ships, reviewed independently of the download inventory.
GADGET_FAMILIES = frozenset("""
    AEROSMITH AVENGERS_INFINITY BATMAN_66 BEATLES_DIAMOND DEADPOOL DUNGEONS_AND_DRAGONS ELVIRA3
    FOO_FIGHTERS GODZILLA GUARDIANS IRON_MAIDEN JAMES_BOND JAMES_BOND_60TH JAWS JOHN_WICK JPP
    JURASSIC_PARK KING_KONG LED_ZEPPELIN MANDALORIAN MET MUNSTERS RUSH STAR_WARS
    STRANGER_THINGS SWH SWORD_OF_RAGE TMNT UNCANNY_XMEN VENOM
""".split())
# Playfield layouts the public Gadget ships, by machine, reviewed with the resources.
PLAYFIELD_GAMES = frozenset("""
    AEROSMITH_LE AEROSMITH_PRO AVENGERS_INFINITY_LE AVENGERS_INFINITY_PRO BATMAN_66 BEATLES_DIAMOND
    DEADPOOL_LE DEADPOOL_PRO DUNGEONS_AND_DRAGONS_LE DUNGEONS_AND_DRAGONS_PRO ELVIRA3 FOO_FIGHTERS_LE
    FOO_FIGHTERS_PRO GODZILLA_LE GODZILLA_PRO GUARDIANS_LE GUARDIANS_PRO IRON_MAIDEN_LE
    IRON_MAIDEN_PRO JAMES_BOND_60TH_LE JAMES_BOND_LE JAMES_BOND_PRO JAWS_LE JAWS_PRO JOHN_WICK_LE
    JOHN_WICK_PRO JURASSIC_PARK_LE JURASSIC_PARK_PRO JURASSIC_PARK_THE_PIN KING_KONG_LE KING_KONG_PRO
    KISS_LE LED_ZEPPELIN_LE LED_ZEPPELIN_PRO MANDALORIAN_LE MANDALORIAN_PRO METALLICA_REMASTERED_LE
    MUNSTERS_LE MUNSTERS_PRO RUSH_LE RUSH_PRO STAR_WARS_ELG STAR_WARS_LE STAR_WARS_PRO
    STRANGER_THINGS_2023_PREMIUM STRANGER_THINGS_LE STRANGER_THINGS_PRO SWORD_OF_RAGE_LE
    SWORD_OF_RAGE_PRO TMNT_LE TMNT_PRO UNCANNY_XMEN_LE UNCANNY_XMEN_PRO VENOM_LE VENOM_PRO
""".split())
# Source catalogs use the artwork code MET. Gadget packages its achievements
# under the matching runtime family, separate from the LE playfield ID.
GADGET_BINARY_IDS = GADGET_FAMILIES | PLAYFIELD_GAMES | {"METALLICA_REMASTERED"}
# Runtime identifiers a public Gadget may contain besides the kiki_host_ API, in
# any letter case: the library, its options and the published status flags.
RUNTIME_NAMES = frozenset("""
    kiki_runtime kiki_runtime_options kiki_runtime_optional_feature_topper
    kiki_runtime_flag_factory_config_invalid kiki_runtime_flag_ic_offline kiki_runtime_flag_ic_online
    kiki_runtime_flag_qr_reader_disconnected kiki_runtime_flag_spike2_factory_config_invalid
    kiki_runtime_flag_spike2_ic_offline kiki_runtime_flag_spike2_ic_online
    kiki_runtime_flag_spike2_qr_reader_disconnected
""".split())
# Command-line options in the --system-* family a public Gadget accepts: none.
SYSTEM_OPTIONS = frozenset()

GENERATION = re.compile(r"spike[ _-]?([0-9]+)", re.I)
GUEST_64 = re.compile(r"(?:^|[^a-z0-9])(?:aarch64|a64|elf64)(?:[^a-z0-9]|$)", re.I)


def generation_errors(text):
    """Spike generations named in text that are not public."""
    return sorted({number for number in GENERATION.findall(text) if number not in GENERATIONS})


def path_errors(component, paths):
    """Source, fixture and resource paths must follow the public tree's structure."""
    errors = []
    for path in paths:
        # Folder names are compared without regard to letter case.
        parts = path.replace("\\", "/").lower().split("/")
        reason = None
        if generation_errors(path):
            reason = "names a non-public hardware generation"
        elif "development" in parts:
            reason = "is a development folder"
        elif component in ("kiki", "runtime") and len(parts) > 2 and parts[0] == "systems" \
                and parts[1] not in SYSTEMS:
            reason = "is outside the public systems"
        else:
            for index, part in enumerate(parts[:-1]):
                if part == "platforms" and parts[index + 1] not in PLATFORM_FOLDERS and index + 2 < len(parts):
                    reason = "is outside the public platforms"
            # Host platform folders may name 64-bit ARM hosts; nothing else may name a 64-bit guest.
            rest = "/".join(part for part in parts if part not in PLATFORM_FOLDERS)
            if reason is None and GUEST_64.search(rest):
                reason = "names a non-public guest architecture"
        if reason:
            errors.append(f"Unapproved {component} source {path}: {reason}")
    return errors


def _texts(data):
    """Binary data read as ASCII and as UTF-16LE at both alignments."""
    texts = [data.decode("latin-1")]
    for start in (0, 1):
        chunk = data[start:len(data) - (len(data) - start) % 2]
        texts.append(chunk.decode("utf-16le", "replace"))
    return texts


def _strings(data, pattern, flags=re.I):
    return [m.group(0) for text in _texts(data) for m in re.finditer(pattern, text, flags)]


# A JSON property name: a short string literal followed by a colon. Matched at
# every quote, so a stray quote earlier in binary data cannot pair with it.
# 64 characters hold "game_id" with every character escaped.
PROPERTY = re.compile(r'"(?=((?:[^"\\\x00-\x1f]|\\["\\/bfnrt]|\\u[0-9a-fA-F]{4}){1,64})("\s*:\s*))')


def game_ids(data):
    """Every "game_id" value in embedded JSON, read with JSON's own string grammar.

    Property names and values are decoded before they are compared, so escapes
    such as "game\\u005fid" are found. Whitespace is allowed as JSON allows it. A
    key followed by a colon and anything but a string (or the end of a C
    string) is unreadable."""
    found, unreadable = [], 0
    for text in _texts(data):
        for match in PROPERTY.finditer(text):
            # An escaped quote is inside a longer string, not the start of a key.
            start = match.start()
            while start and text[start - 1] == "\\":
                start -= 1
            if (match.start() - start) % 2:
                continue
            if json.loads('"' + match[1] + '"').lower() != "game_id":
                continue
            end = match.start() + 1 + len(match[1]) + len(match[2])
            if text[end:end + 1] in ("", "\x00"):
                continue  # A key written by code, its value added at run time.
            try:
                if text[end:end + 1] != '"':
                    raise ValueError
                value, _ = json.decoder.scanstring(text, end + 1)
            except ValueError:
                unreadable += 1
                continue
            found.append(value)
    return found, unreadable


def binary_errors(name, data):
    """A public Gadget executable may name only public games, frontends, DLLs and generations."""
    errors = []
    ids, unreadable = game_ids(data)
    for value in ids:
        if value.upper() not in GADGET_BINARY_IDS:
            errors.append(f"Unlisted game id {value} in {name}")
    if unreadable:
        errors.append(f"Unreadable game id in {name}")
    # A generation label: "spike2", "SPIKE 2", "kiki-spike2"; not a longer number such as spike_252.
    for value in _strings(data, r"spike ?[0-9](?![0-9])"):
        if generation_errors(value):
            errors.append(f"Non-public hardware generation {value!r} in {name}")
    for value in _strings(data, r"dynarmic-a[0-9]+"):
        if value.lower().split("-", 1)[1] not in FRONTENDS:
            errors.append(f"Non-public CPU frontend {value!r} in {name}")
    for value in _strings(data, r"kiki[-_][a-z0-9_-]*\.dll"):
        if value.lower() not in DLLS:
            errors.append(f"Unlisted Kiki library {value!r} in {name}")
    for value in _strings(data, r"kiki_(?:runtime|system)[a-z0-9_]*"):
        if value.lower() not in RUNTIME_NAMES:
            errors.append(f"Unlisted runtime interface {value!r} in {name}")
    for value in _strings(data, r"kiki_[a-z0-9]+_host_"):
        errors.append(f"Host API outside kiki_host_ {value!r} in {name}")
    for value in _strings(data, r"--system-[a-z0-9-]+"):
        if value.lower() not in SYSTEM_OPTIONS:
            errors.append(f"Unlisted command-line option {value!r} in {name}")
    # SD image names: <game>[_spike<N>].Release.<size>G.sdcard.raw.zip.
    for value in _strings(data, r"_spike[0-9]+\.release\.[0-9]+g\.sdcard"):
        if generation_errors(value):
            errors.append(f"Non-public SD image {value!r} in {name}")
    for value in _strings(data, r"\.sdcard[a-z0-9-]*\.raw\.zip"):
        if value.lower() != ".sdcard.raw.zip":
            errors.append(f"Non-public SD image {value!r} in {name}")
    return sorted(set(errors))


def parse_pairs(text):
    """The SDK's profile pairs file: C initialisers {"system", "profile"}, separated by commas.

    Comments, any whitespace, a trailing comma and adjacent string literals are read
    as C reads them; anything else is an error, so no entry can hide in formatting."""
    text = re.sub(r"/\*.*?\*/", " ", text, flags=re.S)
    text = re.sub(r"//[^\n]*", " ", text)
    tokens, position = [], 0
    token = re.compile(r'\s*(?:([{},])|"((?:\\.|[^"\\\n])*)")')
    while position < len(text):
        if not text[position:].strip():
            break
        match = token.match(text, position)
        if not match:
            raise ValueError(f"Unexpected text in profile pairs at {position}")
        if match[1]:
            tokens.append(match[1])
        else:
            value = json.loads('"' + match[2] + '"')
            if tokens and isinstance(tokens[-1], list):
                tokens[-1][0] += value
            else:
                tokens.append([value])
        position = match.end()
    pairs, index = [], 0
    while index < len(tokens):
        entry = tokens[index:index + 5]
        if (len(entry) != 5 or entry[0] != "{" or not isinstance(entry[1], list) or entry[2] != ","
                or not isinstance(entry[3], list) or entry[4] != "}"):
            raise ValueError("Unexpected profile pair entry")
        pairs.append((entry[1][0], entry[3][0]))
        index += 5
        if index < len(tokens):
            if tokens[index] != ",":
                raise ValueError("Profile pairs must be separated by commas")
            index += 1
    return pairs


def cache_errors(entries, guard=CACHE_GUARD):
    """Run the public CMake cache guard itself over (key, value) cache entries."""
    entries = [(key, value) for key, value in entries
               if key.upper().startswith("KIKI_") or key == "DYNARMIC_FRONTENDS" or key.endswith("_SOURCE_DIR")]
    if not entries:
        return []
    lines = ["cmake_minimum_required(VERSION 3.24)", f'include("{Path(guard).as_posix()}")']
    for key, value in entries:
        if not re.fullmatch(r"[A-Za-z0-9_.+-]+", key) or "]==]" in value:
            return [f"Unreadable cache entry {key}"]
        lines.append(f"kiki_public_cache_error(error {key} [==[{value}]==])")
        lines.append('if(error)\n  message(NOTICE "CACHE-ERROR ${error}")\nendif()')
    with tempfile.TemporaryDirectory() as folder:
        script = Path(folder) / "guard.cmake"
        script.write_text("\n".join(lines) + "\n", encoding="utf-8")
        try:
            result = subprocess.run(["cmake", "-P", str(script)], capture_output=True, text=True)
        except OSError as error:
            return [f"The public cache guard could not run: {error}"]
    if result.returncode:
        return ["The public cache guard could not run: " + result.stderr.strip()[:200]]
    return [line.removeprefix("CACHE-ERROR ") for line in result.stderr.splitlines() if line.startswith("CACHE-ERROR ")]


def cache_entries(text):
    return [(m[0], m[1]) for m in re.findall(r"^([A-Za-z0-9_.+-]+):[A-Z]+=(.*)$", text, re.M)]


def dll_exports(data):
    """Everything a PE image exports: names, and "#<ordinal>" for exports without a name."""
    pe = struct.unpack_from("<I", data, 0x3C)[0]
    if data[pe:pe + 4] != b"PE\0\0":
        raise ValueError("Not a PE image")
    sections, optional_size = struct.unpack_from("<H", data, pe + 6)[0], struct.unpack_from("<H", data, pe + 20)[0]
    optional = pe + 24
    directory = optional + (112 if struct.unpack_from("<H", data, optional)[0] == 0x20B else 96)
    rva = struct.unpack_from("<I", data, directory)[0]
    table = [struct.unpack_from("<8sIIII", data, optional + optional_size + 40 * i) for i in range(sections)]

    def offset(address):
        for _, virtual_size, virtual, raw_size, raw in table:
            if virtual <= address < virtual + max(virtual_size, raw_size):
                return address - virtual + raw
        raise ValueError("Export address outside the image")

    if not rva:
        return []
    export = offset(rva)
    base, functions, count, addresses, names, ordinals = struct.unpack_from("<IIIIII", data, export + 16)
    named = {}
    for index in range(count):
        start = offset(struct.unpack_from("<I", data, offset(names) + 4 * index)[0])
        ordinal = struct.unpack_from("<H", data, offset(ordinals) + 2 * index)[0]
        named[ordinal] = data[start:data.index(b"\0", start)].decode("ascii")
    result = []
    for index in range(functions):
        if struct.unpack_from("<I", data, offset(addresses) + 4 * index)[0]:
            result.append(named.get(index, f"#{base + index}"))
    return result


def export_errors(data, declared=None):
    """The runtime exports exactly the reviewed host API, which is also what its SDK declares."""
    exported = set(dll_exports(data))
    errors = [f"Unexpected runtime export {name}" for name in sorted(exported - HOST_EXPORTS)]
    errors += [f"Missing runtime export {name}" for name in sorted(HOST_EXPORTS - exported)]
    if declared is not None and set(declared) != HOST_EXPORTS:
        errors.append("The SDK declares another host API than the reviewed one")
    return errors


def declared_exports(catalog):
    return re.findall(r"^KIKI_HOST_API int32_t KIKI_HOST_CALL (kiki_host_\w+)\(", catalog, re.M)


def spike2_profiles():
    """The same directory keys that KikiCatalog.cmake compiles into the SDK."""
    root = HOME / "systems/spike2/src/games/spike2"
    return sorted(path.parent.relative_to(root).as_posix()
                  for path in root.glob("*/*/profile.conf"))


if __name__ == "__main__":
    import argparse
    parser = argparse.ArgumentParser(description="Refresh the Public profile snapshot for review.")
    parser.add_argument("--write-profiles", action="store_true", required=True)
    parser.parse_args()
    profiles = spike2_profiles()
    if not profiles:
        parser.error("No SPIKE 2 profiles found")
    (HOME / "systems/spike2/profiles.txt").write_bytes(("\n".join(profiles) + "\n").encode())
