"""Regression tests for the cross-repository text check."""
from pathlib import Path
import subprocess
import sys
import tempfile
import unittest

TOOLS = Path(__file__).resolve().parents[1] / "tools"
sys.path.insert(0, str(TOOLS))
from check_encoding import problem


class Encoding(unittest.TestCase):
    def test_valid_text(self):
        for text in ("Pokémon · 6.2 GB → …", "Âge, São Paulo, français — Ελληνικά",
                     "日本語 🎮", "\ufeff# Title\r\n", "Ã Â â ð"):
            self.assertIsNone(problem(text.encode()))

    def test_repeated_misdecoding(self):
        text = "·"
        for _ in range(3):
            text = text.encode().decode("cp1252")
            self.assertEqual(problem(("title\r\n" + text).encode()), (2, "possible mojibake"))
        for char in "é–—→…🎮":
            self.assertIsNotNone(problem(char.encode().decode("cp1252").encode()))

    def test_mixed_encoding_and_lost_characters(self):
        self.assertEqual(problem("—\n".encode() + b"\x97"), (2, "invalid UTF-8"))
        self.assertIsNotNone(problem("\ufffd".encode()))
        self.assertIsNotNone(problem("text".encode("utf-16")))
        self.assertIsNone(problem(b"image\0\xff"))

    def test_staged_bytes_are_independent_of_working_copy(self):
        with tempfile.TemporaryDirectory() as root:
            def git(*args):
                subprocess.run(["git", *args], cwd=root, check=True)

            def check(*flags):
                return subprocess.run([sys.executable, "-B", TOOLS / "check_encoding.py", *flags],
                                      cwd=root, capture_output=True)

            git("init", "-q")
            path = Path(root) / "with spaces.md"
            path.write_bytes(b"title\n\x97")
            (Path(root) / "photo.bin").write_bytes(b"\0\xff")
            git("add", ".")
            path.write_bytes("title\n·".encode())
            result = check("--staged")
            self.assertEqual(result.returncode, 1)
            self.assertIn(b"with spaces.md:2: invalid UTF-8", result.stderr)
            self.assertEqual(check().returncode, 0)
            git("add", ".")
            path.write_bytes(b"\xff")
            self.assertEqual(check("--staged").returncode, 0)
            self.assertEqual(check().returncode, 1)


if __name__ == "__main__":
    unittest.main()
