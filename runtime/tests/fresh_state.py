from pathlib import Path
import subprocess
import sys
import tempfile

runner = Path(sys.argv[1])
# Keep POSIX rename and lock tests on the system temporary filesystem.
# The binary itself can live on a mounted Windows volume under WSL.
with tempfile.TemporaryDirectory(dir=runner.parent if sys.platform == "win32" else None) as parent:
    subprocess.run([runner, Path(parent) / "state-fixture"], check=True)
