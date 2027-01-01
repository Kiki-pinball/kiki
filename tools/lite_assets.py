import configparser
import os
from pathlib import Path
import hashlib

# The jobs run on separate hosts and each supplies its own SHA-256 output.
TARGETS = {
    "linux-x64": ("Linux x64", "tar.gz"),
    "macos-x64": ("macOS Intel", "zip"),
    "macos-arm64": ("macOS Apple Silicon", "zip"),
}


def name(target):
    return f"kiki-gadget-lite-{target}.{TARGETS[target][1]}"


def check_plugin(target, folder):
    """Read with universal newlines without rewriting the files covered by SHA256SUMS."""
    config = configparser.ConfigParser(interpolation=None)
    config.optionxform = str
    config.read_string((folder / "plugin.cfg").read_text(encoding="utf-8"))
    key = target.replace("-", ".")
    player = "kiki-plugin.so" if target == "linux-x64" else "kiki-plugin.dylib"
    if (target not in TARGETS or config.get("libraries", key, fallback=None) != f'"{player}"'
            or not (folder / player).is_file()):
        raise ValueError(f"Expected {key} to load {player}")


def downloads():
    """Only take exact assets from jobs enabled for this release."""
    files = {}
    for target, (title, _) in TARGETS.items():
        key = "LITE_" + target.upper().replace("-", "_")
        expected = os.environ.get(key + "_SHA256", "")
        enabled = os.environ.get(key, "").lower() == "true"
        if not enabled and not expected:
            continue
        if not enabled or not expected:
            raise ValueError(f"Inconsistent release job for {target}")
        path = Path(os.environ["LITE_DIRECTORY"]) / target / name(target)
        if path.is_symlink() or not path.is_file() or not 0 < path.stat().st_size <= 256 << 20:
            raise ValueError(f"Invalid Lite archive for {target}")
        with path.open("rb") as stream:
            if hashlib.file_digest(stream, "sha256").hexdigest() != expected:
                raise ValueError(f"Lite digest mismatch for {target}")
        files[title] = path
    return files


def platforms(files):
    return " and ".join(dict.fromkeys(label.split()[0] for label in files))


def tester_note(files):
    if not files:
        return ""
    text = f"We're looking for {platforms(files)} testers."
    if any(label.startswith("macOS") for label in files):
        text += " macOS may block these builds because Apple has not notarized them."
    return text


def notes(repo, tag, files):
    if not files:
        return ""
    lines = ["", "", f"### Gadget for {platforms(files)}", "",
             "Each kit includes Gadget, its matching VPX plugin and runtime, and setup instructions.", ""]
    for label, path in files.items():
        lines.append(f"- [{label}](https://github.com/{repo}/releases/download/{tag}/{path.name})")
    lines += ["", tester_note(files)]
    return "\n".join(lines)
