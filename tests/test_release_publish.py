"""Offline tests of the tag-triggered public release: tag rule, inputs, signer hand-off, feed and publishing."""
import base64
import contextlib
import hashlib
import io
import json
import os
from pathlib import Path
import shutil
import subprocess
import sys
import tarfile
import tempfile
import unittest
from unittest.mock import patch
from zipfile import ZipFile

sys.path.insert(0, str(Path(__file__).resolve().parents[1] / "tools"))
import release
from candidate import package_name
from desktop import APP, APP_NOTICE
from sources import SOURCE

PLUGIN, GADGET, HOME, RUNTIME = "2" * 40, "4" * 40, "1" * 40, "6" * 40
TAG = "v0.294"
WINDOWS_RUNTIME = f"kiki-runtime-{TAG}-windows-x64.zip"


def sha(data):
    return hashlib.sha256(data).hexdigest()


def gadget_tree(root, version="0.294", notes=None):
    (root / "release-notes").mkdir(parents=True)
    (root / "VERSION").write_text(version + "\n")
    notes = notes if notes is not None else {"version": version, "plain": ["First line.", "Second line."]}
    (root / release.NOTES).write_text(json.dumps({"gadget": notes}))
    return root


class TagAndInputs(unittest.TestCase):
    LOCK = {"minimum_gadget_version": "0.290"}

    def test_tag_is_v_and_the_gadget_version(self):
        self.assertEqual(release.tag_for("0.294"), "v0.294")
        self.assertEqual(release.tag_for("1.2.3"), "v1.2.3")
        self.assertEqual(release.tag_for("1.0.0-alpha1"), "v1.0.0-alpha1")
        self.assertEqual(release.tag_for("1.0.0-rc.1"), "v1.0.0-rc.1")
        self.assertEqual(release.tag_for("1.0.0-x-y.0.7z"), "v1.0.0-x-y.0.7z")
        for bad in ("", ".1", "1.", "1..2", "v1", "01.2", " 1.2", None, "1", "1-alpha1", "1.2.3.4.5", "1.0.0-",
                    "1.0.0-alpha..1", "1.0.0-01", "1.0.0-alpha.01", "1.0.0-alpha_1", "1.0.0+build", "1.0.0-alpha+build", "65536.0",
                    "1.0.65536-rc1", "1." + "9" * 20, "1.0.0-\u0661",
                    "1.0.0-" + "a" * 27):
            with self.subTest(bad=bad), self.assertRaises(ValueError):
                release.tag_for(bad)
        self.assertEqual(release.tag_for("1.0.0-" + "a" * 26), "v1.0.0-" + "a" * 26)
        self.assertEqual(release.tag_for("65535.0.0.65535-99999999"), "v65535.0.0.65535-99999999")

    def test_versions_sort_as_semantic_versions(self):
        ordered = ["0.294", "1.0.0-0", "1.0.0-2", "1.0.0-10", "1.0.0-10.a", "1.0.0-a", "1.0.0-alpha",
                   "1.0.0-alpha.1", "1.0.0-alpha.beta", "1.0.0-alpha1", "1.0.0-alpha10", "1.0.0-alpha2",
                   "1.0.0-beta1", "1.0.0-rc1", "1.0.0", "1.0.1-alpha1", "1.0.1", "1.1", "2.0"]
        key = release.release_lock.version_key
        for lower, higher in zip(ordered, ordered[1:]):
            with self.subTest(lower=lower, higher=higher):
                self.assertLess(key(lower), key(higher))
        self.assertEqual(sorted(reversed(ordered), key=key), ordered)
        self.assertEqual(key("1.0"), key("1.0.0.0"))
        self.assertEqual(key("1.0-rc1"), key("1.0.0-rc1"))
        self.assertLess(key("1.0.0-Z"), key("1.0.0-a"))

    def test_inputs_come_from_the_locked_gadget(self):
        with tempfile.TemporaryDirectory() as temp:
            gadget = gadget_tree(Path(temp))
            inputs = release.release_inputs(gadget, TAG, self.LOCK)
        self.assertEqual(inputs, {"tag": TAG, "gadget_version": "0.294", "summary": "First line. Second line.",
                                  "minimum_gadget_version": "0.290"})

    def test_inputs_reject_a_mismatch_before_building(self):
        cases = {
            "other tag": (dict(), "v0.299", self.LOCK, "push v0.294"),
            "release tag for a pre-release": (dict(version="0.294-rc1"), TAG, self.LOCK, "push v0.294-rc1"),
            "minimum above its pre-release": (dict(version="0.294-rc1", notes={"version": "0.294-rc1",
                                                                               "plain": ["x"]}),
                                              "v0.294-rc1", {"minimum_gadget_version": "0.294"}, "newer than"),
            "unprefixed tag": (dict(), "0.294", self.LOCK, "push v0.294"),
            "notes for another version": (dict(notes={"version": "0.293", "plain": ["x"]}), TAG, self.LOCK, "describes"),
            "no plain notes": (dict(notes={"version": "0.294", "plain": []}), TAG, self.LOCK, "plain"),
            "blank line": (dict(notes={"version": "0.294", "plain": [" "]}), TAG, self.LOCK, "plain"),
            "long summary": (dict(notes={"version": "0.294", "plain": ["x" * 2001]}), TAG, self.LOCK, "limit"),
            "future minimum": (dict(), TAG, {"minimum_gadget_version": "0.295"}, "newer"),
        }
        for case, (tree, tag, lock, message) in cases.items():
            with self.subTest(case), tempfile.TemporaryDirectory() as temp:
                gadget = gadget_tree(Path(temp), **tree)
                with self.assertRaisesRegex(ValueError, message):
                    release.release_inputs(gadget, tag, lock)


@unittest.skipUnless(shutil.which("git"), "requires git")
class TagOnMain(unittest.TestCase):
    def git(self, repo, *args):
        return subprocess.run(["git", "-C", repo, "-c", "user.name=Test", "-c", "user.email=test@example.invalid",
                               *args], check=True, capture_output=True, text=True).stdout.strip()

    def setUp(self):
        temp = tempfile.TemporaryDirectory()
        self.addCleanup(temp.cleanup)
        root = Path(temp.name)
        self.origin, self.clone = root / "origin", root / "clone"
        self.git(root, "init", "-q", "-b", "main", str(self.origin))
        for name in ("one", "two"):
            (self.origin / name).write_text(name)
            self.git(self.origin, "add", name)
            self.git(self.origin, "commit", "-qm", name)
        self.git(self.origin, "checkout", "-qb", "side")
        (self.origin / "side").write_text("side")
        self.git(self.origin, "add", "side")
        self.git(self.origin, "commit", "-qm", "side")
        self.side = self.git(self.origin, "rev-parse", "HEAD")
        self.git(self.origin, "checkout", "-q", "main")
        self.main = self.git(self.origin, "rev-parse", "HEAD")
        self.git(self.origin, "tag", "-a", "-m", "release", TAG, self.main)
        self.git(self.origin, "tag", "v9.9", self.side)
        self.git(root, "clone", "-q", "--no-checkout", str(self.origin), str(self.clone))

    def at(self, revision):
        self.git(self.clone, "checkout", "-q", "--detach", revision)

    def test_tag_on_main_at_head_passes(self):
        self.at(self.main)
        self.assertEqual(release.check_tag_commit(TAG, self.clone), self.main)

    def test_tag_off_main_is_refused(self):
        self.at(self.side)
        with self.assertRaisesRegex(ValueError, "not on main"):
            release.check_tag_commit("v9.9", self.clone)

    def test_tag_elsewhere_or_missing_is_refused(self):
        self.at(self.side)
        with self.assertRaisesRegex(ValueError, "built commit"):
            release.check_tag_commit(TAG, self.clone)
        with self.assertRaisesRegex(ValueError, "built commit"):
            release.check_tag_commit("v0.1", self.clone)


@unittest.skipUnless(shutil.which("git"), "requires git")
class Signer(unittest.TestCase):
    def test_signer_is_exactly_the_reported_publisher(self):
        with tempfile.TemporaryDirectory() as temp:
            folder = Path(temp)
            (folder / release.PUBLISHER).write_bytes(b"signer")
            self.assertEqual(release.load_signer(folder, sha(b"signer")), folder / release.PUBLISHER)
            with self.assertRaisesRegex(ValueError, "signer job"):
                release.load_signer(folder, "0" * 64)
            (folder / "release-inputs.json").write_text("{}")
            with self.assertRaisesRegex(ValueError, "signer job"):
                release.load_signer(folder, sha(b"signer"))

    def test_public_key_comes_from_the_locked_gadget_source(self):
        with tempfile.TemporaryDirectory() as temp:
            gadget = Path(temp) / "gadget"
            (gadget / "src/modules/updates/security").mkdir(parents=True)
            (gadget / release.KEY_TEXT).write_text("0a0b\n0c\n")
            run = lambda *a: subprocess.run(["git", "-C", gadget, "-c", "user.name=T", "-c", "user.email=t@example.invalid",
                                             *a], check=True, capture_output=True, text=True).stdout.strip()
            run("init", "-q")
            run("add", ".")
            run("commit", "-qm", "key")
            head = run("rev-parse", "HEAD")
            out = Path(temp) / "public.bcrypt"
            release.public_key(gadget, {"repositories": {"kiki-gadget": head}}, out)
            self.assertEqual(out.read_bytes(), b"\x0a\x0b\x0c")
            with self.assertRaisesRegex(ValueError, "locked revision"):
                release.public_key(gadget, {"repositories": {"kiki-gadget": "0" * 40}}, out)
            (gadget / release.KEY_TEXT).write_text("not hex")
            with self.assertRaisesRegex(ValueError, "hexadecimal"):
                release.public_key(gadget, {"repositories": {"kiki-gadget": head}}, out)

    def test_host_abi_is_read_from_the_generator(self):
        self.assertEqual(release.host_abi(), 4)
        with tempfile.TemporaryDirectory() as temp:
            generator = Path(temp) / "runtime/src/host_api/generate_catalog.py"
            generator.parent.mkdir(parents=True)
            for text in ('X = {}', '"ABI": 0', '"ABI": 3, "ABI": 4'):
                generator.write_text(text)
                with self.subTest(text=text), self.assertRaisesRegex(ValueError, "host ABI"):
                    release.host_abi(Path(temp))

    def test_signing_runs_without_tokens(self):
        environment = {"SystemRoot": "C:\\Windows", "TEMP": "t", "GH_TOKEN": "secret", "GITHUB_TOKEN": "secret",
                       "ACTIONS_RUNTIME_TOKEN": "secret", "SIGNING_KEY": "secret", "PATH": "p"}
        with patch.dict(os.environ, environment, clear=True):
            kept = {name.upper(): value for name, value in release.minimal_environment().items()}
            self.assertEqual(kept, {"SYSTEMROOT": "C:\\Windows", "TEMP": "t"})


def published(tag, assets, draft=False, prerelease=False, number=1):
    return {"id": number, "tag_name": tag, "draft": draft, "prerelease": prerelease, "body": "",
            "assets": [{"id": number * 100 + i, "name": name, "digest": value}
                       for i, (name, value) in enumerate(assets.items())]}


class AcceptedHashes(unittest.TestCase):
    def test_first_release_accepts_nothing(self):
        self.assertEqual(release.accepted_hashes(TAG, []), [])
        # Its own draft from an earlier attempt does not count.
        self.assertEqual(release.accepted_hashes(TAG, [published(TAG, {APP: "sha256:" + "a" * 64}, draft=True)]), [])

    def test_every_earlier_published_gadget_is_accepted(self):
        releases = [
            published("v0.292", {APP: "sha256:" + "b" * 64, "other.zip": "sha256:" + "c" * 64}, number=1),
            published("v0.299", {APP: "sha256:" + "a" * 64}, number=2),
            published("v0.291", {APP: "sha256:" + "a" * 64}, number=3),
            published("v0.290", {"plugin-only.zip": "sha256:" + "d" * 64}, number=4),
            published("v0.295", {APP: "sha256:" + "e" * 64}, draft=True, number=5),
            published("v0.296", {APP: "sha256:" + "f" * 64}, prerelease=True, number=6),
            published(TAG, {APP: "sha256:" + "9" * 64}, number=7),
        ]
        self.assertEqual(release.accepted_hashes(TAG, releases), ["a" * 64, "b" * 64])

    def test_gadget_release_without_its_exe_is_a_stop(self):
        lacking = published("v0.292", {"kiki-v0.292-x64.zip": "sha256:" + "b" * 64})
        with self.assertRaisesRegex(ValueError, "without kiki-gadget.exe"):
            release.accepted_hashes(TAG, [lacking])

    def test_only_an_archive_of_the_own_tag_makes_a_gadget_release(self):
        other = published("v0.292", {"kiki-v9.0.0-x64.zip": "sha256:" + "b" * 64})
        self.assertEqual(release.accepted_hashes(TAG, [other]), [])
        legacy = published("v0.292", {"kiki-v0.292-x64.zip": "sha256:" + "b" * 64})
        with self.assertRaisesRegex(ValueError, "without kiki-gadget.exe"):
            release.accepted_hashes(TAG, [legacy])

    def test_missing_digest_is_a_stop(self):
        for value in (None, "", "md5:00", "sha256:" + "A" * 64):
            with self.subTest(value=value), self.assertRaisesRegex(ValueError, "No SHA-256"):
                release.accepted_hashes(TAG, [published("v0.1", {APP: value})])


class Candidate:
    """A combined candidate folder with the asset names check_candidate returns."""

    def __init__(self, root):
        self.folder = root / "candidate"
        self.folder.mkdir()
        self.record = {"kind": "combined", "home": HOME, "runtime_revision": RUNTIME, "plugin": PLUGIN,
                       "gadget": GADGET, "run": "77",
                       "plugin_version": "1.0.0", "abi": 3, "gadget_version": "0.294", "gadget_build": 40,
                       "ffmpeg": {"version": "8.1.1"}}
        package = self.folder / package_name(self.record)
        with ZipFile(package, "w") as archive:
            for file in ("plugin.cfg", "kiki_runtime.dll", "libEGL.dll", "libGLESv2.dll", "kiki-plugin.dll",
                         "licenses/ANGLE-LICENSE.txt", "runtime-source.json"):
                archive.writestr("kiki/" + file, file.encode())
            archive.writestr("kiki/SHA256SUMS", f"{'1' * 64}  kiki-plugin.dll\n{'2' * 64}  plugin.cfg\n"
                                                f"{'3' * 64}  kiki_runtime.dll\n")
        self.files = [self.folder / APP, package, self.folder / APP_NOTICE, self.folder / SOURCE]
        self.public_assets = {APP, package.name, release.FEED, WINDOWS_RUNTIME}
        for path in self.files:
            if not path.exists():
                path.write_bytes(path.name.encode())
        (self.folder / "candidate.json").write_text(json.dumps(self.record))


class FakeGitHub:
    """Release state behind gh and the REST calls release.py makes."""

    def __init__(self, releases=(), tag_commit=HOME, on_main=True):
        self.releases = [json.loads(json.dumps(r)) for r in releases]
        self.tag_commit, self.on_main = tag_commit, on_main
        self.calls = []
        self.next_id = 500
        self.latest = None
        self.promotions = []
        # What GitHub has done but does not show yet: new drafts in the list, a new draft
        # to gh's own lookup, new assets in the next read of a release, a first latest release.
        self.unlisted, self.unfound, self.unseen, self.latest_pending = set(), set(), {}, False
        self.latest_stale = False

    def by_tag(self, tag):
        return [r for r in self.releases if r["tag_name"] == tag][-1]

    def gh(self, *args):
        self.calls.append(args[:3])
        if args[:2] == ("release", "create"):
            self.next_id += 1
            self.unlisted.add(self.next_id)
            self.unfound.add(self.next_id)
            self.releases.append({"id": self.next_id, "tag_name": args[2], "draft": True, "prerelease": False,
                                  "body": args[args.index("--notes") + 1], "assets": []})
        elif args[:3] == ("api", "-X", "PATCH"):
            target = next(r for r in self.releases if args[3].endswith(f"/releases/{r['id']}"))
            fields = dict(a.split("=", 1) for a in args[4:] if "=" in a)
            # As GitHub does: an update that leaves the tag out renames the release.
            target["tag_name"] = fields.get("tag_name", f"untagged-{target['id']}")
            if "body" in fields:
                target["body"] = fields["body"]
            if fields.get("draft") == "false":
                self.promotions.append((target["tag_name"], fields["make_latest"]))
                target["draft"] = False
                self.latest_pending = self.latest_stale = self.latest is None
                self.latest = target if fields.get("make_latest") == "true" else self.latest
            return json.dumps(target)
        elif args[:3] == ("api", "-X", "DELETE"):
            for r in self.releases:
                r["assets"] = [a for a in r["assets"] if not args[3].endswith(f"/assets/{a['id']}")]
        elif args[:2] == ("release", "upload"):
            target = self.by_tag(args[2])
            if target["id"] in self.unfound:
                self.unfound.discard(target["id"])
                raise subprocess.CalledProcessError(1, "gh release upload", stderr="release not found")
            self.unseen[target["id"]] = json.loads(json.dumps(target))
            for path in map(Path, args[3:args.index("--repo")]):
                target["assets"] = [a for a in target["assets"] if a["name"] != path.name]
                self.next_id += 1
                target["assets"].append({"id": self.next_id, "name": path.name,
                                         "digest": "sha256:" + sha(path.read_bytes())})
        else:
            raise AssertionError(f"Unexpected gh call {args}")
        return ""

    def api(self, path):
        self.calls.append(("api", path))
        if path == f"git/ref/tags/{TAG}":
            return {"ref": f"refs/tags/{TAG}", "object": {"type": "tag", "sha": "a" * 40}}
        if path == "git/tags/" + "a" * 40:
            return {"object": {"type": "commit", "sha": self.tag_commit}}
        if path.startswith("compare/"):
            return {"status": "ahead" if self.on_main else "diverged"}
        if path == "releases/latest":
            if self.latest_pending:
                self.latest_pending = False
                raise subprocess.CalledProcessError(1, "gh api releases/latest", stderr="gh: Not Found (HTTP 404)")
            if self.latest_stale:
                # The right release, but a view from before its last asset arrived.
                self.latest_stale = False
                return dict(self.latest, assets=self.latest["assets"][:-1])
            return self.latest
        number = int(path.rsplit("/", 1)[1])
        return self.unseen.pop(number, None) or next(r for r in self.releases if r["id"] == number)

    def list(self):
        # As GitHub does: the first list after a draft is created does not show it yet.
        hidden, self.unlisted = self.unlisted, set()
        return json.loads(json.dumps([r for r in self.releases if r["id"] not in hidden]))


class Publish(unittest.TestCase):
    def setUp(self):
        temp = tempfile.TemporaryDirectory()
        self.addCleanup(temp.cleanup)
        self.root = Path(temp.name)
        self.candidate = Candidate(self.root)
        self.signer = self.root / "signer"
        self.signer.mkdir()
        (self.signer / release.PUBLISHER).write_bytes(b"publisher")
        self.gadget = gadget_tree(self.root / "gadget", notes={"version": "0.294", "plain": ["Summary"]})
        self.lock = {"edition": "public", "minimum_gadget_version": "0.290",
                     "repositories": {"kiki-vpx-plugin": PLUGIN, "kiki-gadget": GADGET}}
        self.work = self.root / "work"
        self.signed = []
        self.environments = []

    def publisher(self, command, check, env):
        """Stand-in for KikiUpdatePublisher.exe: writes the feed the arguments describe."""
        self.assertTrue(check)
        self.environments.append(env)
        if command[1] == "verify":
            self.assertEqual(command[2:], [str(self.work / release.PUBLIC_KEY), str(self.work / release.FEED)])
            return
        options, accepted = {}, []
        items = iter(command[2:])
        for option in items:
            value = next(items)
            if option == "--accept":
                accepted.append(value)
            else:
                options[option] = value
        self.signed.append(options)
        payload_file = Path(options["--payload"])
        package = Path(options["--machine-package"])
        metadata = json.loads(Path(options["--package-metadata"]).read_text())
        payload = {"release_version": options["--version"], "summary": options["--summary"],
                   "components": [{"id": "kiki-gadget", "revision": options["--revision"],
                                   "files": [{"name": APP, "url": options["--url"], "size": payload_file.stat().st_size,
                                              "sha256": sha(payload_file.read_bytes()), "from_sha256": accepted}]}],
                   "machine_package": {"url": options["--machine-package-url"], "size": package.stat().st_size,
                                       "sha256": sha(package.read_bytes())}, **metadata}
        Path(options["--out"]).write_text(json.dumps({"payload_base64": base64.b64encode(
            json.dumps(payload).encode()).decode()}))

    def run_publish(self, github, *, signer_sha=None, sign=None, between=None, private=False, sources=None):
        # private: what GitHub answers in prepare and again in finish.
        answers = private if isinstance(private, list) else [private, private]
        args = type("Args", (), dict(tag=TAG, run=77, home=HOME, candidate=self.candidate.folder,
                                     candidate_sha256=sha((self.candidate.folder / "candidate.json").read_bytes()),
                                     signed_sha256=json.dumps({name: "1" * 64 for name in release.authenticode.FILES}),
                                     signer=self.signer, signer_sha256=signer_sha or sha(b"publisher"),
                                     gadget=self.gadget, work=self.work, key=self.root / "private.bcrypt"))
        self.work.mkdir(exist_ok=True)

        def key(gadget, lock, output):
            output.write_bytes(b"public")
            return output

        def runtime(repo, commit):
            self.assertEqual((repo, commit), (release.HOME, HOME))
            return RUNTIME

        with patch.object(release.release_lock, "load", return_value=self.lock), \
                patch.object(release, "check_candidate", return_value=(self.candidate.record, self.candidate.files)), \
                patch.object(release.runtime_revision, "revision", side_effect=runtime), \
                patch.object(release, "public_key", side_effect=key), \
                patch.object(release, "gh", side_effect=github.gh), patch.object(release, "api", side_effect=github.api), \
                patch.object(release, "published_releases", side_effect=github.list), \
                patch.object(release, "repository_is_private", side_effect=list(answers)), \
                patch.object(release, "verify_public_sources", side_effect=sources) as public_sources, \
                patch.object(release.subprocess, "run", side_effect=sign or self.publisher), \
                patch.object(release.time, "sleep"), \
                contextlib.redirect_stdout(io.StringIO()):
            release.prepare(args)
            # Public sources are required exactly when the release itself is public.
            self.assertEqual(public_sources.call_count, 0 if answers[0] else 1)
            token_calls = len(github.calls)
            release.sign(args)
            # Signing talks to nobody.
            self.assertEqual(len(github.calls), token_calls)
            if between:
                between()
            release.finish(args)
            # Asked again at promotion: the repository may have become public meanwhile.
            self.assertEqual(public_sources.call_count, [not answer for answer in answers].count(True))

    def assets(self, github):
        return {a["name"] for a in github.by_tag(TAG)["assets"]}

    def test_native_lite_archives_are_individually_verified_and_published(self):
        env = {"LITE_DIRECTORY": str(self.root)}
        extra = set()
        for target, ext in (("linux-x64", "tar.gz"), ("macos-x64", "zip"), ("macos-arm64", "zip")):
            key = "LITE_" + target.upper().replace("-", "_")
            name = f"kiki-gadget-lite-{target}.{ext}"
            path = self.root / target / name
            path.parent.mkdir()
            suffix = "so" if target.startswith("linux") else "dylib"
            root = f"kiki-gadget-lite-{target}/"
            files = ["kiki-gadget-lite", "BUILD.txt", "kiki/plugin.cfg", "kiki/SHA256SUMS",
                     f"kiki/kiki_runtime.{suffix}", f"kiki/kiki-plugin.{suffix}", "kiki/assets/kikicontroller.vbs"]
            if suffix == "so":
                files.extend(["kiki/licenses/notice.txt", "kiki/runtime-source.json"])
                with tarfile.open(path, "w:gz") as archive:
                    for file in files:
                        entry = tarfile.TarInfo(root + file)
                        entry.size = len(file)
                        archive.addfile(entry, io.BytesIO(file.encode()))
            else:
                files.extend(["notices/notice.txt", "kiki/libEGL.dylib", "kiki/libGLESv2.dylib"])
                with ZipFile(path, "w") as archive:
                    for file in files:
                        archive.writestr(root + file, file.encode())
            extra.update([name, f"kiki-vpx-plugin-{TAG}-{target}.{ext}", f"kiki-runtime-{TAG}-{target}.{ext}"])
            env.update({key: "true", key + "_SHA256": sha(path.read_bytes())})
        github = FakeGitHub()
        with patch.dict(os.environ, env):
            self.run_publish(github)
        final = github.by_tag(TAG)
        self.assertEqual({a["name"] for a in final["assets"]},
                         self.candidate.public_assets | extra)
        for name in extra | {WINDOWS_RUNTIME}:
            self.assertIn(f"/releases/download/{TAG}/{name}", final["body"])
        with ZipFile(self.work / WINDOWS_RUNTIME) as runtime:
            self.assertEqual(set(runtime.namelist()), {"kiki/kiki_runtime.dll", "kiki/libEGL.dll",
                             "kiki/libGLESv2.dll", "BUILD.txt", "kiki/runtime-source.json",
                             "kiki/licenses/ANGLE-LICENSE.txt"})
            self.assertEqual(runtime.read("kiki/kiki_runtime.dll"), b"kiki_runtime.dll")
            self.assertIn(RUNTIME.encode(), runtime.read("BUILD.txt"))
        for target, (_, ext) in release.lite_assets.TARGETS.items():
            suffix = "so" if target.startswith("linux") else "dylib"
            def contents(component):
                path = self.work / f"kiki-{component}-{TAG}-{target}.{ext}"
                return {name: stream.read() for name, stream in release.component_assets.members(path)}

            runtime, plugin = contents("runtime"), contents("vpx-plugin")
            library = f"kiki/kiki_runtime.{suffix}"
            self.assertEqual(runtime[library], plugin[library])
            self.assertIn("kiki/assets/kikicontroller.vbs", plugin)
            self.assertIn(f"kiki/kiki-plugin.{suffix}", plugin)
            self.assertFalse(any("plugin" in file for file in runtime))
            self.assertFalse(any("gadget" in file for file in plugin))
            if suffix == "dylib":
                self.assertIn("kiki/libEGL.dylib", runtime)
                self.assertIn("notices/notice.txt", runtime)
                self.assertIn(f"Public 0.294 {target}", runtime["BUILD.txt"].decode().splitlines())
            else:
                self.assertIn("kiki/licenses/notice.txt", runtime)
                self.assertIn("kiki/runtime-source.json", runtime)
                with tarfile.open(self.work / f"kiki-runtime-{TAG}-{target}.tar.gz") as archive:
                    self.assertTrue(archive.getmember(library).mode & 0o111)

        plugins, gadgets, runtimes, sources = final["body"].split("<details>")
        self.assertTrue(plugins.startswith("### VPX plugin"))
        self.assertNotIn("Gadget", plugins)
        self.assertIn("The runtime is included.", plugins)
        self.assertIn("We're looking for Linux and macOS testers.", plugins)
        self.assertIn("<summary>Gadget (optional)</summary>", gadgets)
        self.assertIn("<summary>Standalone runtime for other hosts</summary>", runtimes)
        self.assertIn("<summary>Source, licenses and updates</summary>", sources)
        for target, (label, ext) in {"windows-x64": ("Windows x64", "zip"), **release.lite_assets.TARGETS}.items():
            app = release.APP if target == "windows-x64" else release.lite_assets.name(target)
            for section, name in ((plugins, f"kiki-vpx-plugin-{TAG}-{target}.{ext}"),
                                  (gadgets, app), (runtimes, f"kiki-runtime-{TAG}-{target}.{ext}")):
                self.assertIn(f"[{label}]({release.asset_url(TAG, name)})", section)
                self.assertEqual(final["body"].count(release.asset_url(TAG, name)), 1)
        self.assertNotIn("experimental", final["body"].lower())
        self.assertIn("not notarized", final["body"])

    def test_native_plugin_matches_vpx_key_and_file_with_either_line_ending(self):
        check = release.lite_assets.check_plugin
        for target in release.lite_assets.TARGETS:
            folder = self.root / target
            folder.mkdir()
            player = "kiki-plugin.so" if target == "linux-x64" else "kiki-plugin.dylib"
            key = target.replace("-", ".")
            cfg = folder / "plugin.cfg"
            for ending in ("\r\n", "\n"):
                raw = f'[libraries]{ending}{key} = "{player}"{ending}'.encode()
                cfg.write_bytes(raw)
                with self.assertRaisesRegex(ValueError, "Expected"):
                    check(target, folder)
                (folder / player).touch()
                check(target, folder)
                self.assertEqual(cfg.read_bytes(), raw)
                for wrong in (raw.replace(b"kiki-plugin", b"plugin-kiki"),
                              raw.replace(key.encode(), b"other.arch")):
                    cfg.write_bytes(wrong)
                    with self.assertRaisesRegex(ValueError, "Expected"):
                        check(target, folder)
                (folder / player).unlink()

    def test_mac_notice_is_only_shown_for_a_mac_download(self):
        notes = release.lite_assets.notes
        self.assertEqual(notes("owner/project", TAG, {}), "")
        linux = {"Linux x64": Path("linux.tar.gz")}
        linux_notes = notes("owner/project", TAG, linux)
        self.assertIn("### Gadget for Linux", linux_notes)
        self.assertNotIn("macOS", linux_notes)
        for mac in ("macOS Intel", "macOS Apple Silicon"):
            mac_notes = notes("owner/project", TAG, {mac: Path("mac.zip")})
            self.assertIn("### Gadget for macOS", mac_notes)
            self.assertNotIn("Linux", mac_notes)
            self.assertIn("not notarized", mac_notes)

    def test_enabled_lite_target_requires_its_exact_archive_and_digest(self):
        env = {"LITE_DIRECTORY": str(self.root), "LITE_MACOS_X64": "true"}
        with patch.dict(os.environ, env):
            with self.assertRaisesRegex(ValueError, "Inconsistent release job"):
                release.lite_assets.downloads()
            os.environ["LITE_MACOS_X64_SHA256"] = sha(b"expected")
            with self.assertRaisesRegex(ValueError, "Invalid Lite archive"):
                release.lite_assets.downloads()
            path = self.root / "macos-x64" / "kiki-gadget-lite-macos-x64.zip"
            path.parent.mkdir()
            path.write_bytes(b"wrong")
            with self.assertRaisesRegex(ValueError, "digest mismatch"):
                release.lite_assets.downloads()
            path.write_bytes(b"expected")
            self.assertEqual(release.lite_assets.downloads(), {"macOS Intel": path})

    def test_waits_until_github_lists_the_new_draft(self):
        github = FakeGitHub()
        with patch.object(release, "gh", side_effect=github.gh), patch.object(release.time, "sleep") as sleep, \
                patch.object(release, "published_releases", side_effect=github.list):
            draft = release.prepare_draft(TAG, "notes", github.list())
            self.assertEqual((draft["tag_name"], draft["draft"]), (TAG, True))
            # One list missed the draft; the next one, a moment later, had it.
            self.assertEqual([call.args[0] for call in sleep.call_args_list], [0, 1])
            with patch.object(release, "published_releases", return_value=[]), \
                    self.assertRaisesRegex(ValueError, "No draft for v0.294 after creating it"):
                release.prepare_draft("v0.294", "notes", [])

    def test_first_release_is_promoted_once_while_github_catches_up(self):
        github = FakeGitHub()
        self.run_publish(github)
        # The draft, the uploads, the assets and the first latest release each needed another look.
        self.assertFalse(github.unlisted or github.unfound or github.unseen or github.latest_pending
                         or github.latest_stale)
        self.assertEqual(github.promotions, [("developer-files", "false"), (TAG, "true")])
        self.assertIs(github.latest, github.by_tag(TAG))

    def test_latest_that_never_names_the_release_fails_after_the_one_promotion(self):
        github = FakeGitHub()

        def other(path):
            return {"id": 1, "draft": False} if path == "releases/latest" else FakeGitHub.api(github, path)

        with patch.object(github, "api", side_effect=other), self.assertRaisesRegex(ValueError, "Latest does not match"):
            self.run_publish(github)
        self.assertEqual(github.promotions, [("developer-files", "false"), (TAG, "true")])

    def test_only_a_read_that_is_early_is_asked_again(self):
        denied = subprocess.CalledProcessError(1, "gh", stderr="gh: Resource not accessible (HTTP 403)")
        with patch.object(release.time, "sleep") as sleep:
            with self.assertRaises(subprocess.CalledProcessError):
                release.wait_for(lambda: (_ for _ in ()).throw(denied), "never")
            self.assertEqual(sleep.call_count, 1)
            # A failed upload that was not a lookup miss may have written: it is not repeated.
            with patch.object(release, "gh", side_effect=denied) as gh, self.assertRaises(subprocess.CalledProcessError):
                release.upload(TAG, Path("feed.json"))
            self.assertEqual(gh.call_count, 1)
            missing = subprocess.CalledProcessError(1, "gh", stderr="release not found")
            with patch.object(release, "gh", side_effect=[missing, ""]) as gh:
                release.upload(TAG, Path("feed.json"))
            self.assertEqual(gh.call_count, 2)

    def test_an_older_view_of_the_release_is_not_an_answer(self):
        files = [self.root / "a.bin"]
        files[0].write_bytes(b"a")
        asset = {"name": "a.bin", "digest": "sha256:" + sha(b"a")}
        good = {"id": 9, "tag_name": TAG, "prerelease": False, "draft": False, "assets": [asset]}
        views = [None, dict(good, draft=True), dict(good, assets=[]), dict(good, id=8), good]
        with patch.object(release.time, "sleep"):
            self.assertIs(release.settled(iter(views).__next__, 9, files, TAG, False, "never"), good)
            with self.assertRaisesRegex(ValueError, "never"):
                release.settled(lambda: dict(good, draft=True), 9, files, TAG, False, "never")

    def test_every_update_names_the_tag(self):
        github = FakeGitHub()
        self.run_publish(github)
        patches = [c for c in github.calls if c[:3] == ("api", "-X", "PATCH")]
        self.assertTrue(patches)
        with patch.object(release, "gh", return_value=json.dumps({"id": 7, "tag_name": "untagged-1"})) as gh, \
                self.assertRaisesRegex(ValueError, "no longer the release"):
            release.update_release(7, TAG, "-F", "draft=false")
        self.assertIn(f"tag_name={TAG}", gh.call_args.args)

    def test_private_repository_rehearses_without_public_sources(self):
        github = FakeGitHub()
        self.run_publish(github, private=True)
        self.assertIs(github.latest, github.by_tag(TAG))

    def test_repository_made_public_before_promotion_needs_public_sources(self):
        github = FakeGitHub()
        with self.assertRaisesRegex(ValueError, "Public source"):
            self.run_publish(github, private=[True, False], sources=ValueError("Public source"))
        self.assertTrue(github.by_tag(TAG)["draft"])
        self.assertIsNone(github.latest)

    def test_only_a_private_repository_skips_the_public_source_check(self):
        for answer, private in (('{"private": true}', True), ('{"private": false}', False),
                                ('{"private": "true"}', False), ('{"private": null}', False)):
            with self.subTest(answer=answer), patch.object(release, "gh", return_value=answer) as gh:
                self.assertIs(release.repository_is_private(), private)
                gh.assert_called_once_with("api", "repos/Kiki-pinball/kiki")

    def test_first_release_publishes_with_an_empty_accept_list(self):
        github = FakeGitHub()
        self.run_publish(github)
        self.assertFalse(github.by_tag(TAG)["draft"])
        self.assertIs(github.latest, github.by_tag(TAG))
        self.assertEqual(self.assets(github), self.candidate.public_assets)
        options, = self.signed
        self.assertEqual(options["--url"], f"https://github.com/{release.REPO}/releases/download/{TAG}/{APP}")
        self.assertEqual(options["--private"], str(self.root / "private.bcrypt"))
        self.assertNotIn("--accept", options)
        for env in self.environments:
            self.assertFalse({"GH_TOKEN", "GITHUB_TOKEN"} & set(env))
        metadata = release.package_metadata(self.candidate.record, self.candidate.folder, "0.290")
        self.assertEqual(metadata["vpx_package_files"], [{"name": "kiki-plugin.dll", "sha256": "1" * 64},
                                                         {"name": "kiki_runtime.dll", "sha256": "3" * 64}])
        # The feed upload precedes promotion, which is addressed by release ID.
        writes = [c for c in github.calls if c[0] == "release" or c[:3] == ("api", "-X", "PATCH")]
        # The first upload is tried again: gh does not find a new draft at once.
        create, upload, publish = ("release", "create"), ("release", "upload"), ("api", "-X")
        self.assertEqual([c[:2] for c in writes], [
            create, upload, upload, upload,  # Player draft, binaries and compatibility feed
            create, upload, upload, publish,  # Developer files
            publish])
        # The tag and main are checked before the draft and again before promotion.
        tag_checks = [i for i, c in enumerate(github.calls) if c == ("api", f"git/ref/tags/{TAG}")]
        self.assertEqual(len(tag_checks), 4)
        self.assertLess(tag_checks[0], github.calls.index(("release", "create", TAG)))
        # Again after the binary upload, before signing.
        self.assertGreater(tag_checks[1], github.calls.index(("release", "upload", TAG)))
        self.assertLess(tag_checks[1], len(github.calls) - 3)

    def test_developer_files_are_versioned_and_the_legacy_feed_is_identical(self):
        github = FakeGitHub()
        self.run_publish(github)
        developer = github.by_tag("developer-files")
        self.assertFalse(developer["draft"])
        self.assertIs(github.latest, github.by_tag(TAG))
        assets = {a["name"]: a["digest"] for a in developer["assets"]}
        self.assertEqual(assets, {
            f"kiki-developer-sources-{TAG}.zip": "sha256:" + sha((self.candidate.folder / SOURCE).read_bytes()),
            f"kiki-stable-feed-{TAG}.json": "sha256:" + sha((self.work / release.FEED).read_bytes())})
        self.assertEqual(next(a["digest"] for a in github.latest["assets"] if a["name"] == release.FEED),
                         assets[f"kiki-stable-feed-{TAG}.json"])
        self.assertNotIn(SOURCE, self.assets(github))
        self.assertNotIn(APP_NOTICE, self.assets(github))

    def test_developer_archive_retains_earlier_versions(self):
        older = {"kiki-stable-feed-v0.1.json": "sha256:" + "a" * 64,
                 "kiki-developer-sources-v0.1.zip": "sha256:" + "b" * 64}
        github = FakeGitHub([published("developer-files", older)])
        self.run_publish(github)
        self.assertNotIn(("release", "create", "developer-files"), github.calls)
        assets = {a["name"]: a["digest"] for a in github.by_tag("developer-files")["assets"]}
        self.assertTrue(older.items() <= assets.items())
        self.assertEqual(len(assets), 4)

    def test_incomplete_developer_upload_leaves_player_release_in_draft(self):
        github = FakeGitHub()
        original = github.gh

        def incomplete(*args):
            result = original(*args)
            if args[:3] == ("release", "upload", "developer-files"):
                github.by_tag("developer-files")["assets"].pop()
            return result

        github.gh = incomplete
        with self.assertRaisesRegex(ValueError, "mismatched developer files"):
            self.run_publish(github)
        self.assertTrue(github.by_tag(TAG)["draft"])
        self.assertIsNone(github.latest)

    def test_later_release_accepts_earlier_gadgets(self):
        earlier = published("v0.293", {APP: "sha256:" + "a" * 64,
                                       "kiki-v0.293-x64.zip": "sha256:" + "b" * 64}, number=9)
        github = FakeGitHub([earlier])
        self.run_publish(github)
        self.assertFalse(github.by_tag(TAG)["draft"])
        feed = json.loads(base64.b64decode(json.loads((self.work / release.FEED).read_text())["payload_base64"]))
        self.assertEqual(feed["components"][0]["files"][0]["from_sha256"], ["a" * 64])
        self.assertEqual(self.signed[0]["--summary"], "Summary")

    def test_older_version_cannot_overtake(self):
        newer = published("v0.295", {APP: "sha256:" + "a" * 64,
                                     "kiki-v0.295-x64.zip": "sha256:" + "b" * 64}, number=9)
        github = FakeGitHub([newer])
        with self.assertRaisesRegex(ValueError, "newer than every stable"):
            self.run_publish(github)
        self.assertFalse([c for c in github.calls if c[0] == "release"])

    def test_rerun_reuses_the_draft_and_replaces_its_assets(self):
        stale = published(TAG, {APP: "sha256:" + "0" * 64, "leftover.bin": "sha256:" + "0" * 64}, draft=True, number=3)
        github = FakeGitHub([stale])
        self.run_publish(github)
        self.assertEqual(len([r for r in github.releases if r["tag_name"] == TAG]), 1)
        self.assertEqual(self.assets(github), self.candidate.public_assets)
        self.assertNotIn(("release", "create", TAG), github.calls)
        self.assertFalse(github.by_tag(TAG)["draft"])

    def test_published_release_is_never_replaced(self):
        github = FakeGitHub([published(TAG, {APP: "sha256:" + "0" * 64}, number=3)])
        with self.assertRaisesRegex(ValueError, "already published"):
            self.run_publish(github)
        self.assertFalse([c for c in github.calls if c[0] == "release"])

    def test_runtime_of_another_revision_is_refused_before_any_upload(self):
        # The tagged commit's own history names the runtime revision, whatever the build job recorded.
        github = FakeGitHub()
        self.candidate.record["runtime_revision"] = "9" * 40
        with self.assertRaisesRegex(ValueError, "runtime revision"):
            self.run_publish(github)
        self.assertEqual(github.calls, [])

    def test_moved_tag_is_refused_before_any_upload(self):
        for github in (FakeGitHub(tag_commit="9" * 40), FakeGitHub(on_main=False)):
            with self.assertRaisesRegex(ValueError, "no longer"):
                self.run_publish(github)
            self.assertFalse([c for c in github.calls if c[0] == "release"])
            shutil.rmtree(self.work)

    def test_tag_moved_during_upload_fails_before_signing(self):
        github = FakeGitHub()
        original = github.gh

        def moving(*args):
            result = original(*args)
            if args[:2] == ("release", "upload"):
                github.tag_commit = "9" * 40
            return result

        github.gh = moving
        with self.assertRaisesRegex(ValueError, "no longer points"):
            self.run_publish(github)
        self.assertEqual(self.signed, [])
        self.assertTrue(github.by_tag(TAG)["draft"])

    def test_tag_moved_after_signing_never_publishes(self):
        github = FakeGitHub()

        def move():
            github.tag_commit = "9" * 40

        with self.assertRaisesRegex(ValueError, "no longer points"):
            self.run_publish(github, between=move)
        self.assertTrue(github.by_tag(TAG)["draft"])
        self.assertIsNone(github.latest)

    def test_bad_feed_never_publishes(self):
        github = FakeGitHub()

        def forged(command, check, env):
            self.publisher(command, check, env)
            if command[1] == "app":
                feed = self.work / release.FEED
                payload = json.loads(base64.b64decode(json.loads(feed.read_text())["payload_base64"]))
                payload["minimum_gadget_version"] = "0.1"
                feed.write_text(json.dumps({"payload_base64": base64.b64encode(json.dumps(payload).encode()).decode()}))

        with self.assertRaisesRegex(ValueError, "selected public release"):
            self.run_publish(github, sign=forged)
        self.assertTrue(github.by_tag(TAG)["draft"])
        self.assertNotIn(release.FEED, self.assets(github))

    def test_failed_signature_check_never_publishes(self):
        github = FakeGitHub()

        def rejecting(command, check, env):
            if command[1] == "verify":
                raise subprocess.CalledProcessError(1, command)
            self.publisher(command, check, env)

        with self.assertRaises(subprocess.CalledProcessError):
            self.run_publish(github, sign=rejecting)
        self.assertTrue(github.by_tag(TAG)["draft"])
        self.assertNotIn(release.FEED, self.assets(github))

    def test_code_signing_preflight_refuses_moved_and_published_tags(self):
        github = FakeGitHub(tag_commit="0" * 40)
        with patch.object(release, "api", side_effect=github.api), \
                patch.object(release, "published_releases", side_effect=github.list):
            with self.assertRaisesRegex(ValueError, "no longer points"):
                release.check_signing(TAG, HOME)
            github.tag_commit = HOME
            release.check_signing(TAG, HOME)
            github.releases.append(dict(id=1, tag_name=TAG, draft=False))
            with self.assertRaisesRegex(ValueError, "already published"):
                release.check_signing(TAG, HOME)

    def test_rehearsal_marker_blocks_even_a_matching_candidate_before_upload(self):
        self.candidate.record["rehearsal"] = True
        github = FakeGitHub()
        with self.assertRaisesRegex(ValueError, "rehearsal cannot be published"):
            self.run_publish(github)
        self.assertEqual(github.calls, [])
        self.assertEqual(self.signed, [])

    def test_inputs_must_match_the_build_jobs(self):
        with self.assertRaisesRegex(ValueError, "signer job"):
            self.run_publish(FakeGitHub(), signer_sha="0" * 64)
        shutil.rmtree(self.work)
        self.lock["repositories"]["kiki-gadget"] = "5" * 40
        with self.assertRaisesRegex(ValueError, "release.lock.json"):
            self.run_publish(FakeGitHub())

    def test_feed_arguments(self):
        record = self.candidate.record
        inputs = {"tag": TAG, "summary": "Summary"}
        command = release.feed_arguments(Path("pub.exe"), Path("key"), self.candidate.folder, record,
                                         inputs, ["a" * 64, "b" * 64], Path("meta.json"), Path("feed.json"))
        base = f"https://github.com/{release.REPO}/releases/download/{TAG}/"
        self.assertEqual(command, [
            "pub.exe", "app", "--private", "key", "--version", "0.294", "--revision", GADGET,
            "--payload", str(self.candidate.folder / APP), "--url", base + APP,
            "--machine-package", str(self.candidate.folder / package_name(record)),
            "--machine-package-url", base + package_name(record),
            "--package-metadata", "meta.json", "--summary", "Summary",
            "--accept", "a" * 64, "--accept", "b" * 64, "--out", "feed.json"])
        first = release.feed_arguments(Path("pub.exe"), Path("key"), self.candidate.folder, record,
                                       inputs, [], Path("meta.json"), Path("feed.json"))
        self.assertNotIn("--accept", first)


class Drafts(unittest.TestCase):
    def test_release_state(self):
        self.assertIsNone(release.release_for(TAG, [published("v0.1", {})]))
        draft = published(TAG, {}, draft=True)
        self.assertEqual(release.release_for(TAG, [draft]), draft)
        with self.assertRaisesRegex(ValueError, "already published"):
            release.release_for(TAG, [draft, published(TAG, {}, number=2)])
        with self.assertRaisesRegex(ValueError, "Several drafts"):
            release.release_for(TAG, [draft, published(TAG, {}, draft=True, number=2)])

    def test_verify_reads_a_tag_push_run_of_the_old_workflow(self):
        run = {"path": ".github/workflows/release.yml", "event": "push", "head_branch": TAG,
               "conclusion": "success", "repository": {"full_name": release.REPO}, "head_sha": HOME}
        with patch.object(release, "api", return_value=run):
            self.assertEqual(release.check_run(77), (HOME, True))
        for change in (dict(head_branch="main"), dict(conclusion="failure")):
            with patch.object(release, "api", return_value={**run, **change}), self.assertRaises(ValueError):
                release.check_run(77)

    def test_verify_reads_the_gate_record_of_a_run_on_main(self):
        run = {"path": ".github/workflows/release.yml", "event": "workflow_dispatch", "head_branch": "main",
               "display_title": "Release " + TAG, "conclusion": "success",
               "repository": {"full_name": release.REPO}, "head_sha": "9" * 40}
        gate = {"tag": TAG, "commit": HOME}

        def download(*args):
            # gh run download RUN --repo REPO --name release-gate --dir DIR
            self.assertEqual(args[:2], ("run", "download"))
            self.assertEqual(args[args.index("--name") + 1], release.GATE)
            Path(args[args.index("--dir") + 1], "gate.json").write_text(json.dumps(gate))

        # The commit comes from the run's gate record, never from the head of main or today's tag.
        with patch.object(release, "api", return_value=run), patch.object(release, "gh", side_effect=download):
            self.assertEqual(release.check_run(77), (HOME, False))
        for change, record in ((dict(event="push"), gate), (dict(head_branch=TAG), gate),
                               (dict(conclusion="failure"), gate), (dict(path=".github/workflows/tag.yml"), gate),
                               (dict(display_title="Release v0.1"), gate), ({}, {"tag": TAG, "commit": "main"}),
                               ({}, {"tag": "main", "commit": HOME})):
            gate = record
            with patch.object(release, "api", return_value={**run, **change}), \
                    patch.object(release, "gh", side_effect=download), self.assertRaises(ValueError):
                release.check_run(77)


if __name__ == "__main__":
    unittest.main()
