"""Exercise the contributor entry point without clones, compilers or downloads."""
from pathlib import Path
import shutil
import subprocess
import tempfile
import unittest


class DevelopTests(unittest.TestCase):
    def test_fetch_missing_then_build_working_sources(self):
        bash = shutil.which("bash")
        if not bash or "system32" in bash.lower() or "windowsapps" in bash.lower():
            self.skipTest("requires Bash")
        script = (Path(__file__).resolve().parents[1] / "develop.sh").read_text(encoding="utf-8")
        stubs = r"""
export PATH=/usr/bin:$PATH
git() {
  case "$1" in
    clone) echo "$*"; mkdir -p "$5/.git" ;;
    -C)
      case "$3" in
        rev-parse) echo 1234 ;;
        status) if [[ "$2" == *kiki-gadget ]]; then echo " M file"; fi ;;
        *) exit 9 ;;
      esac ;;
    *) exit 9 ;;
  esac
}
uname() { echo MINGW64_NT; }
bash() { echo "$*"; }
"""
        with tempfile.TemporaryDirectory() as temp:
            root = Path(temp) / "space in path"
            (root / "kiki").mkdir(parents=True)
            (root / "kiki-vpx-plugin/.git").mkdir(parents=True)

            def run(*args):
                return subprocess.check_output([bash, "-c", stubs + script, "kiki/develop.sh", *args],
                                               cwd=root, text=True)

            fetch = run("--sources-only")
            self.assertIn("clone --branch main https://github.com/Kiki-pinball/kiki-gadget.git", fetch)
            self.assertEqual(fetch.count("clone"), 1)
            self.assertNotIn("build.sh", fetch)
            build = run()
            self.assertNotIn("clone", build)
            self.assertEqual(build.count("build.sh --local"), 3)
            self.assertEqual(build.count("--sdk "), 2)
            snapshot = (root / "kiki/build/local/BUILD.txt").read_text(encoding="utf-8")
            self.assertEqual(snapshot.splitlines(), ["kiki 1234", "kiki-vpx-plugin 1234",
                                                     "kiki-gadget 1234 (modified)"])
