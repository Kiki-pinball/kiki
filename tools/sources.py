"""Verify release checkouts and package the matching dependency sources."""
import hashlib
import json
import os
from pathlib import Path
import re
import shutil
import subprocess
import sys
import tempfile
import tarfile
from zipfile import ZipFile, ZIP_DEFLATED, ZIP_STORED

from desktop import APP_NOTICE, file_hash
import public_inventory
import sdk_check
from stage_sdk import media_pin

SOURCE = "Kiki-Dependencies.zip"
REPOS = {"home": "kiki", "plugin": "kiki-vpx-plugin"}
# The engine lives in the Kiki checkout.
RUNTIME, COMMON, SPIKE2 = "runtime", "systems/spike-common", "systems/spike2"
PLATFORM = "windows-mingw-x64"
TARGETS = {"runtime": "kiki_runtime.dll", "plugin": "kiki-plugin.dll"}
SDK_GENERATED = ("identity.txt", "kiki_host_catalog.h", "kiki_profile_manifest_ids.inc", "kiki_profile_pairs.inc")


def approved_revision(build):
    """Return the Kiki revision a host build was configured to accept.

    The hosts do not pin Kiki. The release passes its own commit to CMake as
    expected_sdk_revision, and configure rejects an SDK staged from any other.
    """
    cache = (build / "CMakeCache.txt").read_text(encoding="utf-8")
    values = re.findall(r"^expected_sdk_revision:[A-Z]+=(.*)$", cache, re.M)
    if len(values) != 1 or not re.fullmatch(r"[0-9a-f]{40}", values[0]):
        raise ValueError("The host build must name exactly one approved Kiki revision")
    return values[0]


def check_host_sdk(sdk, build, revision):
    """Run the SDK's own check for a public candidate of this Kiki revision and bind it to its engine build.

    The rules are the ones every host runs when it configures (cmake/KikiSdk.cmake
    in the SDK). What is left here is the link to the build that produced it.
    """
    sdk_check.check(sdk, "kiki_runtime", ("A32",), revision=revision)
    sums = {name: value for value, name in
            (line.split("  ", 1) for line in (sdk / "SHA256SUMS").read_text(encoding="utf-8").splitlines())}
    for name in (TARGETS["runtime"], *(f"generated/{item}" for item in SDK_GENERATED)):
        if sums.get(name) != file_hash(build / name):
            raise ValueError(f"SDK differs from the engine build: {name}")
    return sums


def repositories(record):
    # The engine inputs are part of the Kiki revision. Refuse records that bind them separately.
    if {"runtime", "common", "spike2"}.intersection(record):
        raise ValueError("Unexpected release components")
    if record["kind"] == "combined":
        return {**REPOS, "gadget": "kiki-gadget"}
    if record["kind"] != "vpx" or {"gadget", "gadget_version", "gadget_build"}.intersection(record):
        raise ValueError("Unexpected release components")
    return REPOS


def verify_media(helper, common, sdk, cache):
    if (cache.get("KIKI_ENABLE_FFMPEG_MEDIA") != "ON" or
            cache.get("KIKI_FFMPEG_REUSE_INSTALL") != "OFF"):
        raise ValueError("Release builds require freshly built static FFmpeg")
    recipe = common / "src/cmake/KikiFFmpeg.cmake"
    pin = media_pin(recipe.read_text())
    version = pin["version"]
    root = Path(cache["KIKI_FFMPEG_BUILD_ROOT"])
    source = root / "source"
    install = root / "install"
    archive = root / f"project/src/ffmpeg-{version}.tar.xz"
    helper.verify_archive(archive, pin["sha256"], source)
    header = (install / "include/libavutil/ffversion.h").read_text()
    if ((source / "RELEASE").read_text().strip() != version or
            f'#define FFMPEG_VERSION "{version}"' not in header.splitlines()):
        raise ValueError("FFmpeg source or installed headers differ from the pin")
    config = (root / "build/config.h").read_text().splitlines()
    for flag, state in {"STATIC": 1, "SHARED": 0, "GPL": 0, "NONFREE": 0,
                        "VERSION3": 0, "NETWORK": 0}.items():
        if f"#define CONFIG_{flag} {state}" not in config:
            raise ValueError(f"Unexpected FFmpeg configuration for {flag}")
    # VPX links the topper decoder against the SDK's copy of this exact build.
    files = helper.checked_bundle_files(sdk / "ffmpeg")
    if files.get("provenance/KikiFFmpeg.cmake") != helper.file_sha256(recipe):
        raise ValueError("SDK FFmpeg was staged from another recipe")
    for name in ("lib/libavcodec.a", "lib/libavutil.a"):
        if files.get(name) != helper.file_sha256(install / name):
            raise ValueError(f"Topper library differs from runtime build: {name}")
    return pin, archive


def write_sdk(z, sdk, vpx):
    # Match the SDK inputs selected by the platform build scripts.
    prefix = f"vpinball-{vpx}/"
    with tarfile.open(sdk, "r:gz") as upstream:
        for member in upstream:
            name = member.name.removeprefix(prefix)
            if member.isfile() and member.name.startswith(prefix) and (
                    name == "LICENSE" or re.fullmatch(r"plugins/plugins/[^/]+\.h", name)):
                z.writestr("upstream/vpx/" + name, upstream.extractfile(member).read())
    check_sdk(z)


def check_sdk(archive, sdk=None):
    names = archive.namelist()
    for name in names:
        if name.startswith("upstream/vpx/") and name != "upstream/vpx/LICENSE":
            if not re.fullmatch(r"upstream/vpx/plugins/plugins/[^/]+\.h", name):
                raise ValueError("Unexpected VPX content")
        elif name.startswith("upstream/vpinball-") or name.endswith(".tar") and "/" not in name:
            raise ValueError("Unexpected full source archive")
    prefix = "upstream/vpx/plugins/plugins/"
    headers = {name.removeprefix(prefix) for name in names if name.startswith(prefix)}
    if ("upstream/vpx/LICENSE" not in names or
            not {"VPXPlugin.h", "MsgPlugin.h", "ControllerPlugin.h"} <= headers):
        raise ValueError("Missing VPX headers or license")
    if sdk is not None:
        if (sorted(headers) != sorted(sdk["headers"]) or
                any(hashlib.sha256(archive.read(prefix + name)).hexdigest() != sdk["headers"][name]
                    for name in headers)):
            raise ValueError("Packaged VPX headers differ from the staged SDK")


DYNARMIC_PIN = "13c4627305a0f1a317c99ce00e1cda8b4a78c24a"
DYNARMIC_RECIPES = ("KikiDynarmic.cmake", "KikiDynarmicDependency.cmake")
DYNARMIC_MODULES = {
    "externals/fmt": "7b273fbb541c7c9058800bc613f4291274b2d26e",
    "externals/mcl": "5fc4beaf331037649b10625736b41365defb4f50",
    "externals/robin-map": "054ec5ad67440fcd65e0497e5a27ef31f53fcc7f",
    "externals/xbyak": "8c0098b69f95d02dea47efcdd42ab5aa2d03c72d",
    "externals/zycore": "0b2432ced0884fd152b471d97ecf0258ff4d859f",
    "externals/zydis": "bffbb610cfea643b98e87658b9058382f7522807",
}
CPU_LIBRARIES = {"libkiki_cpu_dynarmic.a", "libdynarmic.a"}


def archive_digest(archive: ZipFile, name: str) -> str:
    """Hash a ZIP member using only the IO[bytes] read interface."""
    digest = hashlib.sha256()
    with archive.open(name) as stream:
        while chunk := stream.read(1024 * 1024):
            digest.update(chunk)
    return digest.hexdigest()


def check_engine_sources(archive, record):
    if "unicorn" in record:
        raise ValueError("Retired CPU recorded in candidate")
    if "webp" in record:
        raise ValueError("Unexpected decoder in A32 candidate")
    recipe = "\n".join(archive.read(name).decode() for name in DYNARMIC_RECIPES)
    pins = re.findall(r"^[ \t]*set\(KIKI_DYNARMIC_COMMIT ([0-9a-f]{40})\)$", recipe, re.M)
    modules = re.findall(r"set\(KIKI_DYNARMIC_SUBMODULES\s+([^)]+)\)", recipe)
    engine = record["dynarmic"]
    if (pins != [DYNARMIC_PIN] or engine["commit"] != DYNARMIC_PIN or len(modules) != 1 or
            re.findall(r'^\s*set\(DYNARMIC_FRONTENDS\s+"([^"]+)"', recipe, re.M) != ["A32"] or
            sorted(modules[0].split()) != sorted(DYNARMIC_MODULES) or
            engine["submodules"] != DYNARMIC_MODULES):
        raise ValueError("Dynarmic inputs differ from the A32 launch recipe")
    sources = {"upstream/dynarmic.tar", *(f"upstream/dynarmic/{path}.tar" for path in DYNARMIC_MODULES)}
    if set(engine["archives"]) != sources:
        raise ValueError("Unexpected Dynarmic source inventory")
    for name in sources:
        if archive_digest(archive, name) != engine["archives"][name]:
            raise ValueError(f"Dynarmic archive differs from producer: {name}")


def check_sources(archive, record):
    names = archive.namelist()
    if len({name.casefold() for name in names}) != len(names):
        raise ValueError("Duplicate source archive member")
    required = {"REBUILD.md", "relink/WINDOWS_RELINK.md", "build_ffmpeg.sh", *DYNARMIC_RECIPES,
                "upstream/dynarmic.tar"}
    if record["kind"] == "combined" and APP_NOTICE in names:  # Older candidates carried it separately.
        required.add(APP_NOTICE)
    modules = record["dynarmic"]["submodules"]
    for path, revision in modules.items():
        if not re.fullmatch(r"externals/[\w-]+", path) or not re.fullmatch("[0-9a-f]{40}", revision):
            raise ValueError("Unexpected Dynarmic dependency")
        required.add(f"upstream/dynarmic/{path}.tar")
    required.update({"KikiFFmpeg.cmake", "versions.json",
                     f"upstream/ffmpeg-{record['ffmpeg']['version']}.tar.xz"})
    allowed = ("upstream/vpx/", "relink/runtime/", "relink/plugin/")
    for name in names:
        if (name not in required and not name.startswith(allowed)) or "\\" in name or any(
                part in ("", ".", "..") for part in name.split("/")):
            raise ValueError(f"Unexpected source material: {name}")
    for name in required:
        if name not in names or not archive.getinfo(name).file_size:
            raise ValueError(f"Missing source material: {name}")
    check_engine_sources(archive, record)


def check_guest_images(binary, name):
    # Inspect embedded ELF headers even in stripped DLLs. Host CPU strings
    # and generic upstream instruction tables do not identify a guest image.
    for match in re.finditer(rb"\x7fELF\x02\x01\x01", binary):
        offset = match.start()
        if binary[offset + 18:offset + 20] == b"\xb7\x00":
            raise ValueError(f"Unapproved AArch64 guest image in {name}")


def checked_input_digest(stream, name):
    digest = hashlib.sha256()
    tail = b""
    while chunk := stream.read(1024 * 1024):
        digest.update(chunk)
        data = tail + chunk
        check_guest_images(data, name)
        # The machine ID ends at byte 20 of an ELF header.
        tail = data[-19:]
    return digest.hexdigest()


def check_relink(archive, record, binaries, linked_runtime):
    """Verify both relocatable link recipes against the actual packaged DLLs."""
    for component, target in TARGETS.items():
        prefix = f"relink/{component}/"
        manifest = json.loads(archive.read(prefix + "manifest.json"))
        # The kit is exported from Kiki's checkout at the release commit. Its runtime inputs are
        # those of the runtime revision the DLL identity names (tools/runtime_revision.py).
        owner = record["home"] if component == "runtime" else record["plugin"]
        if (manifest["format"] != 1 or manifest["target"] != target
                or manifest["source_revision"] != owner
                or manifest["original_dll_sha256"] != (linked_runtime if component == "runtime" else binaries[target])):
            raise ValueError(f"Mismatched relink material for {component}")
        if any(re.search(r"unicorn|softmmu", name, re.I)
               for name in (*manifest["files"], *manifest["arguments"])):
            raise ValueError(f"Retired CPU relink input for {component}")
        if public_inventory.path_errors(component, [*manifest["files"], *manifest["arguments"]]):
            raise ValueError(f"Unapproved platform relink input for {component}")
        if component == "runtime":
            for library in CPU_LIBRARIES:
                matches = [path for path in manifest["files"] if path.endswith("-" + library)]
                if len(matches) != 1 or matches[0] not in manifest["arguments"]:
                    raise ValueError(f"Missing or unbound runtime CPU library: {library}")
        required = {"libavcodec.a", "libavutil.a"}
        if component == "runtime":
            required.update(("libavformat.a", "libswscale.a"))
        if set(manifest["ffmpeg_archives"]) != required:
            raise ValueError(f"Incomplete FFmpeg relink inputs for {component}")
        for name, path in manifest["ffmpeg_archives"].items():
            if path not in manifest["files"] or path not in manifest["arguments"] or not path.endswith("-" + name):
                raise ValueError(f"Unbound FFmpeg archive for {component}")
        expected = {"manifest.json", "relink.py", *manifest["files"]}
        if {n.removeprefix(prefix) for n in archive.namelist() if n.startswith(prefix)} != expected:
            raise ValueError(f"Unexpected relink files for {component}")
        for path, digest in manifest["files"].items():
            if not re.fullmatch(r"inputs/\d{4}-[A-Za-z0-9_.-]+\.(?:obj|a|def)", path):
                raise ValueError("Unexpected relink input name")
            with archive.open(prefix + path) as stream:
                if checked_input_digest(stream, path) != digest:
                    raise ValueError(f"Corrupt relink input: {path}")


def verify_relinked_pair(scratch, plugin_build, runtime_build, helper, windows_relink):
    """Exercise both kits with replacement FFmpeg archives in a disposable folder."""
    ffmpeg = Path(helper.read_cache(runtime_build)["KIKI_FFMPEG_BUILD_ROOT"]) / "install/lib"
    pair = scratch / "pair"
    pair.mkdir()
    for component, name in TARGETS.items():
        kit = scratch / component
        build = runtime_build if component == "runtime" else plugin_build
        compiler = Path(helper.read_cache(build)["CMAKE_CXX_COMPILER"])
        result = windows_relink.relink_kit(kit, compiler, ffmpeg)
        target = kit / "output" / name
        if result["files"].get(name) != helper.file_sha256(target):
            raise ValueError(f"Relink failed for {component}")
        shutil.copyfile(target, pair / name)
    for dependency in ("libEGL.dll", "libGLESv2.dll"):
        shutil.copyfile(plugin_build / "payload/kiki" / dependency, pair / dependency)
    subprocess.run([plugin_build / "plugin_load.exe", pair / TARGETS["plugin"]], check=True)


def same_path(value, expected):
    return bool(value) and Path(value).resolve() == expected.resolve()


def collect_sources(out, record, home, plugin, plugin_build, gadget=None, *, runtime_build, sdk):
    """Bind the packaged pair to the Kiki engine build, its staged SDK and the pinned sources."""
    # Import the validation helpers only. The private evidence kit contains
    # absolute paths and is never used as a release asset.
    sys.path.insert(0, str(plugin / "tools"))
    import package_sources as helper
    import windows_relink

    projects = {"home": home, "gadget": gadget, "plugin": plugin}
    for key in repositories(record):
        helper.check_project(projects[key], record[key])
    runtime = record["runtime_revision"]
    if approved_revision(plugin_build) != runtime:
        raise ValueError("The plugin was configured for another Kiki revision")
    common = home / COMMON
    build = runtime_build
    cache = helper.read_cache(build)
    host = helper.read_cache(plugin_build)
    if host.get("KIKI_ROM_SET_CATALOG"):
        raise ValueError("Release builds cannot depend on an external ROM set catalog")
    # Kiki builds the engine from its own checkout. VPX sees only the staged SDK.
    if not (same_path(cache.get("CMAKE_HOME_DIRECTORY"), home) and "KIKI_COMPOSITION_ROOT" not in cache and
            same_path(host.get("CMAKE_HOME_DIRECTORY"), plugin) and
            same_path(host.get("KIKI_HOST_BUILD_DIR"), sdk)):
        raise ValueError("Build directory belongs to a different checkout")
    staged = check_host_sdk(sdk, build, runtime)
    bundle = plugin_build / "payload/kiki"
    files = helper.checked_bundle_files(bundle)
    metadata = helper.verify_runtime_metadata(bundle, files, home, runtime)
    runtime_dll = TARGETS["runtime"]
    if (metadata["header_sha256"] != staged["generated/kiki_host_catalog.h"] or
            metadata["unstripped_sha256"] != staged[runtime_dll]):
        raise ValueError("Runtime does not match the staged SDK")
    if (bundle / "VPX_VERSION").read_text().strip() != "10.9":
        raise ValueError("Unexpected VPX host version")
    # The package carries the stripped SDK runtime. Reproduce it with the host's tools.
    with tempfile.TemporaryDirectory() as temp:
        stripped = Path(temp) / runtime_dll
        # Match compose_bundle.py. MinGW strip otherwise stamps the PE with the current time.
        subprocess.run([host["CMAKE_STRIP"], "--strip-unneeded", "-o", stripped, sdk / runtime_dll],
                       env=dict(os.environ, SOURCE_DATE_EPOCH="0"), check=True)
        for path in (stripped, plugin_build / TARGETS["plugin"]):
            if helper.file_sha256(path) != files.get(path.name):
                raise ValueError(f"Staged DLL mismatch: {path.name}")
    for name, value in staged.items():
        notice = name.removeprefix("notices/")
        if notice.startswith(("DYNARMIC-", "FFMPEG-")) and files.get("licenses/" + notice) != value:
            raise ValueError(f"Packaged notice differs from the SDK: {notice}")

    pin, ffmpeg = verify_media(helper, common, sdk, cache)
    record["ffmpeg"] = pin
    recipes = common / "src/cmake"
    if (cache.get("DYNARMIC_FRONTENDS") != "A32" or metadata.get("frontends") != "A32" or
            cache.get("KIKI_DYNARMIC_REVISION") != DYNARMIC_PIN or
            metadata.get("dynarmic_revision") != DYNARMIC_PIN):
        raise ValueError("Runtime differs from the A32 launch recipe")
    lock = json.loads((home / "systems.lock.json").read_bytes())
    if lock["edition"]!="public" or list(lock["systems"])!=["spike2"] or lock["dynarmic"]!={"A32":DYNARMIC_PIN}:
        raise ValueError("Unexpected system lock")
    selector = f'set(KIKI_DYNARMIC_COMMIT {lock["dynarmic"]["A32"]})\nset(DYNARMIC_FRONTENDS "A32")\n'
    recipe = selector + (recipes / "KikiDynarmicDependency.cmake").read_text()
    dyn, engine = helper.verified_dynarmic(cache, recipe)
    if engine["submodules"] != DYNARMIC_MODULES:
        raise ValueError("Dynarmic gitlinks differ from the A32 launch recipe")
    # VPX keeps preparing its own pinned host SDK and CEF dependencies.
    config = (plugin / "platforms/config.sh").read_text()
    vpx = helper.pinned_value(r"^VPINBALL_SHA=([0-9a-f]{40})$", config, "VPX pin")
    vpx_sdk = plugin / "external" / PLATFORM / f"archives/vpinball-{vpx}.tar.gz"
    archives = json.loads((plugin / "platforms/dependency-archives.json").read_bytes())
    helper.verify_archive(vpx_sdk, archives[vpx_sdk.name]["sha256"])
    record["vpx"] = {"commit": vpx, "headers": {
        p.name: helper.file_sha256(p) for p in sorted((plugin / "third-party/include/plugins").glob("*.h"))
    }}

    with tempfile.TemporaryDirectory() as temp, ZipFile(out / SOURCE, "x", ZIP_DEFLATED) as z:
        scratch = Path(temp)

        def snapshot(repo, revision, name):
            tar = scratch / "source.tar"
            helper.archive_project(repo, revision, tar, name)
            engine["archives"][name + ".tar"] = helper.file_sha256(tar)
            z.write(tar, name + ".tar")
            tar.unlink()

        if record["kind"] == "combined":
            z.write(out / APP_NOTICE, APP_NOTICE)
        write_sdk(z, vpx_sdk, vpx)
        for component, target in TARGETS.items():
            kit = scratch / component
            windows_relink.export_kit(build if component == "runtime" else plugin_build, target, kit)
            for path in sorted(kit.rglob("*")):
                if path.is_file():
                    z.write(path, "relink/" + path.relative_to(scratch).as_posix())
        z.write(plugin / "docs/WINDOWS_RELINK.md", "relink/WINDOWS_RELINK.md")
        z.write(recipes / "KikiFFmpeg.cmake", "KikiFFmpeg.cmake")
        z.write(recipes / "build_ffmpeg.sh", "build_ffmpeg.sh")
        z.write(ffmpeg, "upstream/" + ffmpeg.name, compress_type=ZIP_STORED)
        z.writestr("KikiDynarmic.cmake", selector)
        z.write(recipes / "KikiDynarmicDependency.cmake", "KikiDynarmicDependency.cmake")
        record["dynarmic"] = engine
        engine["archives"] = {}
        snapshot(dyn, engine["commit"], "upstream/dynarmic")
        for path, revision in engine["submodules"].items():
            snapshot(dyn / path, revision, "upstream/dynarmic/" + path)
        z.writestr("versions.json", json.dumps(record, indent=2) + "\n")
        z.write(home / "tools/REBUILD.md", "REBUILD.md")

    # Exercise the shipped kits after relocation, using the reviewed local
    # relinker and only the inputs verified against the two DLLs.
    with ZipFile(out / SOURCE) as archive, tempfile.TemporaryDirectory(dir=plugin_build) as temp:
        check_relink(archive, record, files, metadata["unstripped_sha256"])
        for name in archive.namelist():
            if name.startswith(("relink/plugin/", "relink/runtime/")):
                archive.extract(name, temp)
        verify_relinked_pair(Path(temp) / "relink", plugin_build, build, helper, windows_relink)
