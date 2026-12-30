"""Probe the compiled public host contract before opening a session."""
import ctypes as c
from pathlib import Path
import re
import sys

u, s = c.c_uint32, c.c_char_p


class Identity(c.Structure):
    _fields_ = [("size", u), ("abi", u), ("library", s), ("build", s), ("profiles", u)]


class Profile(c.Structure):
    _fields_ = [("size", u), ("abi", u), ("formats", u), ("index", u),
                ("system", s), ("id", s), ("game", s), ("version", s),
                ("title", s), ("capabilities", c.c_uint64)]


def require(ok, reason):
    if not ok:
        raise ValueError(reason)


def probe(library, sdk):
    header = (sdk / "kiki_host_catalog.h").read_text()
    names = re.findall(r"KIKI_HOST_CALL (kiki_host_\w+)\(", header)
    # The reviewed export set is checked at release (tools/public_inventory.py); here
    # the DLL must export every function its own header declares.
    require(names and len(names) == len(set(names)) and "kiki_host_prepare" in names, "Unexpected API surface")
    require("#define KIKI_HOST_CAP_PREPARED_GAME (16384)" in header, "Prepared game bit")
    for name in names:
        require(getattr(library, name, None) is not None, name)
    expected, revision, cpu, count = (sdk / "identity.txt").read_text().splitlines()
    require((expected, cpu) == ("kiki_runtime", "A32") and count.isdigit(), "Wrong edition")
    identity = library.kiki_host_get_identity
    identity.argtypes = [c.POINTER(Identity)]
    at = library.kiki_host_profile_at
    at.argtypes = [u, c.POINTER(Profile)]
    find = library.kiki_host_find_profile
    find.argtypes = [s, s, c.POINTER(Profile)]
    for typ, call in ((Identity, identity), (Profile, lambda p: at(0, p))):
        for size, abi in ((c.sizeof(typ) - 1, 4), (c.sizeof(typ), 9)):
            data = typ(size, abi)
            before = bytes(data)
            require(call(c.byref(data)) == -2 and bytes(data) == before, "Incompatible ABI accepted")
    result = Identity(c.sizeof(Identity), 4)
    require(identity(c.byref(result)) == 0 and result.library == expected.encode()
            and result.build == revision.encode() and result.profiles == int(count), "Identity mismatch")
    ids = set()
    for i in range(result.profiles):
        row = Profile(c.sizeof(Profile), 4)
        require(at(i, c.byref(row)) == 0 and row.system == b"spike2" and row.index == i
                and row.id and row.id not in ids, "Catalog drift")
        require(not row.capabilities & 16384, "Direct profile marked prepared")
        require(row.capabilities & 32768, "Missing connected players support")
        ids.add(row.id)
        other = Profile(c.sizeof(Profile), 4)
        require(find(row.system, row.id, c.byref(other)) == 0 and other.index == i, "Round trip")
    require(at(result.profiles, c.byref(row)) == 1, "Unlisted profiles")
    require(find(b"unknown", row.id, c.byref(other)) == -3, "Unlisted system")
    require(ids == set(re.findall(rb'"([^"]+)"', (sdk / "kiki_profile_manifest_ids.inc").read_bytes())),
            "Catalog differs from generated registry")


if __name__ == "__main__":
    dll, sdk = map(Path, sys.argv[1:])
    probe(c.CDLL(str(dll.resolve(strict=True))), sdk)
