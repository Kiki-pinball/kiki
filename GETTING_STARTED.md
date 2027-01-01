# Play your first Kiki table on Windows

If the table already works, open it in VPX as usual. You can skip setup.

## 1. Check the table requirements

Use Visual Pinball X 10.9 BGFX for Windows x64. Check the table author's
instructions for the game edition and software version. For example,
`GAME_LE/1.15.0` requests the LE edition running version 1.15.0.

Use your own compact VPMU SPIKE 2 ZIP, a full Kiki ZIP or an existing
extracted installation. [Gadget](https://github.com/Kiki-pinball/kiki-gadget)
can prepare a compact set from a card image. Keep any keys private.
The plugin reads prepared sets directly.

## 2. Install the plugin and runtime together

1. Close VPX. Open [Kiki releases](https://github.com/Kiki-pinball/kiki/releases/latest) and download the Windows VPX plugin ZIP.
2. Extract the ZIP. Copy its entire `kiki` folder into the `plugins` folder of the VPX installation you use to play.
3. Check that `plugins/kiki/kiki-plugin.dll` and `plugins/kiki/kiki_runtime.dll` are side by side. Keep the supporting files and `assets` folder with them.

When upgrading, back up your settings and saves first. Keep the plugin
and runtime from the same ZIP.

## 3. Prepare the game

If the edition and version already work, keep your existing paths and saves.
For an existing table, lowercase its profile and replace the slash with a
dash to get the installation ID. For example, `GODZILLA_LE/1.16.0` becomes
`godzilla_le-1.16.0`.

### Use a prepared ROM set

Put the ZIP in `kiki/images/` next to the table or point `ImagesPath` at
your ROM folder. Leave it zipped. A compact SPIKE 2 set contains `game`
and its assets at the top level, the system libraries under `root/` and
`boot/zImage`. ZIP entries must be stored without compression or encryption.
Kiki supplies the audio, graphics and video interfaces. There is no extra
system download.

The plugin looks for a standard set name such as `dpool_116h.zip` for
`DEADPOOL_LE/1.16.0`, then `deadpool_le-1.16.0.zip`, then an existing
extracted installation. If none is present, it can also select a nearby
version or a single modified set. With several variants, specify the desired
[set name in the table](https://github.com/Kiki-pinball/kiki-vpx-plugin/blob/main/docs/installed-systems.md).
Kiki chooses a likely profile at launch. A different revision can still
behave differently from the one the table author tested.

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

### Keep saves separate

On first launch Kiki creates `kiki/states/<installation-id>/` beside the table.
Leave the new version's save folder absent until then. Back up existing saves,
including `.kiki-state-v1`. If Kiki reports a missing or mismatched identity,
preserve the original folder and choose a fresh save location to test.
Never copy the marker between profiles.

For shared folders, set `ImagesPath` and `StatesPath` under `[Plugin.Kiki]`
in the table INI. Each points to a **parent** folder, either absolute or
relative to the table. For example, `ImagesPath = D:\Pinball\Images` puts
the Godzilla ZIP at `D:\Pinball\Images\godzilla_le-1.16.0.zip`. If neither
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
installation from step 2 and the game edition the table expects. See the [plugin configuration guide](https://github.com/Kiki-pinball/kiki-vpx-plugin#configuration)
or [report the problem](https://github.com/Kiki-pinball/kiki/issues/new).
