# Kiki

Kiki runs SPIKE 2 game software inside Visual Pinball X.
VPX simulates the table and ball. Kiki runs the rules, scoring, displays and sound.

[Get started on Windows](GETTING_STARTED.md) · [Downloads](https://github.com/Kiki-pinball/kiki/releases/latest) · [Get help](#get-help)[\*](https://www.youtube.com/watch?v=l60MnDJklnM "Seriously.") · [Contribute](CONTRIBUTING.md)

## Choose a Windows download

Open the [latest release](https://github.com/Kiki-pinball/kiki/releases/latest)
and choose a Windows x64 download. Replace `<tag>` with the release tag, including its leading `v`.

| I want to | Download | First step |
| --- | --- | --- |
| Manage games or test a table | [`kiki-gadget.exe`](https://github.com/Kiki-pinball/kiki/releases/latest/download/kiki-gadget.exe) | Run Full directly and choose Guided Setup. |
| Set up one table at a time | [`kiki-gadget-lite.exe`](https://github.com/Kiki-pinball/kiki/releases/latest/download/kiki-gadget-lite.exe) | Save Lite in a writable folder and run it directly. |
| Play a prepared table directly in VPX | `kiki-vpx-plugin-<tag>-windows-x64.zip` | [Install the complete plugin folder](GETTING_STARTED.md#2-install-the-plugin-and-runtime-together). |

Guided Setup downloads the matching plugin and runtime. To install them manually
through Full, save `kiki-stable-feed.json` beside the plugin ZIP from the same
release and choose **Install plugin from ZIP** in **Installations**.

## Play a table

Use Visual Pinball X 10.9 BGFX for Windows x64, a compatible table and your
own prepared game and system files for the edition and version it requests.
The Windows plugin ZIP includes the matching emulator and supporting files.
It does not include games, keys, tables or a card-image converter.

Follow the [manual setup guide](GETTING_STARTED.md#3-prepare-the-game) for
an extracted installation or a self-contained ZIP. Then open the `.vpx`
file directly in VPX or your usual front end. Playback works offline without
an account or a separate application.

For table scripts and device integration, see the
[table author guide](https://github.com/Kiki-pinball/kiki-vpx-plugin/blob/main/docs/table-script.md).
For setup, porting and troubleshooting examples, browse the
[Table Guidance topics](guidance/topics) or [suggest a correction](guidance/CONTRIBUTING.md).

## Source code

| Project | What it does |
| --- | --- |
| [Kiki VPX plugin](https://github.com/Kiki-pinball/kiki-vpx-plugin) | Connects table scripts and VPX devices to the emulator |
| [Kiki runtime](runtime) | Host API and composition tools |
| [SPIKE Common](systems/spike-common) | Shared devices and media |
| [SPIKE 2](systems/spike2) | Runs SPIKE 2 game software |
| [Gadget and Gadget Lite](https://github.com/Kiki-pinball/kiki-gadget) | Prepare games, manage a library and test tables |

## Build locally

Run `bash build.sh --local` from a checkout of this repository. It builds the runtime from this checkout, runs its tests and stages the host SDK in `build/local/sdk/`. It does not install anything.

- **Windows x64** — In MSYS2 UCRT64, install the tools below, then run
  `bash build.sh --local` in the same shell.
  ```bash
  pacman -S --needed git curl tar bzip2 make perl mingw-w64-ucrt-x86_64-{gcc,nasm,cmake,python,ninja}
  ```
- **Linux x64** — On Ubuntu 24.04, install the packages below and run
  `bash build.sh --local`.
  ```bash
  sudo apt install build-essential cmake ninja-build git ca-certificates python3 pkg-config bzip2 curl nasm libegl1-mesa-dev libgles2-mesa-dev libgl1-mesa-dri
  ```

Each host builds against the staged SDK. On Windows, build Gadget Full and Lite from the same parent folder with `bash kiki-gadget/build.sh --local --sdk "$PWD/kiki/build/local/sdk"` after staging Kiki. To build the plugin too, place `kiki` and `kiki-vpx-plugin` side by side and run these commands from their parent. The plugin output lives in `kiki-vpx-plugin/build/local/stage/`.

```bash
bash kiki/build.sh --local
bash kiki-vpx-plugin/build.sh --local --sdk "$PWD/kiki/build/local/sdk"
```

Without `--local`, `build.sh` requires a clean official checkout and builds a candidate into `build/runtime/` and `build/sdk/`. A plugin candidate requires `PROJECT_HOME` set to the approved `kiki` commit and an SDK staged from it; `release.lock.json` names the plugin and Gadget commits of a public release.

The runtime uses Dynarmic A32 on x86-64. Linux
x64 still needs host qualification. Native ARM64 hosts, including Apple
Silicon, have no supported runtime or VPX package.

## FFmpeg and matching source

The runtime and VPX topper use the same static FFmpeg build. Players need
no extra downloads. Each Windows release links the exact project commits and provides
`Kiki-Dependencies.zip` with matching dependency sources, Windows relink kits and
[rebuild instructions](tools/REBUILD.md). Keep those commits publicly available
for as long as the binaries are offered.

`systems/spike-common/src/cmake/KikiFFmpeg.cmake` pins the release URL and SHA-256.
Never select a moving version. For a proposed change, verify the upstream
archive, update the pin and reuse check together, and build from a fresh
directory. Compare the existing video and topper tests, playback, CPU use
and frame timing against the previous build on the same machine. Record the
benefit and any regressions in the change review before advancing the plugin
pin. A system FFmpeg command may generate test inputs but is never shipped.

## Get help

[Search existing issues](https://github.com/Kiki-pinball/kiki/issues) across all
three projects. If you cannot find a match, choose the closest report.

- [Report a problem](https://github.com/Kiki-pinball/kiki/issues/new?template=01-problem.yml) with setup, playback or an update.
- [Correct a guide](https://github.com/Kiki-pinball/kiki/issues/new?template=02-guidance.yml) if a step is unclear or a link is broken.
- [Suggest an improvement](https://github.com/Kiki-pinball/kiki/issues/new?template=03-idea.yml) for players or table authors.

Before posting, remove personal details and local paths from logs and
screenshots. Keep game files, keys and account information out of reports.

## Release checks

Maintainers should follow the [Windows release procedure](tools/RELEASE.md)
and resolve the [dependency review](runtime/THIRD_PARTY_COMPONENTS.md)
before distributing binaries.

## License

Copyright (C) 2026 Kiki Project contributors.

Original Kiki code and documentation are licensed under the
[GNU General Public License](COPYING), version 3 or any later version
(GPL-3.0-or-later), without warranty. Existing third-party terms and notices
remain in effect. This grant excludes branding, artwork and game data.
