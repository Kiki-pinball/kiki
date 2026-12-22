"""Compose synthetic adapters with a copy of the production CMake and host code, then check the runtime.

The fixture systems have no CPU frontend, so each root registers them through the adapter hook
(KIKI_ADAPTER_HOOK, see runtime/cmake/Compose.cmake). Every runtime exports the same kiki_host_
functions, prepare included. One adapter is a prepared adapter: a session is opened, prepared, started
and destroyed through the exported ABI; the other adapter refuses prepare.
Run with CMake, Ninja, a C++ compiler and binutils on PATH (Linux, or MSYS2 UCRT64 on Windows):
    python -B kiki/runtime/tests/composition.py [folder] [--cmake ... --c-compiler ... and so on]
Each run creates a new uniquely named child of the folder (default kiki/runtime/build/composition)
and keeps it for inspection. The folder itself and its other contents are never removed. The public
runtime build registers this script with CTest and passes its own tools.
"""
import argparse
from concurrent.futures import ThreadPoolExecutor
import ctypes as c
import json
import os
from pathlib import Path
import re
import shutil
import subprocess
import sys
import tempfile

runtime = Path(__file__).resolve().parents[1]
windows = sys.platform == "win32"
macos = sys.platform == "darwin"
arguments = argparse.ArgumentParser(description=__doc__.split("\n", 1)[0])
arguments.add_argument("folder", nargs="?", type=Path, default=runtime / "build" / "composition")
for name, default in (("cmake", "cmake"), ("generator", "Ninja"), ("make-program", ""), ("c-compiler", ""),
                      ("cxx-compiler", ""), ("objdump", "objdump"), ("nm", "nm")):
    arguments.add_argument("--" + name, default=default)
tools = arguments.parse_args() if __name__ == "__main__" else arguments.parse_args([])
scratch = None
# A non-public edition names only its library. Every edition exports kiki_host_ functions.
identities = {"fixture": "kiki_fixture", "other": "kiki_other", "public": "kiki_runtime"}
prefix = "kiki_host_"
# FAILSTOP/1 behaves like an adapter whose stop cannot verify that the game exited.
fixtures = {"amber": (["AMBER/1", "SHARED/1", "FAILSTOP/1"], "CAP_PREPARED_GAME"), "blue": (["SHARED/1"], None)}
hook = """# Adapter hook of the fixture root: builds and registers the selected fixture adapters.
foreach(key IN LISTS native_keys)
  add_subdirectory("${root_${key}}" "native-${key}")
  file(READ "${root_${key}}/composition.json" meta)
  foreach(field system factory count target)
    string(JSON ${field} GET "${meta}" backends 0 ${field})
  endforeach()
  kiki_register_adapter("${system}" "${factory}" "${count}" "${target}")
endforeach()
"""
prepare = """
    // The prepared adapter reports on the opened inputs without starting.
    int32_t prepare(char *text, uint32_t bytes) noexcept override {
        int n = std::snprintf(text, bytes, "@NAME@ %s prepared", profile);
        return n > 0 && uint32_t(n) < bytes ? KIKI_HOST_OK : KIKI_HOST_BUFFER_TOO_SMALL;
    }"""
source = """#include "contract.hpp"
#include <cstdio>
#include <cstring>
#include <new>
namespace {
using namespace kiki::host;
const char *const ids[] = {@IDS@};
struct Fixture final : Machine {
    const char *profile;
    const bool failing;
    int32_t phase = KIKI_HOST_OPENED;
    explicit Fixture(const char *id) : profile(id), failing(!std::strcmp(id, "FAILSTOP/1")) {}
    int32_t start() noexcept override { phase = KIKI_HOST_RUNNING; return KIKI_HOST_OK; }
    int32_t state() const noexcept override { return phase; }
    int32_t native_code() const noexcept override { return phase == KIKI_HOST_FAULTED ? 7 : 0; }
    const char *error() const noexcept override { return phase == KIKI_HOST_FAULTED ? "Guest shutdown failed" : ""; }
    void stop() noexcept override { phase = failing ? KIKI_HOST_FAULTED : KIKI_HOST_STOPPED; }
    int32_t observe(kiki_host_status &out) noexcept override {
        if (out.state == KIKI_HOST_RUNNING) out.state = phase;
        if (phase == KIKI_HOST_FAULTED) out.stop_result = KIKI_HOST_FAILED;
        return KIKI_HOST_OK;
    }@PREPARE@
};
int32_t describe(uint32_t index, kiki_host_profile *p, kiki_host_inventory *inventory) {
    if (index >= sizeof(ids) / sizeof(*ids)) return KIKI_HOST_INVALID;
    if (p) {
        p->formats = KIKI_HOST_EXTRACTED;
        p->system_id = "@NAME@";
        p->profile_id = p->game_id = ids[index];
        p->game_version = "1";
        p->title = "Synthetic fixture";
        p->capabilities = @CAPS@;
    }
    if (inventory) inventory->directory = "";
    return KIKI_HOST_OK;
}
int32_t open_fixture(const kiki_host_profile &p, const kiki_host_options &, std::unique_ptr<Machine> &out) noexcept {
    out.reset(new (std::nothrow) Fixture(p.profile_id));
    return out ? KIKI_HOST_OK : KIKI_HOST_INTERNAL;
}
const Adapter adapter{"@NAME@", describe, open_fixture};
}
extern "C" const Adapter *@NAME@_factory() { return &adapter; }
"""


def require(ok, reason):
    if not ok:
        raise RuntimeError(reason)


def run(*args, reject=None):
    proc = subprocess.run([str(a) for a in args], stdout=subprocess.PIPE, stderr=subprocess.STDOUT, text=True)
    if reject:
        require(proc.returncode and reject in proc.stdout, f"Expected {reject!r}\n{proc.stdout[-1500:]}")
        print("Rejected:", reject, flush=True)
    else:
        require(not proc.returncode, proc.stdout[-3000:])
    return proc.stdout


def configure(case, keys, factories=None, reject=None, edition="fixture", adapters=True, cache=(), relocated=False):
    """Copy the production composition beside fixture adapters and configure one selection."""
    home = scratch / case
    copy = home / "kiki/runtime"
    for name in ("Composition.cmake", "Compose.cmake"):
        (copy / "cmake").mkdir(parents=True, exist_ok=True)
        shutil.copyfile(runtime / "cmake" / name, copy / "cmake" / name)
    shutil.copytree(runtime / "src/host_api", copy / "src/host_api", ignore=shutil.ignore_patterns("__pycache__"))
    for name, (ids, caps) in fixtures.items():
        src = home / name / "src"
        src.mkdir(parents=True)
        backend = {"system": name, "factory": (factories or {}).get(name, name + "_factory"),
                   "count": len(ids), "target": name + "_adapter"}
        (src / "composition.json").write_text(json.dumps({"id": name, "frontend": "", "backends": [backend]}))
        code = source.replace("@IDS@", ", ".join(f'"{i}"' for i in ids)).replace("@NAME@", name)
        code = code.replace("@PREPARE@", prepare.replace("@NAME@", name) if caps else "")
        (src / "fixture.cpp").write_text(code.replace("@CAPS@", "KIKI_HOST_" + caps if caps else "0"))
        (src / "CMakeLists.txt").write_text(
            f"add_library({name}_adapter STATIC fixture.cpp)\ntarget_link_libraries({name}_adapter PRIVATE kiki_contract)\n")
    root = home / "root"
    root.mkdir()
    (root / "adapters.cmake").write_text(hook)
    (root / "systems.lock.json").write_text(json.dumps(
        {"edition": edition, "systems": {name: {"path": name} for name in fixtures}}))
    library = identities["fixture" if edition == "public" else edition]
    (root / "CMakeLists.txt").write_text(
        "cmake_minimum_required(VERSION 3.24)\nproject(CompositionFixture LANGUAGES C CXX)\n"
        f"set(KIKI_EDITION_LIBRARY {library})\n"
        'set(KIKI_COMPONENTS "${CMAKE_CURRENT_SOURCE_DIR}/..")\n'
        + ('set(KIKI_ADAPTER_HOOK "${CMAKE_CURRENT_SOURCE_DIR}/adapters.cmake")\n' if adapters else "")
        + 'include("../kiki/runtime/cmake/Composition.cmake")\n'
        # After CMake identifies the real toolchain, model a different install
        # directory for a configure-only case. No tools run from this path.
        + ('set(CMAKE_CXX_COMPILER "${CMAKE_BINARY_DIR}/relocated/c++")\n' if relocated else "")
        + "".join(f"kiki_add_system({key})\n" for key in keys) + "kiki_build_runtime()\n")
    chosen = [f"-D{name}={value}" for name, value in (("CMAKE_MAKE_PROGRAM", tools.make_program),
              ("CMAKE_C_COMPILER", tools.c_compiler), ("CMAKE_CXX_COMPILER", tools.cxx_compiler)) if value]
    run(tools.cmake, "-S", root, "-B", home / "build", "-G", tools.generator, "-DCMAKE_BUILD_TYPE=Release",
        "-DBUILD_TESTING=OFF", *chosen, *cache, reject=reject)
    return home / "build"


def check_relocation(original):
    moved = configure("relocated", ["amber"], relocated=True)
    def binding(folder):
        return next(line for line in (folder / "CMakeCache.txt").read_text().splitlines()
                    if line.startswith("KIKI_BUILD_ID:INTERNAL="))
    require(binding(original) != binding(moved), "Compiler path did not change the build directory binding")
    require((original / "generated/identity.txt").read_bytes() == (moved / "generated/identity.txt").read_bytes(),
            "Compiler installation directory changed runtime compatibility")


def exports(path):
    if windows:
        table = run(tools.objdump, "-p", path).split("[Ordinal/Name Pointer] Table", 1)[1].split("\n\n", 1)[0]
        return set(re.findall(r"^\s*\[\s*\d+\].*?(\S+)\s*$", table, re.M))
    if macos:
        return {name.removeprefix("_") for name in run(tools.nm, "-gUj", path).splitlines()}
    lines = [line.split() for line in run(tools.nm, "-D", "--defined-only", path).splitlines()]
    return {line[2] for line in lines if len(line) == 3 and line[1].isupper()}


class Identity(c.Structure):
    _fields_ = [("size", c.c_uint32), ("abi", c.c_uint32), ("library", c.c_char_p),
                ("build", c.c_char_p), ("profiles", c.c_uint32)]


class Profile(c.Structure):
    _fields_ = [("size", c.c_uint32), ("abi", c.c_uint32), ("formats", c.c_uint32), ("index", c.c_uint32)] + [
        (name, c.c_char_p) for name in ("system", "id", "game", "version", "title")] + [
        ("capabilities", c.c_uint64)]


class Options(c.Structure):
    _fields_ = [("size", c.c_uint32), ("abi", c.c_uint32), ("required", c.c_uint64), ("flags", c.c_uint32),
                ("reserved", c.c_uint32)] + [(name, c.c_char_p) for name in (
        "system", "profile", "game_path", "sysroot_path", "state_path", "run_dir", "game_sha256",
        "player_uuid", "control_bind_address", "node_lcd_bank")] + [("control_port", c.c_uint32), ("topper", c.c_uint32)]


class Status(c.Structure):
    _fields_ = [("size", c.c_uint32), ("abi", c.c_uint32), ("state", c.c_uint32), ("native_code", c.c_int32),
                ("capabilities", c.c_uint64), ("error", c.c_char_p), ("display_count", c.c_uint32),
                ("child_exit_code", c.c_uint32), ("forced_shutdown", c.c_uint32), ("audio_dropped_frames", c.c_uint64),
                ("frame_sequence", c.c_uint64), ("stop_result", c.c_int32)]


def constant(header, name):
    return int(re.search(rf"#define KIKI_HOST_{name} \((-?\d+)\)", header).group(1))


def load(path):
    return c.CDLL(str(path.resolve(strict=True)), **({"winmode": 0x900} if windows else {}))


def catalog(dll, header, rows, library):
    value = lambda name: constant(header, name)
    abi, ok, end, invalid, missing = map(value, ("ABI", "OK", "END", "INVALID", "NOT_FOUND"))
    identity, at, find = (getattr(dll, prefix + n) for n in ("get_identity", "profile_at", "find_profile"))
    identity.argtypes = [c.POINTER(Identity)]
    at.argtypes = [c.c_uint32, c.POINTER(Profile)]
    find.argtypes = [c.c_char_p, c.c_char_p, c.POINTER(Profile)]
    result = Identity(c.sizeof(Identity), abi)
    require(identity(c.byref(result)) == ok and result.library == library.encode()
            and result.profiles == len(rows), "Identity mismatch")
    pairs = {(system, profile) for system, profile, _ in rows}
    for i, (system, profile, caps) in enumerate(rows):
        row, other = Profile(c.sizeof(Profile), abi), Profile(c.sizeof(Profile), abi)
        require(at(i, c.byref(row)) == ok and (row.system, row.id, row.index) == (system.encode(), profile.encode(), i)
                and row.capabilities == (value(caps) if caps else 0), f"Row {i} differs")
        require(find(row.system, row.id, c.byref(other)) == ok and other.index == i, "Valid pair rejected")
        shared = sum(p == profile for _, p, _ in rows) > 1
        require(find(None, row.id, c.byref(other)) == (invalid if shared else ok), "Ambiguous profile accepted")
        for name in {s for s, _ in pairs} | {"unknown"}:
            if (name, profile) not in pairs:
                require(find(name.encode(), row.id, c.byref(other)) == missing, "Invalid pair accepted")
    require(at(len(rows), c.byref(Profile(c.sizeof(Profile), abi))) == end, "Unlisted profiles")


def sessions(dll, header, keys):
    """Open each fixture profile through the ABI. Prepare works only before start, on a prepared adapter."""
    value = lambda name: constant(header, name)
    ok, invalid, unsupported, wrong = map(value, ("OK", "INVALID", "UNSUPPORTED", "WRONG_STATE"))
    call = lambda name, *args: getattr(dll, prefix + name)(*args)
    for key in sorted(keys):
        caps = fixtures[key][1]
        profile = fixtures[key][0][0]

        def open_session(required):
            options = Options(c.sizeof(Options), value("ABI"), required)
            options.system, options.profile, options.game_path = key.encode(), profile.encode(), b"game"
            session = c.c_void_p()
            return call("open", c.byref(options), c.byref(session)), session
        if not caps:
            rc, _ = open_session(value("CAP_PREPARED_GAME"))
            require(rc == unsupported, "Opened without the required capability")
        rc, session = open_session(value(caps) if caps else 0)
        require(rc == ok and session, "Open failed for " + key)
        text = c.create_string_buffer(64)
        require(call("prepare", session, None, c.c_uint32(0)) == invalid, "Prepare accepted no buffer")
        rc = call("prepare", session, text, c.c_uint32(len(text)))
        if caps:
            require(rc == ok and text.value == f"{key} {profile} prepared".encode(), "Prepare report " + key)
        else:
            require(rc == unsupported and text.value == b"", "Unprepared adapter accepted prepare")
        require(call("start", session) == ok, "Start failed")
        require(call("prepare", session, text, c.c_uint32(len(text))) == wrong, "Prepared a running session")
        require(call("stop", session) == ok and call("destroy", session) == ok, "Teardown failed")


def failed_stop(dll, header):
    """A stop that cannot verify the game's exit: what a host reads afterwards, and destroy still works."""
    value = lambda name: constant(header, name)
    call = lambda name, *args: getattr(dll, prefix + name)(*args)
    options = Options(c.sizeof(Options), value("ABI"), value("CAP_PREPARED_GAME"))
    options.system, options.profile, options.game_path = b"amber", b"FAILSTOP/1", b"game"
    session = c.c_void_p()
    require(call("open", c.byref(options), c.byref(session)) == value("OK"), "Open failed for FAILSTOP/1")
    require(call("start", session) == value("OK"), "Start failed for FAILSTOP/1")
    require(call("stop", session) == value("OK"), "Stop returns OK; the outcome is in the status")
    status = Status(c.sizeof(Status), value("ABI"))
    require(call("get_status", session, c.byref(status)) == value("OK"), "Status after a failed stop")
    # The phase is STOPPED either way: the failure is in stop_result, error and native_code.
    require(status.state == value("STOPPED"), "State after a failed stop")
    require(status.stop_result == value("FAILED"), "stop_result after a failed stop")
    require(status.error == b"Guest shutdown failed" and status.native_code == 7, "Diagnostic after a failed stop")
    require(call("destroy", session) == value("OK"), "Destroy after a failed stop")


def built(keys, edition="fixture"):
    """Configure and build one selection in its own folder."""
    case = "-".join(keys + ([] if edition == "fixture" else [edition]))
    build = configure(case, keys, edition=edition)
    # Multi-config generators place outputs in a per-configuration folder.
    run(tools.cmake, "--build", build, "--config", "Release")
    return build


def linked(build, keys, edition="fixture"):
    """Check one built selection: exports, linked objects, the catalog and the session lifecycle."""
    library = identities[edition]
    header = (build / "generated/kiki_host_catalog.h").read_text()
    suffix = {"win32": ".dll", "darwin": ".dylib"}.get(sys.platform, ".so")
    name = library + suffix
    path = next((p for p in (build / name, build / "Release" / name) if p.is_file()), build / name)
    names = re.findall(r"KIKI_HOST_API int32_t KIKI_HOST_CALL kiki_host_(\w+)\(", header)
    require("prepare" in names, "Every runtime declares prepare")
    require(names and exports(path) == {prefix + n for n in names}, "Exports differ from the generated header")
    link = (build / "runtime.map").read_text(errors="replace")
    for key in fixtures:
        require((key + "_factory" in link) == (key in keys), "Unexpected object code for " + key)
    rows = [(k, i, fixtures[k][1]) for k in sorted(keys) for i in fixtures[k][0]]
    lines = (build / "generated/identity.txt").read_text().splitlines()
    require(lines[:1] + lines[2:] == [library, "native", str(len(rows))], "Identity file")
    dll = load(path)
    catalog(dll, header, rows, library)
    sessions(dll, header, keys)
    if "amber" in keys:
        failed_stop(dll, header)
    print("Linked and exercised", keys, edition, flush=True)
    return header


if __name__ == "__main__":
    tools.folder.mkdir(parents=True, exist_ok=True)
    scratch = Path(tempfile.mkdtemp(prefix="run-", dir=tools.folder))
    print("Scratch", scratch, flush=True)
    selections = [(["amber"], "fixture"), (["blue"], "fixture"), (["amber", "blue"], "fixture"),
                  (["amber", "blue"], "other")]
    # Each case configures and builds in its own folder, so they run side by side. The
    # libraries are loaded and exercised one after the other below.
    with ThreadPoolExecutor(min(4, os.cpu_count() or 1)) as pool:
        builds = [pool.submit(built, keys, edition) for keys, edition in selections]
        refusals = [pool.submit(configure, *case, **options) for case, options in (
            (("empty", []), dict(reject="Empty system selection")),
            (("nohook", ["amber"]), dict(adapters=False, reject="need KIKI_ADAPTER_HOOK")),
            # The public edition takes no hook, and no root reads it from the cache.
            (("public-hook", ["amber"]), dict(edition="public", reject="public composition takes no")),
            (("cache-hook", ["amber"]), dict(cache=["-DKIKI_ADAPTER_HOOK=adapters.cmake"],
                                             reject="KIKI_ADAPTER_HOOK is an input")),
            (("unknown", ["missing_adapter"]), dict(reject="missing_adapter")),
            (("twice", ["amber", "amber"]), dict(reject="Wrong or duplicate adapter")),
            (("factory", ["amber", "blue"], {"blue": "amber_factory"}), dict(reject="Invalid or duplicate backend")))]
        builds = [future.result() for future in builds]
        for future in refusals:
            future.result()
    check_relocation(builds[0])
    ids = [(build / "generated/identity.txt").read_text().splitlines()[1] for build in builds]
    require(len(set(ids)) == len(ids), "Different adapters or editions shared a runtime identity")
    headers = [linked(build, keys, edition) for build, (keys, edition) in zip(builds, selections)]
    # Another library name changes the identity, not the header or the export names.
    require(headers[-1] == headers[-2], "The library name changed the header")
    # The generator takes no edition options.
    for option in ("--prepare", "--other"):
        run(sys.executable, "-B", runtime / "src/host_api/generate_catalog.py", scratch / "generator", "kiki_other",
            option, reject="Unknown option " + option)
    print("All composition checks passed.")
