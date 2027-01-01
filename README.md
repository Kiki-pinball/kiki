# Kiki

Kiki is a SPIKE 2 pinball emulator for Visual Pinball X (VPX).
VPX simulates the table and the ball. Kiki runs the original game code,
which handles the rules, scoring, displays and sound.

When a ball hits a target, the table script reports the switch through
the Kiki plugin. The game decides how many points to award and which
lamps to light. The plugin passes lamp and coil commands back to the table.

Playing a table currently requires VPX. We plan to add support for
[Visual Pinball Engine (VPE)](https://github.com/freezy/VisualPinball.Engine).

[Get started on Windows](GETTING_STARTED.md) · [Downloads](https://github.com/Kiki-pinball/kiki/releases/latest) · [Get help](#get-help)[\*](https://www.youtube.com/watch?v=l60MnDJklnM "Seriously.") · [Contribute](CONTRIBUTING.md)

## Choose a Windows download

On Windows x64, you can use Gadget to set up VPX or install the plugin yourself.
Both use the same emulator.

| Setup | Download | First step |
| --- | --- | --- |
| Gadget | [`kiki-gadget.exe`](https://github.com/Kiki-pinball/kiki/releases/latest/download/kiki-gadget.exe) | Open the library for **Run ROM** or use **Guided Setup** for VPX. |
| Manual | `kiki-vpx-plugin-<tag>-windows-x64.zip` from the [latest release](https://github.com/Kiki-pinball/kiki/releases/latest) | [Copy the complete plugin folder](GETTING_STARTED.md#2-install-the-plugin-and-runtime-together) into your VPX installation. |

In the ZIP filename, `<tag>` is the release version including the leading `v`.
**Windows users only need the EXE.** Gadget includes the runtime and VPX
plugin. With your own prepared game, use **Run ROM** offline without VPX.
For tables, select your existing VPX installation and install the included
plugin. Downloading VPX itself requires internet access.

To install a separate package, choose **Installations → Install plugin from ZIP**
and select the matching Windows plugin ZIP. Automatic updates read the signed
feed directly. No other release files are needed for setup.

## Linux and macOS

The [latest release](https://github.com/Kiki-pinball/kiki/releases/latest)
lists the available kits for Linux x64, Intel Macs and Apple Silicon Macs.
Each kit contains Gadget, the matching VPX plugin and runtime, and a setup
guide. The [Linux and macOS instructions](https://kiki-pinball.com/#setup/lite)
show which files to open on each system.

Apple has not notarized the Mac builds. macOS may warn you or block
Gadget or the VPX plugin.

## Plugin and runtime downloads

For manual VPX setup, use `kiki-vpx-plugin-<tag>-<platform>.<ext>` and copy
the whole `kiki` folder into VPX's `plugins` directory. It includes the runtime.
For another host, use `kiki-runtime-<tag>-<platform>.<ext>`. Linux uses
`.tar.gz`, Windows and macOS use `.zip`. The runtime and any bundled
graphics libraries are in `kiki/`. The top-level `BUILD.txt` names
the runtime revision and host ABI. Check the release assets for available
platforms (`windows-x64`, `linux-x64`, `macos-x64`, `macos-arm64`).

## Play a table

You need VPX 10.9 BGFX, a compatible table and your own game files.
Kiki reads compact VPMU SPIKE 2 sets, full Kiki ZIPs and existing extracted
installations. Check which edition and firmware the table author tested. Some games in the [profile list](https://kiki-pinball.com/#profiles)
have no playable VPX table yet.

The downloads don't include games, keys or tables. The VPX plugin can't
convert a raw card image. The [Windows setup guide](GETTING_STARTED.md#3-prepare-the-game)
shows where to put an extracted game or a self-contained ZIP.

In Gadget, **Run ROM** starts the game without opening the table. If the
game reaches its idle display, you know it can start with those files.
Open the `.vpx` file in VPX to check the switches, lamps and coils.
Once the table is set up, you can play offline through VPX or your usual
front end. You don't need an account or a running copy of Gadget.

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
| [Gadget](https://github.com/Kiki-pinball/kiki-gadget) | Prepare games, manage a library and test tables |

## Build locally

Install the tools for your platform, then run the same two commands on
Windows, Linux or macOS from the folder where you want the projects.

**Windows x64** — Install [MSYS2](https://www.msys2.org/) and open **MSYS2 UCRT64**.
[Update MSYS2](https://www.msys2.org/docs/updating/) with `pacman -Syu`.
If it closes the terminal, reopen UCRT64 and repeat the update.

```bash
pacman -S --needed git curl tar bzip2 make perl mingw-w64-ucrt-x86_64-{gcc,nasm,cmake,python,ninja}
```

**Ubuntu 24.04 x64**

```bash
sudo apt update
sudo apt install build-essential cmake ninja-build git ca-certificates python3 pkg-config bzip2 curl nasm \
  libegl1-mesa-dev libgles2-mesa-dev libgl1-mesa-dev libgl1-mesa-dri libglu1-mesa-dev \
  libx11-dev libxft-dev libxext-dev libxinerama-dev libxcursor-dev libxrender-dev libxfixes-dev \
  libpango1.0-dev libssl-dev libcurl4-openssl-dev libarchive-dev libwebkit2gtk-4.1-dev libasound2-dev
```

**macOS Intel or Apple Silicon** — Install the Xcode command line tools
with `xcode-select --install`, then use [Homebrew](https://brew.sh/).

```bash
brew install cmake ninja nasm openssl@3 python
```

### Get the source and build

```bash
git clone https://github.com/Kiki-pinball/kiki.git
bash kiki/develop.sh
```

The script clones missing `kiki-vpx-plugin` and `kiki-gadget` siblings from
`main`. It builds the current files, including uncommitted edits, and runs
the local tests. It leaves existing checkouts on their current branches and
doesn't install anything. Use `bash kiki/develop.sh --sources-only` to
fetch missing projects without building.

| Output | Directory |
| --- | --- |
| Runtime and SDK | `kiki/build/local/sdk/` |
| VPX plugin | `kiki-vpx-plugin/build/local/stage/` |
| Windows Gadget | `kiki-gadget/build/local/package/` |
| Linux and macOS Gadget Lite | `kiki-gadget/build/local/lite/` |

Rerun `bash kiki/develop.sh` after editing. To update all three checkouts
from their tracked branches first, run this from their parent folder.

```bash
for repo in kiki kiki-vpx-plugin kiki-gadget; do git -C "$repo" pull --ff-only || break; done
```

For the runtime alone, run `bash kiki/build.sh --local`. The combined build
records the three Git revisions and marks modified checkouts in
`kiki/build/local/BUILD.txt`. It doesn't save the edits themselves.
[Release preparation](tools/RELEASE.md#release-a-version) records exact host
commits in [release.lock.json](release.lock.json). Development ignores those
release pins. Third-party dependencies stay at the versions the project selects.

On x86-64, the runtime uses Dynarmic to execute the game's 32-bit ARM code.

## FFmpeg and matching source

The runtime and VPX topper use the same static FFmpeg build. Players need
no extra downloads. Each Windows release links the exact project commits and provides
a [versioned source archive](https://github.com/Kiki-pinball/kiki/releases/tag/developer-files)
with matching dependency sources, Windows relink kits and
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

We use [one issue tracker](https://github.com/Kiki-pinball/kiki/issues)
for the emulator, VPX plugin and Gadget. If someone has reported the
same problem, add your findings there. Otherwise, choose a form below.

- [Report a problem](https://github.com/Kiki-pinball/kiki/issues/new?template=01-problem.yml) with setup, playback or an update.
- [Correct a guide](https://github.com/Kiki-pinball/kiki/issues/new?template=02-guidance.yml) if a step is unclear or a link is broken.
- [Suggest an improvement](https://github.com/Kiki-pinball/kiki/issues/new?template=03-idea.yml) for players or table authors.

For a table problem, include your Kiki and VPX versions, the table,
the game profile and the steps that reproduce it. If the game won't
start, tell us whether it starts with **Run ROM** in Gadget.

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
