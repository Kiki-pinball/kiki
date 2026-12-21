"""Bind timestamped Windows release copies to the exact tested MinGW images."""
import hashlib
import json
from pathlib import Path
import re
import shutil
import struct
import subprocess
import tempfile

from desktop import APP, LITE_APP
from sources import TARGETS


FILES = (APP, LITE_APP, *TARGETS.values())


def sha(data):
    return hashlib.sha256(data).hexdigest()


def hashes(text):
    values = json.loads(text)
    if (not isinstance(values, dict) or set(values) != set(FILES)
            or not all(isinstance(v, str) and re.fullmatch("[0-9a-f]{64}", v) for v in values.values())):
        raise ValueError("Expected four Windows signing digests")
    return values


def offsets(data, name):
    """The only two header fields that signing may change in a PE32+ image."""
    if len(data) < 64 or data[:2] != b"MZ":
        raise ValueError(f"Not a PE file: {name}")
    pe, = struct.unpack_from("<I", data, 60)
    opt = pe + 24
    if (pe < 64 or opt + 240 > len(data) or data[pe:pe + 6] != b"PE\0\0\x64\x86"
            or struct.unpack_from("<H", data, pe + 20)[0] != 240
            or data[opt:opt + 2] != b"\x0b\x02"
            or struct.unpack_from("<I", data, opt + 108)[0] != 16
            or bool(data[pe + 23] & 0x20) != name.endswith(".dll")):
        raise ValueError(f"Unexpected Windows x64 image: {name}")
    return opt + 64, opt + 112 + 4 * 8


def original(data, name):
    checksum, directory = offsets(data, name)
    if data[directory:directory + 8] != bytes(8):
        raise ValueError(f"Expected unsigned build output: {name}")
    return {"unsigned_sha256": sha(data), "size": len(data), "checksum": data[checksum:checksum + 4].hex()}


def check_image(data, name, evidence):
    """Recover the pre-signing hash, including its original checksum and exact length.

    Only a zero alignment gap and one terminal WIN_CERTIFICATE may be added.
    Windows separately validates the embedded signature and timestamp.
    """
    checksum, directory = offsets(data, name)
    start, length = struct.unpack_from("<II", data, directory)
    size = evidence["size"]
    if (type(size) is not int or size < directory + 8 or start != ((size + 7) & ~7)
            or any(data[size:start]) or length < 8 or start + length != len(data)
            or not re.fullmatch("[0-9a-f]{8}", evidence["checksum"])):
        raise ValueError(f"Invalid certificate table: {name}")
    used, revision, kind = struct.unpack_from("<IHH", data, start)
    if (used <= 8 or ((used + 7) & ~7) != length or any(data[start + used:])
            or (revision, kind) != (0x200, 2)):
        raise ValueError(f"Expected one embedded PKCS#7 signature: {name}")
    before = bytearray(data[:size])
    before[checksum:checksum + 4] = bytes.fromhex(evidence["checksum"])
    before[directory:directory + 8] = bytes(8)
    if original(before, name) != evidence:
        raise ValueError(f"Signed image differs from tested input: {name}")


def verify_trust(folder: Path):
    # Windows can search the parent's working directory even with cwd set.
    # Resolve the executable first and keep the PE files out of the child's cwd.
    executable = shutil.which("pwsh")
    if not executable:
        raise FileNotFoundError("Windows signature verification requires PowerShell 7 (pwsh)")
    pwsh = Path(executable).resolve()
    script = Path(__file__).resolve().with_name("verify_authenticode.ps1")
    if pwsh.parent in (Path.cwd().resolve(), folder.resolve()) or pwsh.is_relative_to(script.parent.parent):
        raise ValueError("Refusing PowerShell from the checkout or artifact directory")
    with tempfile.TemporaryDirectory() as work:
        subprocess.run([str(pwsh), "-NoProfile", "-NonInteractive", "-File", str(script),
                        str(folder.resolve())], cwd=work, check=True)


def verify(images, evidence, expected=None):
    if set(images) != set(FILES) or set(evidence) != set(FILES):
        raise ValueError("Unexpected Authenticode inventory")
    if expected is not None and {name: sha(data) for name, data in images.items()} != expected:
        raise ValueError("Files differ from the Windows signing job")
    with tempfile.TemporaryDirectory() as temp:
        for name in FILES:
            check_image(images[name], name, evidence[name])
            (Path(temp) / name).write_bytes(images[name])
        verify_trust(Path(temp))
