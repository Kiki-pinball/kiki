"""Check staged blobs or working files for invalid UTF-8 and common mojibake."""
import argparse
from pathlib import Path
import re
import subprocess
import sys


# A UTF-8 continuation byte (80..BF) displayed as Windows-1252 or Latin-1.
# Match sequences, never an accented letter or punctuation on its own.
TAIL = r"[\x80-\xbf" + re.escape(bytes(range(128, 160)).decode("cp1252", "ignore")) + "]"
SUSPECT = re.compile(
    r"[\ufffd\x80-\x9f]"
    rf"|[\xc2\xc3]{TAIL}"       # Latin accents, symbols and nonbreaking spaces
    rf"|[\xe2\xef]{TAIL}{{2}}"  # punctuation, arrows and a misread BOM
    rf"|\xf0{TAIL}{{3}}"        # emoji
)
SCOPE = ("--", ".", ":(exclude,glob)_*/**")


def problem(data):
    if b"\0" in data[:8000] and not data.startswith((b"\xff\xfe", b"\xfe\xff")):
        return None  # Git's usual binary-file heuristic
    try:
        text = data.decode("utf-8")
    except UnicodeDecodeError as exc:
        return data.count(b"\n", 0, exc.start) + 1, "invalid UTF-8"
    match = SUSPECT.search(text)
    if match:
        return text.count("\n", 0, match.start()) + 1, "possible mojibake"
    return None


def git(*args):
    return subprocess.check_output(["git", *args, *SCOPE]).split(b"\0")[:-1]


def working_files():
    for name in git("ls-files", "-z", "--cached", "--others", "--exclude-standard"):
        path = Path(name.decode("utf-8"))
        if not path.is_symlink() and path.is_file():
            yield path, path.read_bytes()


def staged_files():
    # Read exactly what Git would commit, including partial staging and alternate indexes.
    records = git("diff", "--cached", "--raw", "--no-abbrev", "--no-renames",
                  "--diff-filter=AMT", "-z")
    if not records:
        return
    with subprocess.Popen(["git", "cat-file", "--batch"], stdin=subprocess.PIPE,
                          stdout=subprocess.PIPE) as blobs:
        for header, name in zip(records[::2], records[1::2]):
            _, mode, _, oid, _ = header.split()
            if mode not in (b"100644", b"100755"):
                continue
            blobs.stdin.write(oid + b"\n")
            blobs.stdin.flush()
            actual, kind, size = blobs.stdout.readline().split()
            if actual != oid or kind != b"blob":
                raise ValueError("Unexpected staged object")
            data = blobs.stdout.read(int(size))
            if blobs.stdout.read(1) != b"\n":
                raise ValueError("Incomplete staged blob")
            yield Path(name.decode("utf-8")), data
        blobs.stdin.close()
        if blobs.wait():
            raise RuntimeError("git cat-file failed")


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("--staged", action="store_true", help="check only files in the pending commit")
    args = parser.parse_args()
    count = errors = 0
    for path, data in staged_files() if args.staged else working_files():
        count += 1
        if issue := problem(data):
            line, message = issue
            print(f"{path.as_posix()}:{line}: {message}", file=sys.stderr)
            errors += 1
    if errors:
        print("Review the original text and save as UTF-8 before staging.", file=sys.stderr)
    elif not args.staged:
        print(f"Encoding check passed for {count} files.")
    return int(bool(errors))


if __name__ == "__main__":
    sys.exit(main())
