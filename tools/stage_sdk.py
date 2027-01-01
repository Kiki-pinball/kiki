"""Stage the host SDK of one runtime build of this Kiki checkout into a new, checksummed folder.

python -B tools/stage_sdk.py --build DIR --output DIR [--local]
"""
import argparse
import hashlib
import json
import os
from pathlib import Path
import re
import shutil
import subprocess
import sys
import tempfile

import runtime_revision

GENERATED = ("identity.txt", "kiki_host_catalog.h", "kiki_profile_manifest_ids.inc",
             "kiki_profile_pairs.inc", "kiki_spike2_machines.inc")
HEADERS = ("include/kiki/kiki_runtime.h", "include/kiki/kiki_game_formats.h",
           "include/kiki/kiki_rom_profiles.h", "include/kiki/kiki_save_paths.h", "host_api/tools.hpp", "host_api/tools.inc")
LICENSES = ("LICENSING.md", "THIRD_PARTY_COMPONENTS.md")
CHECK = "cmake/KikiSdk.cmake"
# Notices of the configured Dynarmic sources: cache key, source notice, staged name.
CPU_NOTICES_COMMON = (
    ("dynarmic", "LICENSE.txt", "DYNARMIC-LICENSE.txt"),
    ("FMT", "LICENSE", "DYNARMIC-FMT-LICENSE.txt"),
    ("mcl", "LICENSE", "DYNARMIC-MCL-LICENSE.txt"),
    ("tsl-robin-map", "LICENSE", "DYNARMIC-ROBIN-MAP-LICENSE.txt"),
)
CPU_NOTICES_X86 = (
    ("xbyak", "COPYRIGHT", "DYNARMIC-XBYAK-COPYRIGHT.txt"),
    ("Zycore", "LICENSE", "DYNARMIC-ZYCORE-LICENSE.txt"),
    ("Zydis", "LICENSE", "DYNARMIC-ZYDIS-LICENSE.txt"),
)
CPU_NOTICES_ARM64 = (
    ("oaknut", "LICENSE", "DYNARMIC-OAKNUT-LICENSE.txt"),
)
CPU_NOTICES = CPU_NOTICES_COMMON + CPU_NOTICES_X86
FFMPEG_HEADERS = ("libavcodec/avcodec.h", "libavcodec/packet.h", "libavcodec/version_major.h",
                  "libavutil/avutil.h", "libavutil/frame.h", "libavutil/pixfmt.h", "libavutil/mem.h",
                  "libavutil/version.h", "libavutil/ffversion.h")
FFMPEG_ARCHIVES = (("libavcodec.a", "libavutil.a"), ("avcodec.lib", "avutil.lib"))
FFMPEG_FLAGS = {"STATIC": 1, "SHARED": 0, "GPL": 0, "NONFREE": 0, "VERSION3": 0}
SAFE_NAME = re.compile(r"[a-zA-Z0-9_./+-]+")
ENGINE = Path(__file__).resolve().parents[1]


def media_pin(recipe):
    matches = re.findall(
        r"^\s*URL https://ffmpeg\.org/releases/ffmpeg-(\d+\.\d+(?:\.\d+)?)\.tar\.xz"
        r"\s+URL_HASH SHA256=([0-9a-f]{64})\s*$", recipe, re.M)
    if len(matches) != 1:
        raise ValueError("Expected a single versioned FFmpeg release and SHA-256")
    version, sha = matches[0]
    return {"version": version, "sha256": sha}


def regular(path):
    return path.is_file() and not path.is_symlink()


def digest(path):
    with path.open("rb") as stream:
        return hashlib.file_digest(stream, "sha256").hexdigest()


def copy(source, target):
    if not regular(source) or target.exists():
        raise ValueError("Invalid SDK input " + str(source))
    target.parent.mkdir(parents=True, exist_ok=True)
    shutil.copyfile(source, target)


def git(repo, *args):
    return subprocess.run(["git", "-C", str(repo), *args], check=True, capture_output=True, text=True).stdout


def state(repo):
    return git(repo, "rev-parse", "HEAD").strip(), git(repo, "status", "--porcelain", "--untracked-files=all")


def same(path, other):
    return os.path.normcase(os.path.realpath(path)) == os.path.normcase(os.path.realpath(other))


def read_cache(build):
    values = {}
    for line in (build/"CMakeCache.txt").read_text(errors="replace").splitlines():
        match = re.fullmatch(r"([^#/][^:=]*):[A-Z]+=(.*)", line)
        if match:
            if match[1] in values:
                raise ValueError("Ambiguous cache entry " + match[1])
            values[match[1]] = match[2]
    return values


def runtime_files(build, library):
    if not re.fullmatch(r"[a-z][a-z0-9_]*", library):
        raise ValueError("Unexpected runtime library name")
    families = [names for names in ((library + ".dll", "lib" + library + ".dll.a"), (library + ".so",))
                if any((build/name).exists() for name in names)]
    if len(families) != 1 or not all(regular(build/name) for name in families[0]):
        raise ValueError("Expected exactly one complete runtime for " + library)
    return families[0]


def cpu_notices(values, selector, notices):
    # The selected frontends and resolved pin come from the producing build only.
    revision = values.get("KIKI_DYNARMIC_REVISION", "")
    if (selector == "native" or not re.fullmatch(r"[0-9a-f]{40}", revision) or
            values.get("DYNARMIC_FRONTENDS", "").replace(";", "+") != selector or
            not re.match(r"[a-z]+-" + re.escape(selector) + "-" + revision + "-", values.get("KIKI_BUILD_ID", ""))):
        raise ValueError("Missing or unsupported CPU frontends")
    if values.get("KIKI_ENABLE_UNICORN") == "ON" or values.get("KIKI_DYNARMIC_CANDIDATE_COMMIT"):
        raise ValueError("Reconfigure with the pinned CPU backend")
    # The public A32 build defines no other CPU switch and no image decoder source.
    if selector == "A32" and any((re.match(r"KIKI_(ENABLE_)?DYNARMIC_", key) and key != "KIKI_DYNARMIC_REVISION")
                                 or key == "WebP_SOURCE_DIR" for key in values):
        raise ValueError("Unexpected CPU or decoder options in A32 build")
    selected = list(CPU_NOTICES_COMMON)
    has_x86 = any(values.get(key + "_SOURCE_DIR") for key, _, _ in CPU_NOTICES_X86)
    has_arm64 = any(values.get(key + "_SOURCE_DIR") for key, _, _ in CPU_NOTICES_ARM64)
    if not has_x86 and not has_arm64:
        raise ValueError("Enabled Dynarmic has no backend architecture source notices")
    if has_x86:
        selected.extend(CPU_NOTICES_X86)
    if has_arm64:
        selected.extend(CPU_NOTICES_ARM64)
    inventory = {}
    for key, notice, name in selected:
        source = Path(values.get(key + "_SOURCE_DIR", "")) / notice
        if not values.get(key + "_SOURCE_DIR") or not regular(source):
            raise ValueError("Enabled Dynarmic has no producing source notice for " + key)
        copy(source, notices/name)
        inventory[name] = digest(notices/name)
    record = dict(version=2, dynarmic=True, frontends=selector, revision=revision, notices=inventory)
    (notices/"runtime-cpu-notices.json").write_text(json.dumps(record, indent=2) + "\n", newline="\n")


def canonical(path, base):
    match = re.fullmatch(r"/([a-zA-Z])/(.*)", path)
    if os.name == "nt" and match:
        # FFmpeg records MSYS drive paths on Windows.
        path = match[1] + ":/" + match[2]
    return os.path.normcase(os.path.realpath(base / path))


def ffmpeg(values, common, notices, out):
    """Copy the static FFmpeg built by this runtime, after validating it against the pinned recipe."""
    if values.get("KIKI_ENABLE_FFMPEG_MEDIA") != "ON" or values.get("KIKI_FFMPEG_REUSE_INSTALL", "OFF") != "OFF":
        raise ValueError("The SDK requires the runtime's freshly built static FFmpeg")
    root = Path(values.get("KIKI_FFMPEG_BUILD_ROOT", ""))
    if not root.is_absolute():
        raise ValueError("Runtime cache must identify the FFmpeg build root")
    recipe = common/"src/cmake/KikiFFmpeg.cmake"
    install, source, build = root/"install", root/"source", root/"build"
    config = build/"ffbuild/config.mak"
    for path in (recipe, config, build/"config.h", source/"RELEASE", install/"include/libavutil/ffversion.h"):
        if not regular(path):
            raise ValueError("Pinned FFmpeg input is missing: " + str(path))
    version = media_pin(recipe.read_text())["version"]
    header = (install/"include/libavutil/ffversion.h").read_text().splitlines()
    if (source/"RELEASE").read_text().strip() != version or f'#define FFMPEG_VERSION "{version}"' not in header:
        raise ValueError("FFmpeg source or installed headers differ from the pin")
    settings = config.read_text().splitlines()
    for key, expected in (("prefix", install), ("SRC_PATH", source)):
        entries = [line.split("=", 1)[1] for line in settings if line.startswith(key + "=")]
        if len(entries) != 1 or canonical(entries[0], build) != canonical(str(expected), build):
            raise ValueError("FFmpeg " + key + " does not match the runtime cache")
    for feature in ("STATIC", "AVCODEC", "AVUTIL", "H264_DECODER"):
        if "CONFIG_" + feature + "=yes" not in settings:
            raise ValueError("Runtime FFmpeg lacks required " + feature)
    defines = (build/"config.h").read_text().splitlines()
    for flag, state in FFMPEG_FLAGS.items():
        if f"#define CONFIG_{flag} {state}" not in defines:
            raise ValueError("Unexpected FFmpeg configuration for " + flag)
    for name in FFMPEG_HEADERS:
        if not regular(install/"include"/name):
            raise ValueError("Installed FFmpeg header is missing: " + name)
    families = [names for names in FFMPEG_ARCHIVES if all(regular(install/"lib"/name) for name in names)]
    if len(families) != 1:
        raise ValueError("Expected one family of FFmpeg avcodec and avutil static archives")
    for folder in ("libavcodec", "libavutil"):
        for path in sorted((install/"include"/folder).rglob("*")):
            if path.is_symlink() or not (path.is_dir() or path.is_file()):
                raise ValueError("Unexpected FFmpeg header entry " + str(path))
            if path.is_file():
                copy(path, out/"include"/path.relative_to(install/"include"))
    for name in families[0]:
        copy(install/"lib"/name, out/"lib"/name)
    copy(recipe, out/"provenance/KikiFFmpeg.cmake")
    copy(config, out/"provenance/config.mak")
    copy(source/"RELEASE", out/"provenance/RELEASE")
    copy(source/"COPYING.LGPLv2.1", notices/"FFMPEG-COPYING.LGPLv2.1.txt")
    copy(source/"LICENSE.md", notices/"FFMPEG-LICENSE.md")
    copy(common/"src/third_party/ffmpeg/IJG-ATTRIBUTION.txt", notices/"FFMPEG-IJG-ATTRIBUTION.txt")


def write_sums(folder):
    lines = []
    for path in sorted(folder.rglob("*")):
        name = path.relative_to(folder).as_posix()
        if path.is_symlink() or not (path.is_dir() or path.is_file()) or not SAFE_NAME.fullmatch(name):
            raise ValueError("Unexpected SDK entry " + name)
        if path.is_file():
            lines.append(digest(path) + "  " + name + "\n")
    (folder/"SHA256SUMS").write_text("".join(lines), newline="\n")


def stage(build, output, local=False, environ=None, engine=ENGINE):
    environ = os.environ if environ is None else environ
    if local and (environ.get("CI") or environ.get("GITHUB_ACTIONS")):
        raise ValueError("Local SDK previews are forbidden in CI")
    if not local and (environ.get("KIKI_LOCAL_PREVIEW") == "1" or (build/"preview-sources").exists()):
        raise ValueError("A local preview build cannot produce a candidate SDK")
    build, output, engine = (Path(os.path.abspath(p)) for p in (build, output, engine))
    if output.exists() or output.is_symlink() or not output.parent.is_dir():
        raise ValueError("SDK output must be a new folder in an existing directory")
    runtime, common = engine/"runtime", engine/"systems/spike-common"
    identity = (build/"generated/identity.txt").read_text().splitlines()
    values = read_cache(build)
    if len(identity) != 4 or not re.fullmatch(r"[0-9a-f]{64}", identity[1]):
        raise ValueError("Unexpected composition identity")
    library, _, selector, _ = identity
    binaries = runtime_files(build, library)
    # Kiki configures and owns the public build. A private composition owns its
    # build, names this engine in its cache and is recorded beside it.
    owner = Path(values.get("CMAKE_HOME_DIRECTORY", ""))
    if not owner.is_absolute():
        raise ValueError("Runtime cache must identify the owning checkout")
    states = {"kiki": state(engine)}
    if library == "kiki_runtime":
        if not same(owner, engine):
            raise ValueError("The public runtime must be built by this Kiki checkout")
    else:
        root = values.get("KIKI_ENGINE_ROOT", "")
        if same(owner, engine) or not Path(root).is_absolute() or not same(root, engine):
            raise ValueError("The runtime was built from another engine tree")
        states["owner"] = state(owner)
    # Every host pins the public engine revision. The public runtime names its runtime
    # revision, the commit its embedded identity names; other compositions the checkout's.
    revision = runtime_revision.revision(engine) if library == "kiki_runtime" else states["kiki"][0]
    if not re.fullmatch(r"[0-9a-f]{40}", revision):
        raise ValueError("Unexpected engine revision")
    if not local and any(changes for _, changes in states.values()):
        raise ValueError("Candidate SDKs require clean engine and owning checkouts")
    temp = Path(tempfile.mkdtemp(prefix=output.name + ".", dir=output.parent))
    try:
        for name in GENERATED:
            copy(build/"generated"/name, temp/"generated"/name)
        for name in HEADERS:
            copy(common/"src"/name, temp/"include"/name.removeprefix("include/"))
        copy(runtime/"tests/host_abi.py", temp/"tests/host_abi.py")
        # Every host and tool checks the SDK with the rules shipped inside it.
        copy(runtime/CHECK, temp/CHECK)
        for name in binaries:
            copy(build/name, temp/name)
        for name in LICENSES:
            copy(runtime/name, temp/"notices"/name)
        cpu_notices(values, selector, temp/"notices")
        ffmpeg(values, common, temp/"notices", temp/"ffmpeg")
        write_sums(temp/"ffmpeg")
        (temp/"revision.txt").write_text(revision + "\n", newline="\n")
        if local:
            # Local previews record what they were built from and are never published.
            (temp/"preview.txt").write_text("".join(f"{name} {head}\n{changes}" for name, (head, changes) in states.items()),
                                            newline="\n")
        write_sums(temp)
        temp.rename(output)
    except BaseException:
        shutil.rmtree(temp, ignore_errors=True)
        raise
    return output


def main(argv=None):
    parser = argparse.ArgumentParser(description=__doc__.splitlines()[0])
    for name in ("build", "output"):
        parser.add_argument("--" + name, type=Path, required=True)
    parser.add_argument("--local", action="store_true", help="stage an unpublishable preview of local checkouts")
    args = parser.parse_args(argv)
    print(stage(args.build, args.output, args.local))


if __name__ == "__main__":
    sys.exit(main())
