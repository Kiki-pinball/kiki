"""The public root's cache guard accepts the keys a public configure writes and refuses the rest."""
from pathlib import Path
import shutil
import subprocess
import tempfile
import unittest

HOME = Path(__file__).resolve().parents[1]
GUARD = HOME / "cmake" / "PublicCacheGuard.cmake"

# Cache keys written by a public configure on Windows (MinGW) and on Linux.
WINDOWS = ["KIKI_ANGLE_LICENSE_DIR", "KIKI_ANGLE_RUNTIME_DIR", "KIKI_ENABLE_FFMPEG_MEDIA",
           "KIKI_FFMPEG_BUILD_ROOT", "KIKI_FFMPEG_JOBS", "KIKI_FFMPEG_MAKE", "KIKI_FFMPEG_REUSE_INSTALL",
           "KIKI_FFMPEG_SHELL", "KIKI_BUILD_ID", "KIKI_DYNARMIC_REVISION", "KIKI_ENGINE_ROOT"]
LINUX = WINDOWS + ["KIKI_FFMPEG_HEADERS_FOUND", "KIKI_FFMPEG_HEADERS_INCLUDE_DIRS",
                   "KIKI_FFMPEG_HEADERS_LIBRARIES", "KIKI_FFMPEG_HEADERS_libavcodec_VERSION",
                   "KIKI_FFMPEG_HEADERS_STATIC_LDFLAGS", "KIKI_ENABLE_LINUX_MEDIA_VAAPI",
                   "KIKI_LIBVA_FOUND", "KIKI_LIBVA_INCLUDE_DIRS", "KIKI_LIBVA_LINK_LIBRARIES",
                   "KIKI_TARGET_X86_64", "KIKI_ENABLE_DYNARMIC", "KIKI_REQUIRE_FULL_RUNTIME"]
# <project>_SOURCE_DIR entries a public configure writes.
PROJECTS = ["Kiki_SOURCE_DIR", "dynarmic_SOURCE_DIR", "FMT_SOURCE_DIR", "mcl_SOURCE_DIR",
            "tsl-robin-map_SOURCE_DIR", "xbyak_SOURCE_DIR", "Zycore_SOURCE_DIR", "Zydis_SOURCE_DIR",
            "oaknut_SOURCE_DIR"]
ACCEPTED = [(key, "1") for key in sorted(set(LINUX))] + [(key, "C:/src") for key in PROJECTS] + [
    ("DYNARMIC_FRONTENDS", "A32"), ("KIKI_ADAPTER_HOOK", ""),
    ("CMAKE_BUILD_TYPE", "Release")]
# KIKI_HOST_BINDING_OPTIONS is retired: any value means a cache from an older composition.
REJECTED = [("KIKI_ADAPTER_HOOK", "adapters.cmake"), ("KIKI_HOST_BINDING_OPTIONS", "--prepare"),
            ("KIKI_HOST_BINDING_OPTIONS", ""),
            ("KIKI_A64_LAZY_ASSETS", "ON"), ("KIKI_ENABLE_DYNARMIC_A99", "ON"),
            ("KIKI_DYNARMIC_A99_DEV_DEFAULTS", "ON"), ("KIKI_ENABLE_CPU_C_PC_LOCATIONS", "ON"),
            ("KIKI_SPIKE_ONLY", "ON"), ("DYNARMIC_FRONTENDS", "A32;A64"), ("DYNARMIC_FRONTENDS", "A64"),
            # Lower-case spellings of keys, names inside the FFmpeg namespace that the build
            # never writes, and another project's sources.
            ("kiki_enable_dynarmic_a99", "ON"), ("Kiki_Enable_Other", "ON"), ("KIKI_FFMPEG_OTHER_DECODER", "ON"),
            ("KIKI_FFMPEG_", "ON"), ("WebP_SOURCE_DIR", "C:/src/webp"), ("Other_SOURCE_DIR", "C:/src"),
            ("KIKI_OTHER_BINARY_DIR", "C:/build")]


@unittest.skipUnless(shutil.which("cmake"), "cmake is required")
class CacheGuardTests(unittest.TestCase):
    def verdicts(self, entries):
        lines = ["cmake_minimum_required(VERSION 3.24)", f'include("{GUARD.as_posix()}")']
        for key, value in entries:
            lines.append(f'kiki_public_cache_error(error "{key}" "{value}")')
            lines.append(f'message(NOTICE "VERDICT {key}=[${{error}}]")')
        with tempfile.TemporaryDirectory() as folder:
            script = Path(folder) / "guard.cmake"
            script.write_text("\n".join(lines) + "\n", encoding="utf-8")
            result = subprocess.run(["cmake", "-P", str(script)], capture_output=True, text=True, check=True)
        return [line.split("=[", 1)[1][:-1] for line in result.stderr.splitlines() if line.startswith("VERDICT ")]

    def test_public_configure_keys_are_accepted(self):
        verdicts = self.verdicts(ACCEPTED)
        self.assertEqual(len(verdicts), len(ACCEPTED))
        for (key, _), error in zip(ACCEPTED, verdicts):
            self.assertEqual(error, "", key)

    def test_architecture_and_composition_keys_are_refused(self):
        verdicts = self.verdicts(REJECTED)
        self.assertEqual(len(verdicts), len(REJECTED))
        for (key, value), error in zip(REJECTED, verdicts):
            expected = "composition hook" if key == "KIKI_ADAPTER_HOOK" \
                else "Unsupported public source project" if key.endswith("_SOURCE_DIR") \
                else "Unsupported public architecture option"
            self.assertIn(expected, error, f"{key}={value}")

    def test_root_uses_the_guard(self):
        text = (HOME / "CMakeLists.txt").read_text(encoding="utf-8")
        self.assertLess(text.index("kiki_check_public_cache()"), text.index("runtime/cmake/Composition.cmake"))


if __name__ == "__main__":
    unittest.main()
