# Play your first Kiki table on Windows

If the table already works, open it in VPX as usual. You can skip setup.

## 1. Check the table requirements

Use Visual Pinball X 10.9 BGFX for Windows x64. Check the table author's
instructions for the game edition and software version. For example,
`GAME_LE/1.15.0` requests the LE edition running version 1.15.0.

Check the edition and version in the [SPIKE 2 catalog](https://github.com/Kiki-pinball/kiki/tree/main/systems/spike2/src/games/spike2).

You need a compatible table and your own **prepared game and matching
system files**. Use [Gadget](https://github.com/Kiki-pinball/kiki-gadget#first-run)
to manage your library or [Lite](https://github.com/Kiki-pinball/kiki-gadget/blob/main/lite/README.md)
to set up one table. Keep any keys private. The plugin does not convert card images. If you only have a raw
card download, you still need a prepared installation before you can play.

## 2. Install the plugin and runtime together

1. Close VPX. Open [Kiki releases](https://github.com/Kiki-pinball/kiki/releases/latest) and download the Windows VPX plugin ZIP.
2. Extract the ZIP. Copy its entire `kiki` folder into the `plugins` folder of the VPX installation you use to play.
3. Check that `plugins/kiki/kiki-plugin.dll` and `plugins/kiki/kiki_runtime.dll` are side by side. Keep the supporting files and `assets` folder with them.

When upgrading, back up your settings and saves first. Keep the plugin
and runtime from the same ZIP.

## 3. Prepare the game

If the edition and version already work, keep your existing paths and saves.
Otherwise find the exact profile the table requests. Lowercase its name and
replace the slash with a dash. For example, `GODZILLA_LE/1.16.0` becomes
`godzilla_le-1.16.0`. Use that ID for **one** of the following layouts on
either generation.

### Use an extracted installation

Place the **complete matching system** in the versioned folder beside the
table. Here are the important paths in a Godzilla installation.

```text
Tables/
  MyTable.vpx
  MyTable.ini
  kiki/
    images/
      godzilla_le-1.16.0/
        games/godzilla_le/game
        data/
        connectivity/
        tmp/
        var/tmp/
        ...other matching system and game files
```

Keep exactly one `games/<game-directory>/game` executable per installation.
The internal game directory comes from the game itself. Keep its original
name, contents and links. The four writable directories shown above supply
the initial state. Empty replacements cannot supply missing game data.

### Use a prepared ROM set

Put the complete ZIP in `kiki/images/` and leave it zipped. For example,
`GODZILLA_LE/1.14.0` uses `kiki/images/godzilla_le-1.14.0.zip`.
The plugin also recognizes established set names such as `dpool_116h.zip`
for `DEADPOOL_LE/1.16.0`. A recognized set name takes priority, followed by
the installation-ID ZIP and then the extracted installation. A broken
preferred copy stops startup. Check that copy before trying another.

A Kiki ROM set uses stored, unencrypted ZIP entries. The game executable
`game` and its files are at the top level. The matching system is under
`root/`, including `root/data/`, `root/connectivity/`, `root/tmp/` and
`root/var/tmp/`. Preserve the original boot files, permissions and links during preparation.
Renaming an SD card download or a partial PinMAME ZIP will not supply these files.

### Keep saves separate

On first launch Kiki creates `kiki/states/<installation-id>/` beside the table.
Leave the new version's save folder absent until then. Back up existing saves,
including `.kiki-state-v1`. If Kiki reports a missing or mismatched identity,
preserve the original folder and choose a fresh save location to test.
Never copy the marker between profiles.

For shared folders, set `ImagesPath` and `StatesPath` under `[Plugin.Kiki]`
in the table INI. Each points to a **parent** folder, either absolute or
relative to the table. For example, `ImagesPath = D:\Pinball\Images` puts
the Godzilla ZIP at `D:\Pinball\Images\godzilla_le-1.14.0.zip`. If neither
setting is present, an existing `kiki/root` and `kiki/state` layout still works.

## 4. Open the table

Check the table's INI file for the following setting. Add it if missing,
preserving other settings and any existing section.

```ini
[Plugin.Kiki]
Enable = 1
```

Open the table directly in VPX. An existing Kiki table already
specifies its profile. Leave its script unchanged.

If it fails to start, check that VPX is using the
installation from step 2 and that the table's profile matches the installed
edition and version. See the [plugin configuration guide](https://github.com/Kiki-pinball/kiki-vpx-plugin#configuration)
or [report the problem](https://github.com/Kiki-pinball/kiki/issues/new).
