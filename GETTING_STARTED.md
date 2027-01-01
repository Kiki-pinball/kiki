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

Gadget puts new SPIKE 2 ZIPs in `pinmame/roms/` next to the table. Kiki also
reads existing sets in `kiki/images/`. Keep either layout in place. To use a
shared folder, set `ImagesPath` to that folder. Leave the ROM zipped. A compact SPIKE 2 set contains `game`
and its assets at the top level, the system libraries under `root/` and
`boot/zImage`. ZIP entries must be stored without compression or encryption.
Kiki supplies the audio, graphics and video interfaces. There is no extra
system download.

Gadget names new ZIPs after the installation ID, for example
`deadpool_le-1.16.0.zip`. Keep existing ZIP names. For a table that
requests a profile, the plugin looks for its installation ZIP and extracted
folders first. Kiki can identify other SPIKE 2 ZIPs from the game inside.
If several editions match, [name the ZIP in the table](https://github.com/Kiki-pinball/kiki-vpx-plugin/blob/main/docs/installed-systems.md).

Kiki remembers its choice in `kiki-profiles.ini` in the ROM folder. If a
game starts with the wrong profile, select it in Gadget and open
**Game startup settings**. Choose **ROM profile**, save and restart the
game. Select **Automatic** to detect it again. VPX uses the same choice.
A read-only folder still works, but Kiki must identify the ROM again.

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

### Keep your progress

On Windows, Kiki uses `%LOCALAPPDATA%\Kiki\Saves\<installation-id>` for each
game revision. Tables running the same revision share that progress. On first
use, Kiki brings saves forward from the old table folder. A newer revision
can start from an earlier save while the original revision keeps its own copy.
Include `.kiki-state-v1` when backing up saves.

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
