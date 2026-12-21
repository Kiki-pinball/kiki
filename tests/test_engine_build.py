"""The engine build stages an SDK from its own checkout with both hosts absent."""
import os
from pathlib import Path
import shutil
import subprocess
import tempfile
import unittest

HOME = Path(__file__).resolve().parents[1]
SCRIPT = HOME / "build.sh"


def usable_bash():
    bash = shutil.which("bash")
    # Windows may resolve bash to a WSL launcher, which cannot see this path.
    if not bash or any(part in bash.lower() for part in ("system32", "windowsapps")):
        return None
    return bash


class EngineBuildTests(unittest.TestCase):
    def test_build_never_reads_a_host_or_another_checkout(self):
        text = SCRIPT.read_text(encoding="utf-8").lower()
        for host in ("plugin", "gadget", "config.sh", "kiki_home_sha", "kiki-runtime", "kiki-spike",
                     "composition_root", "git init", "fetch", "clone"):
            self.assertNotIn(host, text)

    def test_outputs_and_preview_rules(self):
        text = SCRIPT.read_text(encoding="utf-8")
        for required in ('cmake -S "$home"', 'mode=candidate; out="$home/build"', 'mode=local; out="$home/build/local"',
                         'runtime_build="$out/runtime"', 'sdk="$out/sdk"',
                         'stage=(--build "$runtime_build" --output "$sdk")', "tools/stage_sdk.py",
                         '[[ ! -e "$sdk/preview.txt" ]]', '[[ -f "$sdk/preview.txt" ]]',
                         'runtime="$("$py" -B tools/runtime_revision.py)"',
                         '"$(cat "$sdk/revision.txt")" == "$runtime"', "unset KIKI_LOCAL_PREVIEW",
                         "'^(https://github\\.com/Kiki-pinball/kiki(\\.git)?|git@github\\.com:Kiki-pinball/kiki\\.git)$'"):
            self.assertIn(required, text)

    def test_angle_pair_uses_the_approved_archive(self):
        text = SCRIPT.read_text(encoding="utf-8")
        self.assertIn("cef_sha256=175964769178a4ac498db3cf39a4e56beff42dea9827acc5c6016e411b1a9cbf\n", text)
        self.assertIn("cef_url=https://cef-builds.spotifycdn.com/", text)
        self.assertIn("--proto '=https' --proto-redir '=https'", text)

    def run_build(self, *args, script=SCRIPT, **env):
        bash = usable_bash()
        if bash is None:
            self.skipTest("bash is not available")
        clean = {k: v for k, v in os.environ.items() if k not in ("CI", "GITHUB_ACTIONS", "KIKI_LOCAL_PREVIEW")}
        clean.update(env)
        # Every case here must stop before any build or download.
        return subprocess.run([bash, Path(script).as_posix(), *args], env=clean, capture_output=True,
                              text=True, timeout=60)

    def test_rejects_unknown_options(self):
        for args in (("--with-gadget",), ("--local", "--local"), ("--sdk",)):
            with self.subTest(args=args):
                result = self.run_build(*args)
                self.assertEqual(result.returncode, 2)
                self.assertIn("Usage", result.stderr)

    def test_candidate_requires_a_clean_official_checkout(self):
        if not shutil.which("git"):
            self.skipTest("git is not available")
        cases = (("https://github.com/someone/kiki.git", False, "official kiki checkout"),
                 ("git@github.com:someone/kiki.git", False, "official kiki checkout"),
                 ("https://github.com/Kiki-pinball/kiki-other", False, "official kiki checkout"),
                 ("https://github.com/Kiki-pinball/kiki", True, "clean kiki checkout"),
                 ("git@github.com:Kiki-pinball/kiki.git", True, "clean kiki checkout"))
        for origin, dirty, message in cases:
            with self.subTest(origin=origin), tempfile.TemporaryDirectory() as folder:
                repo = Path(folder) / "kiki"
                repo.mkdir()
                shutil.copyfile(SCRIPT, repo / "build.sh")
                for args in (["init", "-q"], ["remote", "add", "origin", origin], ["add", "-A"],
                             ["-c", "user.name=test", "-c", "user.email=test@example.invalid", "commit", "-qm", "init"]):
                    subprocess.run(["git", "-C", str(repo), *args], check=True, capture_output=True)
                if dirty:
                    (repo / "stray.txt").write_text("x\n")
                result = self.run_build(script=repo / "build.sh")
                self.assertEqual(result.returncode, 1)
                self.assertIn(message, result.stderr)
                self.assertFalse((repo / "build").exists())

    def test_local_preview_is_refused_in_ci(self):
        for variable in ("CI", "GITHUB_ACTIONS"):
            with self.subTest(variable=variable):
                result = self.run_build("--local", **{variable: "true"})
                self.assertEqual(result.returncode, 2)
                self.assertIn("forbidden in CI", result.stderr)


if __name__ == "__main__":
    unittest.main()
