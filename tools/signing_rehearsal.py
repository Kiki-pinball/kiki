"""Verify a main-only signing rehearsal. The only output is a small JSON report."""
import argparse
import base64
import json
import os
from pathlib import Path
import re
import struct
import subprocess
import tempfile

import authenticode
import candidate
import desktop
from release import release_inputs, tag_for
import release_lock
import runtime_revision
from sources import TARGETS

PROOFS = {desktop.APP: "FULL_PROOF", desktop.LITE_APP: "LITE_PROOF",
          TARGETS["plugin"]: "PLUGIN_PROOF", TARGETS["runtime"]: "RUNTIME_PROOF"}


def check_inputs(commit, gadget):
    """Keep the production lock, version and notes checks without resolving a tag."""
    def git(folder, *args):
        return subprocess.check_output(["git", "-C", folder, *args], text=True).strip()

    if (not re.fullmatch("[0-9a-f]{40}", commit) or git(".", "rev-parse", "HEAD") != commit
            or git(".", "rev-parse", "refs/remotes/origin/main") != commit):
        raise ValueError("Rehearsal requires the checked-out main tip")
    lock = release_lock.load()
    if (git(gadget, "rev-parse", "HEAD") != lock["repositories"]["kiki-gadget"]
            or git(gadget, "status", "--porcelain", "--untracked-files=all")):
        raise ValueError("Expected clean locked Gadget checkout")
    version = (gadget / "VERSION").read_text(encoding="utf-8").strip()
    release_inputs(gadget, tag_for(version), lock)
    return version, lock["repositories"]


def reconstruct(name, original, proof):
    """Restore just the PE fields that signing may modify. Never run a PE."""
    checksum, table, publisher, timestamp = proof.split(".")
    if not all(re.fullmatch("[A-F0-9]{64}", value) for value in (publisher, timestamp)):
        raise ValueError("Invalid certificate fingerprint")
    checksum = base64.b64decode(checksum, validate=True)
    table = base64.b64decode(table, validate=True)
    if len(checksum) != 4 or not 8 <= len(table) <= 24000:
        raise ValueError("Invalid signing proof size")
    checksum_at, directory = authenticode.offsets(original, name)
    data = bytearray(original)
    data.extend(bytes(-len(data) % 8))
    data[checksum_at:checksum_at + 4] = checksum
    struct.pack_into("<II", data, directory, len(data), len(table))
    data.extend(table)
    return bytes(data), {"publisher_certificate_sha256": publisher, "timestamp_certificate_sha256": timestamp}


def verify(unsigned, gadget, env):
    commit, run = env["RELEASE_COMMIT"], env["GITHUB_RUN_ID"]
    version, locked = check_inputs(commit, gadget)
    expected = authenticode.hashes(env["SIGNED_SHA256"])
    if candidate.digest(unsigned / "build.json") != env["UNSIGNED_SHA256"]:
        raise ValueError("Rehearsal build inventory changed")
    record, _ = candidate.check_candidate(unsigned, run, commit, inventory="build.json")
    if (record.get("rehearsal") is not True or record["kind"] != "combined"
            or record["gadget_version"] != version or record["plugin"] != locked["kiki-vpx-plugin"]
            or record["gadget"] != locked["kiki-gadget"]
            or record["gadget_build"] != desktop.public_number(env["GITHUB_RUN_NUMBER"])
            or record.get("runtime_run") != run or record["runtime_revision"] != runtime_revision.revision()):
        raise ValueError("Rehearsal provenance mismatch")
    fingerprints = {}
    with tempfile.TemporaryDirectory() as temp:
        signed, out = Path(temp) / "signed", Path(temp) / "verified"
        signed.mkdir()
        for name, original in candidate.images(unsigned, record).items():
            data, fingerprints[name] = reconstruct(name, original, env[PROOFS[name]])
            if authenticode.sha(data) != expected[name]:
                raise ValueError(f"Signing proof differs from the verified job output for {name}")
            (signed / name).write_bytes(data)
        # Production validates all four original hashes, Windows trust, both
        # packages, the locked Gadget verifier and the final sealed candidate.
        candidate.finalize(unsigned, signed, out, gadget, run=run, home=commit,
                           unsigned_sha256=env["UNSIGNED_SHA256"], signed_hashes=expected)
        inventory = out / "candidate.json"
        final = json.loads(inventory.read_bytes())
        return {"rehearsal": True, "verified": True, "run": run, "home": commit, "hosts": locked,
                "runtime_revision": record["runtime_revision"], "version": version,
                "build": record["gadget_build"], "certificates": fingerprints,
                "unsigned_sha256": {name: final["authenticode"][name]["unsigned_sha256"] for name in expected},
                "signed_sha256": expected, "assets_sha256": final["sha256"],
                "candidate_sha256": candidate.digest(inventory)}


if __name__ == "__main__":
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("command", choices=("check", "verify"))
    if parser.parse_args().command == "check":
        check_inputs(os.environ["RELEASE_COMMIT"], Path("gadget"))
    else:
        report = verify(Path("handoff/unsigned"), Path("gadget"), os.environ)
        with open(os.environ["GITHUB_OUTPUT"], "a", encoding="utf-8") as output:
            print("report=" + json.dumps(report, separators=(",", ":")), file=output)
