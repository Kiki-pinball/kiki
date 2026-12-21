"""Name the runtime revision of a Kiki checkout: the newest commit that changed a runtime input.

The public runtime and its SDK record this revision instead of the checkout's own
commit, so two commits that differ only outside the inputs below build the same
bytes. A release whose inputs did not change can therefore reuse the SDK staged
for an earlier commit, and still name the commit it was built from.

    python -B tools/runtime_revision.py [--repo DIR] [--commit REV]
        the runtime revision of the commit (default HEAD)
    python -B tools/runtime_revision.py --key --machine FILE
        the cache key of the staged SDK: the runtime revision, the trees of its
        inputs, the build settings of the environment (SETTINGS and every KIKI_
        variable) and the description of the build machine and recipe in FILE
    python -B tools/runtime_revision.py --record OUT --machine FILE --run RUN --commit-built SHA --tests LINE --sdk DIR
        after a build: what the cache entry holds, written by the run that built it
        (the release workflow writes build/runtime-record.json beside build/sdk)
    python -B tools/runtime_revision.py --check-sdk DIR --machine FILE
        refuse a restored SDK that is not the one of this checkout's runtime revision,
        that runtime-record.json beside it does not describe, or whose key differs
        from this build's; print the record
"""
import argparse
import hashlib
import json
import os
from pathlib import Path
import re
import subprocess
import sys

HOME = Path(__file__).resolve().parents[1]
# Everything in this checkout that the runtime build, its tests and the SDK staging read.
INPUTS = (".gitattributes", "CMakeLists.txt", "build.sh", "cmake", "runtime", "systems", "systems.lock.json",
          "tools/msys2_toolchain.sh", "tools/runtime_revision.py", "tools/stage_sdk.py")
# Environment variables that reach a configure, compile or link line of the runtime build,
# besides every KIKI_ variable. The build's own settings are in build.sh, one of the inputs.
SETTINGS = ("CC", "CXX", "CFLAGS", "CXXFLAGS", "CPPFLAGS", "LDFLAGS", "ASFLAGS", "NASMENV", "MAKEFLAGS",
            "CMAKE_BUILD_TYPE", "CMAKE_GENERATOR", "CMAKE_TOOLCHAIN_FILE", "CMAKE_PREFIX_PATH",
            "CMAKE_C_COMPILER_LAUNCHER", "CMAKE_CXX_COMPILER_LAUNCHER", "PKG_CONFIG_PATH", "SOURCE_DATE_EPOCH")
RECORD = "kiki runtime record 1"


def git(repo, *args):
    result = subprocess.run(["git", "-C", str(repo), *args], capture_output=True, text=True)
    if result.returncode:
        raise ValueError(f"git {args[0]} failed in {repo}: {result.stderr.strip()}")
    return result.stdout


def trees(repo, commit):
    """The object IDs of the runtime inputs at a commit, one ls-tree line each."""
    return git(repo, "ls-tree", "--full-tree", commit, "--", *INPUTS)


def revision(repo=HOME, commit="HEAD"):
    repo = Path(repo)
    # A shallow history ends in a commit that seems to add every file, which would name another revision.
    if git(repo, "rev-parse", "--is-shallow-repository").strip() != "false":
        raise ValueError("The runtime revision needs the complete history of the Kiki checkout")
    # rev-list peels a tag; ^{commit} can be mangled by MSYS argument globbing.
    head = git(repo, "rev-list", "-n", "1", commit, "--").strip()
    found = git(repo, "log", "-1", "--format=%H", head, "--", *INPUTS).strip()
    if len(found) != 40:
        raise ValueError(f"No commit at or before {head} changes the runtime inputs")
    # Holds for every history; checked so a surprise in history simplification cannot pass.
    if trees(repo, found) != trees(repo, head):
        raise ValueError(f"The runtime inputs of {found} differ from those of {head}")
    return found


def settings(environ=None):
    """The build settings of an environment, one NAME=value line each, sorted; unset ones too."""
    environ = os.environ if environ is None else environ
    names = sorted({*SETTINGS, *(name for name in environ if name.startswith("KIKI_"))})
    return "".join(f"{name}={environ[name]}\n" if name in environ else f"{name} unset\n" for name in names)


def inputs(machine, repo=HOME, commit="HEAD", environ=None):
    found = revision(repo, commit)
    return {"runtime_revision": found, "trees": trees(repo, found), "settings": settings(environ),
            "machine": machine}


def key(machine, repo=HOME, commit="HEAD", environ=None):
    parts = inputs(machine, repo, commit, environ)
    digest = hashlib.sha256()
    for part in ("kiki runtime SDK 2", parts["runtime_revision"], parts["trees"], parts["settings"], machine):
        digest.update(part.encode("utf-8") + b"\0")
    return f"runtime-sdk-{parts['runtime_revision']}-{digest.hexdigest()[:32]}"


def file_digest(path):
    with open(path, "rb") as stream:
        return hashlib.file_digest(stream, "sha256").hexdigest()


def record(sdk, machine, run, built, tests, repo=HOME, environ=None):
    """What the building run states about its cache entry: who built it from what, and what it holds."""
    if not re.fullmatch(r"[0-9a-f]{40}", built) or not re.fullmatch(r"[1-9][0-9]*", str(run)):
        raise ValueError("A record needs the run and the commit it built")
    if not re.fullmatch(r"100% tests passed, 0 tests failed out of [1-9][0-9]*|100% tests passed out of [1-9][0-9]*",
                        tests.strip()):
        raise ValueError(f"Not a passing test summary: {tests!r}")
    sdk = Path(sdk)
    return {"record": RECORD, "key": key(machine, repo, environ=environ), "run": str(run), "commit": built,
            "inputs": inputs(machine, repo, environ=environ), "tests": tests.strip(),
            "kiki_runtime.dll": file_digest(sdk / "kiki_runtime.dll"), "SHA256SUMS": file_digest(sdk / "SHA256SUMS")}


def check_sdk(sdk, repo=HOME, recorded=None, machine=None, environ=None):
    """The SDK must carry this runtime revision, in revision.txt and in the runtime's embedded identity.
    With a record: the record must be the one of this build's key and describe these files."""
    sys.path.insert(0, str(Path(__file__).resolve().parent))
    import sdk_check

    expected = revision(repo)
    sdk = Path(sdk)
    if (sdk / "preview.txt").exists():
        raise ValueError("A preview SDK is never reused")
    sdk_check.check(sdk, "kiki_runtime", ("A32",), revision=expected)
    stamp = f"schema=1\ncomponent=kiki\nrevision={expected}\ndirty=no\n".encode()
    binary = (sdk / "kiki_runtime.dll").read_bytes()
    if stamp not in binary and stamp.replace(b"\n", b"\r\n") not in binary:
        raise ValueError(f"The SDK's runtime was not built from runtime revision {expected}")
    if recorded is not None:
        if (recorded.get("record") != RECORD or recorded.get("key") != key(machine, repo, environ=environ)
                or recorded.get("inputs") != inputs(machine, repo, environ=environ)
                or recorded.get("kiki_runtime.dll") != file_digest(sdk / "kiki_runtime.dll")
                or recorded.get("SHA256SUMS") != file_digest(sdk / "SHA256SUMS")
                or not str(recorded.get("tests", "")).startswith("100% tests passed")
                or not re.fullmatch(r"[0-9a-f]{40}", str(recorded.get("commit")))
                or not re.fullmatch(r"[1-9][0-9]*", str(recorded.get("run")))):
            raise ValueError("The restored SDK differs from the record of the run that built it")
    return expected


def main(argv=None):
    parser = argparse.ArgumentParser(description=__doc__, formatter_class=argparse.RawDescriptionHelpFormatter)
    parser.add_argument("--repo", type=Path, default=HOME)
    parser.add_argument("--commit", default="HEAD")
    parser.add_argument("--machine", type=Path, help="description of the build machine and recipe")
    parser.add_argument("--run", help="with --record: the run that built the SDK")
    parser.add_argument("--commit-built", help="with --record: the release commit that run built")
    parser.add_argument("--tests", help="with --record: the runtime test summary of that run")
    parser.add_argument("--sdk", type=Path, help="with --record: the staged SDK")
    mode = parser.add_mutually_exclusive_group()
    mode.add_argument("--key", action="store_true")
    mode.add_argument("--record", type=Path)
    mode.add_argument("--check-sdk", type=Path)
    args = parser.parse_args(argv)
    try:
        machine = args.machine.read_text(encoding="utf-8") if args.machine else None
        if (args.key or args.record or args.check_sdk) and machine is None:
            raise ValueError("--key, --record and --check-sdk need --machine")
        if args.key:
            print(key(machine, args.repo, args.commit))
        elif args.record:
            written = record(args.sdk, machine, args.run, args.commit_built, args.tests or "", args.repo)
            args.record.write_text(json.dumps(written, indent=2) + "\n", encoding="utf-8", newline="\n")
            print(json.dumps(written, indent=2))
        elif args.check_sdk:
            recorded = json.loads((args.check_sdk.parent / "runtime-record.json").read_text(encoding="utf-8"))
            check_sdk(args.check_sdk, args.repo, recorded, machine)
            print(json.dumps(recorded, indent=2))
            print(f"Runtime SDK built and tested by run {recorded['run']} for commit {recorded['commit']}")
        else:
            print(revision(args.repo, args.commit))
    except (OSError, ValueError, json.JSONDecodeError) as error:
        sys.exit(str(error))


if __name__ == "__main__":
    main()
