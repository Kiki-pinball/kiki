# OpenH264 declaration provenance

Verified on 2026-10-26 against the primary
[Cisco OpenH264 repository](https://github.com/cisco/openh264).
The three vendored headers and `LICENSE` are byte-for-byte identical to
OpenH264 **v2.6.0**, at commit
[`652bdb7719f30b52b08e506645a7322ff1b2cc6f`](https://github.com/cisco/openh264/commit/652bdb7719f30b52b08e506645a7322ff1b2cc6f).
`git ls-remote https://github.com/cisco/openh264.git refs/tags/v2.6.0`
resolved that release tag to this commit during verification.

This establishes an exact upstream source match. It does not establish the
historical download date or uniquely identify the original checkout: unchanged
files may also occur in other upstream revisions. The separately configured
decoder binary version was not used as proof of header provenance.

## Files and immutable sources

| Vendored file | Upstream file at the verified commit | Bytes |
| --- | --- | ---: |
| `LICENSE` | [LICENSE](https://raw.githubusercontent.com/cisco/openh264/652bdb7719f30b52b08e506645a7322ff1b2cc6f/LICENSE) | 1295 |
| `wels/codec_api.h` | [codec/api/wels/codec_api.h](https://raw.githubusercontent.com/cisco/openh264/652bdb7719f30b52b08e506645a7322ff1b2cc6f/codec/api/wels/codec_api.h) | 21178 |
| `wels/codec_app_def.h` | [codec/api/wels/codec_app_def.h](https://raw.githubusercontent.com/cisco/openh264/652bdb7719f30b52b08e506645a7322ff1b2cc6f/codec/api/wels/codec_app_def.h) | 33380 |
| `wels/codec_def.h` | [codec/api/wels/codec_def.h](https://raw.githubusercontent.com/cisco/openh264/652bdb7719f30b52b08e506645a7322ff1b2cc6f/codec/api/wels/codec_def.h) | 7630 |

SHA-256 values below matched both the vendored bytes and the corresponding
upstream downloads, with no line-ending or whitespace normalization:

```text
dd5c1c9668512530fa5a96e4c29ac4033d70a7eeb0eed7a42fddb6dd794ebdbb  LICENSE
21f29b20c24f7c7946f2e243d0bc2532fb3542f6c28af338209477e70d9036c9  wels/codec_api.h
a40581a24263866dca19911928f7bc4eb354ff78d9dd56dbf0f55fc4fd923726  wels/codec_app_def.h
f974d269b5935e8dc7265b8bfc02f60e5185b4d6165d30541d2758a4506f1979  wels/codec_def.h
```

The upstream `LICENSE` and each header retain Cisco's copyright and source
license notices. No existing vendored file was changed by this verification.
This record concerns these declaration files and their license text; it does
not certify decoder binaries, patent coverage, or compatibility of a complete
distribution's licenses.

## Reproduce the comparison

Run this Python snippet from the repository root. It downloads the four small
files from the immutable commit and compares their raw bytes before reporting
the hashes. It does not write to the source tree.

```python
import hashlib
from pathlib import Path
from urllib.request import urlopen

revision = "652bdb7719f30b52b08e506645a7322ff1b2cc6f"
base_url = f"https://raw.githubusercontent.com/cisco/openh264/{revision}/"
vendored_root = Path("src/third_party/openh264")
files = {
    "LICENSE": "LICENSE",
    "wels/codec_api.h": "codec/api/wels/codec_api.h",
    "wels/codec_app_def.h": "codec/api/wels/codec_app_def.h",
    "wels/codec_def.h": "codec/api/wels/codec_def.h",
}
for vendored_path, upstream_path in files.items():
    with urlopen(base_url + upstream_path, timeout=30) as response:
        upstream_bytes = response.read()
    vendored_bytes = (vendored_root / vendored_path).read_bytes()
    if vendored_bytes != upstream_bytes:
        raise SystemExit(f"Upstream bytes differ: {vendored_path}")
    print(hashlib.sha256(vendored_bytes).hexdigest(), vendored_path)
```
