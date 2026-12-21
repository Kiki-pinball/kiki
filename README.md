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
| Gadget | [`kiki-gadget.exe`](https://github.com/Kiki-pinball/kiki/releases/latest/download/kiki-gadget.exe) | Run the EXE and choose **Guided Setup** to install VPX or select an existing copy. |
| Manual | `kiki-vpx-plugin-<tag>-windows-x64.zip` from the [latest release](https://github.com/Kiki-pinball/kiki/releases/latest) | [Copy the complete plugin folder](GETTING_STARTED.md#2-install-the-plugin-and-runtime-together) into your VPX installation. |

In the ZIP filename, `<tag>` is the release version including the leading `v`.
Guided Setup downloads the matching plugin and runtime. If you already have
the ZIP and want Gadget to install it, save `kiki-stable-feed.json` from the
same release beside the ZIP. In **Installations**, choose **Install plugin from ZIP**.

If you used Gadget Lite on Windows, run `kiki-gadget.exe` and select your
existing VPX installation. Keep your game and save folders. The final
Windows Lite update only displays a retirement notice.

## Linux and macOS (experimental)

The [latest release](https://github.com/Kiki-pinball/kiki/releases/latest)
includes separate kits for Linux x64, Intel Macs and Apple Silicon Macs.
Each kit contains Gadget, the matching VPX plugin and runtime, and a setup
guide. The [Linux and macOS instructions](https://kiki-pinball.com/#setup/lite)
show which files to open on each system.

Apple has not notarized the Mac builds. macOS may warn you or block
Gadget or the VPX plugin.

## Play a table

You need VPX 10.9 BGFX, a compatible table and your own prepared game and
system files. Check the table author's instructions for the exact edition
and firmware version. Some games in the [profile list](https://kiki-pinball.com/#profiles)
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

Run `bash build.sh --local` from the root of this repository. It builds
the runtime, runs its tests and stages the host SDK in `build/local/sdk/`.
It does not install anything.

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

The VPX plugin and Gadget both build against the staged SDK. To build
the plugin, put `kiki` and `kiki-vpx-plugin` side by side and run these
commands from their parent folder. The first command stages the SDK.
You can skip it if you just built the runtime above.

```bash
bash kiki/build.sh --local
bash kiki-vpx-plugin/build.sh --local --sdk "$PWD/kiki/build/local/sdk"
```

The plugin output is in `kiki-vpx-plugin/build/local/stage/`. On Windows,
put `kiki-gadget` alongside `kiki` and run the following command from the
same parent folder to build Gadget and the Windows Lite retirement notice.

```bash
bash kiki-gadget/build.sh --local --sdk "$PWD/kiki/build/local/sdk"
```

Without `--local`, `build.sh` requires a clean official checkout and writes
the release candidate to `build/runtime/` and `build/sdk/`. For a plugin
candidate, set `PROJECT_HOME` to the [runtime revision](tools/RELEASE.md#check-an-existing-windows-build-locally)
of the approved checkout. The plugin checks that the SDK matches that
revision. A documentation change alone doesn't change the runtime revision.
[`release.lock.json`](release.lock.json) lists the plugin and Gadget commits
for the release.

On x86-64, the runtime uses Dynarmic to execute the game's 32-bit ARM code.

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
