"""Validate release.lock.json and name the host revisions of a public release.

The lock in this checkout names the plugin and Gadget commits released with it,
and the oldest installed Gadget version that may apply the release's machine
package (minimum_gadget_version in the signed feed). The engine revision is
this checkout's own commit and is never written here.
Without arguments the lock is only validated. With --record, snapshot the two sibling HEADs for a release.
With --github-env the workflow
variables read by the host checkout steps are appended to that file.
"""
from pathlib import Path
import argparse
import json
import re
import sys
import subprocess

HOME = Path(__file__).resolve().parents[1]
LOCK = HOME/"release.lock.json"
# Each locked host repository and the workflow variable its checkout step reads.
VARIABLES = {"kiki-vpx-plugin": "PLUGIN", "kiki-gadget": "GADGET"}
REVISION = re.compile(r"[0-9a-f]{40}")
# The shape Gadget's build and package tools accept: Semantic Versioning without
# build metadata. The core has two to four segments, so 0.294 stays valid.
NUMBER, IDENTIFIER = r"(?:0|[1-9][0-9]*)", r"(?:0|[1-9][0-9]*|[0-9]*[A-Za-z-][0-9A-Za-z-]*)"
VERSION = re.compile(rf"{NUMBER}(?:\.{NUMBER}){{1,3}}(?:-{IDENTIFIER}(?:\.{IDENTIFIER})*)?")
# release_version in the signed feed holds at most this many characters.
MAX_VERSION = 32


def is_version(value):
    if not isinstance(value, str) or len(value) > MAX_VERSION or VERSION.fullmatch(value) is None:
        return False
    # Each number also fills one 16-bit field of the Windows file version.
    return all(int(part) <= 65535 for part in value.partition("-")[0].split("."))


def version_key(version):
    """Sort key in Semantic Versioning order. A missing core segment counts as 0."""
    core, _, prerelease = version.partition("-")
    numbers = [int(part) for part in core.split(".")]
    while len(numbers) > 1 and numbers[-1] == 0:
        numbers.pop()
    if not prerelease:
        # A release is newer than each of its pre-releases.
        return tuple(numbers), 1, ()
    # Numeric identifiers compare as numbers and sort below the others, which compare as ASCII.
    return tuple(numbers), 0, tuple((0, int(part), "") if part.isdigit() else (1, 0, part)
                                    for part in prerelease.split("."))


# What an installed Gadget reads as a version in a release tag: looser than
# is_version, with any number of core segments of any size and leading zeros.
UPDATER_VERSION = re.compile(rf"[0-9]{{1,19}}(?:\.[0-9]{{1,19}})*(?:-{IDENTIFIER}(?:\.{IDENTIFIER})*)?")


def updater_key(version):
    """version_key of a version as an installed Gadget parses it, or None."""
    return version_key(version) if isinstance(version, str) and UPDATER_VERSION.fullmatch(version) else None


def check(condition, message):
    if not condition:
        raise ValueError(message)


def unique(pairs):
    keys = [key for key, _ in pairs]
    check(len(keys) == len(set(keys)), "duplicate lock key")
    return dict(pairs)


def load(path=LOCK):
    lock = json.loads(Path(path).read_bytes(), object_pairs_hook=unique)
    check(isinstance(lock, dict) and set(lock) == {"edition", "repositories", "minimum_gadget_version"},
          "unexpected lock fields")
    check(lock["edition"] == "public", "unexpected edition")
    repositories = lock["repositories"]
    check(isinstance(repositories, dict) and set(repositories) == set(VARIABLES), "unknown or missing repository")
    for name, value in repositories.items():
        check(isinstance(value, str) and REVISION.fullmatch(value) is not None, "invalid revision for " + name)
    check(is_version(lock["minimum_gadget_version"]), "invalid minimum Gadget version")
    return lock


def variables(lock):
    return {VARIABLES[name]: value for name, value in lock["repositories"].items()}


def record_hosts(lock, home):
    from check_launch import checkout, git

    revisions = {}
    for name in VARIABLES:
        repo = home.parent / name
        revisions[name] = checkout(repo, name)
        check(not git(repo, "status", "--porcelain"), f"Commit {name} edits before recording a release")
    return {**lock, "repositories": revisions}


def main(argv=None):
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("--lock", type=Path, default=LOCK)
    mode = parser.add_mutually_exclusive_group()
    mode.add_argument("--github-env", type=Path)
    mode.add_argument("--record", action="store_true", help="Record clean sibling commits in the release lock")
    args = parser.parse_args(argv)
    try:
        lock = load(args.lock)
        if args.record:
            lock = record_hosts(lock, HOME)
            args.lock.write_text(json.dumps(lock, indent=2) + "\n", encoding="utf-8", newline="\n")
    except (OSError, ValueError, subprocess.CalledProcessError) as error:
        sys.exit("Rejected release lock: " + str(error))
    if args.github_env:
        with args.github_env.open("a", encoding="utf-8", newline="\n") as target:
            for name, value in variables(lock).items():
                target.write(name + "=" + value + "\n")
    for name, value in lock["repositories"].items():
        print(name, value)


if __name__ == "__main__":
    main()
