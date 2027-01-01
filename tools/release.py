"""Publish the public release that a pushed v* tag starts. CI only, see tools/RELEASE.md.

Pushing the tag starts the release workflow on main with the tag as its input.
That workflow runs these steps:

    candidate job:  python -B tools/release.py check-tag --tag TAG --gadget gadget
    signer job:     python -B tools/release.py host-abi
    publish job:    python -B tools/release.py prepare --tag TAG --run RUN --home SHA --work DIR \
                        --candidate candidate --candidate-sha256 SHA256 --signed-sha256 JSON \
                        --signer signer --signer-sha256 SHA256 --gadget gadget
                    python -B tools/release.py sign --work DIR --key PRIVATE.bcrypt
                    python -B tools/release.py finish --work DIR

The signer job builds KikiUpdatePublisher.exe alone from the locked Gadget source
and has no secrets. In the publish job only prepare and finish hold the GitHub
token and only sign holds the signing key; sign runs the publisher with an empty
environment. A release never becomes latest without its verified feed, and a
published release is never replaced.

To inspect the candidate of a finished run without uploading anything:

    python -B tools/release.py verify --run RUN
"""
import argparse
import base64
import hashlib
import json
import os
from pathlib import Path
import re
import shutil
import subprocess
import sys
import tempfile
import time
from zipfile import ZipFile

import authenticode
from candidate import check_candidate, digest, host_abi, package_name
from desktop import APP, APP_NOTICE, check_build
import release_lock
import lite_assets
import component_assets
import runtime_revision
from sources import SOURCE, repositories
from urllib.request import urlopen

REPO = "Kiki-pinball/kiki"
HOME = Path(__file__).resolve().parents[1]
FEED = "kiki-stable-feed.json"
DEVELOPER_TAG = "developer-files"
CHANNEL = "public"
PUBLISHER = "KikiUpdatePublisher.exe"
PUBLIC_KEY = "PublisherPublicKey.bcrypt"
NOTES = "release-notes/latest.json"
KEY_TEXT = "src/modules/updates/security/PublisherPublicKey.txt"
MAX_SUMMARY = 2000


def gh(*args):
    result = subprocess.run(["gh", *args], capture_output=True, encoding="utf-8")
    if result.returncode:
        # gh's own message stays in the job log, and tells a read that is early from one that failed.
        sys.stderr.write(result.stderr)
        raise subprocess.CalledProcessError(result.returncode, result.args, result.stdout, result.stderr)
    return result.stdout.strip()


def api(path):
    return json.loads(gh("api", f"repos/{REPO}/{path}"))


def git(*args, cwd=HOME):
    return subprocess.run(["git", "-C", cwd, *args], capture_output=True, text=True)


# Tag and version

def tag_for(version):
    """The one tag a Gadget version is released under: v<VERSION>, for example v1.0.0 or v1.0.0-alpha1."""
    if not release_lock.is_version(version):
        raise ValueError(f"Invalid Gadget version {version!r}")
    return "v" + version


def release_inputs(gadget, tag, lock):
    """Derive the inputs that used to be typed by hand from the locked Gadget checkout."""
    version = (gadget / "VERSION").read_text(encoding="utf-8").strip()
    if tag != tag_for(version):
        raise ValueError(f"Tag {tag} does not name Gadget {version}; push {tag_for(version)}")
    notes = json.loads((gadget / NOTES).read_bytes())["gadget"]
    if notes.get("version") != version:
        raise ValueError(f"{NOTES} describes Gadget {notes.get('version')}, not {version}")
    plain = notes.get("plain")
    if not isinstance(plain, list) or not plain or not all(isinstance(line, str) and line.strip() for line in plain):
        raise ValueError(f"{NOTES} needs the plain Gadget notes")
    summary = " ".join(line.strip() for line in plain)
    if len(summary.encode("utf-8")) > MAX_SUMMARY:
        raise ValueError("The release summary exceeds the publisher limit")
    minimum = lock["minimum_gadget_version"]
    if release_lock.version_key(minimum) > release_lock.version_key(version):
        raise ValueError(f"minimum_gadget_version {minimum} is newer than Gadget {version}")
    return {"tag": tag, "gadget_version": version, "summary": summary, "minimum_gadget_version": minimum}


def check_tag_commit(tag, repo=HOME):
    """The tag must name the checked-out commit, and that commit must be on main."""
    head = git("rev-parse", "--verify", "HEAD", cwd=repo).stdout.strip()
    # rev-list peels an annotated tag; it avoids ^{commit}, which MSYS argument globbing can mangle.
    tagged = git("rev-list", "-n", "1", f"refs/tags/{tag}", "--", cwd=repo).stdout.strip()
    if not tagged or tagged != head:
        raise ValueError(f"Tag {tag} does not point at the built commit")
    if git("merge-base", "--is-ancestor", head, "refs/remotes/origin/main", cwd=repo).returncode != 0:
        raise ValueError(f"Tag {tag} is not on main")
    return head


def check_tag(tag, gadget):
    lock = release_lock.load()
    locked = lock["repositories"]["kiki-gadget"]
    if git("rev-parse", "--verify", "HEAD", cwd=gadget).stdout.strip() != locked:
        raise ValueError("The Gadget checkout is not the locked revision")
    inputs = release_inputs(gadget, tag, lock)
    head = check_tag_commit(tag)
    print(f"Tag {tag} names {head} on main and Gadget {inputs['gadget_version']}")
    return inputs


# The signer is built by its own job; the verification key comes from source.

def write_output(name, value):
    if os.environ.get("GITHUB_OUTPUT"):
        with open(os.environ["GITHUB_OUTPUT"], "a", encoding="utf-8") as out:
            print(f"{name}={value}", file=out)


def load_signer(folder, expected):
    """The signer job's artifact: exactly the publisher, with the digest that job reported."""
    if {p.name for p in folder.iterdir()} != {PUBLISHER} or digest(folder / PUBLISHER) != expected:
        raise ValueError("Signer differs from the signer job")
    return folder / PUBLISHER


def public_key(gadget, lock, output):
    """The verification key from the Gadget source at the exact locked revision."""
    if git("rev-parse", "--verify", "HEAD", cwd=gadget).stdout.strip() != lock["repositories"]["kiki-gadget"]:
        raise ValueError("The Gadget checkout is not the locked revision")
    key = re.sub(r"\s+", "", (gadget / KEY_TEXT).read_text(encoding="ascii"))
    if not re.fullmatch(r"(?:[0-9a-fA-F]{2})+", key):
        raise ValueError("The committed publisher public key is not hexadecimal")
    output.write_bytes(bytes.fromhex(key))
    return output


# Feed

def developer_sources(tag):
    return f"kiki-developer-sources-{tag}.zip"


def developer_feed(tag):
    return f"kiki-stable-feed-{tag}.json"


def asset_url(tag, name):
    return f"https://github.com/{REPO}/releases/download/{tag}/{name}"


def package_files(package):
    with ZipFile(package) as archive:
        entries = [line.split("  ", 1) for line in archive.read("kiki/SHA256SUMS").decode().splitlines()]
    return [{"name": name, "sha256": sha} for sha, name in sorted(entries, key=lambda row: row[1])
            if name != "plugin.cfg"]


def package_metadata(record, folder, minimum):
    """The fields the publisher copies into the feed besides the Gadget component."""
    return {"minimum_gadget_version": minimum, "vpx_package_files": package_files(folder / package_name(record)),
            "channel": CHANNEL, "systems": ["spike2"]}


def feed_arguments(publisher, key, folder, record, inputs, accepted, metadata, feed):
    tag, package = inputs["tag"], package_name(record)
    return [str(publisher), "app", "--private", str(key),
            "--version", record["gadget_version"], "--revision", record["gadget"],
            "--payload", str(folder / APP), "--url", asset_url(tag, APP),
            "--machine-package", str(folder / package), "--machine-package-url", asset_url(tag, package),
            "--package-metadata", str(metadata), "--summary", inputs["summary"],
            *[arg for value in accepted for arg in ("--accept", value)],
            "--out", str(feed)]


def check_feed(feed, tag, record, files, summary, minimum=None, accepted=None):
    envelope = json.loads(feed.read_bytes())
    payload = json.loads(base64.b64decode(envelope["payload_base64"], validate=True))
    app, = payload["components"]
    exe, = app["files"]
    if (payload.get("channel") != CHANNEL or payload.get("systems") != ["spike2"]
            or app["id"] != "kiki-gadget" or app["revision"] != record["gadget"]
            or payload["release_version"] != record["gadget_version"] or payload["summary"] != summary
            or (minimum is not None and payload.get("minimum_gadget_version") != minimum)
            or (accepted is not None and exe.get("from_sha256") != list(accepted))
            or {"installer", "vpx_package", "development_vpx_package", "native_backends"}.intersection(payload)):
        raise ValueError("Feed differs from the selected public release")
    assets = {p.name: p for p in files}
    package = assets[package_name(record)]
    if payload.get("vpx_package_files") != package_files(package):
        raise ValueError("Signed runtime file list differs from the packaged DLLs and support files")
    for binding, asset in ((exe, assets[APP]), (payload["machine_package"], package)):
        if (binding["url"] != asset_url(tag, asset.name)
                or binding["sha256"] != digest(asset) or binding["size"] != asset.stat().st_size):
            raise ValueError(f"Signed asset mismatch: {asset.name}")


def published_releases():
    # One compact JSON object per line, drafts included (the job token can see them).
    lines = gh("api", "--paginate", f"repos/{REPO}/releases?per_page=100", "--jq", ".[] | @json")
    return [json.loads(line) for line in lines.splitlines() if line.strip()]


def application_version(release):
    """Sort key of the version an installed Gadget reads from a release, or None.

    Include the original versioned Gadget archive for older releases.
    """
    tag = release["tag_name"]
    key = release_lock.updater_key(tag[1:]) if tag.startswith("v") and len(tag) <= 33 else None
    names = {APP, f"kiki-{tag}-x64.zip"}
    if key is None or not any(asset["name"] in names for asset in release["assets"]):
        return None
    return key


def accepted_hashes(tag, releases):
    """SHA-256 of kiki-gadget.exe in every earlier published release.

    The first release has none. The feed then carries an empty from_sha256 list,
    which the Gadget feed parser accepts; installed Gadgets do not consult it.
    """
    hashes = set()
    for release in releases:
        if release["draft"] or release["prerelease"] or release["tag_name"] == tag:
            continue
        names = [asset["name"] for asset in release["assets"]]
        coordinated = application_version(release) is not None
        if coordinated and APP not in names:
            raise ValueError(f"Release {release['tag_name']} ships Gadget without {APP}")
        for asset in release["assets"]:
            if asset["name"] == APP:
                # GitHub's digest of the bytes attached now.
                value = asset.get("digest") or ""
                if not re.fullmatch("sha256:[0-9a-f]{64}", value):
                    raise ValueError(f"No SHA-256 for {APP} in release {release['tag_name']}")
                hashes.add(value.removeprefix("sha256:"))
    return sorted(hashes)


# Checks kept from the manual procedure

GATE = "release-gate"


def check_run(run):
    """The commit a successful release run built, from data bound to that run, and whether the run
    is a tag push of the earlier workflow."""
    info = api(f"actions/runs/{run}")
    if (info["path"] != ".github/workflows/release.yml" or info["conclusion"] != "success"
            or info["repository"]["full_name"] != REPO):
        raise ValueError("Expected a successful release workflow run")
    if info["event"] == "push":
        # Before the release ran on main, the tag push itself built the commit the tag named then.
        if not (info["head_branch"] or "").startswith("v") or not release_lock.is_version(info["head_branch"][1:]):
            raise ValueError("Expected a successful tag-push release workflow")
        return info["head_sha"], True
    if info["event"] != "workflow_dispatch" or info["head_branch"] != "main":
        raise ValueError("Expected a successful release workflow run on main")
    # The runs API returns no inputs. The run's gate job uploaded the tag and the commit it resolved.
    with tempfile.TemporaryDirectory() as tmp:
        gh("run", "download", str(run), "--repo", REPO, "--name", GATE, "--dir", tmp)
        gate = json.loads((Path(tmp) / "gate.json").read_bytes())
    tag, commit = gate.get("tag"), gate.get("commit")
    if (not isinstance(tag, str) or not tag.startswith("v") or not release_lock.is_version(tag[1:])
            or not re.fullmatch("[0-9a-f]{40}", str(commit)) or info.get("display_title") != "Release " + tag):
        raise ValueError("The run's gate record names no release")
    return commit, False


def source_notes(record):
    links = [f"- [{repo} @ {record[key]}](https://github.com/Kiki-pinball/{repo}/tree/{record[key]})"
             for key, repo in repositories(record).items()]
    return "### Matching source code\n\n" + "\n".join(links)


def repository_is_private():
    return json.loads(gh("api", f"repos/{REPO}"))["private"] is True


def verify_public_sources(record):
    # Read without credentials: the sources must be public, not merely visible to CI.
    for key, repo in repositories(record).items():
        url = f"https://api.github.com/repos/Kiki-pinball/{repo}/commits/{record[key]}"
        with urlopen(url, timeout=30) as response:
            if json.load(response)["sha"] != record[key]:
                raise ValueError(f"Public source revision mismatch for {repo}")


def check_channel(record, releases=None):
    if record["kind"] == "vpx":
        raise ValueError("The coordinated launch requires Gadget and the signed feed")
    if releases is None:
        releases = published_releases()
    newest = release_lock.version_key(record["gadget_version"])
    for release in releases:
        if release["draft"] or release["prerelease"]:
            continue
        key = application_version(release)
        if key is not None and newest <= key:
            raise ValueError("Gadget version must be newer than every stable public release")


def verify_assets(release, files, tag):
    expected = {p.name: "sha256:" + digest(p) for p in files}
    if release["tag_name"] != tag or release["prerelease"]:
        raise ValueError("Unexpected release tag or channel")
    assets = release["assets"]
    if len(assets) != len(files) or {a["name"]: a["digest"] for a in assets} != expected:
        raise ValueError("GitHub assets differ from the verified local release")


def download_notes(tag, plugin, native, components):
    def links(files):
        return " · ".join(f"[{label}]({asset_url(tag, name)})" for label, name in files.items())

    plugins = {"Windows x64": plugin}
    gadgets = {"Windows x64": APP}
    gadgets.update({label: path.name for label, path in (native or {}).items()})
    runtimes = {}
    targets = {"windows-x64": ("Windows x64", "zip"), **lite_assets.TARGETS}
    names = {path.name for path in components}
    for target, (label, ext) in targets.items():
        for kind, files in (("vpx-plugin", plugins), ("runtime", runtimes)):
            name = f"kiki-{kind}-{tag}-{target}.{ext}"
            if name in names:
                files[label] = name

    sections = ["### VPX plugin", links(plugins),
                "Copy the extracted `kiki` folder into VPX's `plugins` folder. The runtime is included."]
    if native:
        sections.append(lite_assets.tester_note(native))
    sections.append("<details>\n<summary>Gadget (optional)</summary>\n\n"
                    "For guided setup and game management. Each download includes the plugin and runtime "
                    "for offline setup.\n\n" + links(gadgets) + "\n\n</details>")
    if runtimes:
        sections.append("<details>\n<summary>Standalone runtime for other hosts</summary>\n\n"
                        + links(runtimes) + "\n\n</details>")
    return "\n\n".join(sections)


def release_notes(summary, record, native=None, components=()):
    product = f"VPX plugin {record['plugin_version']}, SPIKE runtime ABI {record['abi']}."
    built = ""
    if "runtime_run" in record:
        built = ("The runtime was built and tested in this release run. " if record["runtime_run"] == record["run"]
                 else f"The runtime was built and tested in release run {record['runtime_run']} from the same "
                      f"runtime inputs (commit {record['runtime_revision']}) and reused unchanged. ")
    sources = (f"{source_notes(record)}\n\n{built}"
               f"Includes FFmpeg {record['ffmpeg']['version']} under LGPL-2.1-or-later.")
    if record["kind"] == "combined":
        check_build(record)
        tag = tag_for(record["gadget_version"])
        downloads = download_notes(tag, package_name(record), native, components)
        versions = f"{product} Gadget {record['gadget_version']} (build {record['gadget_build']})."
        notice = f"https://github.com/Kiki-pinball/kiki-gadget/blob/{record['gadget']}/THIRD_PARTY_COMPONENTS.md"
        return (f"{downloads}\n\n### What's new\n\n{summary}\n\n"
                f"<details>\n<summary>Source, licenses and updates</summary>\n\n{versions}\n\n{sources}\n\n"
                f"- [Dependency sources, relinking materials and rebuild instructions]({asset_url(DEVELOPER_TAG, developer_sources(tag))})\n"
                f"- [Third-party notices]({notice})\n"
                f"- [Automatic update feed]({asset_url(DEVELOPER_TAG, developer_feed(tag))})\n\n</details>")
    product += (" Install the complete kiki folder from the Windows plugin ZIP. "
                "Use your own prepared game files. See docs/GETTING_STARTED.md in the ZIP.")
    return (f"{summary}\n\n{product}\n\n{sources} "
            f"Download {SOURCE} for dependency sources, relinking materials and rebuild instructions.")


# Draft and publish

def release_for(tag, releases):
    """The draft to reuse for this tag, or None. A published release for the tag is final."""
    matching = [r for r in releases if r["tag_name"] == tag]
    if any(not r["draft"] for r in matching):
        raise ValueError(f"Release {tag} is already published; it is never replaced. Push a new tag.")
    if len(matching) > 1:
        raise ValueError(f"Several drafts exist for {tag}; delete all but one")
    return matching[0] if matching else None


# GitHub answers a read that follows a write from a copy that may be a few seconds behind.
SETTLE = (0, 1, 2, 4, 8, 15, 30)


def not_there_yet(error):
    """gh did not find what this job has just written: nothing was changed, and asking again may find it."""
    message = (error.stderr or "").lower()
    return "http 404" in message or "release not found" in message


def wait_for(read, message):
    """The first answer read() gives that is not None, asking again for up to a minute.
    Not Found counts as no answer yet. Any other failure of read() is passed on at once."""
    for delay in SETTLE:
        time.sleep(delay)
        try:
            value = read()
        except subprocess.CalledProcessError as error:
            if not not_there_yet(error):
                raise
            value = None
        if value is not None:
            return value
    raise ValueError(message)


def settled(read, number, files, tag, draft, message):
    """The answer of read() once it is release number, draft or published as expected, with
    exactly the verified files. An older view of the release is no answer yet; when none
    arrives, the complaint about the last view of the right release is the error."""
    complaint = []

    def current():
        release = read()
        if not release or release.get("id") != number or release.get("draft") is not draft:
            return None
        try:
            verify_assets(release, files, tag)
        except ValueError as error:
            complaint[:] = [error]
            return None
        return release

    try:
        return wait_for(current, message)
    except ValueError:
        if complaint:
            raise complaint[0] from None
        raise


def update_release(release, tag, *fields):
    """Change a release by ID. GitHub renames a draft to untagged-<hash> when an update leaves
    its tag out, so every update names the tag, and the answer must still carry it."""
    updated = json.loads(gh("api", "-X", "PATCH", f"repos/{REPO}/releases/{release}", "-f", f"tag_name={tag}", *fields))
    if updated["id"] != release or updated["tag_name"] != tag:
        raise ValueError(f"Release {release} is no longer the release of {tag}")
    return updated


def upload(tag, *paths):
    """Attach files to the draft of the tag. gh finds the draft through its own lookup, which may
    lag behind the list. Only that miss is tried again: nothing was written then."""
    def attempt():
        gh("release", "upload", tag, *map(str, paths), "--repo", REPO, "--clobber")
        return True
    wait_for(attempt, f"gh does not find the draft of {tag}")


def prepare_draft(tag, notes, releases):
    draft = release_for(tag, releases)
    if draft is None:
        gh("release", "create", tag, "--repo", REPO, "--verify-tag", "--draft",
           "--title", tag, "--notes", notes)
    else:
        # A rerun after a partial upload: keep the draft, refresh its text.
        update_release(draft["id"], tag, "-f", f"name={tag}", "-f", f"body={notes}")
    # The uploads find the draft by its tag in this list.
    return wait_for(lambda: release_for(tag, published_releases()), f"No draft for {tag} after creating it")


def publish_developer_files(tag, home, source, feed):
    """Keep versioned rebuild kits and signed feeds on one non-latest release."""
    def find():
        return next((r for r in published_releases() if r["tag_name"] == DEVELOPER_TAG), None)

    release = find()
    if release is None:
        gh("release", "create", DEVELOPER_TAG, "--repo", REPO, "--target", home, "--draft",
           "--title", "Developer files", "--notes", "Versioned sources, relinking kits and signed update feeds.")
        release = wait_for(find, "Developer files draft did not appear")
    number = release["id"]
    with tempfile.TemporaryDirectory(dir=feed.parent) as work:
        kit = Path(work) / developer_sources(tag)
        signed = Path(work) / developer_feed(tag)
        try:
            kit.hardlink_to(source)
        except OSError:  # Candidate and runner temp may be on different volumes.
            shutil.copyfile(source, kit)
        shutil.copyfile(feed, signed)
        expected = {p.name: "sha256:" + digest(p) for p in (kit, signed)}
        upload(DEVELOPER_TAG, kit, signed)

    def uploaded(*, public=False):
        current = api(f"releases/{number}")
        if current["tag_name"] != DEVELOPER_TAG:
            raise ValueError("Developer files release changed tags")
        if public and current["draft"]:
            return None
        assets = {a["name"]: a.get("digest") for a in current["assets"]}
        return current if expected.items() <= assets.items() else None

    current = wait_for(uploaded, f"Missing or mismatched developer files for {tag}")
    if current["draft"]:
        update_release(number, DEVELOPER_TAG, "-F", "draft=false", "-f", "make_latest=false")
        wait_for(lambda: uploaded(public=True), "Developer files release is still a draft")


def remove_stale_assets(draft, names):
    for asset in draft["assets"]:
        if asset["name"] not in names:
            gh("api", "-X", "DELETE", f"repos/{REPO}/releases/assets/{asset['id']}")


def remote_tag_commit(tag):
    """The commit the remote tag names, peeled through annotated tags."""
    target = api(f"git/ref/tags/{tag}")
    if target.get("ref") != f"refs/tags/{tag}":
        raise ValueError(f"Tag {tag} does not exist")
    target = target["object"]
    for _ in range(8):
        if target["type"] == "commit":
            return target["sha"]
        if target["type"] != "tag":
            raise ValueError(f"Tag {tag} does not name a commit")
        target = api(f"git/tags/{target['sha']}")["object"]
    raise ValueError(f"Tag {tag} is nested too deeply")


def check_remote_tag(tag, home):
    """Now, on GitHub: the tag names the built commit, and that commit is on main."""
    if remote_tag_commit(tag) != home:
        raise ValueError(f"Tag {tag} no longer points at the built commit")
    if api(f"compare/{home}...main")["status"] not in ("ahead", "identical"):
        raise ValueError("The built commit is no longer on main")


STATE = "release-state.json"


def check_signing(tag, home):
    """Refuse a stale or already published tag before requesting code signatures."""
    check_remote_tag(tag, home)
    releases = published_releases()
    release_for(tag, releases)
    check_channel({"kind": "combined", "gadget_version": tag.removeprefix("v")}, releases)


def prepare(args):
    """With the GitHub token, before the key exists: check everything, fill a draft with the binaries."""
    lock = release_lock.load()
    if digest(args.candidate / "candidate.json") != args.candidate_sha256:
        raise ValueError("Candidate differs from the finalization job")
    record, files = check_candidate(args.candidate, str(args.run), args.home,
                                    signed_hashes=authenticode.hashes(args.signed_sha256))
    if "rehearsal" in record:
        raise ValueError("A signing rehearsal cannot be published")
    # Recomputed here from the tagged commit's own history, not taken from the build job.
    if runtime_revision.revision(HOME, args.home) != record["runtime_revision"]:
        raise ValueError("The candidate's runtime revision is not the one of the tagged commit")
    if (record["kind"] != "combined" or record["plugin"] != lock["repositories"]["kiki-vpx-plugin"]
            or record["gadget"] != lock["repositories"]["kiki-gadget"]):
        raise ValueError("Candidate differs from release.lock.json")
    if tag_for(record["gadget_version"]) != args.tag:
        raise ValueError(f"Tag {args.tag} does not name Gadget {record['gadget_version']}")
    inputs = release_inputs(args.gadget, args.tag, lock)
    publisher = load_signer(args.signer, args.signer_sha256)
    key = public_key(args.gadget, lock, args.work / PUBLIC_KEY)
    check_remote_tag(args.tag, args.home)
    # Read inside the publish job's one repository-wide concurrency group.
    releases = published_releases()
    release_for(args.tag, releases)  # Diagnose an immutable tag before comparing versions.
    check_channel(record, releases)
    if repository_is_private():
        # Nobody outside can read a release of a private repository, so this is a
        # rehearsal: its sources need not be public yet.
        print(f"{REPO} is private: the sources are not checked for public access")
    else:
        verify_public_sources(record)
    accepted = accepted_hashes(args.tag, releases)
    native = lite_assets.downloads()
    components = component_assets.packages(args.candidate / package_name(record), native,
                                           args.work, args.tag, record)
    # The notice ships inside the dependency archive.
    files = [path for path in files if path.name not in (APP_NOTICE, SOURCE)]
    files.extend(native.values())
    files.extend(components)
    notes = release_notes(inputs["summary"], record, native, components)
    draft = prepare_draft(args.tag, notes, releases)
    remove_stale_assets(draft, {p.name for p in files} | {FEED})
    upload(args.tag, *files)
    # A tag moved during the upload fails here, before the feed is signed.
    check_remote_tag(args.tag, args.home)
    metadata = args.work / "package-metadata.json"
    metadata.write_text(json.dumps(package_metadata(record, args.candidate, inputs["minimum_gadget_version"])),
                        encoding="utf-8", newline="\n")
    state = {"tag": args.tag, "home": args.home, "release_id": draft["id"], "notes": notes,
             "record": record, "files": [str(p) for p in files], "candidate": str(args.candidate),
             "inputs": inputs, "accepted": accepted, "publisher": str(publisher), "public_key": str(key),
             "metadata": str(metadata), "feed": str(args.work / FEED)}
    (args.work / STATE).write_text(json.dumps(state, indent=2), encoding="utf-8", newline="\n")
    print(f"Draft {draft['id']} for {args.tag} holds the binaries")


def minimal_environment():
    """What a Windows console program needs, and nothing else: no tokens, no runner variables."""
    keep = ("SYSTEMROOT", "WINDIR", "TEMP", "TMP")
    return {name: os.environ[name] for name in os.environ if name.upper() in keep}


def sign(args):
    """With the key, without the GitHub token: sign and verify the feed with the isolated signer."""
    state = json.loads((args.work / STATE).read_bytes())
    publisher, feed = Path(state["publisher"]), Path(state["feed"])
    record, inputs = state["record"], state["inputs"]
    environment = minimal_environment()
    subprocess.run(feed_arguments(publisher, args.key, Path(state["candidate"]), record, inputs,
                                  state["accepted"], Path(state["metadata"]), feed),
                   check=True, env=environment)
    subprocess.run([str(publisher), "verify", state["public_key"], str(feed)], check=True, env=environment)
    check_feed(feed, state["tag"], record, [Path(p) for p in state["files"]], inputs["summary"],
               inputs["minimum_gadget_version"], state["accepted"])
    print("Signed and verified", feed.name)


def finish(args):
    """With the GitHub token, after the key is gone: upload the feed, verify, then publish by release ID."""
    state = json.loads((args.work / STATE).read_bytes())
    tag, files = state["tag"], [Path(p) for p in state["files"]]
    feed = Path(state["feed"])
    record, inputs = state["record"], state["inputs"]
    check_feed(feed, tag, record, files, inputs["summary"], inputs["minimum_gadget_version"], state["accepted"])
    # Compatibility for installed Gadgets using releases/latest/download.
    upload(tag, feed)
    number, assets = state["release_id"], [*files, feed]

    def by_id():
        return api(f"releases/{number}")

    draft = settled(by_id, number, assets, tag, True, "The draft does not show the verified files")
    if draft["body"].replace("\r\n", "\n").strip() != state["notes"].strip():
        raise ValueError("Expected the prepared draft")
    # Immediately before promotion: a repository that was private in prepare may have
    # become public, and the tag and main may have moved since the build.
    if not repository_is_private():
        verify_public_sources(record)
    check_remote_tag(tag, state["home"])
    publish_developer_files(tag, state["home"], Path(state["candidate"]) / SOURCE, feed)
    check_remote_tag(tag, state["home"])
    # Sent once. From here on the release is public and a failure must not be answered by a rerun.
    published = update_release(number, tag, "-f", f"name={tag}", "-F", "draft=false", "-f", "make_latest=true")
    if published["draft"]:
        raise ValueError(f"Release {tag} is still a draft")
    answers = iter([published])
    settled(lambda: next(answers, None) or by_id(), number, assets, tag, False,
            "The published release does not show the verified files")
    # Not Found until GitHub has the first published release in view.
    settled(lambda: api("releases/latest"), number, assets, tag, False, "Latest does not match the published release")
    print(f"Published {tag} with {len(files) + 1} assets")


def verify_run(run):
    home, legacy = check_run(run)
    with tempfile.TemporaryDirectory() as tmp:
        gh("run", "download", str(run), "--repo", REPO, "--name", "windows-candidate", "--dir", tmp)
        record, _ = check_candidate(Path(tmp), str(run), home, legacy)
        print(json.dumps(record, indent=2))
        print("Local verification passed. No uploads.")


def main(argv=None):
    parser = argparse.ArgumentParser(description=__doc__, formatter_class=argparse.RawDescriptionHelpFormatter)
    steps = parser.add_subparsers(dest="step", required=True)
    step = steps.add_parser("check-tag")
    step.add_argument("--tag", required=True)
    step.add_argument("--gadget", type=Path, required=True)
    steps.add_parser("host-abi")
    step = steps.add_parser("check-signing")
    step.add_argument("--tag", required=True)
    step.add_argument("--home", required=True)
    step = steps.add_parser("prepare")
    step.add_argument("--tag", required=True)
    step.add_argument("--run", type=int, required=True)
    step.add_argument("--home", required=True)
    step.add_argument("--work", type=Path, required=True)
    step.add_argument("--candidate", type=Path, required=True)
    step.add_argument("--candidate-sha256", required=True)
    step.add_argument("--signed-sha256", required=True)
    step.add_argument("--signer", type=Path, required=True)
    step.add_argument("--signer-sha256", required=True)
    step.add_argument("--gadget", type=Path, required=True)
    step = steps.add_parser("sign")
    step.add_argument("--work", type=Path, required=True)
    step.add_argument("--key", type=Path, required=True, help="Temporary file holding the CNG private key")
    step = steps.add_parser("finish")
    step.add_argument("--work", type=Path, required=True)
    step = steps.add_parser("verify")
    step.add_argument("--run", type=int, required=True)
    args = parser.parse_args(argv)
    if args.step == "check-tag":
        check_tag(args.tag, args.gadget)
    elif args.step == "check-signing":
        check_signing(args.tag, args.home)
    elif args.step == "host-abi":
        value = host_abi()
        write_output("abi", value)
        print(value)
    elif args.step == "prepare":
        args.work.mkdir(parents=True, exist_ok=False)
        prepare(args)
    elif args.step == "sign":
        sign(args)
    elif args.step == "finish":
        finish(args)
    else:
        verify_run(args.run)


if __name__ == "__main__":
    main()
