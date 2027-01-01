"""Hermetic checks for the host SDK producer, using synthetic checkouts and a fake build."""
import hashlib
import json
import os
from pathlib import Path
import shutil
import subprocess
import sys
import tempfile
import unittest

HOME = Path(__file__).resolve().parents[1]
sys.path.insert(0, str(HOME / "tools"))
import stage_sdk

VERSION = "8.0.1"
DYNARMIC = "13c4627305a0f1a317c99ce00e1cda8b4a78c24a"
BUILD_ID = "ab" * 32
EXPECTED = {
    "generated/identity.txt", "generated/kiki_host_catalog.h", "generated/kiki_profile_manifest_ids.inc",
    "generated/kiki_profile_pairs.inc", "generated/kiki_spike2_machines.inc",
    "include/kiki/kiki_runtime.h",
    "include/kiki/kiki_game_formats.h",
    "include/kiki/kiki_rom_profiles.h", "include/kiki/kiki_save_paths.h", "include/host_api/tools.hpp", "include/host_api/tools.inc",
    "tests/host_abi.py", "cmake/KikiSdk.cmake", "kiki_runtime.dll", "libkiki_runtime.dll.a", "revision.txt",
    "notices/LICENSING.md", "notices/THIRD_PARTY_COMPONENTS.md", "notices/runtime-cpu-notices.json",
    *("notices/" + name for _, _, name in stage_sdk.CPU_NOTICES),
    "notices/FFMPEG-COPYING.LGPLv2.1.txt", "notices/FFMPEG-LICENSE.md", "notices/FFMPEG-IJG-ATTRIBUTION.txt",
    *("ffmpeg/include/" + name for name in stage_sdk.FFMPEG_HEADERS),
    "ffmpeg/SHA256SUMS", "ffmpeg/lib/libavcodec.a", "ffmpeg/lib/libavutil.a",
    "ffmpeg/provenance/KikiFFmpeg.cmake", "ffmpeg/provenance/config.mak", "ffmpeg/provenance/RELEASE",
}


def write(path, text="x\n"):
    path.parent.mkdir(parents=True, exist_ok=True)
    path.write_text(text, newline="\n")


def commit(repo):
    for args in (["init", "-q"], ["add", "-A"],
                 ["-c", "user.name=test", "-c", "user.email=test@example.invalid", "commit", "-qm", "init"]):
        subprocess.run(["git", "-C", str(repo), *args], check=True, capture_output=True)


def head(repo):
    return subprocess.check_output(["git", "-C", str(repo), "rev-parse", "HEAD"], text=True).strip()


class RuntimeIdentityTest(unittest.TestCase):
    def test_panel_capability_in_embedded_runtime_identity(self):
        script = HOME/"cmake/BuildIdentity.cmake"
        source = script.read_text()
        self.assertIn("get_property(identity_keys DIRECTORY PROPERTY KIKI_KEYS)", source)
        self.assertIn('target STREQUAL "kiki_runtime" AND "spike2" IN_LIST identity_keys', source)
        self.assertIn('"-DNODE_LCD_RGB565_320X240=${lcd_panel}"', source)
        with tempfile.TemporaryDirectory() as temp:
            output = Path(temp)/"identity.txt"
            for component, panel, expected in (("kiki", "ON", 1), ("kiki", "OFF", 0),
                                                ("other", "ON", 0)):
                with self.subTest(component=component, panel=panel):
                    subprocess.run(["cmake", "-DKIKI_IDENTITY_GENERATE=ON",
                                    f"-DSOURCE={HOME}", f"-DOUTPUT={output}",
                                    f"-DCOMPONENT={component}", f"-DNODE_LCD_RGB565_320X240={panel}",
                                    "-P", str(script)], check=True, capture_output=True)
                    identity = output.read_text()
                    self.assertIn(f"schema=1\ncomponent={component}\n", identity)
                    self.assertEqual(identity.count("\nnode_lcd_rgb565_320x240=1\n"), expected)


class StageSdkTest(unittest.TestCase):
    def setUp(self):
        self.temp = tempfile.TemporaryDirectory()
        self.root = root = Path(self.temp.name)
        # One merged engine checkout holds the runtime and Spike Common.
        self.engine = root/"kiki"
        self.common, self.runtime = self.engine/"systems/spike-common", self.engine/"runtime"
        self.build, self.output = root/"build", root/"sdk"
        write(self.engine/"CMakeLists.txt")
        for name in stage_sdk.HEADERS:
            write(self.common/"src"/name)
        write(self.common/"src/cmake/KikiFFmpeg.cmake",
              f"  URL https://ffmpeg.org/releases/ffmpeg-{VERSION}.tar.xz\n  URL_HASH SHA256={'c' * 64}\n")
        write(self.common/"src/third_party/ffmpeg/IJG-ATTRIBUTION.txt")
        for name in ("tests/host_abi.py", *stage_sdk.LICENSES):
            write(self.runtime/name)
        write(self.runtime/stage_sdk.CHECK, (HOME/"runtime"/stage_sdk.CHECK).read_text())
        commit(self.engine)
        for name in stage_sdk.GENERATED:
            write(self.build/"generated"/name)
        write(self.build/"generated/identity.txt", f"kiki_runtime\n{BUILD_ID}\nA32\n13\n")
        write(self.build/"generated/helpers.inc")
        for name in ("kiki_runtime.dll", "libkiki_runtime.dll.a"):
            write(self.build/name)
        deps, media = root/"deps", root/"media"
        cache = [f"CMAKE_HOME_DIRECTORY:INTERNAL={self.engine.as_posix()}",
                 f"KIKI_BUILD_ID:INTERNAL=public-A32-{DYNARMIC}-g++-Release",
                 f"KIKI_DYNARMIC_REVISION:INTERNAL={DYNARMIC}", "DYNARMIC_FRONTENDS:STRING=A32",
                 "KIKI_ENABLE_FFMPEG_MEDIA:BOOL=ON", "KIKI_FFMPEG_REUSE_INSTALL:BOOL=OFF",
                 f"KIKI_FFMPEG_BUILD_ROOT:PATH={media.as_posix()}", "// comment", "#comment"]
        for key, notice, _ in stage_sdk.CPU_NOTICES:
            write(deps/key/notice, key + "\n")
            cache.append(f"{key}_SOURCE_DIR:STATIC={(deps/key).as_posix()}")
        write(self.build/"CMakeCache.txt", "\n".join(cache) + "\n")
        for name in stage_sdk.FFMPEG_HEADERS:
            write(media/"install/include"/name)
        write(media/"install/include/libavutil/ffversion.h", f'#define FFMPEG_VERSION "{VERSION}"\n')
        for name in ("libavcodec.a", "libavutil.a"):
            write(media/"install/lib"/name)
        for name in ("RELEASE", "COPYING.LGPLv2.1", "LICENSE.md"):
            write(media/"source"/name, VERSION + "\n")
        write(media/"build/ffbuild/config.mak", "prefix=../install\nSRC_PATH=" + (media/"source").as_posix() + "\n" +
              "".join(f"CONFIG_{f}=yes\n" for f in ("STATIC", "AVCODEC", "AVUTIL", "H264_DECODER")))
        write(media/"build/config.h", "".join(f"#define CONFIG_{k} {v}\n" for k, v in stage_sdk.FFMPEG_FLAGS.items()))
        self.config_h = media/"build/config.h"

    def tearDown(self):
        self.temp.cleanup()

    def stage(self, local=False, environ=None):
        return stage_sdk.stage(self.build, self.output, local, environ or {}, engine=self.engine)

    def leftovers(self):
        return sorted(p.name for p in self.output.parent.iterdir() if p.name.startswith("sdk"))

    def other_edition(self, engine_root):
        """Turn the build into another composition's runtime of this engine."""
        owner = self.root/"other-edition"
        write(owner/"CMakeLists.txt")
        commit(owner)
        write(self.build/"generated/identity.txt", f"kiki_other_runtime\n{BUILD_ID}\nA32\n13\n")
        for name in ("kiki_runtime.dll", "libkiki_runtime.dll.a"):
            (self.build/name).rename(self.build/name.replace("kiki_runtime", "kiki_other_runtime"))
        cache = self.build/"CMakeCache.txt"
        text = cache.read_text().replace("CMAKE_HOME_DIRECTORY:INTERNAL=" + self.engine.as_posix(),
                                         "CMAKE_HOME_DIRECTORY:INTERNAL=" + owner.as_posix())
        if engine_root:
            text += f"KIKI_ENGINE_ROOT:INTERNAL={engine_root.as_posix()}\n"
        write(cache, text)
        return owner

    def test_candidate_layout_and_sums(self):
        sdk = self.stage()
        sums = dict(reversed(line.split("  ", 1)) for line in (sdk/"SHA256SUMS").read_text().splitlines())
        files = {p.relative_to(sdk).as_posix() for p in sdk.rglob("*") if p.is_file()}
        self.assertEqual(set(sums), EXPECTED)
        self.assertEqual(files, EXPECTED | {"SHA256SUMS"})
        for name, value in sums.items():
            self.assertEqual(hashlib.sha256((sdk/name).read_bytes()).hexdigest(), value)
        self.assertEqual((sdk/"revision.txt").read_bytes(), head(self.engine).encode() + b"\n")
        inventory = json.loads((sdk/"notices/runtime-cpu-notices.json").read_text())
        self.assertEqual((inventory["version"], inventory["frontends"], inventory["revision"]), (2, "A32", DYNARMIC))
        self.assertEqual(len(inventory["notices"]), 7)

    def test_linux_runtime(self):
        for name in ("kiki_runtime.dll", "libkiki_runtime.dll.a"):
            (self.build/name).unlink()
        write(self.build/"kiki_runtime.so")
        sdk = self.stage()
        self.assertTrue((sdk/"kiki_runtime.so").is_file())
        self.assertFalse((sdk/"kiki_runtime.dll").exists())

    def test_rejects_ambiguous_or_incomplete_runtime(self):
        write(self.build/"kiki_runtime.so")
        self.assertRaises(ValueError, self.stage)
        (self.build/"kiki_runtime.so").unlink()
        (self.build/"libkiki_runtime.dll.a").unlink()
        self.assertRaises(ValueError, self.stage)
        self.assertEqual(self.leftovers(), [])

    def test_local_preview(self):
        write(self.common/"src/host_api/tools.hpp", "edited\n")
        self.assertRaises(ValueError, self.stage)
        sdk = self.stage(local=True)
        preview = (sdk/"preview.txt").read_text()
        self.assertTrue(preview.startswith("kiki " + head(self.engine) + "\n"))
        self.assertIn("M systems/spike-common/src/host_api/tools.hpp", preview)
        self.assertIn("preview.txt", (sdk/"SHA256SUMS").read_text())

    def test_other_edition_records_engine_revision(self):
        owner = self.other_edition(self.engine)
        sdk = self.stage()
        self.assertEqual((sdk/"revision.txt").read_text(), head(self.engine) + "\n")
        self.assertTrue((sdk/"kiki_other_runtime.dll").is_file())
        shutil.rmtree(sdk)
        write(owner/"stray.txt")
        self.assertRaises(ValueError, self.stage)
        preview = (self.stage(local=True)/"preview.txt").read_text()
        self.assertIn("kiki " + head(self.engine), preview)
        self.assertIn("owner " + head(owner) + "\n?? stray.txt", preview)

    def test_rejects_wrong_engine_tree(self):
        other = self.root/"other"
        write(other/"CMakeLists.txt")
        commit(other)
        cache = self.build/"CMakeCache.txt"
        original = cache.read_text()
        write(cache, original.replace(self.engine.as_posix(), other.as_posix()))
        self.assertRaises(ValueError, self.stage)
        write(cache, original)
        self.other_edition(None)
        self.assertRaises(ValueError, self.stage)
        with cache.open("a") as stream:
            stream.write(f"KIKI_ENGINE_ROOT:INTERNAL={other.as_posix()}\n")
        self.assertRaises(ValueError, self.stage)
        self.assertEqual(self.leftovers(), [])

    def test_missing_notice_is_rejected(self):
        (self.runtime/"THIRD_PARTY_COMPONENTS.md").unlink()
        subprocess.run(["git", "-C", str(self.engine), "-c", "user.name=test", "-c", "user.email=test@example.invalid",
                        "commit", "-qam", "drop"], check=True, capture_output=True)
        self.assertRaises(ValueError, self.stage)
        self.assertEqual(self.leftovers(), [])

    def test_cli_takes_only_build_output_and_local(self):
        with self.assertRaises(SystemExit):
            stage_sdk.main(["--build", str(self.build), "--output", str(self.output), "--common", str(self.common)])

    def test_preview_boundaries(self):
        self.assertRaises(ValueError, self.stage, True, {"CI": "true"})
        self.assertRaises(ValueError, self.stage, True, {"GITHUB_ACTIONS": "true"})
        self.assertRaises(ValueError, self.stage, False, {"KIKI_LOCAL_PREVIEW": "1"})
        (self.build/"preview-sources").mkdir()
        self.assertRaises(ValueError, self.stage)
        self.assertEqual(self.leftovers(), [])

    def test_untracked_input_blocks_candidate(self):
        write(self.runtime/"stray.txt")
        self.assertRaises(ValueError, self.stage)

    def test_existing_output_is_kept(self):
        write(self.output/"keep.txt")
        self.assertRaises(ValueError, self.stage)
        self.assertEqual([p.name for p in self.output.iterdir()], ["keep.txt"])

    def test_rejects_unpinned_media(self):
        write(self.config_h, self.config_h.read_text().replace("CONFIG_GPL 0", "CONFIG_GPL 1"))
        self.assertRaises(ValueError, self.stage)
        self.assertEqual(self.leftovers(), [])

    def test_rejects_other_cpu_pin(self):
        cache = self.build/"CMakeCache.txt"
        write(cache, cache.read_text().replace("public-A32-" + DYNARMIC, "public-A32-" + "0" * 40))
        self.assertRaises(ValueError, self.stage)

    def test_arm64_oaknut_sdk_staging(self):
        for name in ("kiki_runtime.dll", "libkiki_runtime.dll.a"):
            (self.build/name).unlink()
        write(self.build/"kiki_runtime.so")
        deps = self.root/"deps"
        write(deps/"oaknut"/"LICENSE", "oaknut\n")
        cache_lines = [line for line in (self.build/"CMakeCache.txt").read_text().splitlines()
                       if not any(line.startswith(k + "_SOURCE_DIR:") for k, _, _ in stage_sdk.CPU_NOTICES_X86)]
        cache_lines.append(f"oaknut_SOURCE_DIR:STATIC={(deps/'oaknut').as_posix()}")
        write(self.build/"CMakeCache.txt", "\n".join(cache_lines) + "\n")
        sdk = self.stage()
        self.assertTrue((sdk/"kiki_runtime.so").is_file())
        self.assertTrue((sdk/"notices/DYNARMIC-OAKNUT-LICENSE.txt").is_file())
        self.assertFalse((sdk/"notices/DYNARMIC-XBYAK-COPYRIGHT.txt").exists())

    def test_identity_hook_uses_own_checkout(self):
        text = (HOME/"CMakeLists.txt").read_text()
        self.assertIn('include("${CMAKE_CURRENT_SOURCE_DIR}/cmake/BuildIdentity.cmake")', text)
        self.assertIn('kiki_embed_build_identity(kiki_runtime "${CMAKE_CURRENT_SOURCE_DIR}" kiki', text)
        self.assertNotIn("kiki-vpx-plugin", text)
        self.assertNotIn("KIKI_COMPOSITION_ROOT", text)


if __name__ == "__main__":
    unittest.main()
