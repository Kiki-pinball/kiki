"""Read-only preflight for the coordinated public repositories.

Without arguments it checks the original one-commit publication snapshot.
Use --reviewed with one full pin per checkout for later reviewed revisions.
"""
import hashlib
import json
from struct import error as struct_error
from pathlib import Path
import re
import subprocess
import sys

import public_inventory
from public_inventory import GADGET_FAMILIES, PLAYFIELD_GAMES
import release_lock
import sdk_check
from sources import DYNARMIC_PIN, REPOS, RUNTIME, SPIKE2, approved_revision, check_host_sdk


def git(repo, *arguments):
    return subprocess.check_output(
        ["git", "--no-optional-locks", "--no-replace-objects", "-C", repo, *arguments],
        text=True, encoding="utf-8").strip()


def checkout(repo, name):
    """Return HEAD of a repository root with the exact project origin."""
    urls = {f"git@github.com:Kiki-pinball/{name}.git",
            f"https://github.com/Kiki-pinball/{name}.git",
            f"https://github.com/Kiki-pinball/{name}"}
    if Path(git(repo, "rev-parse", "--show-toplevel")).resolve() != repo.resolve():
        raise ValueError(f"{name} is not a repository root")
    for options in ([], ["--push"]):
        if git(repo, "remote", "get-url", "--all", *options, "origin") not in urls:
            raise ValueError(f"{name} has an unexpected origin")
    return git(repo, "rev-parse", "HEAD")


def check_root(repo, revision):
    # Read the commit object itself. A shallow clone can hide its parent
    # from normal history traversal.
    header = git(repo, "cat-file", "commit", revision).partition("\n\n")[0]
    problems = ["HEAD still has development ancestry"] if re.search(r"^parent ", header, re.M) else []
    for role in ("author", "committer"):
        if not re.search(rf"^{role} Kiki Project <anon@localhost> ", header, re.M):
            problems.append(f"unexpected root {role}")
    return problems


def inspect(repo, name):
    """Compare the original publication snapshot with every advertised remote ref."""
    revision = checkout(repo, name)
    problems = []
    if git(repo, "branch", "--show-current") != "main" or git(repo, "status", "--porcelain"):
        problems.append("expected a clean main checkout")
    problems.extend(check_root(repo, revision))
    refs = {ref: sha for sha, ref in (line.split() for line in
            git(repo, "ls-remote", "--refs", "origin").splitlines())}
    if refs.get("refs/heads/main") != revision:
        problems.append("remote main differs from the intended snapshot")
    other = sorted(set(refs) - {"refs/heads/main"})
    if other:
        problems.append("additional remote refs require review: " + ", ".join(other))
    return revision, problems


def reviewed(repo, name, pin):
    """Check a later reviewed revision offline against its explicit pin."""
    problems = []
    if checkout(repo, name) != pin:
        problems.append("HEAD differs from the reviewed pin")
    if git(repo, "status", "--porcelain", "--untracked-files=all"):
        problems.append("expected a clean checkout")
    # Later history must still descend only from the reviewed snapshot.
    if git(repo, "rev-parse", "--is-shallow-repository") != "false":
        problems.append("history is incomplete")
    else:
        roots = git(repo, "rev-list", "--max-parents=0", pin).split()
        if len(roots) != 1:
            problems.append("expected exactly one root commit")
        else:
            problems.extend(check_root(repo, roots[0]))
    return problems


def parse_pins(arguments):
    keys = {*REPOS, "gadget"}
    pins = dict(argument.partition("=")[::2] for argument in arguments)
    if (len(pins) != len(arguments) or set(pins) != keys
            or not all(re.fullmatch("[0-9a-f]{40}", pin) for pin in pins.values())):
        raise ValueError("Pass one full revision for each of " + ", ".join(sorted(keys)))
    return pins


def check_host_headers(runtime, plugin, gadget):
    """Release hosts compile against one generated SDK, checked by its own cmake/KikiSdk.cmake, and carry no
    private SDK copies."""
    issues = []
    if not (runtime / "src/host_api/generate_catalog.py").is_file():
        issues.append("Missing host ABI generator")
    checker = runtime / "cmake/KikiSdk.cmake"
    for source, script in ((plugin,"cmake/Host.cmake"), (gadget,"src/modules/runtime/engine/Engine.cmake")):
        path = source / script
        recipe = path.read_text(encoding="utf-8") if path.is_file() else ""
        # A host built alone trusts the checker digest it pins next to its recipe.
        pin = path.parent / "KikiSdk.sha256"
        if (not checker.is_file() or not pin.is_file()
                or pin.read_text(encoding="utf-8").split()[:1] != [sdk_check.digest(checker)]):
            issues.append(f"{pin.relative_to(source).as_posix()} does not pin this Kiki SDK check")
        # The check comes from the SDK folder the host is given, not from a copy of its own.
        # The recipe names that file once, verifies it, then includes it through the same variable.
        bound = re.search(r'set\((\w+) "\$\{\w+\}/cmake/KikiSdk\.cmake"\)', recipe)
        if ("kiki_host_catalog.h" not in recipe or not bound
                or f'include("${{{bound.group(1)}}}")' not in recipe):
            issues.append(f"Missing generated SDK binding in {script}")
        for folder in ("src/system","src/runtime_abi/kiki"):
            for name in ("kiki_host_client.hpp","kiki_host_core.hpp","kiki_host_module.hpp",
                         "kiki_module_host.h","kiki_module_worker.h","kiki_system_module.h",
                         "kiki_system_module_v2.h","kiki_host_catalog.h"):
                if (source/folder/name).exists():
                    issues.append(f"Unexpected vendored host file {source/folder/name}")
    return issues


def check_catalog(runtime):
    games = runtime / "src/games"
    issues = []
    seen = set()
    for path in sorted(games.glob("*/*/*/profile.conf")):
        platform, game, version, _ = path.relative_to(games).parts
        profile = f"{game}/{version}"
        fields = path.read_text(encoding="utf-8").splitlines()
        if (platform != "spike2" or profile in seen or any(
                [line for line in fields if line.startswith(key + "=")] != [key + "=" + value]
                for key, value in (("profile_id", profile), ("platform", "spike2"), ("guest_abi", "armhf")))):
            issues.append(f"Unexpected launch profile: {path.relative_to(games)}")
        seen.add(profile)
    if not seen:
        issues.append("Missing SPIKE 2 catalog")
    return issues


def check_gadget_catalog(gadget):
    """Verify the generated SD rows and the accompanying offline HEAD cache."""
    root = gadget / "src/modules/game_library/stern"
    try:
        source = (root / "SternGameCodeData.cpp").read_text(encoding="utf-8")
        cache = json.loads((root / "SternGameCodeData.json").read_text(encoding="utf-8"))
    except (OSError, ValueError):
        return ["Missing or invalid Gadget catalog inputs"]
    start = "const SdImageRow kSdImageRows[] = {"
    if source.count(start) != 1 or not isinstance(cache, dict):
        return ["Unexpected Gadget catalog format"]
    rows, end, _ = source.split(start)[1].partition("\n};")
    urls = set()
    visible = False
    # This is the narrow, generated row format, including empty mirror ID.
    # Retired ISO rows support recognizing old installations only.
    for line in rows.splitlines():
        line = line.strip()
        if line in ("", "#ifdef KIKI_CATALOG_EXTRA_IMAGES",
                    "#include KIKI_CATALOG_EXTRA_IMAGES", "#endif"):
            continue
        fields = re.findall(r'L?"((?:\\.|[^"\\])*)"', line)
        if (len(fields) != 10 or fields[-1] or not line.endswith('},')
                or not re.search(r', false, L"[^"]*", L""\},$', line)):
            return ["Unexpected or private Gadget SD image fields"]
        platform, url = fields[2], fields[6]
        valid = (platform == "spike2" and url.endswith(".sdcard.raw.zip")
                 or platform == "spike1" and url.lower().endswith((".iso", ".iso.zip")))
        # The row's platform field names the generation. An image file name may repeat
        # it as "_spike<N>.Release."; then it must agree. Free text in the URL is not read.
        image = re.fullmatch(r"(.+?)(?:_spike([0-9]+))?\.release\.[0-9]+g\.sdcard\.raw\.zip", url.rsplit("/", 1)[-1], re.I)
        if (not valid or not url.startswith("https://f002.backblazeb2.com/file/gamecode/")
                or platform == "spike2" and (not image or image[2] not in (None, "2"))):
            return ["Unapproved Gadget SD image"]
        visible |= platform == "spike2"
        urls.add(url)
    if not end or not visible:
        return ["Missing Gadget launch images"]
    if set(cache) - urls:
        return ["Unapproved Gadget cache entries"]
    return []


DND_TOPPER_SHA256 = "cf69ef0f75c9cc6f30e2001fde39ee4ccb2c7314575daa96314760922add9bd4"


def check_gadget_resources(gadget):
    """Validate the reviewed offline families independently of the download inventory."""
    resources = gadget / "src/app/resources"
    try:
        data = json.loads((resources / "achievement_library/catalog.json").read_bytes())
        logos = json.loads((resources / "game_logos/catalog.json").read_bytes())
        for rows in (data["games"], logos):
            if len(rows) != len(GADGET_FAMILIES) or {r["game_id"] for r in rows} != GADGET_FAMILIES:
                return ["Unexpected Gadget game families"]
        references = {g["game_id"] + "/" + item["image"]["file"]
                      for g in data["games"] for item in g["achievements"]}
        if not references or set(data["badges"]) != references:
            return ["Unexpected Gadget badge inventory"]
        # Playfield layouts ship per machine; their folders and ids are the reviewed set.
        playfields = resources / "playfield_defaults"
        if playfields.is_symlink() or not playfields.is_dir():
            return ["Missing Gadget playfield defaults"]
        if any(p.is_symlink() or (not p.is_dir() and p.name != "README.md") for p in playfields.iterdir()):
            return ["Unexpected file in Gadget playfield defaults"]
        folders = {p.name for p in playfields.iterdir() if p.is_dir()}
        if folders != PLAYFIELD_GAMES:
            return ["Unexpected Gadget playfield layouts"]
        # Only position data and drawing recipes ship. D&D also has a reviewed topper layout.
        topper = playfields / "DUNGEONS_AND_DRAGONS_LE"
        layout = topper / "topper-presentation/topper-layout.json"
        for name in sorted(folders):
            folder = playfields / name
            files = {folder / f"{key}.json" for key in ("source", "layout", "inventory")}
            expected = files | {layout.parent} if folder == topper else files
            if (folder.is_symlink() or set(folder.iterdir()) != expected
                    or any(p.is_symlink() or not p.is_file() for p in files)
                    or json.loads((folder / "source.json").read_bytes()).get("game_id") != name):
                return [f"Unexpected Gadget playfield resources for {name}"]
        if (layout.parent.is_symlink() or set(layout.parent.iterdir()) != {layout}
                or layout.is_symlink() or not layout.is_file()
                or hashlib.sha256(layout.read_bytes().replace(b"\r\n", b"\n")).hexdigest()
                != DND_TOPPER_SHA256):
            return ["Unexpected D&D topper resources"]
    except (OSError, KeyError, TypeError, ValueError):
        return ["Missing or invalid Gadget offline resources"]
    return []


def check_source_paths(component, paths):
    """Source, fixture and resource paths, including unlinked files, follow the public tree."""
    return public_inventory.path_errors(component, paths)


REQUIRED_TESTS = frozenset("""
    control_address kiki_ic_data_store
    video_pixels_bounds video_rgba video_decoder_policy video_ff_packet
    spike2_video_decoder spike2_guest_media spike2_rom_names kiki_video_ff_probe
    host_session host_fixture
    runtime_abi_load runtime_abi_load_release runtime_machine_catalog
    runtime_state_lifecycle runtime_cpu_backend runtime_discovery runtime_rom_set_selection
    game_installation rom_set_archive rom_set_names display_d3d11_shared
    cpu_dynarmic_announced_code_writes cpu_dynarmic_contract_armv5te cpu_dynarmic_contract_armv7
""".split())


def compiled_profiles(build, *, composed=False):
    """Compare CMake's generated list to the approved inventory in that checkout."""
    lines = (build / "CMakeCache.txt").read_text(encoding="utf-8").splitlines()
    homes = [line.split("=", 1)[1] for line in lines if line.startswith("CMAKE_HOME_DIRECTORY:INTERNAL=")]
    if len(homes) != 1 or not Path(homes[0]).is_absolute():
        raise ValueError("Missing or ambiguous runtime source path")
    # Kiki builds the public adapter from its own checkout.
    source = Path(homes[0]) if composed else Path(homes[0]).parent
    inventory = f"{SPIKE2}/profiles.txt" if composed else "tools/launch/profiles.txt"
    expected = (source / inventory).read_text(encoding="utf-8").splitlines()
    generated = (build / "generated/kiki_profile_manifest_ids.inc").read_text(encoding="utf-8")
    # The release test also compares this reviewed snapshot with every source profile.
    if (not expected or len(set(expected)) != len(expected) or
            any(not re.fullmatch(r"[A-Z0-9_]+/[0-9]+(?:\.[0-9]+)+", name) for name in expected) or
            sorted(line.strip() for line in generated.splitlines()) != sorted(f'"{name}",' for name in expected)):
        raise ValueError(f"The built profile list must match the {len(expected)} approved SPIKE 2 profiles")
    return set(expected)


def check_website(page, profiles):
    """Check the generated catalog the visitor actually receives, without fetching any site."""
    try:
        html = page.read_text(encoding="utf-8")
        models = re.findall(r'<script type="application/json" id="model">([^<]*)</script>', html)
        if len(models) != 1:
            return ["Expected one embedded website catalog"]
        model = json.loads(models[0])
        rows = model["library"]
        ids = [row["id"] for row in rows]
        actual = set(ids)
        errors = []
        if len(ids) != len(actual) or actual != profiles:
            errors.append(f"Website profiles differ from the build ({len(profiles - actual)} missing, "
                          f"{len(actual - profiles)} extra, {len(ids) - len(actual)} duplicates)")
        if (not isinstance(model["platforms"], dict) or set(model["platforms"]) != {"2"} or
                any(row["platform"] != "2" or row["version"] != row["id"].split("/")[1] for row in rows)):
            errors.append("Unexpected website platform or version")
        if model["labels"]["ai"]["profileId"] not in profiles:
            errors.append("Scripting example uses an unavailable profile")
        return errors
    except (OSError, ValueError, TypeError, KeyError, IndexError, AttributeError):
        return ["Unreadable or malformed website catalog"]


def enabled_tests(build):
    inventory = json.loads(subprocess.check_output(
        ["ctest", "--test-dir", build, "--show-only=json-v1"], text=True))
    return {test["name"] for test in inventory["tests"] if not any(
        prop["name"] == "DISABLED" and prop["value"] for prop in test.get("properties", []))}


def check_composition(build, sdk, player):
    """The engine ABI is tested in its build, staged as the SDK and tested again in the exact VPX staging directory."""
    errors = []
    cache = (build / "CMakeCache.txt").read_text().splitlines()
    required = {"DYNARMIC_FRONTENDS:STRING=A32", "KIKI_ENABLE_FFMPEG_MEDIA:BOOL=ON",
                "KIKI_DYNARMIC_REVISION:INTERNAL=" + DYNARMIC_PIN, "CMAKE_BUILD_TYPE:STRING=Release"}
    prefix = f"KIKI_BUILD_ID:INTERNAL=public-A32-{DYNARMIC_PIN}-"
    if (not required.issubset(cache) or not any(line.startswith(prefix) and line.endswith("-Release") for line in cache)
            or public_inventory.cache_errors(public_inventory.cache_entries("\n".join(cache)))):
        errors.append("Expected the composed A32 release configuration")
    generated = build / "generated"
    try:
        approved = compiled_profiles(build, composed=True)
    except (ValueError, OSError) as exc:
        errors.append(f"Profile inventory check failed ({exc})")
        approved = None
    # The identity and the registry count what the approved inventory lists.
    count = str(len(approved)) if approved else None
    library, revision, cpu, profiles = (generated / "identity.txt").read_text().splitlines()
    if ((library, cpu, profiles) != ("kiki_runtime", "A32", count) or not re.fullmatch("[a-f0-9]{64}", revision)
            or (generated / "kiki_platforms.inc").read_text().splitlines() != ['#include "platforms/spike2/api/catalog.inc"']
            or re.findall(r'\{"([^"]+)", &(\w+), (\d+)\}', (generated / "factories.inc").read_text())
            != [("spike2", "kiki_spike2_factory", count)]):
        errors.append("Unexpected public runtime composition")
    if approved:
        try:
            pairs = public_inventory.parse_pairs((generated / "kiki_profile_pairs.inc").read_text())
            if len(pairs) != len(set(pairs)) or set(pairs) != {("spike2", profile) for profile in approved}:
                errors.append("The SDK's profile pairs differ from the approved public inventory")
        except (ValueError, OSError) as exc:
            errors.append(f"Profile pair check failed ({exc})")
    try:
        errors.extend(public_inventory.export_errors(
            (build / "kiki_runtime.dll").read_bytes(),
            public_inventory.declared_exports((generated / "kiki_host_catalog.h").read_text())))
    except (ValueError, OSError, struct_error) as exc:
        errors.append(f"Runtime export check failed ({exc})")
    links = [line.split("=", 1)[1] for line in (player / "CMakeCache.txt").read_text().splitlines()
             if line.startswith("KIKI_HOST_BUILD_DIR:")]
    if len(links) != 1 or Path(links[0]).resolve() != sdk.resolve():
        errors.append("VPX was configured for another SDK")
    try:
        approved = approved_revision(player)
    except (OSError, ValueError) as exc:
        errors.append(f"VPX has no approved Kiki revision ({exc})")
    else:
        # The SDK check VPX ran when it configured, for the revision VPX accepted.
        try:
            check_host_sdk(sdk, build, approved)
        except (OSError, ValueError) as exc:
            errors.append(f"SDK does not match the engine build or the VPX configuration ({exc})")
    runtime = sdk / "kiki_runtime.dll"
    staged = player / "stage" / runtime.name
    if not staged.is_file() or not runtime.is_file() or staged.read_bytes() != runtime.read_bytes():
        errors.append("VPX staging does not contain the Windows runtime under test")
    player_tests = {"game_installation", "rom_set_archive", "rom_set_names", "runtime_abi_load_release"}
    runtime_tests = (REQUIRED_TESTS - player_tests - {"runtime_state_lifecycle"}) | {"state_lifecycle"}
    for folder, required in ((player, player_tests | {"load_plugin", "settings_lifecycle"}), (build, runtime_tests)):
        missing = sorted(required - enabled_tests(folder))
        if missing:
            errors.append(f"{folder.name} missing or disabled tests: " + ", ".join(missing))
    return errors


def check_build(build):
    """Reject a mixed graph, stale registry or reduced test selection before running CTest."""
    cache = (build / "CMakeCache.txt").read_text(encoding="utf-8").splitlines()
    expected = {
        "DYNARMIC_FRONTENDS:STRING=A32", "KIKI_REQUIRE_FULL_RUNTIME:BOOL=ON",
        "KIKI_ENABLE_DYNARMIC:BOOL=ON", "KIKI_ENABLE_FFMPEG_MEDIA:BOOL=ON",
        "KIKI_DYNARMIC_REVISION:INTERNAL=" + DYNARMIC_PIN,
    }
    errors = []
    if not expected.issubset(cache) or public_inventory.cache_errors(public_inventory.cache_entries("\n".join(cache))):
        errors.append("Expected the standalone A32 delivery configuration")
    platforms = (build / "generated/kiki_platforms.inc").read_text(encoding="utf-8")
    if platforms.splitlines() != ['#include "platforms/spike2/api/catalog.inc"']:
        errors.append("Unexpected linked platform inventory")
    try:
        compiled_profiles(build)
    except (OSError, ValueError) as error:
        errors.append(f"Profile inventory check failed ({error})")
    missing = sorted(REQUIRED_TESTS - enabled_tests(build))
    if missing:
        errors.append("Missing or disabled launch tests: " + ", ".join(missing))
    return errors


def check_angle(home, plugin):
    """Runtime tests and the Windows player must use the same pinned graphics libraries."""
    script = (home / "build.sh").read_text()
    pins = dict(re.findall(r"^\s*(cef|cef_url|cef_sha256)=(\S+)$", script, re.M))
    config = (plugin / "platforms/config.sh").read_text()
    versions = re.findall(r"^CEF_VERSION=(\S+)$", config, re.M)
    if len(versions) != 1:
        return ["Expected one plugin CEF version"]
    archive = f"cef_binary_{versions[0]}_windows64_minimal"
    entry = json.loads((plugin / "platforms/dependency-archives.json").read_bytes()).get(archive + ".tar.bz2")
    if not entry or pins != {"cef": archive, "cef_url": entry["url"], "cef_sha256": entry["sha256"]}:
        return ["Engine and plugin ANGLE archives differ"]
    return []


def check_inputs(home, plugin, gadget):
    issues = check_catalog(home / SPIKE2) + check_host_headers(home / RUNTIME, plugin, gadget)
    issues.extend(check_angle(home, plugin))
    issues.extend(check_gadget_catalog(gadget))
    issues.extend(check_gadget_resources(gadget))
    for component, root in (("kiki", home), ("plugin", plugin), ("gadget", gadget)):
        # Read the pinned revision, including files outside the build graph.
        names = git(root, "ls-tree", "-rz", "--name-only", "HEAD").split("\0")
        issues.extend(check_source_paths(component, names))
    return issues


def check(home, pins=None):
    paths = {"home": home, "plugin": home.parent / "kiki-vpx-plugin", "gadget": home.parent / "kiki-gadget"}
    revisions = {}
    problems = []
    for key, name in {**REPOS, "gadget": "kiki-gadget"}.items():
        if pins is None:
            revision, issues = inspect(paths[key], name)
        else:
            revision, issues = pins[key], reviewed(paths[key], name, pins[key])
        revisions[key] = revision
        print(name, revision)
        problems.extend(f"{name}: {reason}" for reason in issues)
    # Kiki builds the engine. Its release lock names the host commits released with it.
    try:
        locked = release_lock.load(paths["home"] / "release.lock.json")["repositories"]
        if (locked["kiki-vpx-plugin"], locked["kiki-gadget"]) != (revisions["plugin"], revisions["gadget"]):
            problems.append("release.lock.json must name the checked plugin and Gadget revisions")
    except (OSError, ValueError) as exc:
        problems.append(f"Invalid release lock ({exc})")
    return problems + check_inputs(paths["home"], paths["plugin"], paths["gadget"])


if __name__ == "__main__":
    if len(sys.argv) == 5 and sys.argv[1] == "--composition":
        findings = check_composition(*map(Path, sys.argv[2:5]))
        if findings:
            sys.exit("\n".join(findings))
        print("Checked the Windows A32 composition, staged SDK, DLL and required test inventories.")
        sys.exit(0)
    if len(sys.argv) == 6 and sys.argv[1] == "--website":
        build = Path(sys.argv[2])
        findings = (check_composition(build, Path(sys.argv[3]), Path(sys.argv[4])) or
                    check_website(Path(sys.argv[5]), compiled_profiles(build, composed=True)))
        if findings:
            sys.exit("\n".join(findings))
        print("Website catalog, platform filters and example match the launch build.")
        sys.exit(0)
    if len(sys.argv) == 3 and sys.argv[1] == "--build":
        findings = check_build(Path(sys.argv[2]))
        if findings:
            sys.exit("\n".join(findings))
        print("Checked the A32 build, platform inventory and required tests.")
        sys.exit(0)
    if sys.argv[1:] == ["--inputs"]:
        findings = check_inputs(Path("."), Path("plugin"), Path("gadget"))
        if findings:
            sys.exit("\n".join(findings))
        print("Checked launch profile declarations and generated host SDK requirements.")
        sys.exit(0)
    if sys.argv[1:2] == ["--reviewed"]:
        try:
            pins = parse_pins(sys.argv[2:])
        except ValueError as error:
            sys.exit(str(error))
        findings = check(Path(__file__).resolve().parents[1], pins)
        for issue in findings:
            print(issue, file=sys.stderr)
        if findings:
            sys.exit("Reviewed revision check failed. No refs were changed.")
        print("Checked reviewed pins, origins, clean checkouts, root history and the release lock.")
        sys.exit(0)
    if sys.argv[1:]:
        sys.exit("Usage: check_launch.py [--reviewed home=SHA plugin=SHA gadget=SHA"
                 " | --inputs | --build PATH | --composition BUILD SDK PLAYER | --website BUILD SDK PLAYER PAGE]")
    findings = check(Path(__file__).resolve().parents[1])
    for issue in findings:
        print(issue, file=sys.stderr)
    if findings:
        sys.exit("Initial publication preflight failed. No refs were changed.")
    print("Checked roots, advertised refs and the release lock. Content and rights review remain separate.")
