"""The runtime revision names the newest commit that changed a runtime input, and keys the reused SDK."""
from pathlib import Path
import shutil
import subprocess
import sys
import tempfile
import unittest
from unittest.mock import patch

HOME = Path(__file__).resolve().parents[1]
sys.path.insert(0, str(HOME / "tools"))
import runtime_revision


@unittest.skipUnless(shutil.which("git"), "requires git")
class RuntimeRevisionTests(unittest.TestCase):
    def setUp(self):
        temp = tempfile.TemporaryDirectory()
        self.addCleanup(temp.cleanup)
        self.repo = Path(temp.name) / "kiki"
        self.repo.mkdir()
        self.git("init", "-q")

    def git(self, *args):
        return subprocess.run(["git", "-C", str(self.repo), "-c", "user.name=Test",
                               "-c", "user.email=test@example.invalid", *args],
                              check=True, capture_output=True, text=True).stdout.strip()

    def commit(self, files, message):
        for name, text in files.items():
            path = self.repo / name
            path.parent.mkdir(parents=True, exist_ok=True)
            path.write_text(text, newline="\n")
        self.git("add", "-A")
        self.git("commit", "-qm", message)
        return self.git("rev-parse", "HEAD")

    def test_commits_outside_the_inputs_keep_the_revision_and_the_key(self):
        first = self.commit({"runtime/a.c": "a\n", "README.md": "r\n"}, "runtime")
        docs = self.commit({"README.md": "changed\n", "tools/release.py": "x\n", "tests/t.py": "t\n"}, "docs")
        self.assertEqual(runtime_revision.revision(self.repo), first)
        self.assertEqual(runtime_revision.revision(self.repo, docs), first)
        self.assertEqual(runtime_revision.key("machine", self.repo, first),
                         runtime_revision.key("machine", self.repo, docs))
        self.assertTrue(runtime_revision.key("machine", self.repo).startswith(f"runtime-sdk-{first}-"))
        self.assertNotEqual(runtime_revision.key("machine", self.repo), runtime_revision.key("other", self.repo))
        for name in ("systems/spike2/x.c", "cmake/Build.cmake", "CMakeLists.txt", "build.sh",
                     "tools/stage_sdk.py", "tools/msys2_toolchain.sh", "systems.lock.json"):
            with self.subTest(name=name):
                changed = self.commit({name: name + "\n"}, name)
                self.assertEqual(runtime_revision.revision(self.repo), changed)
                self.assertNotEqual(runtime_revision.key("machine", self.repo, changed),
                                    runtime_revision.key("machine", self.repo, docs))

    def test_build_settings_are_part_of_the_key(self):
        self.commit({"runtime/a.c": "a\n"}, "runtime")
        base = {"PATH": "x"}
        same = runtime_revision.key("machine", self.repo, environ=base)
        self.assertEqual(runtime_revision.key("machine", self.repo, environ={**base, "CCACHE_DIR": "elsewhere"}), same)
        for change in ({"CFLAGS": "-O0"}, {"CMAKE_CXX_COMPILER_LAUNCHER": "ccache"}, {"KIKI_BUILD_JOBS": "2"},
                       {"KIKI_ANYTHING": ""}, {"LDFLAGS": "-s"}):
            with self.subTest(change=change):
                self.assertNotEqual(runtime_revision.key("machine", self.repo, environ={**base, **change}), same)
        self.assertIn("CFLAGS unset\n", runtime_revision.settings(base))

    def test_a_reverted_input_names_the_revert(self):
        first = self.commit({"runtime/a.c": "a\n"}, "runtime")
        self.commit({"runtime/a.c": "b\n"}, "change")
        revert = self.commit({"runtime/a.c": "a\n"}, "revert")
        # The same trees as the first commit, but the stamp of a rebuild would be the revert.
        self.assertEqual(runtime_revision.revision(self.repo), revert)
        self.assertNotEqual(runtime_revision.key("machine", self.repo), runtime_revision.key("machine", self.repo, first))

    def test_a_shallow_history_is_refused(self):
        self.commit({"runtime/a.c": "a\n"}, "runtime")
        (self.repo / ".git/shallow").write_text(self.git("rev-parse", "HEAD") + "\n")
        with self.assertRaisesRegex(ValueError, "complete history"):
            runtime_revision.revision(self.repo)

    def test_a_history_without_inputs_is_refused(self):
        self.commit({"README.md": "r\n"}, "docs")
        with self.assertRaisesRegex(ValueError, "No commit"):
            runtime_revision.revision(self.repo)


@unittest.skipUnless(shutil.which("cmake"), "CMake runs the SDK check")
class ReusedSdkTests(unittest.TestCase):
    """A restored SDK must be the staged SDK of this checkout's runtime revision."""

    def setUp(self):
        sys.path.insert(0, str(HOME / "tests"))
        import test_sdk_check
        self.make = test_sdk_check.make_sdk
        temp = tempfile.TemporaryDirectory()
        self.addCleanup(temp.cleanup)
        self.root = Path(temp.name)
        self.revision = test_sdk_check.REVISION
        self.build_id = test_sdk_check.BUILD_ID
        self.enterContext(patch.dict("os.environ", {"KIKI_LOCAL_PREVIEW": ""}))
        self.enterContext(patch.object(runtime_revision, "revision", return_value=self.revision))
        self.enterContext(patch.object(runtime_revision, "trees", return_value="trees\n"))

    def sdk(self, name, stamp, **options):
        runtime = b"runtime\0" + self.build_id.encode() + b"\0" + stamp
        return self.make(self.root / name, runtime=runtime, **options)

    def test_the_sdk_of_this_runtime_revision_passes(self):
        stamp = f"schema=1\ncomponent=kiki\nrevision={self.revision}\ndirty=no\n".encode()
        for name, data in (("lf", stamp), ("crlf", stamp.replace(b"\n", b"\r\n"))):
            with self.subTest(name):
                self.assertEqual(runtime_revision.check_sdk(self.sdk(name, data)), self.revision)

    def test_another_revision_a_dirty_runtime_or_a_preview_is_refused(self):
        cases = {
            "another revision": (f"schema=1\ncomponent=kiki\nrevision={'2' * 40}\ndirty=no\n", {}),
            "dirty": (f"schema=1\ncomponent=kiki\nrevision={self.revision}\ndirty=yes\n", {}),
            "other SDK revision": (f"schema=1\ncomponent=kiki\nrevision={self.revision}\ndirty=no\n",
                                   {"revision": "2" * 40}),
        }
        for name, (stamp, options) in cases.items():
            with self.subTest(name), self.assertRaises(ValueError):
                runtime_revision.check_sdk(self.sdk(name.replace(" ", "-"), stamp.encode(), **options))
        preview = self.sdk("preview", b"", extra=("preview.txt",))
        with self.assertRaisesRegex(ValueError, "preview"):
            runtime_revision.check_sdk(preview)

    def test_the_record_of_the_building_run_must_describe_the_restored_sdk(self):
        stamp = f"schema=1\ncomponent=kiki\nrevision={self.revision}\ndirty=no\n".encode()
        sdk = self.sdk("recorded", stamp)
        environ = {"CFLAGS": "-O2"}
        written = runtime_revision.record(sdk, "machine\n", 41, "3" * 40, "100% tests passed out of 28\n",
                                          environ=environ)
        self.assertEqual((written["run"], written["commit"], written["tests"]), ("41", "3" * 40, "100% tests passed out of 28"))
        self.assertEqual(runtime_revision.check_sdk(sdk, recorded=written, machine="machine\n", environ=environ),
                         self.revision)
        refusals = {"another machine": (dict(written), "other\n", environ),
                    "other settings": (dict(written), "machine\n", {"CFLAGS": "-O0"}),
                    "other runtime": ({**written, "kiki_runtime.dll": "0" * 64}, "machine\n", environ),
                    "other inventory": ({**written, "SHA256SUMS": "0" * 64}, "machine\n", environ),
                    "failed tests": ({**written, "tests": "96% tests passed"}, "machine\n", environ),
                    "no run": ({**written, "run": ""}, "machine\n", environ)}
        for name, (recorded, machine, settings) in refusals.items():
            with self.subTest(name), self.assertRaisesRegex(ValueError, "record"):
                runtime_revision.check_sdk(sdk, recorded=recorded, machine=machine, environ=settings)
        for tests in ("", "96% tests passed, 1 tests failed out of 28"):
            with self.subTest(tests=tests), self.assertRaisesRegex(ValueError, "passing"):
                runtime_revision.record(sdk, "machine\n", 41, "3" * 40, tests, environ=environ)


if __name__ == "__main__":
    unittest.main()
