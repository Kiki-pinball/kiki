"""Collect the tested Windows binaries and bind them to their source revisions."""
import argparse
import hashlib
import json
import os
from pathlib import Path
import re
import subprocess
import sys
import tempfile

import desktop
import release_lock
import runtime_revision
from desktop import APP, APP_NOTICE, file_hash as digest
from sources import DYNARMIC_PIN, check_guest_images
from sources import SOURCE, TARGETS, approved_revision, collect_sources, check_relink, check_sdk, check_sources
from sources import media_pin, repositories
from zipfile import ZipFile, ZIP_DEFLATED


def package_name(record):
    if record["kind"] == "combined":
        version = record.get("gadget_version")
        if not release_lock.is_version(version):
            raise ValueError("Invalid Gadget version")
        return f"kiki-vpx-plugin-v{version}-windows-x64.zip"
    return f"kiki-vpx-plugin-windows-mingw-x64-{record['plugin'][:12]}-{record['home'][:12]}.zip"


GUIDES = ("installed-systems", "table-script", "table-mechanics", "topper-photo-scenes", "dnd-v069-migration")
EXAMPLES = ("dnd-startup-launch-callbacks", "dnd-startup-recovery", "dnd-topper-preview")
REQUIRED = {"KIKI_CHANNEL", "plugin.cfg", "VPX_VERSION", "runtime-source.json", "assets/kikicontroller.vbs",
            "libEGL.dll", "libGLESv2.dll", *TARGETS.values()}
NOTICES = {
    "GPL-3.0.txt", "KIKI-LICENSING-STATUS.md", "KIKI-VPX-LICENSES.txt", "KIKI-VPX-LICENSE-SCOPE.md",
    "THIRD-PARTY-COMPONENTS.md", "VPX-SDK-LICENSE.txt", "CEF-LICENSE.txt", "ANGLE-LICENSE.txt",
    "FFMPEG-COPYING.LGPLv2.1.txt", "FFMPEG-LICENSE.md", "FFMPEG-IJG-ATTRIBUTION.txt",
    "DYNARMIC-LICENSE.txt", "DYNARMIC-FMT-LICENSE.txt", "DYNARMIC-MCL-LICENSE.txt",
    "DYNARMIC-ROBIN-MAP-LICENSE.txt", "DYNARMIC-XBYAK-COPYRIGHT.txt",
    "DYNARMIC-ZYCORE-LICENSE.txt", "DYNARMIC-ZYDIS-LICENSE.txt",
    "GCC-COPYING3.txt", "GCC-COPYING.RUNTIME.txt", "MINGW-CRT-COPYING.txt",
    "MINGW-CRT-COPYING.MinGW-w64.txt", "MINGW-CRT-COPYING.MinGW-w64-runtime.txt", "WINPTHREAD-COPYING.txt",
}
LEGACY_GCC = {"GCC-RUNTIME-README.txt", "GCC-COPYING.LIB.txt"}


def source_note(record):
    return f"repository=https://github.com/Kiki-pinball/kiki.git\ncommit={record['runtime_revision']}\n"


def check_package(path, record):
    """Verify the ZIP users download, independently of any desktop installer."""
    with ZipFile(path) as z:
        names = z.namelist()
        if len(set(n.casefold() for n in names)) != len(names):
            raise ValueError("Duplicate package member")
        expected = {"docs/KIKI-SOURCE.txt", *(f"docs/{name}.md" for name in GUIDES)}
        expected.update(f"docs/examples/{name}.vbs" for name in EXAMPLES)
        if record["kind"] == "vpx":
            expected.add("docs/GETTING_STARTED.md")
        if not expected <= set(names) or z.read("docs/KIKI-SOURCE.txt").decode() != source_note(record):
            raise ValueError("Missing guides or mismatched runtime reference")
        if any(n not in expected and not n.startswith("kiki/") for n in names):
            raise ValueError("Unexpected package file")
        if any("\\" in n or any(p in ("", ".", "..") for p in n.split("/")) for n in names):
            raise ValueError("Invalid package member")
        entries = {}
        for line in z.read("kiki/SHA256SUMS").decode().splitlines():
            match = re.fullmatch(r"([0-9a-f]{64})  (.+)", line)
            if not match or match[2] in entries:
                raise ValueError("Invalid bundle checksum record")
            entries[match[2]] = match[1]
        payload = {n.removeprefix("kiki/") for n in names if n.startswith("kiki/") and n != "kiki/SHA256SUMS"}
        notices = {n.removeprefix("licenses/") for n in payload if n.startswith("licenses/")}
        if (set(entries) != payload or {n for n in payload if not n.startswith("licenses/")} != REQUIRED
                or notices not in (NOTICES, NOTICES | LEGACY_GCC)):
            raise ValueError("Incomplete or unexpected plugin bundle")
        for name, expected_hash in entries.items():
            if not z.getinfo("kiki/" + name).file_size:
                raise ValueError(f"Empty packaged file: {name}")
            with z.open("kiki/" + name) as stream:
                if hashlib.file_digest(stream, "sha256").hexdigest() != expected_hash:
                    raise ValueError(f"Incorrect packaged file: {name}")
        if z.read("kiki/VPX_VERSION").strip() != b"10.9":
            raise ValueError("Unexpected host version")
        meta = json.loads(z.read("kiki/runtime-source.json"))
        runtime = TARGETS["runtime"]
        if (meta.get("local_preview") or meta["runtime_abi"] != 3
                or z.read("kiki/KIKI_CHANNEL").strip() != b"public"
                or meta.get("channel") != "public" or meta.get("systems") != ["spike2"]
                or meta.get("build_id") != record.get("build_id")
                or not re.fullmatch("[0-9a-f]{64}",meta.get("build_id",""))
                or meta["kiki_revision"] != record["runtime_revision"]
                or meta.get("frontends") != "A32" or meta.get("dynarmic_revision") != DYNARMIC_PIN
                or meta["files"] != {runtime: entries[runtime]}
                or not re.fullmatch("[0-9a-f]{64}", meta.get("unstripped_sha256", ""))
                or meta["unstripped_sha256"] == entries[runtime]
                or not re.fullmatch("[0-9a-f]{64}", meta["header_sha256"])):
            raise ValueError("Runtime identity differs from the candidate")
        if (meta.get("plugin_revision") != record["plugin"]
                or meta.get("sources") != {"kiki": record["runtime_revision"]}):
            raise ValueError("Unexpected composition revisions")
        for key, dll in TARGETS.items():
            # Kiki's own checkout builds the runtime. Its identity names the runtime revision.
            owner = ("kiki", record["runtime_revision"]) if key == "runtime" else ("kiki-vpx-plugin", record["plugin"])
            identity = ("schema=1\ncomponent={}\nrevision={}\ndirty=no\n".format(*owner)).encode()
            binary = z.read("kiki/" + dll)
            check_guest_images(binary, dll)
            if meta["build_id"].encode() not in binary:
                raise ValueError("Unmatched runtime build identity in " + dll)
            # The Windows identity resource uses the producer's line endings.
            if not any(identity.replace(b"\n", eol) in binary for eol in (b"\n", b"\r\n")):
                raise ValueError(f"Expected a clean build from the selected {key} revision")
            if b"api_header_sha256=" + meta["header_sha256"].encode() not in binary:
                raise ValueError(f"ABI header mismatch in {dll}")
        return entries, meta["unstripped_sha256"]


def check_candidate(folder, run, home, legacy=False):
    """legacy: the candidate of a tag-push run from before runtime revisions, whose runtime names home."""
    record = json.loads((folder / "candidate.json").read_bytes())
    stated = dict(record)
    if legacy and "runtime_revision" not in record:
        record["runtime_revision"] = home
    for field in (*repositories(record), "runtime_revision"):
        if not re.fullmatch("[0-9a-f]{40}", record[field]):
            raise ValueError(f"Invalid {field} revision")
    if record["home"] != home or record["run"] != run or record["abi"] != 3:
        raise ValueError("Candidate provenance mismatch")
    if "runtime_run" in record and not re.fullmatch(r"[1-9][0-9]*", record["runtime_run"]):
        raise ValueError("Invalid runtime run")
    package = folder / package_name(record)
    files = [package, folder / SOURCE]
    if record["kind"] == "combined":
        files = [folder / APP, package, folder / APP_NOTICE, folder / SOURCE,
                 folder / desktop.asset_names(record)[1]]
    if {p.name for p in folder.iterdir()} != {"candidate.json", *(p.name for p in files)}:
        raise ValueError("Unexpected candidate contents")
    if record["sha256"] != {p.name: digest(p) for p in files}:
        raise ValueError("Candidate checksums differ")
    if record["kind"] == "combined":
        desktop.check_apps(folder, record)
        def check_application(binary, name, *, full):
            check_guest_images(binary, name)
            desktop.check_catalog(binary, name, full=full)

        check_application((folder / APP).read_bytes(), APP, full=True)
        lite = desktop.asset_names(record)[1]
        check_application((folder / lite).read_bytes(), lite, full=False)
    binaries, linked_runtime = check_package(package, record)
    with ZipFile(folder / SOURCE) as archive:
        versions = json.loads(archive.read("versions.json"))
        if versions != {k: v for k, v in stated.items() if k != "sha256"}:
            raise ValueError("Source revisions differ from candidate")
        check_sdk(archive, record["vpx"])
        check_relink(archive, record, binaries, linked_runtime)
        pin = media_pin(archive.read("KikiFFmpeg.cmake").decode())
        if pin != record["ffmpeg"]:
            raise ValueError("FFmpeg pin differs from the packaged build recipe")
        with archive.open(f"upstream/ffmpeg-{pin['version']}.tar.xz") as source:
            if hashlib.file_digest(source, "sha256").hexdigest() != pin["sha256"]:
                raise ValueError("FFmpeg archive differs from the packaged build recipe")
        check_sources(archive, record)
    return record, files


def add_app(out, record, package, gadget):
    sys.path.insert(0, str((gadget / "tools").resolve()))
    from prepare_update_packages import prepare

    with tempfile.TemporaryDirectory() as temp:
        prepare(package, Path(temp), record["gadget_version"])
    desktop.stage(out, gadget, record)


def collect(out=Path("candidate"), plugin=Path("plugin"), build_dir="build", gadget=Path("gadget"), *,
            runtime_build=Path("build/runtime"), sdk=Path("build/sdk"), context=None):
    if context is None:
        context = os.environ
    # The workflow passes relative paths. Source verification also runs
    # commands from a scratch directory outside those checkouts.
    plugin, runtime_build, sdk = plugin.resolve(), runtime_build.resolve(), sdk.resolve()
    out.mkdir()
    plugin_build = plugin / build_dir
    stage = plugin_build / "payload/kiki"
    source = json.loads((stage / "runtime-source.json").read_bytes())
    generated = sdk / "generated"
    library, build_id, cpu, count = (generated / "identity.txt").read_text().splitlines()
    home = context["RELEASE_COMMIT"]
    # The runtime names the newest commit at or before the release commit that changed a
    # runtime input. Its inputs are those of the release commit, tree for tree.
    runtime = runtime_revision.revision(Path.cwd(), home)
    # collect_sources() runs the SDK's own check on this SDK and binds it to the engine build.
    if (source["kiki_revision"] != runtime or approved_revision(plugin_build) != runtime
            or source["header_sha256"] != digest(generated / "kiki_host_catalog.h")
            or (sdk / "revision.txt").read_text() != runtime + "\n" or (sdk / "preview.txt").exists()
            or (library, cpu) != ("kiki_runtime", "A32") or source.get("build_id") != build_id):
        raise ValueError("Staged runtime differs from the approved Kiki revision, Kiki SDK or ABI header")
    header = (plugin / "src/KikiVersion.h").read_text()
    plugin_version = ".".join(re.search(
        rf"^#define KIKI_PLUGIN_VERSION_{part}\s+(\d+)", header, re.M
    )[1] for part in ("MAJOR", "MINOR", "PATCH"))
    record = {
        "kind": "combined" if context.get("GADGET") else "vpx",
        "home": home, "runtime_revision": runtime, "run": context["GITHUB_RUN_ID"],
        "plugin": context["PLUGIN"], "plugin_version": plugin_version,
        "abi": source["runtime_abi"], "build_id": build_id,
    }
    # The release workflow records which run built and tested this runtime: this run, or an
    # earlier one of the same runtime revision whose SDK it reused.
    built = sdk.parent / "runtime-record.json"
    if built.exists():
        recorded = json.loads(built.read_bytes())
        if (recorded.get("kiki_runtime.dll") != digest(sdk / "kiki_runtime.dll")
                or recorded.get("inputs", {}).get("runtime_revision") != runtime
                or not re.fullmatch(r"[1-9][0-9]*", str(recorded.get("run")))):
            raise ValueError("The runtime record describes another runtime")
        record["runtime_run"] = str(recorded["run"])
    if record["kind"] == "combined":
        # A public release pairs this Kiki commit with the host commits its lock names.
        locked = release_lock.load(Path.cwd() / "release.lock.json")["repositories"]
        if (record["plugin"], context["GADGET"]) != (locked["kiki-vpx-plugin"], locked["kiki-gadget"]):
            raise ValueError("Host revisions differ from release.lock.json")
        record["gadget_version"] = (gadget / "VERSION").read_text().strip()
    package = out / package_name(record)
    with ZipFile(package, "x", ZIP_DEFLATED) as archive:
        for path in sorted(stage.rglob("*")):
            if path.is_file():
                archive.write(path, path.relative_to(stage.parent))
        for guide in GUIDES:
            archive.write(plugin / f"docs/{guide}.md", f"docs/{guide}.md")
        for example in EXAMPLES:
            path = plugin / f"docs/examples/{example}.vbs"
            archive.write(path, path.relative_to(plugin))
        archive.writestr("docs/KIKI-SOURCE.txt", source_note(record))
        if record["kind"] == "vpx":
            archive.write("GETTING_STARTED.md", "docs/GETTING_STARTED.md")
    if record["kind"] == "combined":
        record["gadget"] = context["GADGET"]
        record["gadget_build"] = desktop.public_number(context["GITHUB_RUN_NUMBER"])
        add_app(out, record, package, gadget)
    collect_sources(out, record, Path.cwd(), plugin, plugin_build, gadget, runtime_build=runtime_build, sdk=sdk)
    record["sha256"] = {path.name: digest(path) for path in sorted(out.iterdir())}
    text = json.dumps(record, indent=2)
    (out / "candidate.json").write_text(text + "\n", encoding="utf-8")
    check_candidate(out, record["run"], record["home"])
    print(text)


def check_local():
    """Exercise existing sibling builds without installing or retaining a release."""
    home = Path(__file__).resolve().parents[1]
    if not Path.cwd().samefile(home):
        raise ValueError("Run this check from the Kiki project root")
    plugin = home.parent / "kiki-vpx-plugin"

    def head(path):
        return subprocess.check_output(["git", "-C", path, "rev-parse", "HEAD"], text=True).strip()

    context = {"RELEASE_COMMIT": head(home), "GITHUB_RUN_ID": "local", "PLUGIN": head(plugin)}
    with tempfile.TemporaryDirectory(dir=plugin / "build", prefix="candidate-") as scratch:
        collect(Path(scratch) / "candidate", plugin, runtime_build=home / "build/runtime",
                sdk=home / "build/sdk", context=context)
    print("Verified the local Windows pair and both relink kits. Temporary packages removed.")


if __name__ == "__main__":
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("--check-local", action="store_true",
                        help="Only test the existing sibling Windows builds, with no release output")
    if parser.parse_args().check_local:
        check_local()
    else:
        collect()
