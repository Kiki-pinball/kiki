"""Asset-free regression checks for the Windows candidate and promotion tools."""
import base64
import contextlib
import hashlib
import io
import json
import os
from pathlib import Path
import shutil
import struct
import subprocess
import sys
import tempfile
import unittest
from unittest.mock import patch
from zipfile import ZIP_DEFLATED, ZipFile

HOME = Path(__file__).resolve().parents[1]
sys.path.insert(0, str(HOME / "tools"))
import candidate
import authenticode
import desktop
import check_launch
import public_inventory
import release
import signing_rehearsal
import sources


def sha(content):
    return hashlib.sha256(content).hexdigest()


def write(path, data):
    path.parent.mkdir(parents=True, exist_ok=True)
    path.write_bytes(data)


def json_bytes(value):
    return json.dumps(value).encode()


def write_zip(path, contents):
    with ZipFile(path, "w") as archive:
        for name, data in contents.items():
            archive.writestr(name, data)


# The 69 public SPIKE 2 profiles as reviewed. A change to the launch inventory
# must change this list too, so a missing or extra profile cannot pass unnoticed.
PUBLIC_PROFILES = frozenset("""
    AEROSMITH_LE/1.16.0 AEROSMITH_PRO/1.16.0 AVENGERS_INFINITY_LE/1.10.0 AVENGERS_INFINITY_LE/1.12.0
    AVENGERS_INFINITY_PRO/1.12.0 BATMAN_66/1.14.0 BEATLES_DIAMOND/1.29.0 DEADPOOL_LE/1.16.0
    DEADPOOL_PRO/1.16.0 DUNGEONS_AND_DRAGONS_LE/1.01.0 DUNGEONS_AND_DRAGONS_LE/1.10.0
    DUNGEONS_AND_DRAGONS_LE/1.11.0 DUNGEONS_AND_DRAGONS_PRO/1.11.0 ELVIRA3/1.13.0 FOO_FIGHTERS_LE/1.04.0
    FOO_FIGHTERS_LE/1.05.0 FOO_FIGHTERS_LE/1.06.0 FOO_FIGHTERS_PRO/1.05.0 FOO_FIGHTERS_PRO/1.06.0
    GODZILLA_LE/1.13.0 GODZILLA_LE/1.14.0
    GODZILLA_LE/1.15.0 GODZILLA_LE/1.16.0 GODZILLA_LE/1.17.0 GODZILLA_PRO/1.17.0 GUARDIANS_LE/1.14.0
    GUARDIANS_LE/1.15.0 GUARDIANS_PRO/1.15.0 IRON_MAIDEN_LE/1.18.0 IRON_MAIDEN_PRO/1.18.0
    JAMES_BOND_60TH_LE/1.11.0 JAMES_BOND_LE/1.06.0 JAMES_BOND_PRO/1.06.0 JAWS_LE/1.02.0 JAWS_PRO/1.02.0
    JOHN_WICK_LE/1.02.0 JOHN_WICK_PRO/1.02.0 JURASSIC_PARK_LE/1.16.0 JURASSIC_PARK_PRO/1.16.0
    JURASSIC_PARK_THE_PIN/1.05.0 KING_KONG_LE/0.97.0 KING_KONG_LE/1.01.0 KING_KONG_LE/1.03.0
    KING_KONG_PRO/1.01.0 KING_KONG_PRO/1.03.0
    LED_ZEPPELIN_LE/1.22.0 LED_ZEPPELIN_PRO/1.22.0 MANDALORIAN_LE/1.45.0 MANDALORIAN_PRO/1.45.0
    METALLICA_REMASTERED_LE/1.04.0 METALLICA_REMASTERED_LE/1.05.0 MUNSTERS_LE/1.27.0 MUNSTERS_LE/1.28.0
    MUNSTERS_PRO/1.28.0 RUSH_LE/1.19.0 RUSH_PRO/1.19.0 STAR_WARS_ELG/1.10.0 STAR_WARS_LE/1.31.0
    STAR_WARS_PRO/1.31.0 STRANGER_THINGS_LE/1.13.0 STRANGER_THINGS_PRO/1.13.0 SWORD_OF_RAGE_LE/1.19.0
    SWORD_OF_RAGE_PRO/1.19.0 TMNT_LE/1.59.0 TMNT_PRO/1.59.0 UNCANNY_XMEN_LE/0.98.0
    UNCANNY_XMEN_PRO/0.98.0 VENOM_LE/1.07.0 VENOM_PRO/1.07.0
""".split())


# Strings a public Gadget contains, as in the real executables; check_catalog accepts them.
PUBLIC_PAYLOAD = b"\0".join([
    b'{"game_id":"STAR_WARS"}', b'{"game_id": "KISS_LE"}', b'"identity":{"game_id":', b"kiki_runtime.dll",
    b"kiki-plugin.dll", b"KIKI_RUNTIME_FLAG_IC_ONLINE", b"kiki_runtime_options", b"kiki_host_open",
    b"SPIKE 2", b"metallica_spike_252_1.04.0", b"demo_spike2.Release.8G.sdcard.raw.zip", b"dynarmic-a32", b""])


def pe_image(exports, unnamed=0):
    """A minimal PE32+ image exporting the given names, plus `unnamed` ordinal-only functions."""
    names = sorted(exports)
    functions = len(names) + unnamed
    section_rva, section_offset = 0x1000, 0x200
    addresses = section_rva + 40
    name_table = addresses + 4 * functions
    ordinal_table = name_table + 4 * len(names)
    strings = ordinal_table + 2 * len(names)
    blob, rvas = b"", []
    for name in names:
        rvas.append(strings + len(blob))
        blob += name.encode() + b"\0"
    directory = struct.pack("<IIHHIIIIIII", 0, 0, 0, 0, 0, 1, functions, len(names), addresses, name_table,
                            ordinal_table)
    section = (directory + b"".join(struct.pack("<I", 0x2000 + i) for i in range(functions))
               + b"".join(struct.pack("<I", rva) for rva in rvas)
               + b"".join(struct.pack("<H", i) for i in range(len(names))) + blob)
    pe = 0x80
    optional = bytearray(240)
    struct.pack_into("<H", optional, 0, 0x20B)
    struct.pack_into("<II", optional, 112, section_rva, len(section))
    header = bytearray(section_offset)
    struct.pack_into("<I", header, 0x3C, pe)
    header[pe:pe + 4] = b"PE\0\0"
    struct.pack_into("<HH", header, pe + 4, 0x8664, 1)
    struct.pack_into("<H", header, pe + 20, len(optional))
    header[pe + 24:pe + 24 + len(optional)] = optional
    struct.pack_into("<8sIIIII", header, pe + 24 + len(optional), b".edata", 0x2000, section_rva,
                     len(section), section_offset, 0)
    return bytes(header) + section


# NUL-delimited host literals in the shape of a companion descriptor check, with an
# invented CPU frontend and library: neither is in the public inventory.
HOST_CHECK = b"\0".join([
    b"", b"Incompatible runtime descriptor", b"abi", b"platform", b"system", b"cpu",
    b"dynarmic-a99", b"module", b"kiki-other.dll", b"files", b"module_sha256",
    b"egl_sha256", b"libEGL.dll", b"gles_sha256", b"libGLESv2.dll",
    b"Runtime descriptor differs from its signed inventory", b"",
])


class CandidateTests(unittest.TestCase):
    def setUp(self):
        temp = tempfile.TemporaryDirectory()
        self.addCleanup(temp.cleanup)
        self.root = Path(temp.name)
        self.plugin = self.root / "plugin"
        self.out = self.root / "candidate"
        write(self.root / "GETTING_STARTED.md", b"standalone guide")
        self.context = {"RELEASE_COMMIT": "1" * 40, "PLUGIN": "2" * 40, "GITHUB_RUN_ID": "77"}
        # The runtime names the newest commit that changed a runtime input, here an earlier one.
        self.runtime = getattr(self, "legacy_runtime", "6" * 40)
        self.config = self.plugin / "platforms/config.sh"
        write(self.config, f"VPINBALL_SHA={'7' * 40}\n".encode())
        # The release passes its runtime revision to the plugin's configure step; the plugin pins no Kiki.
        self.plugin_cache = self.plugin / "build/CMakeCache.txt"
        write(self.plugin_cache, f"expected_sdk_revision:UNINITIALIZED={self.runtime}\n".encode())
        write(self.root / "release.lock.json", json_bytes({"edition": "public", "minimum_gadget_version": "0.300", "repositories": {
            "kiki-vpx-plugin": self.context["PLUGIN"], "kiki-gadget": "4" * 40}}))
        self.header = b"synthetic header"
        self.sdk = self.root / "build/sdk"
        self.build_id = "d"*64
        write(self.sdk / "generated/kiki_host_catalog.h", self.header)
        write(self.sdk / "generated/identity.txt", f"kiki_runtime\n{self.build_id}\nA32\n65\n".encode())
        write(self.sdk / "revision.txt", (self.runtime + "\n").encode())
        self.channel = "public"
        write(self.plugin / "src/KikiVersion.h", b"".join(
            f"#define KIKI_PLUGIN_VERSION_{part} 1\n".encode() for part in ("MAJOR", "MINOR", "PATCH")))
        for name in candidate.GUIDES:
            write(self.plugin / f"docs/{name}.md", b"guide")
        for name in candidate.EXAMPLES:
            write(self.plugin / f"docs/examples/{name}.vbs", b"table example")
        write(self.plugin / "docs/examples/untracked.txt", b"excluded")
        self.payload = {name: b"support" for name in candidate.REQUIRED}
        self.payload.update({f"licenses/{name}": b"notice" for name in candidate.NOTICES})
        self.payload["KIKI_CHANNEL"] = b"public\n"
        self.payload["VPX_VERSION"] = b"10.9\n"
        for key, dll in sources.TARGETS.items():
            component = "kiki" if key == "runtime" else "kiki-vpx-plugin"
            revision = self.runtime if key == "runtime" else self.context["PLUGIN"]
            identity = (f"schema=1\ncomponent={component}\nrevision={revision}\ndirty=no\n"
                        f"api_header_sha256={sha(self.header)}\nbuild_id={self.build_id}\n").encode()
            self.payload[dll] = identity.replace(b"\n", b"\r\n") if key == "runtime" else identity
        self.metadata = {"sources": {"kiki": self.runtime},
                         "plugin_revision": self.context["PLUGIN"], "frontends": "A32",
                         "dynarmic_revision": sources.DYNARMIC_PIN,
                         "runtime_abi": candidate.host_abi(), "channel": self.channel, "systems": ["spike2"],
                         "build_id": self.build_id, "kiki_revision": self.runtime,
                         "unstripped_sha256": sha(b"linked runtime"),
                         "header_sha256": sha(self.header)}
        self.header_files = ("VPXPlugin.h", "MsgPlugin.h", "ControllerPlugin.h")

    def collect(self, mutate=lambda data: None, *, for_signing=False):
        runtime = sources.TARGETS["runtime"]
        self.metadata["files"] = {runtime: sha(self.payload[runtime])}
        self.payload["runtime-source.json"] = json_bytes(self.metadata)
        stage = self.plugin / "build/payload/kiki"
        for name, data in self.payload.items():
            write(stage / name, data)
        checksums = "".join(f"{sha(data)}  {name}\n" for name, data in self.payload.items())
        write(stage / "SHA256SUMS", checksums.encode())

        def fake_sources(out, record, home, plugin, plugin_build, *_args, runtime_build, sdk):
            self.assertEqual(plugin, self.plugin.resolve())
            self.assertEqual(plugin_build, self.plugin.resolve() / "build")
            self.assertEqual((runtime_build, sdk), ((self.root / "build/runtime").resolve(), self.sdk.resolve()))
            data = self.dependencies(record)
            mutate(data)
            write_zip(out / sources.SOURCE, data)

        def runtime_revision(repo, commit):
            self.assertEqual((Path(repo), commit), (Path.cwd(), self.context["RELEASE_COMMIT"]))
            return self.runtime

        with patch.object(candidate, "collect_sources", side_effect=fake_sources), \
                patch.object(candidate.runtime_revision, "revision", side_effect=runtime_revision), \
                contextlib.chdir(self.root), contextlib.redirect_stdout(io.StringIO()):
            # Exercise the workflow's relative checkout paths.
            candidate.collect(self.out, context=self.context, for_signing=for_signing)
        return candidate.check_candidate(self.out, "77", self.context["RELEASE_COMMIT"],
                                         inventory="build.json" if for_signing else "candidate.json")

    def desktop_fixture(self):
        self.context.update(GADGET="4" * 40, GITHUB_RUN_NUMBER="2")
        root = self.root / "gadget"
        write(root / "VERSION", b"0.300\n")
        config = (f"KIKI_DEFAULT_UPDATE_FEED:STRING={desktop.PUBLIC_FEED}\n"
                  "KIKI_BUILD_RUN_NUMBER:STRING=16\nKIKI_BUILD_ORIGIN:STRING=\n"
                  f"expected_sdk_revision:UNINITIALIZED={self.runtime}\n")
        write(root / "build/windows/CMakeCache.txt", config.encode())
        write(root / "lite/build/windows/CMakeCache.txt", (config + "KIKI_LITE_PUBLIC_RELEASES:BOOL=ON\n").encode())
        for name in (desktop.APP, "licenses/" + desktop.APP_NOTICE):
            write(root / "build/package" / name, b"Full " + name.encode())
        write(root / "lite/build/portable" / desktop.LITE_APP, b"Lite")
        # Standalone project tests need no sibling source tree.
        write(root / "tools/prepare_update_packages.py", b"")
        return root

    def test_gadget_verifier_uses_locked_cli_and_propagates_failure(self):
        gadget = self.desktop_fixture()
        script = gadget / "tools/prepare_update_packages.py"
        package = self.root / "release copy.zip"
        package.write_bytes(b"package fixture")
        script.write_text("""
import sys
from pathlib import Path
assert sys.flags.isolated and sys.flags.dont_write_bytecode
assert sys.argv[1::2] == ['--package', '--output-directory', '--minimum-gadget-version']
assert Path(sys.argv[2]).read_bytes() == b'package fixture'
assert Path(sys.argv[4]).samefile(Path.cwd()) and not list(Path.cwd().iterdir())
assert sys.argv[6] == '0.300'
""")
        with contextlib.chdir(self.root):
            candidate.check_gadget_package({"gadget_version": "0.300"}, Path(package.name), Path("gadget"))
        script.write_text("raise SystemExit(17)")
        with self.assertRaises(subprocess.CalledProcessError) as failure:
            candidate.check_gadget_package({"gadget_version": "0.300"}, package, gadget)
        self.assertEqual(failure.exception.returncode, 17)

    def test_archive_digest_streams_exact_uncompressed_bytes(self):
        data = bytes(range(256)) * 8192 + b"tail"
        with ZipFile(self.root / "digest.zip", "w", compression=ZIP_DEFLATED) as archive:
            archive.writestr("empty", b"")
            archive.writestr("large", data)
        with ZipFile(self.root / "digest.zip") as archive:
            self.assertEqual(sources.archive_digest(archive, "large"), sha(data))
            self.assertEqual(sources.archive_digest(archive, "empty"), sha(b""))
            with self.assertRaises(KeyError):
                sources.archive_digest(archive, "missing")

    def test_plugin_version_requires_each_numeric_component_once(self):
        header = ("#define KIKI_PLUGIN_VERSION_MAJOR 1 // version\n"
                  "#define KIKI_PLUGIN_VERSION_MINOR 23\n#define KIKI_PLUGIN_VERSION_PATCH 4\n")
        self.assertEqual(candidate.plugin_version(header), "1.23.4")
        for bad in (header.replace("MINOR", "OTHER"), header.replace("23", "23x"),
                    header + "#define KIKI_PLUGIN_VERSION_MINOR 7\n"):
            with self.assertRaisesRegex(ValueError, "KIKI_PLUGIN_VERSION_MINOR"):
                candidate.plugin_version(bad)

    def test_verify_trust_runs_in_empty_directory_with_absolute_paths(self):
        executable = self.root / "installed" / "pwsh.exe"
        images = self.root / "images"
        write(images / desktop.APP, b"input")
        visited = []

        def inspect(command, *, cwd, check):
            work = Path(cwd)
            visited.append(work)
            self.assertTrue(check)
            self.assertEqual(list(work.iterdir()), [])
            self.assertNotIn(work.resolve(), (Path.cwd().resolve(), images.resolve()))
            self.assertEqual(command, [str(executable.resolve()), "-NoProfile", "-NonInteractive", "-File",
                                       str(HOME / "tools/verify_authenticode.ps1"), str(images.resolve())])
            raise subprocess.CalledProcessError(1, command)

        with contextlib.chdir(self.root), patch.object(shutil, "which", return_value=str(executable)), \
                patch.object(subprocess, "run", side_effect=inspect), self.assertRaises(subprocess.CalledProcessError):
            authenticode.verify_trust(Path("images"))
        self.assertEqual(len(visited), 1)
        self.assertFalse(visited[0].exists())

    def test_verify_trust_rejects_missing_or_shadowed_powershell(self):
        images = self.root / "images"
        with patch.object(subprocess, "run") as launch:
            with patch.object(shutil, "which", return_value=None), self.assertRaises(FileNotFoundError):
                authenticode.verify_trust(images)
            for directory in (Path.cwd(), HOME / "tools", images):
                with patch.object(shutil, "which", return_value=str(directory / "pwsh.exe")), \
                        self.assertRaisesRegex(ValueError, "Refusing PowerShell"):
                    authenticode.verify_trust(images)
            launch.assert_not_called()

    def signing_fixture(self):
        """Synthetic x64 images. Only the Windows certificate trust decision is mocked."""
        def image(name, payload):
            header = bytearray(pe_image([]))
            header[:2] = b"MZ"
            if name.endswith(".dll"):
                header[0x80 + 23] = 0x20
            struct.pack_into("<I", header, 0x80 + 24 + 108, 16)
            struct.pack_into("<I", header, 0x80 + 24 + 64, 1234)
            return header + payload

        gadget = self.desktop_fixture()
        for path in (gadget / "build/package" / desktop.APP, gadget / "lite/build/portable" / desktop.LITE_APP):
            path.write_bytes(image(path.name, path.read_bytes()))
        for name in sources.TARGETS.values():
            self.payload[name] = bytes(image(name, self.payload[name]))
        record, _ = self.collect(for_signing=True)
        self.assertFalse((self.out / "candidate.json").exists())
        self.signed = self.root / "signed"
        self.final = self.root / "final"
        before = candidate.stage_signing(self.out, self.signed, "77", record["home"])
        self.assertEqual(set(before), set(authenticode.FILES))
        self.assertEqual(set(before), {p.name for p in self.signed.iterdir()})
        hashes = {}
        for path in self.signed.iterdir():
            data = bytearray(path.read_bytes())
            self.assertEqual(before[path.name], sha(data))
            checksum, directory = authenticode.offsets(data, path.name)
            data.extend(bytes(-len(data) % 8))
            struct.pack_into("<I", data, checksum, 9876)
            struct.pack_into("<II", data, directory, len(data), 16)
            data.extend(struct.pack("<IHH", 16, 0x200, 2) + b"testcert")
            path.write_bytes(data)
            hashes[path.name] = sha(data)
        self.options = dict(run="77", home=record["home"], gadget=gadget, signed_hashes=hashes,
                            unsigned_sha256=candidate.digest(self.out / "build.json"))
        self.trust = self.enterContext(patch.object(authenticode, "verify_trust"))
        return record

    def finalize(self):
        with contextlib.redirect_stdout(io.StringIO()):
            candidate.finalize(self.out, self.signed, self.final, **self.options)

    def rehearsal_fixture(self):
        self.context["REHEARSAL"] = "true"
        write(self.sdk / "kiki_runtime.dll", b"linked runtime")
        write(self.sdk.parent / "runtime-record.json", json_bytes({
            "run": "77", "kiki_runtime.dll": sha(b"linked runtime"), "inputs": {"runtime_revision": self.runtime}}))
        record = self.signing_fixture()
        self.assertIs(record["rehearsal"], True)
        env = dict(self.context, UNSIGNED_SHA256=self.options["unsigned_sha256"],
                   SIGNED_SHA256=json.dumps(self.options["signed_hashes"]))
        for name, key in signing_rehearsal.PROOFS.items():
            data = (self.signed / name).read_bytes()
            checksum, directory = authenticode.offsets(data, name)
            start, length = struct.unpack_from("<II", data, directory)
            env[key] = ".".join((base64.b64encode(data[checksum:checksum+4]).decode(),
                                 base64.b64encode(data[start:start+length]).decode(), "A"*64, "B"*64))
        locked = {"kiki-gadget": record["gadget"], "kiki-vpx-plugin": record["plugin"]}
        self.enterContext(patch.object(signing_rehearsal, "check_inputs", return_value=("0.300", locked)))
        self.enterContext(patch.object(signing_rehearsal.runtime_revision, "revision", return_value=self.runtime))
        return env

    def test_rehearsal_round_trip_retains_only_the_report(self):
        env = self.rehearsal_fixture()
        before = set(self.root.rglob("*"))
        with contextlib.redirect_stdout(io.StringIO()):
            report = signing_rehearsal.verify(self.out, self.options["gadget"], env)
        self.assertEqual(before, set(self.root.rglob("*")))
        self.assertEqual(self.trust.call_count, 2)
        self.assertIs(report["verified"], True)
        self.assertEqual(report["signed_sha256"], self.options["signed_hashes"])
        self.assertEqual(len(report["assets_sha256"]), 5)
        self.assertEqual(set(report["certificates"]), set(authenticode.FILES))
        for key in signing_rehearsal.PROOFS.values():
            self.assertNotIn(env[key], json.dumps(report))
        for call in self.trust.call_args_list:
            self.assertFalse(call.args[0].exists())

    def test_rehearsal_rejects_mixed_proofs_bad_inventory_and_wrong_run(self):
        env = self.rehearsal_fixture()
        for change in ({"UNSIGNED_SHA256": "0"*64}, {"GITHUB_RUN_ID": "78"}, {"GITHUB_RUN_NUMBER": "20"},
                       {"SIGNED_SHA256": "{}"}, {"LITE_PROOF": ""}, {"FULL_PROOF": "!!!!.AAAA.0.0"},
                       {"PLUGIN_PROOF": env["PLUGIN_PROOF"].replace(
                           env["PLUGIN_PROOF"].split(".")[1], base64.b64encode(b"x"*16).decode())}):
            with self.subTest(field=next(iter(change))), self.assertRaises(ValueError):
                signing_rehearsal.verify(self.out, self.options["gadget"], {**env, **change})
        self.trust.assert_not_called()
        self.trust.side_effect = subprocess.CalledProcessError(1, "pwsh")
        with self.assertRaises(subprocess.CalledProcessError):
            signing_rehearsal.verify(self.out, self.options["gadget"], env)

    def test_rehearsal_validates_main_and_locked_notes_without_a_tag(self):
        gadget = self.desktop_fixture()
        write(gadget / "release-notes/latest.json", json_bytes({"gadget": {"version":"0.300", "plain":["Test"]}}))
        lock = candidate.release_lock.load(self.root / "release.lock.json")
        commit = self.context["RELEASE_COMMIT"]
        check = signing_rehearsal.check_inputs
        with patch.object(candidate.release_lock, "load", return_value=lock):
            with patch.object(subprocess, "check_output", side_effect=[commit, "0"*40]), \
                    self.assertRaisesRegex(ValueError, "main tip"):
                check(commit, gadget)
            for head, dirty in (("0"*40, ""), (self.context["GADGET"], " M VERSION")):
                with patch.object(subprocess, "check_output", side_effect=[commit, commit, head, dirty]), \
                        self.assertRaisesRegex(ValueError, "clean locked"):
                    check(commit, gadget)
            good = [commit, commit, self.context["GADGET"], ""]
            with patch.object(subprocess, "check_output", side_effect=good):
                self.assertEqual(check(commit, gadget), ("0.300", lock["repositories"]))
            write(gadget / "VERSION", b"0.301")
            with patch.object(subprocess, "check_output", side_effect=good), self.assertRaisesRegex(ValueError, "describes"):
                check(commit, gadget)

    def test_signed_release_rebuilds_all_shipped_hashes_and_preserves_link_inputs(self):
        original = self.signing_fixture()
        self.finalize()
        self.assertEqual(self.trust.call_count, 2)
        expected = self.options["signed_hashes"]
        final, files = candidate.check_candidate(self.final, "77", original["home"], signed_hashes=expected)
        self.assertEqual(len(files), 5)
        self.assertEqual(final["lite_sha256"], expected[desktop.LITE_APP])
        self.assertNotEqual(original["lite_sha256"], final["lite_sha256"])
        self.assertEqual(final["sha256"][desktop.APP], expected[desktop.APP])
        self.assertEqual(candidate.check_candidate(self.out, "77", original["home"], inventory="build.json")[0], original)
        package = self.final / candidate.package_name(final)
        with ZipFile(package) as z:
            metadata = json.loads(z.read("kiki/runtime-source.json"))
            self.assertEqual(metadata, {**self.metadata, "files": {"kiki_runtime.dll": expected["kiki_runtime.dll"]}})
            for name, data in self.payload.items():
                if name not in (*sources.TARGETS.values(), "runtime-source.json"):
                    self.assertEqual(z.read("kiki/" + name), data)
            feed = {f["name"]: f["sha256"] for f in release.package_files(package)}
            self.assertNotIn("plugin.cfg", feed)
            for name in sources.TARGETS.values():
                self.assertEqual(feed[name], expected[name])
            self.assertEqual(feed["runtime-source.json"], sha(z.read("kiki/runtime-source.json")))
        with ZipFile(self.out / sources.SOURCE) as before, ZipFile(self.final / sources.SOURCE) as after:
            for name in before.namelist():
                if name != "versions.json":
                    self.assertEqual(before.read(name), after.read(name))
            self.assertEqual(json.loads(after.read("versions.json")), {k: v for k, v in final.items() if k != "sha256"})
        with self.assertRaisesRegex(ValueError, "Missing Windows"):
            candidate.check_candidate(self.out, "77", original["home"], signed_hashes=expected, inventory="build.json")
        with self.assertRaisesRegex(ValueError, "signing job"):
            candidate.check_candidate(self.final, "77", original["home"], signed_hashes={})

    def test_refuse_changed_code_even_with_matching_signing_job_hash(self):
        self.signing_fixture()
        for path in self.signed.iterdir():
            original = path.read_bytes()
            for altered in (original[:400] + b"!" + original[401:], original + bytes(8), original[:-16]):
                path.write_bytes(altered)
                self.options["signed_hashes"][path.name] = sha(altered)
                with self.assertRaisesRegex(ValueError, "tested input|certificate table"):
                    self.finalize()
                self.assertFalse(self.final.exists())
            path.write_bytes(original)
            self.options["signed_hashes"][path.name] = sha(original)
        self.trust.assert_not_called()

    def test_signing_handoffs_fail_before_packaging(self):
        self.signing_fixture()
        with patch.dict(self.options, unsigned_sha256="0"*64), self.assertRaisesRegex(ValueError, "build job"):
            self.finalize()
        with patch.dict(self.options, signed_hashes={}), self.assertRaisesRegex(ValueError, "signing job"):
            self.finalize()
        self.trust.side_effect = subprocess.CalledProcessError(1, "pwsh")
        with self.assertRaises(subprocess.CalledProcessError):
            self.finalize()
        write(self.signed / "libEGL.dll", b"third party")
        with self.assertRaisesRegex(ValueError, "Unexpected signed"):
            self.finalize()
        self.assertFalse(self.final.exists())
        for invalid in ("{}", "", "null", '{"kiki-plugin.dll":"bad"}'):
            with self.assertRaises(ValueError):
                authenticode.hashes(invalid)

    def test_reject_signed_hash_substituted_for_the_plugin_link_hash(self):
        record = self.signing_fixture()
        self.finalize()
        source = self.final / sources.SOURCE
        with ZipFile(source) as archive:
            contents = {name: archive.read(name) for name in archive.namelist()}
        manifest = "relink/plugin/manifest.json"
        contents[manifest] = json_bytes({**json.loads(contents[manifest]),
                                        "original_dll_sha256": self.options["signed_hashes"]["kiki-plugin.dll"]})
        write_zip(source, contents)
        inventory = self.final / "candidate.json"
        data = json.loads(inventory.read_bytes())
        data["sha256"][sources.SOURCE] = candidate.digest(source)
        inventory.write_bytes(json_bytes(data))
        with self.assertRaisesRegex(ValueError, "Mismatched relink material for plugin"):
            candidate.check_candidate(self.final, "77", record["home"], signed_hashes=self.options["signed_hashes"])

    @unittest.skipUnless(os.name == "nt", "Windows signature policy")
    def test_windows_trust_policy_requires_embedded_timestamped_signatures(self):
        # Exercise the actual script without signing anything or contacting a CA.
        script = HOME / "tools/verify_authenticode.ps1"
        command = """
        $ErrorActionPreference = 'Stop'
        function Get-AuthenticodeSignature($LiteralPath) {
            [pscustomobject]@{ Status=$status; SignatureType=$kind; SignerCertificate=$true
                               TimeStamperCertificate=$timestamp }
        }
        foreach ($case in @('Valid','Authenticode',$true), @('HashMismatch','Authenticode',$true),
                          @('Valid','Catalog',$true), @('Valid','Authenticode',$false)) {
            $status,$kind,$timestamp = $case
            $accepted = $true
            try { & $env:VERIFY_SCRIPT -Directory . } catch {
                if ($_.Exception.Message -notlike 'Expected a trusted embedded*') { throw }
                $accepted = $false
            }
            if ($accepted -ne ($status -eq 'Valid' -and $kind -eq 'Authenticode' -and $timestamp)) { exit 1 }
        }
        """
        subprocess.run([shutil.which("pwsh") or "powershell.exe", "-NoProfile", "-NonInteractive",
                        "-Command", command], env=dict(os.environ, VERIFY_SCRIPT=str(script)), check=True)

    def test_combined_pair_has_the_names_the_updaters_read(self):
        self.desktop_fixture()
        record, files = self.collect()
        self.assertEqual(record["gadget_build"], 16)
        self.assertEqual(record["gadget_version"], "0.300")
        self.assertEqual(len(files), 5)
        full, lite = desktop.asset_names(record)
        self.assertEqual((full, lite), ("kiki-gadget.exe", "kiki-gadget-lite.exe"))
        self.assertEqual(files[1].name, "kiki-vpx-plugin-v0.300-windows-x64.zip")
        self.assertEqual({p.name for p in files}, {full, lite, files[1].name, desktop.APP_NOTICE, candidate.SOURCE})
        self.assertEqual((self.out / lite).read_bytes(), b"Lite")
        notes = release.release_notes("Notes", record)
        for name in (full, lite, files[1].name, release.FEED):
            self.assertIn(release.asset_url("v0.300", name), notes)
        assets = [{"name": f.name, "digest": "sha256:" + sha(f.read_bytes())} for f in files]
        draft = dict(tag_name="v0.300", prerelease=False, assets=assets)
        release.verify_assets(draft, files, "v0.300")
        with self.assertRaisesRegex(ValueError, "release tag"):
            release.verify_assets(draft, files, "v0.294")
        assets.pop()
        with self.assertRaisesRegex(ValueError, "GitHub assets"):
            release.verify_assets(draft, files, "v0.300")

    def test_combined_pair_uses_the_locked_host_revisions(self):
        self.desktop_fixture()
        for key, value in (("PLUGIN", "5" * 40), ("GADGET", "5" * 40)):
            with self.subTest(key=key), patch.dict(self.context, {key: value}), \
                    self.assertRaisesRegex(ValueError, "release.lock.json"):
                self.collect()
            shutil.rmtree(self.out, ignore_errors=True)

    def test_gadget_must_be_configured_for_this_kiki_revision(self):
        root = self.desktop_fixture()
        cache = root / "lite/build/windows/CMakeCache.txt"
        write(cache, cache.read_bytes().replace(self.runtime.encode(), b"8" * 40))
        with self.assertRaisesRegex(ValueError, "another Kiki revision"):
            self.collect()

    def test_reject_empty_standalone_assets(self):
        self.desktop_fixture()
        record, _ = self.collect()
        for name in (desktop.APP, desktop.APP_NOTICE):
            with self.subTest(name=name):
                path = self.out / name
                data = path.read_bytes()
                path.write_bytes(b"")
                with self.assertRaisesRegex(ValueError, "Invalid application size"):
                    desktop.check_apps(self.out, record)
                path.write_bytes(data)

    def test_reject_old_lite_build(self):
        root = self.desktop_fixture() / "lite/build/portable"
        (root / desktop.LITE_APP).rename(root / desktop.APP)
        with self.assertRaisesRegex(ValueError, "Missing kiki-gadget-lite.exe"):
            self.collect()

    def test_reject_swapped_executable_even_with_updated_asset_hash(self):
        self.desktop_fixture()
        record, _ = self.collect()
        lite = self.out / desktop.asset_names(record)[1]
        lite.write_bytes((self.out / desktop.APP).read_bytes())
        record["sha256"][lite.name] = candidate.digest(lite)
        write(self.out / "candidate.json", json_bytes(record))
        with self.assertRaisesRegex(ValueError, "Application payload mismatch"):
            candidate.check_candidate(self.out, "77", record["home"])

    def test_reject_private_image_in_lite(self):
        root = self.desktop_fixture()
        private_image = b"prefix\x7fELF\x02\x01\x01" + bytes(11) + b"\xb7\x00"
        write(root / "lite/build/portable" / desktop.LITE_APP, private_image)
        with self.assertRaisesRegex(ValueError, "AArch64 guest image"):
            self.collect()

    def test_reject_image_of_an_unlisted_generation_in_full(self):
        root = self.desktop_fixture()
        data = "fixture_spike9.Release.64G.sdcard.raw.zip".encode("utf-16le")
        write(root / "build/package" / desktop.APP, data)
        with self.assertRaisesRegex(ValueError, "Non-launch Gadget content.*generation"):
            self.collect()

    def test_reject_unlisted_image_kind_in_lite(self):
        root = self.desktop_fixture()
        write(root / "lite/build/portable" / desktop.LITE_APP, b"fixture.sdcard-other.raw.zip")
        with self.assertRaisesRegex(ValueError, "Non-launch Gadget content.*SD image"):
            self.collect()

    def test_reject_disk_encryption_reader(self):
        root = self.desktop_fixture()
        marker = "No LUKS2 keyslot accepted the selected key".encode("utf-16le")
        write(root / "lite/build/portable" / desktop.LITE_APP, marker)
        with self.assertRaisesRegex(ValueError, "Disk-encryption reader"):
            self.collect()

    def test_full_rejects_companion_validation(self):
        root = self.desktop_fixture()
        write(root / "build/package" / desktop.APP, b"Full" + HOST_CHECK + b"more host data")
        with self.assertRaisesRegex(ValueError, "Non-launch Gadget content"):
            self.collect()

    def test_lite_rejects_companion_validation(self):
        root = self.desktop_fixture()
        write(root / "lite/build/portable" / desktop.LITE_APP, b"Lite" + HOST_CHECK)
        with self.assertRaisesRegex(ValueError, "Non-launch Gadget content"):
            self.collect()

    def test_full_rejects_unlisted_frontend_library_and_interface(self):
        for data, reason in ((b"dynarmic-a99", "CPU frontend"), (b"Dynarmic-A99", "CPU frontend"),
                             ("dynarmic-a99".encode("utf-16le"), "CPU frontend"),
                             (b"load kiki-other.dll", "Kiki library"), (b"kiki_runtime_v99\0", "runtime interface"),
                             (b"kiki_system_other\0", "runtime interface"), (b"kiki_other_host_open", "Host API"),
                             (HOST_CHECK, "CPU frontend")):
            with self.subTest(data=data), self.assertRaisesRegex(ValueError, reason):
                desktop.check_catalog(data, desktop.APP, full=True)
        # The public names pass.
        desktop.check_catalog(b"kiki_runtime.dll\0kiki-plugin.dll\0dynarmic-a32\0kiki_runtime_options\0"
                              b"kiki_host_open\0SPIKE 2\0spike2\0spike1\0metallica_spike_252", desktop.APP, full=True)

    def test_public_payload_cannot_mask_an_added_marker(self):
        # The base passes on its own, so each rejection below comes from the added marker.
        base = PUBLIC_PAYLOAD
        desktop.check_catalog(base, desktop.APP, full=True)
        for marker in ("component=kiki-spike9", '"game_id":"OTHER_GAME"', "LUKS key file",
                       "_spike9.Release.64G.sdcard", "SPIKE 9 - Lazy asset loading", "--system-other",
                       "KIKI_RUNTIME_V99", "Kiki_System_Other", "dynarmic-a99", "kiki-other.dll"):
            for encoding in ("ascii", "utf-16le"):
                with self.subTest(marker=marker, encoding=encoding), self.assertRaises(ValueError):
                    desktop.check_catalog(base + marker.encode(encoding) + b"\0", desktop.APP, full=True)

    def test_full_host_cannot_mask_guest_image(self):
        root = self.desktop_fixture()
        guest = b"\x7fELF\x02\x01\x01" + bytes(11) + b"\xb7\x00"
        write(root / "build/package" / desktop.APP, HOST_CHECK + guest)
        with self.assertRaisesRegex(ValueError, "AArch64 guest image"):
            self.collect()

    def test_reject_unlisted_game_ids(self):
        desktop.check_catalog(b'{"game_id":"STAR_WARS"}', "launch")
        desktop.check_catalog(b'{"game_id":"star_wars"}', "launch")
        for marker in ('"game_id":"OTHER_GAME"', '"game_id":"STAR_WARS_OTHER"', 'dynarmic-a99'):
            for encoding in ("ascii", "utf-16le"):
                with self.assertRaisesRegex(ValueError, "Non-launch Gadget content"):
                    desktop.check_catalog(marker.encode(encoding), "mixed")

    def test_reject_alternate_gadget_inputs(self):
        root = self.desktop_fixture()
        for lite, build in ((False, root / "build/windows"), (True, root / "lite/build/windows")):
            path = build / "CMakeCache.txt"
            old = path.read_text()
            for key in ("KIKI_STERN_CATALOG", "KIKI_GADGET_ADAPTER_DIRS", "KIKI_ROM_SET_CATALOG",
                        "KIKI_CARD_PROVIDER_DIR", "KIKI_ASSETS_DIR", "KIKI_DRIVE_TITLE_CATALOG",
                        "KIKI_IC_CATALOG", "KIKI_RUNTIME_OPTION_CATALOG", "KIKI_STERN_RELEASE_CATALOG"):
                write(path, (old + key + ":FILEPATH=elsewhere\n").encode())
                with self.assertRaisesRegex(ValueError, key):
                    desktop.check_config(build, 16, lite=lite)

    def test_relink_guest_image_spanning_chunks(self):
        import io
        from sources import checked_input_digest
        image = b"\x7fELF\x02\x01\x01" + bytes(11) + b"\xb7\x00"
        with self.assertRaisesRegex(ValueError, "AArch64 guest image"):
            checked_input_digest(io.BytesIO(bytes(1024 * 1024 - 19) + image), "runtime.a")

    def test_reject_zip_in_place_of_lite_executable(self):
        self.desktop_fixture()
        record, _ = self.collect()
        lite = self.out / desktop.LITE_APP
        write_zip(lite, {desktop.LITE_APP: lite.read_bytes()})
        with self.assertRaisesRegex(ValueError, "Application payload mismatch"):
            desktop.check_apps(self.out, record)

    def test_reject_same_app_in_both_editions(self):
        root = self.desktop_fixture()
        write(root / "lite/build/portable" / desktop.LITE_APP, (root / "build/package" / desktop.APP).read_bytes())
        with self.assertRaisesRegex(ValueError, "executables must differ"):
            self.collect()

    def test_reject_preview_updates_in_either_app(self):
        root = self.desktop_fixture()
        for lite in (False, True):
            folder = root / ("lite/build/windows" if lite else "build/windows")
            cache = folder / "CMakeCache.txt"
            original = cache.read_text()
            for flag in ("KIKI_GITHUB_REHEARSAL", "KIKI_PUBLIC_PREVIEW"):
                with self.subTest(lite=lite, flag=flag):
                    cache.write_text(original + f"{flag}:BOOL=ON\n")
                    with self.assertRaisesRegex(ValueError, "configuration"):
                        desktop.check_config(folder, 16, lite=lite)

    def test_reject_wrong_embedded_build_or_private_origin(self):
        root = self.desktop_fixture()
        folder = root / "lite/build/windows"
        with self.assertRaisesRegex(ValueError, "configuration"):
            desktop.check_config(folder, 15, lite=True)
        with (folder / "CMakeCache.txt").open("a") as cache:
            cache.write("KIKI_RUNTIME_FEED:STRING=https://private.invalid/feed.json\n")
        with self.assertRaisesRegex(ValueError, "configuration"):
            desktop.check_config(folder, 16, lite=True)

    def test_signed_runtime_bound_to_same_combined_release(self):
        gadget = self.desktop_fixture()
        record, files = self.collect()

        def binding(asset):
            return {"url": f"https://github.com/Kiki-pinball/kiki/releases/download/v1/{asset.name}",
                    "sha256": candidate.digest(asset), "size": asset.stat().st_size}

        with ZipFile(files[1]) as zipfile:
            rows = zipfile.read("kiki/SHA256SUMS").decode().splitlines()
        entries = [{"name": row[66:], "sha256": row[:64]} for row in rows if row[66:] != "plugin.cfg"]
        payload = {"channel":self.channel, "systems":["spike2"], "components": [{"id": "kiki-gadget", "revision": record["gadget"],
                                   "files": [binding(files[0])]}],
                   "release_version": record["gadget_version"], "summary": "Notes",
                   "machine_package": binding(files[1]),
                   "vpx_package_files": sorted(entries, key=lambda entry: entry["name"])}
        feed = self.out / release.FEED

        def check():
            write(feed, json_bytes({"payload_base64": base64.b64encode(json_bytes(payload)).decode()}))
            release.check_feed(feed, "v1", record, files, "Notes")

        for field,wrong in (("channel","private"),("systems",["spike2","other"])):
            valid=payload[field]
            payload[field]=wrong
            with self.assertRaisesRegex(ValueError,"selected public release"):
                check()
            payload[field]=valid
        check()
        # The signed minimum version and installed-hash list are checked when the caller names them.
        payload["minimum_gadget_version"] = "0.300"
        payload["components"][0]["files"][0]["from_sha256"] = []
        write(feed, json_bytes({"payload_base64": base64.b64encode(json_bytes(payload)).decode()}))
        release.check_feed(feed, "v1", record, files, "Notes", "0.300", [])
        for minimum, accepted in (("0.299", []), ("0.300", ["a" * 64])):
            with self.assertRaisesRegex(ValueError, "selected public release"):
                release.check_feed(feed, "v1", record, files, "Notes", minimum, accepted)
        payload["machine_package"]["sha256"] = "0" * 64
        with self.assertRaisesRegex(ValueError, "Signed asset"):
            check()
        payload["vpx_package_files"].pop()
        with self.assertRaisesRegex(ValueError, "runtime file list"):
            check()

    def dependencies(self, record):
        media = b"FFmpeg"
        modules = dict(sources.DYNARMIC_MODULES)
        archives = {"upstream/dynarmic.tar": sha(b"file")}
        archives.update({f"upstream/dynarmic/{name}.tar": sha(b"file") for name in modules})
        record.update(
            ffmpeg={"version": "8.1.1", "sha256": sha(media)},
            dynarmic={"commit": sources.DYNARMIC_PIN, "submodules": modules, "archives": archives},
            vpx={"commit": "7" * 40, "headers": {n: sha(b"sdk") for n in self.header_files}})
        data = {name: b"file" for name in (
            "REBUILD.md", "relink/WINDOWS_RELINK.md", "build_ffmpeg.sh", "upstream/vpx/LICENSE",
            *archives)}
        data.update({f"upstream/vpx/plugins/plugins/{n}": b"sdk" for n in self.header_files})
        data["versions.json"] = json_bytes(record)
        data["KikiFFmpeg.cmake"] = (f"URL https://ffmpeg.org/releases/ffmpeg-8.1.1.tar.xz\n"
                                    f"URL_HASH SHA256={sha(media)}\n").encode()
        data["KikiDynarmic.cmake"] = (
            'set(DYNARMIC_FRONTENDS "A32" CACHE STRING "" FORCE)\n'
            f'set(KIKI_DYNARMIC_COMMIT {sources.DYNARMIC_PIN})\n').encode()
        data["KikiDynarmicDependency.cmake"] = (
            f'set(KIKI_DYNARMIC_SUBMODULES {" ".join(modules)})\n').encode()
        data["upstream/ffmpeg-8.1.1.tar.xz"] = media
        for key, name in sources.TARGETS.items():
            libraries = ["libavcodec.a", "libavutil.a"]
            if key == "runtime":
                libraries += ["libavformat.a", "libswscale.a", *sorted(sources.CPU_LIBRARIES)]
            prefix = f"relink/{key}/"
            inputs = {lib: f"inputs/{i:04d}-{lib}" for i, lib in enumerate(libraries)}
            data[prefix + "relink.py"] = b"relinker"
            for path in inputs.values():
                data[prefix + path] = b"library"
            data[prefix + "manifest.json"] = json_bytes({
                "format": 1, "target": name, "source_revision": record["home" if key == "runtime" else key],
                "original_dll_sha256": sha(b"linked runtime" if key == "runtime" else self.payload[name]),
                "ffmpeg_archives": {lib: path for lib, path in inputs.items() if lib not in sources.CPU_LIBRARIES},
                "files": {path: sha(b"library") for path in inputs.values()}, "arguments": list(inputs.values())})
        return data

    def test_standalone_pair_and_rebuild_materials(self):
        with patch("os.environ", {**os.environ, "GADGET": "unused"}):
            record, files = self.collect()
        self.assertEqual(record["kind"], "vpx")
        self.assertEqual(set(sources.repositories(record)), {"home", "plugin"})
        self.assertEqual(files[0].name, candidate.package_name(record))
        self.assertIn(self.context["RELEASE_COMMIT"][:12], files[0].name)
        self.assertEqual((record["home"], record["runtime_revision"]), (self.context["RELEASE_COMMIT"], self.runtime))
        self.assertEqual(len(files), 2)
        with ZipFile(files[0]) as archive:
            self.assertIn("kiki/kiki_runtime.dll", archive.namelist())
            self.assertIn("kiki/kiki-plugin.dll", archive.namelist())
            self.assertIn("docs/GETTING_STARTED.md", archive.namelist())
            self.assertNotIn("docs/examples/untracked.txt", archive.namelist())
            self.assertEqual(archive.read("docs/KIKI-SOURCE.txt").decode(),
                             f"repository=https://github.com/Kiki-pinball/kiki.git\ncommit={self.runtime}\n")
        notes = release.release_notes("Notes", record)
        self.assertNotIn("Gadget", notes)
        self.assertEqual(notes.count("](https://github.com/Kiki-pinball/"), 2)
        for legacy in ("runtime", "common", "spike2"):
            with self.assertRaisesRegex(ValueError, "release components"):
                sources.repositories({**record, legacy: record["home"]})
        with self.assertRaisesRegex(ValueError, "provenance"):
            candidate.check_candidate(self.out, "78", self.context["RELEASE_COMMIT"])
        with self.assertRaisesRegex(ValueError, "provenance"):
            candidate.check_candidate(self.out, "77", self.runtime)
        files[0].write_bytes(b"wrong bytes")
        with self.assertRaisesRegex(ValueError, "checksums"):
            candidate.check_candidate(self.out, "77", self.context["RELEASE_COMMIT"])

    def test_the_candidate_names_the_run_that_built_the_runtime(self):
        write(self.sdk / "kiki_runtime.dll", b"linked runtime")
        recorded = {"run": "41", "kiki_runtime.dll": sha(b"linked runtime"), "inputs": {"runtime_revision": self.runtime}}
        write(self.sdk.parent / "runtime-record.json", json_bytes(recorded))
        record, _ = self.collect()
        self.assertEqual(record["runtime_run"], "41")
        self.assertIn("built and tested in release run 41", release.release_notes("Notes", {**record, "ffmpeg": {"version": "8"}}))
        self.assertIn("built and tested in this release run",
                      release.release_notes("Notes", {**record, "runtime_run": "77", "ffmpeg": {"version": "8"}}))
        for change in ({"kiki_runtime.dll": "0" * 64}, {"inputs": {"runtime_revision": "9" * 40}}, {"run": "x"}):
            shutil.rmtree(self.out, ignore_errors=True)
            write(self.sdk.parent / "runtime-record.json", json_bytes({**recorded, **change}))
            with self.subTest(change=change), self.assertRaisesRegex(ValueError, "runtime record"):
                self.collect()

    def test_a_legacy_tag_push_candidate_names_its_runtime_by_home(self):
        # Before runtime revisions the runtime and the SDK named the release commit itself,
        # and the candidate record had no runtime_revision.
        home = self.context["RELEASE_COMMIT"]
        self.legacy_runtime = home
        self.setUp()
        record, _ = self.collect()
        source = self.out / sources.SOURCE
        with ZipFile(source) as archive:
            data = {name: archive.read(name) for name in archive.namelist()}
        versions = json.loads(data["versions.json"])
        del versions["runtime_revision"]
        data["versions.json"] = (json.dumps(versions, indent=2) + "\n").encode()
        source.unlink()
        write_zip(source, data)
        legacy = {k: v for k, v in record.items() if k != "runtime_revision"}
        legacy["sha256"][sources.SOURCE] = candidate.digest(source)
        write(self.out / "candidate.json", json_bytes(legacy))
        checked, _ = candidate.check_candidate(self.out, "77", home, legacy=True)
        self.assertEqual(checked["runtime_revision"], home)
        # Only a verified legacy run gets the default; the rest is compared as before.
        with self.assertRaises(KeyError):
            candidate.check_candidate(self.out, "77", home)
        with self.assertRaisesRegex(ValueError, "provenance"):
            candidate.check_candidate(self.out, "77", "9" * 40, legacy=True)

    def test_reject_local_preview(self):
        self.metadata["local_preview"] = True
        with self.assertRaisesRegex(ValueError, "Runtime identity"):
            self.collect()

    def test_reject_missing_linked_runtime_hash(self):
        del self.metadata["unstripped_sha256"]
        with self.assertRaisesRegex(ValueError, "Runtime identity"):
            self.collect()

    def test_reject_unstripped_player_runtime(self):
        self.metadata["unstripped_sha256"] = sha(self.payload[sources.TARGETS["runtime"]])
        with self.assertRaisesRegex(ValueError, "Runtime identity"):
            self.collect()

    def test_reject_runtime_kit_from_another_link(self):
        self.metadata["unstripped_sha256"] = sha(b"different linked runtime")
        with self.assertRaisesRegex(ValueError, "Mismatched relink material for runtime"):
            self.collect()

    def test_reject_dirty_plugin_with_valid_checksum(self):
        name = sources.TARGETS["plugin"]
        self.payload[name] = self.payload[name].replace(b"dirty=no", b"dirty=yes")
        with self.assertRaisesRegex(ValueError, "clean build"):
            self.collect()

    def test_reject_wrong_runtime_pin(self):
        self.metadata["kiki_revision"] = "9" * 40
        with self.assertRaisesRegex(ValueError, "approved Kiki revision"):
            self.collect()

    def test_reject_sdk_from_another_kiki_revision(self):
        write(self.sdk / "revision.txt", b"9" * 40 + b"\n")
        with self.assertRaisesRegex(ValueError, "Kiki SDK"):
            self.collect()

    def test_reject_preview_sdk(self):
        write(self.sdk / "preview.txt", b"M src/file\n")
        with self.assertRaisesRegex(ValueError, "Kiki SDK"):
            self.collect()

    def test_runtime_identity_names_the_kiki_checkout(self):
        name = sources.TARGETS["runtime"]
        self.payload[name] = self.payload[name].replace(self.runtime.encode(), b"3" * 40)
        with self.assertRaisesRegex(ValueError, "clean build"):
            self.collect()
        # Nor the release commit, when that is not the runtime revision.
        shutil.rmtree(self.out)
        self.payload[name] = self.payload[name].replace(b"3" * 40, self.context["RELEASE_COMMIT"].encode())
        with self.assertRaisesRegex(ValueError, "clean build"):
            self.collect()

    def test_reject_engine_sources_other_than_kiki(self):
        self.metadata["sources"] = {"kiki": self.runtime, "kiki-runtime": "3" * 40}
        with self.assertRaisesRegex(ValueError, "composition revisions"):
            self.collect()

    def test_plugin_must_be_configured_for_this_kiki_revision(self):
        write(self.plugin_cache, f"expected_sdk_revision:STRING={'8' * 40}\n".encode())
        with self.assertRaisesRegex(ValueError, "approved Kiki revision"):
            self.collect()

    def test_matching_graphics_archive(self):
        write(self.config, b"CEF_VERSION=1\n")
        write(self.plugin/"platforms/dependency-archives.json", json.dumps({
            "cef_binary_1_windows64_minimal.tar.bz2": {"url": "example", "sha256": "abc"}
        }).encode())
        script = self.root/"build.sh"
        write(script, b"  cef=cef_binary_1_windows64_minimal\n  cef_url=example\n  cef_sha256=abc\n")
        self.assertEqual(check_launch.check_angle(self.root, self.plugin), [])
        write(script, script.read_bytes().replace(b"abc", b"def"))
        self.assertTrue(check_launch.check_angle(self.root, self.plugin))

    def test_approved_revision_must_be_single_and_exact(self):
        build = self.plugin / "build"
        original = self.plugin_cache.read_bytes()
        self.assertEqual(sources.approved_revision(build), self.runtime)
        for text in (b"", b"expected_sdk_revision:UNINITIALIZED=\n", b"expected_sdk_revision:STRING=main\n",
                     b"expected_sdk_revision:STRING=" + b"1" * 12 + b"\n",
                     b"expected_sdk_revision:STRING=" + b"A" * 40 + b"\n",
                     original + b"expected_sdk_revision:STRING=" + b"1" * 40 + b"\n"):
            write(self.plugin_cache, text)
            with self.subTest(text=text), self.assertRaisesRegex(ValueError, "exactly one approved"):
                sources.approved_revision(build)
        write(self.plugin_cache, b"")
        with self.assertRaisesRegex(ValueError, "exactly one approved"):
            self.collect()

    def test_reject_missing_notice(self):
        self.payload.pop("licenses/DYNARMIC-LICENSE.txt")
        with self.assertRaisesRegex(ValueError, "plugin bundle"):
            self.collect()

    def test_reject_unexpected_player_binary(self):
        self.payload["other.exe"] = b"unrelated"
        with self.assertRaisesRegex(ValueError, "plugin bundle"):
            self.collect()

    def test_reject_altered_sdk(self):
        with self.assertRaisesRegex(ValueError, "staged SDK"):
            self.collect(lambda d: d.update({"upstream/vpx/plugins/plugins/VPXPlugin.h": b"different"}))

    def test_reject_changed_relink_object(self):
        with self.assertRaisesRegex(ValueError, "Corrupt relink input"):
            self.collect(lambda d: d.update({"relink/plugin/inputs/0000-libavcodec.a": b"different"}))

    def test_reject_missing_cpu_source(self):
        with self.assertRaisesRegex(ValueError, "Missing source material"):
            self.collect(lambda d: d.pop("upstream/dynarmic/externals/fmt.tar"))

    def test_reject_mixed_runtime(self):
        self.metadata["frontends"] = "A32,A64"
        with self.assertRaisesRegex(ValueError, "Runtime identity"):
            self.collect()

    def test_reject_different_cpu_revision(self):
        self.metadata["dynarmic_revision"] = "1" * 40
        with self.assertRaisesRegex(ValueError, "Runtime identity"):
            self.collect()

    def test_reject_development_source(self):
        with self.assertRaisesRegex(ValueError, "Unexpected source material"):
            self.collect(lambda d: d.update({"upstream/libwebp-1.6.0.tar.gz": b"WebP"}))

    def test_reject_mixed_notices(self):
        self.payload["licenses/MOPS-COPYING.LIB.txt"] = b"notice"
        with self.assertRaisesRegex(ValueError, "unexpected plugin bundle"):
            self.collect()

    def test_reject_extra_cpu_frontend(self):
        def mixed(data):
            data["KikiDynarmic.cmake"] = data["KikiDynarmic.cmake"].replace(b'"A32"', b'"A32;A64"')
        with self.assertRaisesRegex(ValueError, "Dynarmic inputs differ"):
            self.collect(mixed)

    def test_reject_wrong_engine_recipe(self):
        with self.assertRaisesRegex(ValueError, "Dynarmic inputs differ"):
            self.collect(lambda d: d.update({"KikiDynarmic.cmake": b"wrong pin"}))

    def test_reject_corrupt_cpu_source(self):
        with self.assertRaisesRegex(ValueError, "Dynarmic archive differs"):
            self.collect(lambda d: d.update({"upstream/dynarmic.tar": b"changed"}))

    def test_reject_retired_source(self):
        with self.assertRaisesRegex(ValueError, "Unexpected source material"):
            self.collect(lambda d: d.update({"upstream/unicorn.tar": b"stale"}))

    def test_reject_retired_relink_input(self):
        def stale(data):
            path = "relink/runtime/manifest.json"
            manifest = json.loads(data[path])
            manifest["arguments"].append("inputs/0999-libunicorn.a")
            data[path] = json_bytes(manifest)
        with self.assertRaisesRegex(ValueError, "Retired CPU relink input"):
            self.collect(stale)

    def test_reject_unapproved_platform_inputs(self):
        def mixed(data):
            path = "relink/runtime/manifest.json"
            manifest = json.loads(data[path])
            manifest["arguments"].append("inputs/0999-libkiki_cpu_a64_backend.a")
            data[path] = json_bytes(manifest)
        with self.assertRaisesRegex(ValueError, "Unapproved platform"):
            self.collect(mixed)

    def test_detect_embedded_guest_after_stripping(self):
        prefix = b"MZ" + bytes(52) + b"\x7fELF\x02\x01\x01" + bytes(11)
        with self.assertRaisesRegex(ValueError, "guest image"):
            candidate.check_guest_images(prefix + b"\xb7\x00" + bytes(90), "fixture")
        candidate.check_guest_images(b"AArch64 host optimizations", "fixture")

    def test_reject_unbound_arm32_cpu_library(self):
        def unbind(data):
            path = "relink/runtime/manifest.json"
            manifest = json.loads(data[path])
            manifest["arguments"] = [arg for arg in manifest["arguments"]
                                     if not arg.endswith("-libkiki_cpu_dynarmic.a")]
            data[path] = json_bytes(manifest)
        with self.assertRaisesRegex(ValueError, "unbound runtime CPU library"):
            self.collect(unbind)

    def test_reject_swapped_relink_manifest(self):
        def swap(data):
            path = "relink/plugin/manifest.json"
            manifest = json.loads(data[path])
            manifest["original_dll_sha256"] = "0" * 64
            data[path] = json_bytes(manifest)

        with self.assertRaisesRegex(ValueError, "Mismatched relink"):
            self.collect(swap)

    def test_reject_unlisted_source_material(self):
        with self.assertRaisesRegex(ValueError, "Unexpected source material"):
            self.collect(lambda d: d.update({"private-note.txt": b"unrelated"}))

    def test_require_ffmpeg_source_pin(self):
        with self.assertRaisesRegex(ValueError, "FFmpeg archive"):
            self.collect(lambda d: d.update({"upstream/ffmpeg-8.1.1.tar.xz": b"different"}))


class PromotionTests(unittest.TestCase):
    def test_build_numbers_start_above_the_fixed_floor(self):
        # Public build numbers are the fixed floor plus the run number; no repository setting is read.
        self.assertEqual(desktop.BUILD_FLOOR, 14)
        self.assertEqual(desktop.public_number("1"), 15)
        self.assertEqual(desktop.public_number("19"), 33)
        self.assertLess(desktop.public_number("19"), desktop.public_number("20"))
        self.assertEqual(desktop.public_number("2147483633"), 2**31 - 1)
        for value in ("0", "014", "14.0", "-2", "", "2147483634"):
            with self.assertRaises(ValueError):
                desktop.public_number(value)

    def test_a_release_must_be_newer_than_every_published_version(self):
        # Installed Gadgets take the newest version among the releases, not the newest build number.
        def published(tag, *names, draft=False, prerelease=False):
            return {"tag_name": tag, "draft": draft, "prerelease": prerelease,
                    "assets": [{"name": name} for name in names]}

        def pair(tag, **state):
            return published(tag, desktop.APP, desktop.LITE_APP, **state)

        earlier = [pair("v0.294"), pair("v1.0.0-alpha2"),
                   # Not application releases: no archive of the own tag, a draft, a GitHub pre-release.
                   published("v3.0.0", "kiki-vpx-plugin-windows-mingw-x64-aaaaaaaaaaaa-bbbbbbbbbbbb.zip"),
                   published("v4.0.0", "kiki-v9.0.0-x64.zip", "Kiki-Gadget-Windows-x64-build-18.zip"),
                   published("nightly", "kiki-nightly-x64.zip"), published("v5.0.0+1", "kiki-v5.0.0+1-x64.zip"),
                   pair("v6.0.0", draft=True), pair("v7.0.0", prerelease=True)]
        with patch.object(release, "published_releases", return_value=earlier):
            # "alpha10" and "alpha.3" are below "alpha2": an identifier with a letter is ordered as text.
            for version in ("0.293", "0.294", "1.0.0-alpha1", "1.0.0-alpha2", "1.0.0-alpha10", "1.0.0-alpha.3"):
                with self.assertRaisesRegex(ValueError, "newer"):
                    release.check_channel(dict(kind="combined", gadget_version=version, gadget_build=99))
            for version in ("1.0.0-alpha3", "1.0.0-beta1", "1.0.0", "1.0.1-alpha1"):
                release.check_channel(dict(kind="combined", gadget_version=version, gadget_build=15))
        record = dict(kind="combined", gadget_version="1.0.0", gadget_build=15)
        # One of the two executables is enough: Gadget stops its update check at such a release.
        release.check_channel(record, [published("v0.9", "kiki-lite-v0.9-x64.zip")])
        for tag in ("v1.0.0", "v1.0", "v01.00.0", "v70000.0", "v1.0.1-alpha1", "v2"):
            # Gadget reads these tags although the release tools would not create all of them.
            for name in (desktop.APP, desktop.LITE_APP):
                with self.assertRaisesRegex(ValueError, "newer"):
                    release.check_channel(record, [published(tag, name)])
        self.assertEqual(desktop.asset_names(dict(gadget_version="1.0.0-alpha1", gadget_build=16)),
                         ("kiki-gadget.exe", "kiki-gadget-lite.exe"))
        for record in ({}, {"gadget_version": "v1.0.0", "gadget_build": 15}, {"gadget_version": 1, "gadget_build": 15},
                       {"gadget_version": "1.0.0", "gadget_build": 14}):
            with self.assertRaises(ValueError):
                desktop.asset_names(record)

    def test_launch_requires_both_editions_even_before_first_feed(self):
        for previous in ("", release.FEED):
            with patch.object(release, "gh", return_value=previous):
                with self.assertRaisesRegex(ValueError, "both Gadget editions"):
                    release.check_channel(self.record)

    def setUp(self):
        temp = tempfile.TemporaryDirectory()
        self.addCleanup(temp.cleanup)
        self.folder = Path(temp.name)
        self.record = {"kind": "vpx", "plugin_version": "1.0.0", "abi": candidate.host_abi(), "ffmpeg": {"version": "8.1.1"},
                       **{key: str(i) * 40 for i, key in enumerate(sources.REPOS)}}

    def test_vpx_only_records_stay_releasable_parts(self):
        with self.assertRaisesRegex(ValueError, "Unexpected release components"):
            sources.repositories(dict(self.record, gadget="0" * 40))
        combined = dict(self.record, kind="combined", gadget="0" * 40, gadget_version="1.0.0")
        self.assertIn("gadget", sources.repositories(combined))

    def test_public_access_checks_only_selected_revisions(self):
        responses = [io.BytesIO(json_bytes({"sha": self.record[key]})) for key in sources.REPOS]
        with patch.object(release, "urlopen", side_effect=responses) as get:
            release.verify_public_sources(self.record)
        self.assertEqual(get.call_count, len(sources.REPOS))
        for call, (key, repo) in zip(get.call_args_list, sources.REPOS.items()):
            self.assertEqual(call.args[0], f"https://api.github.com/repos/Kiki-pinball/{repo}/commits/{self.record[key]}")

    def test_public_source_mismatch_is_a_stop(self):
        with patch.object(release, "urlopen", return_value=io.BytesIO(b'{"sha":"wrong"}')):
            with self.assertRaisesRegex(ValueError, "Public source"):
                release.verify_public_sources(self.record)


class LaunchInputTests(unittest.TestCase):
    def test_gadget_catalog_requires_open_launch_images_and_matching_cache(self):
        with tempfile.TemporaryDirectory() as folder:
            base = Path(folder)
            root = base / "src/modules/game_library/stern"
            source = root / "SternGameCodeData.cpp"
            cache = root / "SternGameCodeData.json"
            url = "https://f002.backblazeb2.com/file/gamecode/demo_spike2.Release.8G.sdcard.raw.zip"
            row = ('const SdImageRow kSdImageRows[] = {\n'
                   '    {L"demo", L"1", L"spike2", L"", L"Title", L"", L"' +
                   url + '", 1ULL, "", false, L"8G", L""},\n};\n')
            write(source, row.encode())
            write(cache, json_bytes({url: {}}))
            self.assertEqual([], check_launch.check_gadget_catalog(base))
            # A real locked row: a number in the folder name is not a hardware generation.
            real = ("https://f002.backblazeb2.com/file/gamecode/metallica_spike_252_1.04.0_1782517931772746104/"
                    "metallica_spike-1_04_0.Release.32G.sdcard.raw.zip")
            locked = ('const SdImageRow kSdImageRows[] = {\n'
                      '    {L"metallica_remastered_le", L"1.04.0", L"spike2", L"Pre", L"Metallica Remastered", '
                      'L"METALLICA_REMASTERED_LE/1.04.0", L"' + real + '", 10518131642ULL, '
                      '"c1032edb1561f218abbca83d330a8b955f83faff", false, L"32G", L""},\n};\n')
            write(source, locked.encode())
            write(cache, json_bytes({real: {}}))
            self.assertEqual([], check_launch.check_gadget_catalog(base))
            write(cache, json_bytes({url: {}}))
            for invalid in ('', row.replace('spike2', 'spike9'), row.replace('false', 'true'),
                            row.replace('_spike2.Release', '_spike9.Release'), row.replace('.Release.8G', ''),
                            row.replace('L""},', 'L"mirror"},'), row.replace('},', ', L"package"},')):
                write(source, invalid.encode())
                self.assertTrue(check_launch.check_gadget_catalog(base))
            write(source, row.encode())
            write(cache, json_bytes({url: {}, "obsolete": {}}))
            self.assertTrue(check_launch.check_gadget_catalog(base))

    def test_offline_families_have_an_independent_inventory(self):
        with tempfile.TemporaryDirectory() as folder:
            base = Path(folder)
            resources = base / "src/app/resources"
            achievements = resources / "achievement_library/catalog.json"
            logos = resources / "game_logos/catalog.json"
            ids = sorted(check_launch.GADGET_FAMILIES)
            self.assertEqual(30, len(ids))
            self.assertEqual(ids, sorted(public_inventory.GADGET_FAMILIES))
            games = [{"game_id": name, "achievements": [{"image": {"file": "badge.png"}}]} for name in ids]
            data = {"games": games, "badges": {name + "/badge.png": "" for name in ids}}
            write(achievements, json_bytes(data))
            self.assertTrue(check_launch.check_gadget_resources(base))
            write(logos, json_bytes(games))
            self.assertEqual([], check_launch.check_gadget_resources(base))
            write(logos, json_bytes(games + games[:1]))
            self.assertTrue(check_launch.check_gadget_resources(base))
            write(logos, json_bytes(games))
            data["badges"]["hidden/unknown.png"] = ""
            write(achievements, json_bytes(data))
            self.assertTrue(check_launch.check_gadget_resources(base))
            games[0]["game_id"] = "OTHER"
            write(achievements, json_bytes(data))
            self.assertTrue(check_launch.check_gadget_resources(base))

    def test_new_playfield_versions_reuse_reviewed_service_layouts(self):
        gadget = HOME.parent / "kiki-gadget/src/app/resources/playfield_defaults"
        if not gadget.is_dir():
            self.skipTest("the public Gadget checkout is not beside Kiki")
        foo = json.loads((gadget / "FOO_FIGHTERS_LE/source.json").read_text())
        self.assertEqual("FOO_FIGHTERS_LE/1.06.0", foo["profile_id"])
        for model, switches, drivers in (("KING_KONG_LE", 88, 25),
                                         ("KING_KONG_PRO", 86, 18)):
            with self.subTest(model=model):
                runtime = HOME / "systems/spike2/src/games/spike2" / model
                old = (runtime / "1.01.0/ui_profile_firmware.json").read_bytes()
                new = (runtime / "1.03.0/ui_profile_firmware.json").read_bytes()
                bundle = gadget / model
                self.assertEqual(old, new)
                self.assertEqual(new, (bundle / "layout.json").read_bytes())
                source = json.loads((bundle / "source.json").read_text())
                self.assertEqual(f"{model}/1.03.0", source["profile_id"])
                self.assertEqual("manual", source["device_keys"])
                self.assertIn(model, public_inventory.PLAYFIELD_GAMES)
                layout = json.loads(new)
                inventory = json.loads((bundle / "inventory.json").read_text())
                self.assertEqual(switches, len(inventory["switches"]))
                self.assertEqual(drivers, len(inventory["drivers"]))
                for section in ("lamps", "switches", "drivers"):
                    placed = {key for overlay in layout["overlays"]
                              for key in overlay.get("devices", {}).get(section, {})}
                    reported = {row["id"] for row in inventory[section]}
                    self.assertLessEqual(placed, reported)
                    if section == "lamps":
                        self.assertEqual(placed, reported)
                artwork = source["artwork"]
                self.assertEqual(1, len(artwork))
                image, location = next(iter(artwork.items()))
                self.assertEqual(layout["overlays"][0]["image"], image)
                self.assertEqual("firmware:" + image, location)

    def test_topper_only_folder_does_not_extend_the_playfield_inventory(self):
        with tempfile.TemporaryDirectory() as folder:
            base = Path(folder)
            resources = base / "src/app/resources"
            fields = resources / "playfield_defaults"
            games = [{"game_id": "GAME", "achievements": [{"image": {"file": "badge.png"}}]}]
            write(resources / "achievement_library/catalog.json",
                  json_bytes({"games": games, "badges": {"GAME/badge.png": ""}}))
            write(resources / "game_logos/catalog.json", json_bytes(games))
            source = fields / "GAME" / "source.json"
            write(source, json_bytes({"game_id": "GAME"}))
            scene = fields / "DUNGEONS_AND_DRAGONS_LE/topper-presentation/topper-layout.json"
            layout = b'{"version": 2}\n'
            with patch.multiple(check_launch, GADGET_FAMILIES={"GAME"}, PLAYFIELD_GAMES={"GAME"},
                                DND_TOPPER_SHA256=sha(layout)):
                self.assertEqual([], check_launch.check_gadget_resources(base))
                write(scene, layout.replace(b"\n", b"\r\n"))
                self.assertEqual([], check_launch.check_gadget_resources(base))
                for extra in (scene.with_suffix(".jpg"), scene.parent.parent / "source.json",
                              fields / "OTHER/topper-presentation/topper-layout.json"):
                    write(extra, layout)
                    self.assertTrue(check_launch.check_gadget_resources(base))
                    if extra.is_relative_to(fields / "OTHER"):
                        shutil.rmtree(fields / "OTHER")
                    else:
                        extra.unlink()
                write(scene, b"{}")
                self.assertTrue(check_launch.check_gadget_resources(base))
                write(scene, layout)
                source.unlink()
                self.assertTrue(check_launch.check_gadget_resources(base))

    def test_delivery_needs_matching_graph_platform_and_tests(self):
        with tempfile.TemporaryDirectory() as folder:
            build = Path(folder)
            platform = build / "generated/kiki_platforms.inc"
            write(platform, b'#include "platforms/spike2/api/catalog.inc"\n')
            cache = build / "CMakeCache.txt"
            profiles = [f"GAME_{i}/1.0.0" for i in range(65)]
            write(build / "tools/launch/profiles.txt", "\n".join(profiles).encode())
            manifest = build / "generated/kiki_profile_manifest_ids.inc"
            content = "".join(f'    "{p}",\n' for p in reversed(profiles)).encode()
            write(manifest, content)
            lines = [f"CMAKE_HOME_DIRECTORY:INTERNAL={build / 'src'}",
                     "DYNARMIC_FRONTENDS:STRING=A32", "KIKI_REQUIRE_FULL_RUNTIME:BOOL=ON",
                     "KIKI_ENABLE_DYNARMIC:BOOL=ON", "KIKI_ENABLE_FFMPEG_MEDIA:BOOL=ON",
                     "KIKI_DYNARMIC_REVISION:INTERNAL=" + sources.DYNARMIC_PIN]
            cache.write_text("\n".join(lines))
            tests = [{"name": name} for name in check_launch.REQUIRED_TESTS]
            with patch.object(check_launch.subprocess, "check_output") as inventory:
                inventory.return_value = json.dumps({"tests": tests})
                self.assertEqual([], check_launch.check_build(build))
                for bad in (content.replace(b"GAME_3/", b"GAME_4/"), content.replace(b"GAME_3/", b"EXTRA/"),
                            b"\n".join(content.splitlines()[1:])):
                    write(manifest, bad)
                    self.assertIn("profile", check_launch.check_build(build)[0])
                write(manifest, content)
                cache.write_text("\n".join(lines + ["KIKI_ENABLE_DYNARMIC_OTHER:BOOL=OFF"]))
                self.assertIn("A32", check_launch.check_build(build)[0])
                cache.write_text("\n".join(lines))
                tests[0]["properties"] = [{"name": "DISABLED", "value": True}]
                inventory.return_value = json.dumps({"tests": tests})
                self.assertIn(tests[0]["name"], check_launch.check_build(build)[0])
                inventory.return_value = json.dumps({"tests": tests[1:]})
                self.assertIn(tests[0]["name"], check_launch.check_build(build)[0])
                write(platform, platform.read_bytes() + b'#include "platforms/extra/api/catalog.inc"\n')
                self.assertIn("platform", check_launch.check_build(build)[0])

    @staticmethod
    def stage_sdk(build, sdk, extra=()):
        """Stage the files the consumers bind to, with the rest of the layout and check stage_sdk.py adds."""
        names = [sources.TARGETS["runtime"], *(f"generated/{name}" for name in sources.SDK_GENERATED)]
        for name in names:
            write(sdk / name, (build / name).read_bytes())
        write(sdk / "revision.txt", b"1" * 40 + b"\n")
        for name in ("libkiki_runtime.dll.a", "tests/host_abi.py", "include/kiki/kiki_runtime.h",
                     "include/kiki/kiki_game_formats.h", "include/host_api/tools.hpp", "include/host_api/tools.inc"):
            write(sdk / name, b"staged")
        write(sdk / "cmake/KikiSdk.cmake", (HOME / "runtime/cmake/KikiSdk.cmake").read_bytes())
        for name in extra:
            write(sdk / name, b"extra")
        files = sorted(p.relative_to(sdk).as_posix() for p in sdk.rglob("*") if p.is_file())
        write(sdk / "SHA256SUMS", "".join(f"{sha((sdk / n).read_bytes())}  {n}\n" for n in files).encode())

    @unittest.skipUnless(shutil.which("cmake"), "CMake runs the SDK's own check")
    def test_host_sdk_is_complete_and_bound_to_the_build(self):
        with tempfile.TemporaryDirectory() as folder:
            build, sdk = Path(folder) / "build", Path(folder) / "sdk"
            write(build / "kiki_runtime.dll", b"runtime " + b"a" * 64)
            for name in sources.SDK_GENERATED:
                write(build / "generated" / name, name.encode())
            write(build / "generated/identity.txt", b"kiki_runtime\n" + b"a" * 64 + b"\nA32\n3\n")
            self.stage_sdk(build, sdk, ["ffmpeg/SHA256SUMS"])
            revision = "1" * 40
            self.assertIn("ffmpeg/SHA256SUMS", sources.check_host_sdk(sdk, build, revision))
            with self.assertRaisesRegex(ValueError, "is not the approved"):
                sources.check_host_sdk(sdk, build, "2" * 40)
            write(build / "generated/kiki_host_catalog.h", b"rebuilt")
            with self.assertRaisesRegex(ValueError, "engine build"):
                sources.check_host_sdk(sdk, build, revision)
            write(sdk / "generated/identity.txt", b"changed")
            with self.assertRaisesRegex(ValueError, "changed after staging"):
                sources.check_host_sdk(sdk, build, revision)
            write(sdk / "generated/identity.txt", (build / "generated/identity.txt").read_bytes())
            write(sdk / "stray.txt", b"stray")
            with self.assertRaisesRegex(ValueError, "unrecorded"):
                sources.check_host_sdk(sdk, build, revision)
            for path in sdk.rglob("*"):
                if path.is_file():
                    path.unlink()
            self.stage_sdk(build, sdk, ["preview.txt"])
            with self.assertRaisesRegex(ValueError, "preview"):
                sources.check_host_sdk(sdk, build, revision)
            sums = sdk / "SHA256SUMS"
            write(sums, sums.read_bytes() + f"{'0' * 64}  ../outside\n".encode())
            with self.assertRaisesRegex(ValueError, "invalid inventory"):
                sources.check_host_sdk(sdk, build, revision)

    @unittest.skipUnless(shutil.which("cmake"), "CMake runs the SDK's own check")
    def test_composed_release_requires_both_test_inventories_and_matched_stage(self):
        with tempfile.TemporaryDirectory() as folder:
            root = Path(folder)
            build, sdk, player = root / "build/runtime", root / "build/sdk", root / "player"
            generated = build / "generated"
            profiles = [f"GAME_{i}/1.0" for i in range(5)]
            identity = b"kiki_runtime\n" + b"a"*64 + b"\nA32\n5\n"
            inventory = root / sources.SPIKE2 / "profiles.txt"
            write(inventory, "\n".join(profiles).encode())
            write(generated / "kiki_profile_manifest_ids.inc", "".join(f'"{p}",\n' for p in profiles).encode())
            write(generated / "identity.txt", identity)
            catalog = "".join(f"KIKI_HOST_API int32_t KIKI_HOST_CALL {name}(void);\n"
                              for name in sorted(public_inventory.HOST_EXPORTS))
            write(generated / "kiki_host_catalog.h", catalog.encode())
            pairs = generated / "kiki_profile_pairs.inc"
            write(pairs, "".join(f'    {{"spike2", "{p}"}},\n' for p in profiles).encode())
            write(generated / "kiki_platforms.inc", b'#include "platforms/spike2/api/catalog.inc"\n')
            factory = generated / "factories.inc"
            write(factory, b'{"spike2", &kiki_spike2_factory, 5},\n')
            # The runtime carries its build identity, as the SDK check requires.
            runtime_dll = pe_image(public_inventory.HOST_EXPORTS) + b"a" * 64
            write(build / "kiki_runtime.dll", runtime_dll)
            self.stage_sdk(build, sdk)
            staged = player / "stage/kiki_runtime.dll"
            write(staged, runtime_dll)
            player_cache = f"KIKI_HOST_BUILD_DIR:PATH={sdk}\nexpected_sdk_revision:UNINITIALIZED={'1' * 40}\n"
            write(player / "CMakeCache.txt", player_cache.encode())
            cache = build / "CMakeCache.txt"
            config = "\n".join([f"CMAKE_HOME_DIRECTORY:INTERNAL={root}",
                                "CMAKE_BUILD_TYPE:STRING=Release", "DYNARMIC_FRONTENDS:STRING=A32",
                                "KIKI_ENABLE_FFMPEG_MEDIA:BOOL=ON",
                                "KIKI_DYNARMIC_REVISION:INTERNAL=" + sources.DYNARMIC_PIN,
                                f"KIKI_BUILD_ID:INTERNAL=public-A32-{sources.DYNARMIC_PIN}-gcc-Release"])
            write(cache, config.encode())
            hosts = {"load_plugin", "settings_lifecycle", "game_installation", "rom_set_names",
                     "rom_set_archive", "runtime_abi_load_release"}
            runtime = (check_launch.REQUIRED_TESTS - hosts - {"runtime_state_lifecycle"}) | {"state_lifecycle"}
            def check():
                return check_launch.check_composition(build, sdk, player)

            def has(text):
                findings = check()
                return any(text in finding for finding in findings) or findings

            with patch.object(check_launch, "enabled_tests", side_effect={player: hosts, build: runtime}.__getitem__):
                self.assertEqual([], check())
                hosts.remove("runtime_abi_load_release")
                self.assertIs(has("runtime_abi_load_release"), True)
                hosts.add("runtime_abi_load_release")
                write(staged, b"old")
                self.assertIs(has("staging"), True)
                write(staged, runtime_dll)
                write(player / "CMakeCache.txt", player_cache.replace(str(sdk), str(build)).encode())
                self.assertIs(has("another SDK"), True)
                # A valid SDK staged from another Kiki revision than the one VPX accepted.
                write(player / "CMakeCache.txt", player_cache.replace("1" * 40, "2" * 40).encode())
                self.assertIs(has("is not the approved"), True)
                write(player / "CMakeCache.txt", f"KIKI_HOST_BUILD_DIR:PATH={sdk}".encode())
                self.assertIs(has("no approved Kiki revision"), True)
                write(player / "CMakeCache.txt", player_cache.encode())
                write(build / "kiki_runtime.dll", b"rebuilt")
                self.assertIs(has("SDK does not match"), True)
                write(build / "kiki_runtime.dll", runtime_dll)
                write(inventory, "\n".join(profiles[1:]).encode())
                self.assertIs(has("Profile inventory"), True)
                write(inventory, "\n".join(profiles).encode())
                # A profile pair the approved inventory does not list.
                write(pairs, pairs.read_bytes() + b'    {"spike2", "OTHER_GAME/1.0"},\n')
                self.assertIs(has("profile pairs"), True)
                write(pairs, "".join(f'    {{"spike2", "{p}"}},\n' for p in profiles).encode())
                # An unknown cache key and a wrong CPU frontend, through the public cache guard.
                if shutil.which("cmake"):
                    cache.write_text(config + "\nKIKI_ENABLE_OTHER_SYSTEM:BOOL=OFF")
                    self.assertIs(has("A32 release configuration"), True)
                    cache.write_text(config.replace("DYNARMIC_FRONTENDS:STRING=A32", "DYNARMIC_FRONTENDS:STRING=A99"))
                    self.assertIs(has("A32 release configuration"), True)
                cache.write_text(config)
                write(generated / "identity.txt", identity.replace(b"A32", b"A99"))
                self.assertIs(has("composition"), True)
                # A count that differs from the approved inventory.
                write(generated / "identity.txt", identity.replace(b"\n5\n", b"\n6\n"))
                self.assertIs(has("composition"), True)
                write(generated / "identity.txt", identity)
                # An export outside the reviewed host API, and one missing.
                for other in (pe_image(public_inventory.HOST_EXPORTS | {"kiki_host_other"}),
                              pe_image(public_inventory.HOST_EXPORTS - {"kiki_host_open"}),
                              pe_image(public_inventory.HOST_EXPORTS, unnamed=1)):
                    write(build / "kiki_runtime.dll", other)
                    self.assertIs(has("runtime export"), True)
                write(build / "kiki_runtime.dll", runtime_dll)
                self.assertEqual([], check())
                write(factory, factory.read_bytes() + b'{"extra", &extra, 1},\n')
                self.assertIs(has("composition"), True)

    def test_website_uses_exact_built_catalog(self):
        with tempfile.TemporaryDirectory() as folder:
            page = Path(folder) / "index.html"
            profile = "GAME/1.0"
            row = {"id": profile, "platform": "2", "version": "1.0"}

            def check(rows, platforms=None, example=profile):
                model = dict(library=rows, platforms=platforms or {"2": {}}, labels={"ai": {"profileId": example}})
                page.write_text('<script type="application/json" id="model">' + json.dumps(model) + "</script>",
                                encoding="utf-8")
                return check_launch.check_website(page, {profile})

            self.assertEqual([], check([row]))
            self.assertIn("missing", check([])[0])
            self.assertIn("extra", check([row, dict(row, id="OTHER/1.0")])[0])
            self.assertIn("duplicates", check([row, row])[0])
            self.assertTrue(check([dict(row, version="2.0")]))
            self.assertTrue(check([dict(row, platform="3")]))
            self.assertTrue(check([row], platforms={"2": {}, "3": {}}))
            self.assertTrue(check([row], example="OTHER/1.0"))
            self.assertTrue(check([{}]))
            page.write_text("", encoding="utf-8")
            self.assertTrue(check_launch.check_website(page, {profile}))

    def test_unlinked_implementation_is_still_a_publication_blocker(self):
        # Invented names: an unlisted platform, generation, system and 64-bit guest files.
        paths = ["src/platforms/other/kernel/display.c", "src/kernel/aarch64_guest.c",
                 "src/resources/platforms/other/guest.elf", "src/app/Spike9MenuOptions.h",
                 "src/cpu/a64_backend.cpp", "src/loader/elf64_reader.c", "systems/other/src/adapter.c"]
        self.assertEqual(len(check_launch.check_source_paths("kiki", paths)), len(paths))
        # A generation after a hyphen is still that generation.
        self.assertTrue(check_launch.check_source_paths("runtime", ["src/platforms/spike2-spike9/shared.c"]))
        for path in ("src/development/AdditionalPlatform.h", "tests/development/AdditionalProfiles.h",
                     "development/launch/inputs.txt"):
            self.assertTrue(check_launch.check_source_paths("host", [path]), path)
        self.assertEqual(check_launch.check_source_paths("plugin", [
            "platforms/linux-aarch64/external.sh", "src/platforms/spike/shared.c",
            "src/games/spike2/EXAMPLE/1.0/profile.conf", "platforms/compose.sh"]), [])
        self.assertEqual(check_launch.check_source_paths("kiki", [
            "systems/spike2/src/platforms/spike2/api/catalog.inc", "systems/spike-common/README.md",
            "systems.lock.json"]), [])


    def test_game_ids_are_read_as_json(self):
        accept = (b'{"game_id":"STAR_WARS"}', b'{ "game_id" :\n "star_wars" }', b'{"game_id":"\\u0053TAR_WARS"}')
        for data in accept:
            with self.subTest(data=data):
                self.assertEqual(public_inventory.binary_errors("app", data), [])
        for data in (b'{"game_id" : "OTHER_GAME"}', b'{"game_id":\t"OTHER_GAME"}', b'{"game_id":"\\u004fTHER_GAME"}',
                     b'{"game_id": 7}'):
            with self.subTest(data=data):
                self.assertTrue(public_inventory.binary_errors("app", data))

    def test_escaped_game_id_names_are_decoded(self):
        # Escapes in the property name, in either case, after a stray quote, or also in the value.
        for data in (b'{"game\\u005fid":"OTHER_GAME"}', b'{"GAME\\u005Fid" : "OTHER_GAME"}',
                     b'x"y {"\\u0067ame_id":"OTHER_GAME"}', b'{"game\\u005fid":"\\u004fTHER_GAME"}'):
            with self.subTest(data=data):
                self.assertEqual(public_inventory.binary_errors("app", data), ["Unlisted game id OTHER_GAME in app"])
        self.assertEqual(public_inventory.binary_errors("app", b'{"game\\u005fid":"STAR_WARS"}'), [])
        # An escaped quote inside a longer key or value does not start a key.
        for data in (b'{"note\\"game_id":"OTHER_GAME"}', b'{"a":"x\\\\\\"game_id":"OTHER_GAME"}'):
            with self.subTest(data=data):
                self.assertEqual(public_inventory.game_ids(data), ([], 0))
        self.assertEqual(public_inventory.game_ids(b'{"a":"x\\\\","game_id":"STAR_WARS"}'), (["STAR_WARS"], 0))
        # Other properties, escaped or not, are not game ids.
        self.assertEqual(public_inventory.game_ids(b'{"game\\u005fname":"OTHER_GAME","game_idx":"OTHER_GAME"}'),
                         ([], 0))

    def test_profile_pairs_are_tokenised(self):
        base = '{"spike2", "A/1.0"},\n{"spike2", "B/1.0"},\n'
        self.assertEqual(public_inventory.parse_pairs(base), [("spike2", "A/1.0"), ("spike2", "B/1.0")])
        # Legal C formatting cannot hide an entry.
        for extra in ('{"spike2",\n   "C/1.0"}', '/* c */{"spike2", "C" "/1.0"}', '{ "spike2" , "C/1.0" } // note'):
            with self.subTest(extra=extra):
                self.assertEqual(public_inventory.parse_pairs(base + extra)[-1], ("spike2", "C/1.0"))
        for bad in (base + 'EXTRA_ENTRY', base + '{"spike2"}', base + '{"spike2", "C/1.0"} {"x", "y"}'):
            with self.subTest(bad=bad), self.assertRaises(ValueError):
                public_inventory.parse_pairs(bad)

    def test_host_exports_are_one_set(self):
        # Every edition exports the same 41 functions; prepare is part of the public set.
        self.assertEqual(len(public_inventory.HOST_EXPORTS), 41)
        self.assertIn("kiki_host_prepare", public_inventory.HOST_EXPORTS)
        self.assertTrue(all(name.startswith("kiki_host_") for name in public_inventory.HOST_EXPORTS))

    def test_ordinal_only_exports_are_reported(self):
        self.assertEqual(public_inventory.export_errors(pe_image(public_inventory.HOST_EXPORTS)), [])
        errors = public_inventory.export_errors(pe_image(public_inventory.HOST_EXPORTS, unnamed=1))
        self.assertEqual(errors, [f"Unexpected runtime export #{len(public_inventory.HOST_EXPORTS) + 1}"])

    def test_development_folders_in_any_letter_case(self):
        for path in ("src/Development/Extra.h", "DEVELOPMENT/notes.txt", "src/Platforms/Other/a.c"):
            with self.subTest(path=path):
                self.assertTrue(check_launch.check_source_paths("kiki", [path]))
        self.assertEqual(check_launch.check_source_paths("kiki", ["src/Platforms/Spike2/a.c"]), [])

    def test_launch_inventory_is_the_reviewed_public_set(self):
        home = Path(__file__).resolve().parents[1]
        listed = (home / sources.SPIKE2 / "profiles.txt").read_text(encoding="utf-8").split()
        self.assertEqual(len(listed), len(set(listed)))
        self.assertEqual(set(listed), PUBLIC_PROFILES)
        self.assertEqual(len(PUBLIC_PROFILES), 69)
        root = home / sources.SPIKE2 / "src/games/spike2"
        configs = {path.parent.relative_to(root).as_posix() for path in root.glob("*/*/profile.conf")}
        self.assertEqual(configs, PUBLIC_PROFILES)

    def test_reject_mixed_or_mislabeled_profile(self):
        with tempfile.TemporaryDirectory() as folder:
            runtime = Path(folder)
            path = runtime / "src/games/spike2/EXAMPLE/1.0/profile.conf"
            fields = b"platform=spike2\nprofile_id=EXAMPLE/1.0\nguest_abi=armhf\n"
            write(path, fields)
            self.assertEqual(check_launch.check_catalog(runtime), [])
            write(path, fields + b"guest_abi=other\n")
            self.assertTrue(check_launch.check_catalog(runtime))
            write(path, fields)
            write(runtime / "src/games/other/EXAMPLE/1.0/profile.conf", fields)
            self.assertTrue(check_launch.check_catalog(runtime))

    def test_public_hosts_pin_this_sdk_check(self):
        # The hosts beside this checkout: siblings locally, plugin/ and gadget/ in the release workflow.
        for plugin, gadget in ((HOME/"plugin", HOME/"gadget"), (HOME.parent/"kiki-vpx-plugin", HOME.parent/"kiki-gadget")):
            if plugin.is_dir() and gadget.is_dir():
                issues = check_launch.check_host_headers(HOME/"runtime", plugin, gadget)
                self.assertEqual(issues, [])
                return
        self.skipTest("the public hosts are not checked out beside Kiki")

    def test_hosts_require_the_generated_sdk(self):
        with tempfile.TemporaryDirectory() as folder:
            base = Path(folder)
            runtime, plugin, gadget = base/"runtime", base/"plugin", base/"gadget"
            write(runtime/"src/host_api/generate_catalog.py", b"fixture")
            write(runtime/"cmake/KikiSdk.cmake", b"checker\r\n")
            recipe=b'kiki_host_catalog.h set(sdk_check "${sdk_root}/cmake/KikiSdk.cmake") include("${sdk_check}")'
            write(plugin/"cmake/Host.cmake", recipe)
            write(gadget/"src/modules/runtime/engine/Engine.cmake", recipe)
            for folder in (plugin/"cmake", gadget/"src/modules/runtime/engine"):
                write(folder/"KikiSdk.sha256", (sha(b"checker\n") + "\n").encode())
            self.assertEqual(check_launch.check_host_headers(runtime, plugin, gadget), [])
            # A checker change without the hosts' pinned digests does not pass.
            write(runtime/"cmake/KikiSdk.cmake", b"changed checker\n")
            self.assertTrue(check_launch.check_host_headers(runtime, plugin, gadget))
            write(runtime/"cmake/KikiSdk.cmake", b"checker\n")
            for stale in (plugin/"src/system/kiki_system_module.h",
                          gadget/"src/runtime_abi/kiki/kiki_host_catalog.h"):
                write(stale,b"old")
                self.assertTrue(check_launch.check_host_headers(runtime,plugin,gadget))
                stale.unlink()
            write(plugin/"cmake/Host.cmake",b"kiki_host_catalog.h")
            self.assertTrue(check_launch.check_host_headers(runtime, plugin, gadget))
            # A host that kept its own copy of the SDK check instead of the SDK's.
            write(plugin/"cmake/Host.cmake",b'kiki_host_catalog.h include(cmake/KikiSdk.cmake)')
            self.assertTrue(check_launch.check_host_headers(runtime, plugin, gadget))


class InitialLaunchTests(unittest.TestCase):
    def inspect(self, *, parent="", extra="", url="git@github.com:Kiki-pinball/kiki.git"):
        repo = Path(__file__).resolve().parents[1]
        identity = "Kiki Project <anon@localhost> 1000000000 +0000"
        revision = "1" * 40
        responses = {"rev-parse": revision, "branch": "main", "status": "", "remote": url,
                     "cat-file": f"tree {'0' * 40}\n{parent}author {identity}\ncommitter {identity}\n\nmessage",
                     "ls-remote": f"{revision}\trefs/heads/main\n{extra}"}

        def git(path, *args):
            return str(repo) if "--show-toplevel" in args else responses[args[0]]

        with patch.object(check_launch, "git", side_effect=git):
            return check_launch.inspect(repo, "kiki")[1]

    def test_only_matching_root_and_origin_pass(self):
        self.assertEqual(self.inspect(), [])
        with self.assertRaisesRegex(ValueError, "unexpected origin"):
            self.inspect(url="https://example.invalid/Kiki.git")

    def test_hidden_ancestry_and_unreviewed_refs_are_flagged(self):
        issues = self.inspect(parent=f"parent {'2' * 40}\n", extra=f"{'3' * 40}\trefs/heads/another")
        self.assertTrue(any("ancestry" in issue for issue in issues))
        self.assertTrue(any("refs/heads/another" in issue for issue in issues))


class ReviewedRevisionTests(unittest.TestCase):
    PIN = "1" * 40

    def reviewed(self, *, head=PIN, status="", shallow="false", roots="r" * 40,
                 identity="Kiki Project <anon@localhost>", url="https://github.com/Kiki-pinball/kiki.git"):
        repo = Path(__file__).resolve().parents[1]
        stamp = f"{identity} 1000000000 +0000"

        def git(path, *args):
            if args[:2] == ("rev-parse", "--show-toplevel"):
                return str(repo)
            if args[:2] == ("rev-parse", "--is-shallow-repository"):
                return shallow
            if args[0] == "rev-list":
                self.assertEqual(args[-1], self.PIN)
                return roots
            return {"rev-parse": head, "remote": url, "status": status,
                    "cat-file": f"tree {'0' * 40}\nauthor {stamp}\ncommitter {stamp}\n\nmessage"}[args[0]]

        with patch.object(check_launch, "git", side_effect=git):
            return check_launch.reviewed(repo, "kiki", self.PIN)

    def test_clean_pinned_descendant_of_the_reviewed_root_passes(self):
        self.assertEqual(self.reviewed(), [])

    def test_project_name_alone_does_not_qualify_either_root_identity(self):
        self.assertEqual(self.reviewed(identity="Kiki Project <other@example.invalid>"),
                         ["unexpected root author", "unexpected root committer"])

    def test_pin_origin_cleanliness_and_history_are_enforced(self):
        with self.assertRaisesRegex(ValueError, "unexpected origin"):
            self.reviewed(url="https://example.invalid/kiki.git")
        for options, reason in ((dict(head="2" * 40), "reviewed pin"), (dict(status="?? extra"), "clean"),
                                (dict(shallow="true"), "incomplete"),
                                (dict(roots=f"{'r' * 40}\n{'s' * 40}"), "one root"),
                                (dict(identity="Someone <someone@example.invalid>"), "root author")):
            with self.subTest(reason=reason):
                self.assertTrue(any(reason in issue for issue in self.reviewed(**options)))

    def test_reviewed_mode_needs_one_full_pin_per_checkout(self):
        keys = ("home", "plugin", "gadget")
        pins = [f"{key}={'a' * 40}" for key in keys]
        self.assertEqual(check_launch.parse_pins(pins), dict.fromkeys(keys, "a" * 40))
        for bad in (pins[:-1], pins + pins[:1], pins[:-1] + ["gadget=" + "a" * 12],
                    pins[:-1] + ["other=" + "a" * 40], pins[:-1] + ["gadget=main"],
                    pins + ["runtime=" + "a" * 40]):
            with self.assertRaisesRegex(ValueError, "one full revision"):
                check_launch.parse_pins(bad)

    def test_publication_snapshot_check_is_unchanged_by_reviewed_mode(self):
        with patch.object(check_launch, "inspect", return_value=(self.PIN, [])) as original, \
                patch.object(check_launch, "reviewed", return_value=[]) as later, \
                patch.object(check_launch, "check_inputs", return_value=[]), \
                patch.object(check_launch.release_lock, "load", return_value={"repositories": {
                    "kiki-vpx-plugin": self.PIN, "kiki-gadget": self.PIN}}) as lock, \
                contextlib.redirect_stdout(io.StringIO()):
            self.assertEqual(check_launch.check(Path("home")), [])
            self.assertEqual((original.call_count, later.call_count), (3, 0))
            original.reset_mock()
            pins = dict.fromkeys(("home", "plugin", "gadget"), self.PIN)
            self.assertEqual(check_launch.check(Path("home"), pins), [])
            self.assertEqual((original.call_count, later.call_count), (0, 3))
            self.assertEqual(lock.call_args.args, (Path("home/release.lock.json"),))
            # Kiki's release lock names the host commits; the plugin no longer pins Kiki.
            for host in ("kiki-vpx-plugin", "kiki-gadget"):
                lock.return_value = {"repositories": {"kiki-vpx-plugin": self.PIN, "kiki-gadget": self.PIN,
                                                      host: "2" * 40}}
                self.assertIn("release.lock.json", check_launch.check(Path("home"), pins)[0])
            lock.side_effect = ValueError("unexpected lock fields")
            self.assertIn("Invalid release lock", check_launch.check(Path("home"), pins)[0])


class ToolchainTests(unittest.TestCase):
    HOME = Path(__file__).resolve().parents[1]

    def test_ci_installs_exact_signed_ucrt64_packages(self):
        script = (self.HOME / "tools/msys2_toolchain.sh").read_text(encoding="utf-8")
        self.assertIn("REPO=https://repo.msys2.org/mingw/ucrt64\n", script)
        self.assertIn("packages=(gcc-16.1.0-7 gcc-libs-16.1.0-7 ninja-1.13.2-1 cmake-4.5.1-3 "
                      "python-3.14.11-1 nasm-3.02-1)", script)
        self.assertIn("python-cryptography) packages+=(python-cryptography-51.0.1-1)", script)
        self.assertIn("ccache) packages+=(ccache-4.14.4-1)", script)
        for required in ("--proto '=https'", "--proto-redir '=https'",
                         'if ! pacman -Uw --noconfirm "${options[@]}" "${files[@]}"; then',
                         '\npacman -U --noconfirm "${options[@]}" "${files[@]}"\n',
                         'pacman-key --verify "$store/$2.sig" "$store/$2" &&\n',
                         'pacman -Qp "$store/$2"',
                         # Without it pacman-key refuses to verify anything.
                         "grep -qx 'lock-never' \"$keyring\" || echo lock-never >> \"$keyring\"\n"):
            self.assertIn(required, script)
        for rolling in ("pacman -S", "-Sy", "http://"):
            self.assertNotIn(rolling, script)
        # A package file kept from an earlier run is used only after the same signature check as a
        # download: the check that fills the install list is the last thing before each entry.
        loop = script[script.index('for package in "${packages[@]}"; do\n  file='):script.index("# Drop package files")]
        self.assertEqual(loop.count('files+=("$store/$file")'), 1)
        self.assertEqual(script.count('files+=('), 1)
        # Either the kept file is genuine, or a fresh download is, before the file is listed.
        self.assertIn('|| ! genuine "$package" "$file"; then\n    download "$file"\n'
                      '    genuine "$package" "$file" || {', loop)
        self.assertLess(loop.index('genuine "$package" "$file" || {'), loop.index('files+=("$store/$file")'))
        self.assertIn('store="$work"\n', script)
        self.assertIn('if [[ -n "${KIKI_TOOLCHAIN_PACKAGES:-}" ]]; then\n', script)

    def test_release_workflow_uses_only_the_pinned_toolchain(self):
        workflows = self.HOME / ".github/workflows"
        workflow = (workflows / "windows-build.yml").read_text(encoding="utf-8")
        workflow += (workflows / "release.yml").read_text(encoding="utf-8")
        self.assertIn("install: git curl tar bzip2 make perl\n", workflow)
        self.assertIn("run: bash tools/msys2_toolchain.sh\n", workflow)
        self.assertNotIn("mingw-w64-ucrt-x86_64", workflow)
        self.assertNotIn("PRIVATE_BUILD_OFFSET", workflow)
        self.assertLess(workflow.index("msys2_toolchain.sh"), workflow.index("Build and test the matched plugin"))
