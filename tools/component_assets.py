"""Split verified public packages without extracting or rebuilding the binaries."""
from contextlib import ExitStack
from io import BytesIO
from pathlib import PurePosixPath
import tarfile
from zipfile import ZIP_DEFLATED, ZipFile, ZipInfo

import lite_assets


def members(path):
    if path.name.endswith(".tar.gz"):
        with tarfile.open(path, "r|gz") as archive:
            for item in archive:
                if item.isfile():
                    with archive.extractfile(item) as stream:
                        yield item.name, stream
    else:
        with ZipFile(path) as archive:
            for item in archive.infolist():
                if not item.is_dir():
                    with archive.open(item) as stream:
                        yield item.filename, stream


def create(path):
    if path.name.endswith(".tar.gz"):
        return tarfile.open(path, "w:gz")
    return ZipFile(path, "w")


def add(archive, name, data):
    mode = 0o755 if name.endswith((".so", ".dylib")) else 0o644
    if isinstance(archive, tarfile.TarFile):
        entry = tarfile.TarInfo(name)
        entry.mode, entry.size = mode, len(data)
        archive.addfile(entry, BytesIO(data))
    else:
        entry = ZipInfo(name)
        entry.create_system = 3
        entry.external_attr = (0o100000 | mode) << 16
        archive.writestr(entry, data, compress_type=ZIP_DEFLATED)


def split(source, out, tag, target, abi, revision):
    windows = target == "windows-x64"
    suffix = "dll" if windows else "so" if target == "linux-x64" else "dylib"
    ext = "zip" if windows else lite_assets.TARGETS[target][1]
    runtime = f"kiki/kiki_runtime.{suffix}"
    angle = {f"kiki/libEGL.{suffix}", f"kiki/libGLESv2.{suffix}"}
    prefix = "" if windows else f"kiki-gadget-lite-{target}/"
    outputs = [out / f"kiki-runtime-{tag}-{target}.{ext}"]
    required = {runtime, "kiki/plugin.cfg", "kiki/SHA256SUMS", f"kiki/kiki-plugin.{suffix}"}
    if suffix != "dylib":
        required.add("kiki/runtime-source.json")
    if windows:
        required.update(angle)
    with ExitStack() as stack:
        host = stack.enter_context(create(outputs[0]))
        # Windows already has a complete, signed plugin package.
        if not windows:
            outputs.append(out / f"kiki-vpx-plugin-{tag}-{target}.{ext}")
            plugin = stack.enter_context(create(outputs[1]))
        for path, stream in members(source):
            if not path.startswith(prefix):
                continue
            name = path[len(prefix):]
            if not name.startswith(("kiki/", "notices/")) and name != "BUILD.txt":
                continue
            if ".." in PurePosixPath(name).parts or "\\" in name:
                raise ValueError(f"Unexpected component path {name}")
            required.discard(name)
            data = stream.read()
            if not windows:
                add(plugin, name, data)
            if (name in (runtime, "kiki/runtime-source.json") or name in angle
                    or name.startswith(("kiki/licenses/", "notices/"))):
                add(host, name, data)
        if required:
            raise ValueError(f"Incomplete {target} package, missing {sorted(required)}")
        # Keep the native kit layout and version spelling for existing hosts.
        build = f"Public {tag.removeprefix('v')} {target}\nRuntime {revision}\nHost ABI {abi}\n"
        add(host, "BUILD.txt", build.encode())
    return outputs


def packages(windows, native, out, tag, record):
    sources = {"windows-x64": windows}
    for target, (title, _) in lite_assets.TARGETS.items():
        if title in native:
            sources[target] = native[title]
    return [asset for target, source in sources.items()
            for asset in split(source, out, tag, target, record["abi"], record["runtime_revision"])]
