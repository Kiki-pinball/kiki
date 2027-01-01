"""Check which environment variables the engine honours without KIKI_DIAGNOSTICS=1.

Usage: environment_options.py <source root> [<source root> ...]
       environment_options.py --self-test

Release builds read only the options below directly. Hosts set them on
purpose (Gadget, the VPX plugin) or document them for users; renaming one
breaks a host. Every other variable is a developer diagnostic and must be
read through kiki_diagnostic_getenv (host/diagnostic_env.h), which returns
NULL unless KIKI_DIAGNOSTICS=1. Guest programs and tests are not scanned.
"""
from pathlib import Path
import re
import sys

SUPPORTED = {
    "HOME",  # macOS and Linux per-user saves, documented in runtime/README.md
    "XDG_STATE_HOME",  # Linux per-user saves, overrides the HOME default
    "KIKI_BOOT_FAST_FORWARD",  # disable boot virtual-clock fast-forwarding (0)
    "KIKI_CPU_BACKEND",  # documented CPU override (VPX plugin README)
    "KIKI_LOG_NODEBUS",  # Gadget runtime debug environment, VPX plugin debug
    "KIKI_LOG_PROGRESS",  # Gadget runtime debug environment
    "KIKI_RUN_DIR",  # Gadget runtime host lifecycle
    "KIKI_RUN_EPOCH_MS",  # Gadget runtime host lifecycle
    "KIKI_RUNTIME_OPTIONS",  # Gadget launch options
    "KIKI_SHIM_TERM_DUMP",  # Gadget runtime debug environment
    "KIKI_SPIKE2_SERIAL",  # Gadget ROM launch
    "KIKI_STDIO_TTY",  # Gadget runtime debug environment
    "KIKI_WINDOWS_TIMER_POLICY",  # Gadget settings
}
SWITCH = "KIKI_DIAGNOSTICS"
SUFFIXES = {".c", ".cc", ".cpp", ".h", ".hpp", ".inc"}
SKIP = {"tests", "test", "guest", "third_party"}
READ = re.compile(r"(?<![\w])(?:std::)?(getenv|kiki_diagnostic_getenv|runtime_env_flag_enabled)\s*\(")


def calls(text):
    """Every call site with its whole argument, nested calls included: each
    one is found on its own, so a read inside another call is checked too."""
    for match in READ.finditer(text):
        depth, end = 1, match.end()
        while end < len(text) and depth:
            depth += {"(": 1, ")": -1}.get(text[end], 0)
            end += 1
        yield match.start(), match[1], text[match.end():end - 1]


def scan(roots):
    errors, diagnostics = [], set()
    for root in roots:
        for path in sorted(Path(root).rglob("*")):
            if path.suffix not in SUFFIXES or SKIP & set(path.relative_to(root).parts[:-1]):
                continue
            text = path.read_text(encoding="utf-8", errors="replace")
            # The whole file: a call may break its argument onto the next line.
            for start, function, argument in calls(text):
                argument = " ".join(argument.split())
                where = f"{path}:{text.count(chr(10), 0, start) + 1}"
                if not argument or argument.startswith("const "):
                    continue  # a mention in a comment, or a definition
                literal = re.fullmatch(r'"(\w+)"', argument)
                if function == "kiki_diagnostic_getenv":
                    if literal and literal[1] in SUPPORTED:
                        errors.append(f"{where}: {literal[1]} is a supported option")
                    elif literal:
                        diagnostics.add(literal[1])
                    elif not (argument == "name" and path.name == "diagnostic_env.h"):
                        errors.append(f"{where}: {function}({argument}) takes a literal name")
                    continue
                if literal and (literal[1] in SUPPORTED or
                                (literal[1] == SWITCH and path.name == "diagnostic_env.h")):
                    continue
                # The flag reader and the diagnostics helper take a name.
                if function == "getenv" and argument == "name" and (
                        path.name in ("diagnostic_env.h", "kiki_runtime.c")):
                    continue
                errors.append(f"{where}: {function}({argument})")
    return errors, diagnostics


def self_test():
    """The check must reject an unclassified read, also across lines."""
    import tempfile
    cases = {
        'const char *a = getenv("KIKI_EXAMPLE_TRACE");': 1,
        'const char *a = getenv(\n\t"KIKI_EXAMPLE_TRACE");': 1,
        'const char *a = std::getenv(\n  "KIKI_EXAMPLE_TRACE"\n);': 1,
        'const char *a = getenv(\n"KIKI_RUN_DIR");': 0,
        'const char *a = kiki_diagnostic_getenv(\n"KIKI_EXAMPLE_TRACE");': 0,
        'const char *a = kiki_diagnostic_getenv("KIKI_RUN_DIR");': 1,
        # A direct read nested in a diagnostic call: both calls are wrong.
        'const char *a = kiki_diagnostic_getenv(\n  getenv("KIKI_EXAMPLE_TRACE"));': 2,
        'int a = strlen(getenv(\n"KIKI_EXAMPLE_TRACE"));': 1,
    }
    for body, expected in cases.items():
        with tempfile.TemporaryDirectory() as root:
            (Path(root) / "unit.c").write_text("/* getenv() */\n" + body + "\n")
            if len(scan([root])[0]) != expected:
                raise SystemExit("environment_options self-test failed: " + body)
    print("environment_options: self-test passed")


def main(argv):
    if argv[1:] == ["--self-test"]:
        return self_test()
    if len(argv) < 2:
        raise SystemExit(__doc__)
    errors, diagnostics = scan(argv[1:])
    if errors:
        raise SystemExit("Environment read outside the diagnostics switch:\n" + "\n".join(errors))
    print(f"environment_options: {len(SUPPORTED)} supported options, "
          f"{len(diagnostics)} diagnostics behind {SWITCH}=1")


if __name__ == "__main__":
    main(sys.argv)
