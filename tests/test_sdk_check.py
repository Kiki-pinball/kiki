"""The SDK check every host and tool runs (runtime/cmake/KikiSdk.cmake), proved to fail closed."""
import hashlib
import os
from pathlib import Path
import shutil
import subprocess
import sys
import tempfile
import unittest
from unittest.mock import patch

HOME = Path(__file__).resolve().parents[1]
sys.path.insert(0, str(HOME / "tools"))
import sdk_check

MODULE = HOME / "runtime" / sdk_check.CHECK
BUILD_ID = "ab" * 32
REVISION = "1" * 40
SOURCES = ("tests/host_abi.py", "generated/kiki_host_catalog.h", "generated/kiki_profile_manifest_ids.inc",
           "generated/kiki_profile_pairs.inc", "generated/kiki_spike2_machines.inc",
           "include/kiki/kiki_runtime.h", "include/kiki/kiki_game_formats.h",
           "include/kiki/kiki_rom_profiles.h", "include/kiki/kiki_save_paths.h",
           "include/host_api/tools.hpp", "include/host_api/tools.inc")


def write_sums(sdk):
    files = sorted(p.relative_to(sdk).as_posix() for p in sdk.rglob("*") if p.is_file() and p.name != "SHA256SUMS")
    (sdk / "SHA256SUMS").write_text("".join(
        hashlib.sha256((sdk / name).read_bytes()).hexdigest() + "  " + name + "\n" for name in files), newline="\n")


def make_sdk(sdk, library="kiki_runtime", build_id=BUILD_ID, frontends="A32", profiles=3, revision=REVISION,
             runtime=None, extra=(), platform="windows"):
    """A checksum-valid SDK in the staged layout, with the real check inside it."""
    sdk.mkdir(parents=True, exist_ok=True)
    files = {name: name.encode() for name in SOURCES}
    files["generated/identity.txt"] = f"{library}\n{build_id}\n{frontends}\n{profiles}\n".encode()
    files["revision.txt"] = (revision + "\n").encode()
    binary = runtime if runtime is not None else b"runtime\0" + build_id.encode() + b"\0"
    if platform == "windows":
        files[library + ".dll"] = binary
        files["lib" + library + ".dll.a"] = b"import library"
    else:
        files[library + ".so"] = binary
    files.update({name: b"extra" for name in extra})
    for name, data in files.items():
        (sdk / name).parent.mkdir(parents=True, exist_ok=True)
        (sdk / name).write_bytes(data)
    (sdk / "cmake").mkdir(exist_ok=True)
    shutil.copyfile(MODULE, sdk / sdk_check.CHECK)
    write_sums(sdk)
    return sdk


@unittest.skipUnless(shutil.which("cmake"), "CMake runs the SDK check")
class SdkCheckTests(unittest.TestCase):
    def setUp(self):
        # Local previews are refused in CI; these cases run the check as a developer would.
        self.enterContext(patch.dict(os.environ))
        for name in ("CI", "GITHUB_ACTIONS", "KIKI_LOCAL_PREVIEW"):
            os.environ.pop(name, None)
        temp = tempfile.TemporaryDirectory()
        self.addCleanup(temp.cleanup)
        self.root = Path(temp.name)
        self.sdk = make_sdk(self.root / "sdk")

    def check(self, **options):
        options.setdefault("revision", REVISION)
        return sdk_check.check(self.sdk, options.pop("library", "kiki_runtime"),
                               options.pop("frontends", ("A32",)), **options)

    def refused(self, reason, **options):
        with self.assertRaisesRegex(ValueError, "Kiki SDK refused: .*" + reason):
            self.check(**options)

    def rewrite(self, name, data):
        (self.sdk / name).write_bytes(data)
        write_sums(self.sdk)

    def test_accepts_the_approved_sdk_and_reads_its_identity(self):
        self.assertEqual(self.check(), {"library": "kiki_runtime", "build_id": BUILD_ID, "frontends": "A32",
                                        "profiles": 3, "revision": REVISION, "preview": 0})
        linux = make_sdk(self.root / "linux", platform="linux")
        self.assertEqual(sdk_check.check(linux, "kiki_runtime", ("A32",), revision=REVISION)["build_id"], BUILD_ID)
        # CMake writes the identity with the platform's line ends.
        self.rewrite("generated/identity.txt", f"kiki_runtime\r\n{BUILD_ID}\r\nA32\r\n3\r\n".encode())
        self.assertEqual(self.check()["profiles"], 3)

    def test_missing_or_malformed_identity(self):
        (self.sdk / "generated/identity.txt").unlink()
        write_sums(self.sdk)
        self.refused("identity.txt is missing")
        for text in (b"", b"kiki_runtime\n" + BUILD_ID.encode() + b"\nA32\n",
                     b"kiki_runtime\n" + BUILD_ID.encode() + b"\nA32\n3\nextra\n",
                     b"kiki_runtime\r" + BUILD_ID.encode() + b"\rA32\r3\r",
                     b"kiki_runtime\n" + BUILD_ID.encode() + b"\nA32\n3\n\0trailing\n",
                     b"kiki_runtime\n" + BUILD_ID[:-2].encode() + b"\nA32\n3\n",
                     b"kiki_runtime\n" + BUILD_ID.encode() + b"\nA32\n0\n"):
            with self.subTest(text=text):
                self.rewrite("generated/identity.txt", text)
                self.refused("malformed identity")

    def test_preview_sdk_in_a_candidate(self):
        self.sdk = make_sdk(self.root / "preview", extra=["preview.txt"])
        self.refused("candidates cannot use a local preview SDK")
        self.assertEqual(self.check(preview=True, revision=None)["preview"], 1)

    def test_previews_are_forbidden_in_ci(self):
        command = [shutil.which("cmake"), f"-DKIKI_SDK_ROOT={self.sdk.as_posix()}", "-DKIKI_SDK_LIBRARY=kiki_runtime",
                   "-DKIKI_SDK_FRONTENDS=A32", "-DKIKI_SDK_MODE=preview", "-P", (self.sdk / sdk_check.CHECK).as_posix()]
        result = subprocess.run(command, capture_output=True, text=True, env={**os.environ, "CI": "true"})
        self.assertNotEqual(result.returncode, 0)
        self.assertIn("local previews are forbidden in CI", result.stderr)

    def test_wrong_or_missing_revision(self):
        self.refused("is not the approved", revision="2" * 40)
        for value in (None, "", "1" * 39, "A" * 40):
            with self.subTest(value=value):
                self.refused("approved 40-character Kiki commit", revision=value)
        for text in (b"1" * 40, b"1" * 40 + b"\r\n", b"1" * 39 + b"\n", b"X" * 40 + b"\n"):
            with self.subTest(text=text):
                self.rewrite("revision.txt", text)
                self.refused("invalid revision.txt", preview=True)

    def test_wrong_build_id(self):
        self.sdk = make_sdk(self.root / "stale", runtime=b"runtime\0" + b"cd" * 32 + b"\0")
        self.refused("runtime does not match the SDK identity")

    def test_wrong_library_name(self):
        self.refused("the runtime is kiki_runtime, this host takes kiki_other_runtime", library="kiki_other_runtime")
        self.sdk = make_sdk(self.root / "other", library="kiki_other_runtime")
        self.refused("this host takes kiki_runtime")

    def test_cpu_selection_is_exact(self):
        for frontends in ("A32+A64", "A64"):
            with self.subTest(frontends=frontends):
                self.sdk = make_sdk(self.root / frontends.replace("+", "-"), frontends=frontends)
                self.refused("CPU frontends")
                self.assertEqual(self.check(frontends=("A32", "A64", "A32+A64"))["frontends"], frontends)

    def test_changed_extended_or_incomplete_sdk(self):
        (self.sdk / "generated/kiki_host_catalog.h").write_bytes(b"changed")
        self.refused("file changed after staging")
        make_sdk(self.sdk)
        (self.sdk / "stray.txt").write_bytes(b"stray")
        self.refused("unrecorded file: stray.txt")
        write_sums(self.sdk)
        self.refused("unexpected file: stray.txt")
        (self.sdk / "stray.txt").unlink()
        for name in ("generated/helpers.inc",):
            (self.sdk / name).write_bytes(b"another composition")
            write_sums(self.sdk)
            self.refused("unexpected file")
            (self.sdk / name).unlink()
        (self.sdk / "tests/host_abi.py").unlink()
        write_sums(self.sdk)
        self.refused("host_abi.py is missing")
        sums = self.sdk / "SHA256SUMS"
        for data in (sums.read_bytes().replace(b"\n", b"\r\n"), sums.read_bytes()[:-1], b""):
            with self.subTest(data=data[-8:]):
                original = sums.read_bytes()
                sums.write_bytes(data)
                self.refused("invalid inventory")
                sums.write_bytes(original)
        sums.write_bytes(sums.read_bytes() + b"0" * 64 + b"  ../outside\n")
        self.refused("invalid inventory")
        sums.unlink()
        self.refused("no inventory")

    def test_sdk_does_not_decide_its_own_validity(self):
        # A permissive checker inside an SDK is refused before it runs.
        (self.sdk / sdk_check.CHECK).write_bytes(b"function(kiki_sdk_check)\nendfunction()\n")
        write_sums(self.sdk)
        with self.assertRaisesRegex(ValueError, "differs from the trusted check"):
            self.check(revision="2" * 40)
        # Line ends of a checkout do not change the digest.
        (self.sdk / sdk_check.CHECK).write_bytes(MODULE.read_bytes().replace(b"\n", b"\r\n"))
        write_sums(self.sdk)
        self.assertEqual(self.check()["revision"], REVISION)

    def test_missing_check(self):
        (self.sdk / sdk_check.CHECK).unlink()
        with self.assertRaisesRegex(ValueError, "has no cmake/KikiSdk.cmake"):
            self.check()

    def test_hosts_include_the_staged_check(self):
        # The same refusal at configure time, through the function hosts call.
        project = self.root / "host"
        project.mkdir()
        (project / "CMakeLists.txt").write_text(
            "cmake_minimum_required(VERSION 3.24)\nproject(Host NONE)\n"
            'include("${KIKI_HOST_BUILD_DIR}/cmake/KikiSdk.cmake")\n'
            'kiki_sdk_check("${KIKI_HOST_BUILD_DIR}" kiki_runtime A32 "${expected_sdk_revision}")\n'
            'message(STATUS "SDK ${KIKI_SDK_BUILD_ID} ${KIKI_SDK_PROFILES}")\n')
        env = {k: v for k, v in os.environ.items() if k not in ("KIKI_LOCAL_PREVIEW", "CI", "GITHUB_ACTIONS")}

        def configure(build, revision):
            return subprocess.run([shutil.which("cmake"), "-S", project, "-B", self.root / build,
                                   f"-DKIKI_HOST_BUILD_DIR={self.sdk.as_posix()}", f"-Dexpected_sdk_revision={revision}"],
                                  capture_output=True, text=True, env=env)
        accepted = configure("good", REVISION)
        self.assertEqual(accepted.returncode, 0, accepted.stderr)
        self.assertIn(f"SDK {BUILD_ID} 3", accepted.stdout)
        refused = configure("bad", "2" * 40)
        self.assertNotEqual(refused.returncode, 0)
        self.assertIn("is not the approved", " ".join(refused.stderr.split()))


if __name__ == "__main__":
    unittest.main()
