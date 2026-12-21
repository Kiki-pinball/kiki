"""Windows application assets consumed by the public Full and Lite updaters."""
import hashlib
import re
import shutil

import public_inventory
import release_lock


APP = "kiki-gadget.exe"
APP_NOTICE = "THIRD_PARTY_COMPONENTS-kiki-gadget.md"
LITE_APP = "kiki-gadget-lite.exe"
PUBLIC_FEED = "https://github.com/Kiki-pinball/kiki/releases/latest/download/kiki-stable-feed.json"
MAX_BYTES = 256 << 20
# Public build numbers start above this fixed floor and follow the workflow's
# increasing run order. Never derive it from settings.
BUILD_FLOOR = 14


def public_number(run):
    if not re.fullmatch(r"[1-9][0-9]{0,9}", run):
        raise ValueError("Expected a positive workflow run number")
    number = BUILD_FLOOR + int(run)
    if number > 2**31 - 1:
        raise ValueError("Invalid Gadget build range")
    return number


def asset_names(record):
    number = record.get("gadget_build")
    if type(number) is not int or not BUILD_FLOOR < number <= 2**31 - 1:
        raise ValueError("Invalid public Gadget build number")
    version = record.get("gadget_version")
    if not release_lock.is_version(version):
        raise ValueError("Invalid Gadget version")
    return APP, LITE_APP


def check_catalog(binary, name, *, full=False):
    """A Gadget executable may contain only the approved public inventory.

    The catalog is compiled into both EXEs, so a stale generated source or an
    alternate CMake input must also be caught in a prebuilt candidate.
    """
    errors = public_inventory.binary_errors(name, binary)
    if errors:
        raise ValueError("Non-launch Gadget content: " + "; ".join(errors[:5]))
    # The public SD images are not encrypted, so no disk-encryption reader ships.
    lowered = binary.lower()
    for marker in ("no luks2 keyslot accepted", "the luks2 metadata header size is invalid", "luks key file"):
        if any(marker.encode(enc) in lowered for enc in ("ascii", "utf-16le")):
            raise ValueError(f"Disk-encryption reader in {name}")


def check_config(build, number, *, lite):
    cache = dict(re.findall(r"^(\w+):\w+=(.*)$", (build / "CMakeCache.txt").read_text(), re.M))
    for key in ("KIKI_STERN_CATALOG", "KIKI_STERN_CATALOG_CHECKS", "KIKI_ROM_SET_CATALOG",
                "KIKI_GADGET_ADAPTER_DIRS", "KIKI_CATALOG_DIR", "KIKI_CARD_PROVIDER_DIR",
                "KIKI_ASSETS_DIR", "KIKI_DRIVE_TITLE_CATALOG", "KIKI_IC_CATALOG",
                "KIKI_RUNTIME_OPTION_CATALOG", "KIKI_STERN_RELEASE_CATALOG"):
        if cache.get(key):
            raise ValueError(f"Unexpected Gadget input {key} in {build}")
    if (cache.get("KIKI_BUILD_RUN_NUMBER") != str(number)
            or cache.get("KIKI_DEFAULT_UPDATE_FEED") != PUBLIC_FEED
            or cache.get("KIKI_GITHUB_REHEARSAL", "OFF") != "OFF"
            or cache.get("KIKI_PUBLIC_PREVIEW", "OFF") != "OFF"
            or cache.get("KIKI_BUILD_ORIGIN") or cache.get("KIKI_RUNTIME_FEED")
            or cache.get("KIKI_UPDATE_PUBLIC_KEY_FILE")
            or (lite and (cache.get("KIKI_LITE_PACKAGE") or cache.get("KIKI_LITE_PUBLIC_RELEASES") != "ON"))):
        raise ValueError(f"Unexpected public update configuration in {build}")


def stage(out, gadget, record):
    full, lite = asset_names(record)
    check_config(gadget / "build/windows", record["gadget_build"], lite=False)
    check_config(gadget / "lite/build/windows", record["gadget_build"], lite=True)
    for build in (gadget / "build/windows", gadget / "lite/build/windows"):
        # Configure accepted only the SDK staged from this Kiki commit's runtime revision.
        approved = re.findall(r"^expected_sdk_revision:\w+=(.*)$", (build / "CMakeCache.txt").read_text(), re.M)
        if approved != [record["runtime_revision"]]:
            raise ValueError(f"Gadget in {build} was configured for another Kiki revision")
    package = gadget / "build/package"
    portable = gadget / "lite/build/portable"
    if not (portable / LITE_APP).is_file():
        raise ValueError(f"Missing {LITE_APP}. Check the Gadget revision in release.lock.json")
    shutil.copyfile(package / APP, out / full)
    shutil.copyfile(package / "licenses" / APP_NOTICE, out / APP_NOTICE)
    shutil.copyfile(portable / LITE_APP, out / lite)
    record["lite_sha256"] = file_hash(portable / LITE_APP)


def file_hash(path):
    with path.open("rb") as source:
        return hashlib.file_digest(source, "sha256").hexdigest()


def check_apps(folder, record):
    full, lite = asset_names(record)
    for name in (full, lite, APP_NOTICE):
        if not 0 < (folder / name).stat().st_size <= MAX_BYTES:
            raise ValueError(f"Invalid application size for {name}")
    if record["lite_sha256"] == file_hash(folder / full):
        raise ValueError("Full and Lite executables must differ")
    if file_hash(folder / lite) != record["lite_sha256"]:
        raise ValueError(f"Application payload mismatch in {lite}")
