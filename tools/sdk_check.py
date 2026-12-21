"""Run the staged SDK's own check (cmake/KikiSdk.cmake) from a tool and return the identity it read.

Hosts include the same file when they configure, so a tool cannot accept an SDK
that a host refuses, or the other way round.
"""
import hashlib
import json
from pathlib import Path
import shutil
import subprocess
import tempfile

CHECK = "cmake/KikiSdk.cmake"
# The checker of this Kiki checkout. An SDK never decides its own validity.
TRUSTED = Path(__file__).resolve().parents[1] / "runtime" / CHECK


def digest(path):
    """SHA-256 of a checker without CRs, so a checkout's line ends cannot change it."""
    return hashlib.sha256(Path(path).read_bytes().replace(b"\r", b"")).hexdigest()


def check(sdk, library, frontends, *, revision=None, preview=False, cmake=None, trusted=TRUSTED):
    """Return library, build_id, frontends, profiles, revision and preview of a valid SDK.

    frontends lists the exact CPU selections the caller accepts. A candidate
    (preview=False) needs the approved 40-character Kiki revision.
    """
    sdk = Path(sdk).resolve()
    script = sdk / CHECK
    if not script.is_file():
        raise ValueError(f"Kiki SDK refused: {sdk} has no {CHECK}")
    if digest(script) != digest(trusted):
        raise ValueError(f"Kiki SDK refused: its {CHECK} differs from the trusted check {trusted}")
    cmake = cmake or shutil.which("cmake")
    if not cmake:
        raise ValueError("Checking a Kiki SDK needs CMake")
    with tempfile.TemporaryDirectory() as temp:
        result = Path(temp) / "sdk.json"
        args = [cmake, f"-DKIKI_SDK_ROOT={sdk.as_posix()}", f"-DKIKI_SDK_LIBRARY={library}",
                "-DKIKI_SDK_FRONTENDS=" + ";".join(frontends),
                "-DKIKI_SDK_MODE=" + ("preview" if preview else "candidate"),
                f"-DKIKI_SDK_REVISION={revision or ''}", f"-DKIKI_SDK_RESULT={result.as_posix()}",
                "-P", script.as_posix()]
        run = subprocess.run(args, capture_output=True, text=True)
        if run.returncode or not result.is_file():
            raise ValueError(reason(run.stderr + run.stdout))
        return json.loads(result.read_text())


def reason(output):
    """The refusal CMake printed, unwrapped. CMake ends it with a blank line or the call stack."""
    lines = [line.strip() for line in output.splitlines()]
    start = next((i for i, line in enumerate(lines) if line.startswith("Kiki SDK refused")), None)
    if start is None:
        return next((line for line in reversed(lines) if line), "Kiki SDK refused")
    end = next((i for i in range(start, len(lines)) if not lines[i] or lines[i].startswith("Call Stack")), len(lines))
    return " ".join(lines[start:end])
