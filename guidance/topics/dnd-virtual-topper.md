# Dungeons & Dragons virtual topper

Select Dungeons & Dragons in Gadget, open **Topper**, then choose **Use the
Kiki topper**. It is offered even when a downloaded topper is already on.
You can also open **Manage toppers...**, select **Dungeons & Dragons LE's Kiki
topper**, and choose **Show this topper**. The built-in entry remains available
when another topper is selected or the topper is off. Switching sources keeps
downloaded images and videos so you can return to either choice later.

The three original photographs are a separate, approximately 51 MiB artwork
download. Gadget keeps the layout embedded and offers the topper before the
photos are installed. Choosing it downloads the pack (or imports its matching
ZIP) into `KikiData/assets/dnd_topper`, which survives application updates.
Existing enabled D&D Kiki toppers trigger a background download at startup;
off, video and image choices do not. Automatic selection downloads only when
the topper fitment is enabled and no installed video or static image takes
precedence. There is no extraction from older Gadget executables.

Failed or cancelled downloads preserve the saved choice. Open **Topper** and
choose the Kiki topper again to retry or import the pack. Startup retries an
enabled topper's missing pack next time. Table launches remain available while
photos are missing; the photo presentation becomes available on the next launch
after installation. User layout and artwork overrides keep their priority.

Choosing the Kiki topper enables its optional topper board and exports the photo
presentation to `kiki/topper` on a managed VPX launch. The export includes the
closed, treasure and Mimic photographs and their layout. An explicit Kiki choice
suppresses a downloaded topper video for that session; switching back restores
the saved media choice. The original source photos are unchanged, and the
renderer crop excludes the backglass.

The presentation uses thirteen independent letter outputs (324–336), bright
gold lit glyphs, and 280 ms transitions between the chest's endpoint contacts.
The game decides which outputs and contacts are active. The diagnostic Topper
test surface remains separate from this presentation.

This requires a VPX plugin with photo-scene layout version 2 support. Ship the
Gadget integration and matching plugin change together. An older plugin cannot
render the animated layout. The retained runtime ABI is unchanged.

## Decorative lighting

The scene also reads all 26 additional lighting channels from the D&D LE
1.11.0 output map, independently of the thirteen letters:

| Area | Kiki lamp IDs |
| --- | --- |
| Four torches, left to right | 344–347 |
| Gold, left front/back and right front/back | 337–340 |
| Warrior | 341 |
| Eyes, top/bottom | 342–343 |
| Chest left RGB / right RGB | 310–312 / 313–315 |
| Lid left RGB / center RGB / right RGB | 307–309 / 304–306 / 301–303 |

These are Kiki host IDs, not the firmware light-test numbers. Outputs 316–318
are motor controls and are deliberately excluded. Live levels drive feathered
illumination, including dimming to off; no free-running fake flicker is added.
Monochrome regions retain the photograph's details with a warm or colored halo.
RGB regions use each channel independently. The three lid positions have
separate fitted regions that blend with chest transitions. Light placement and
spill approximate the photographed hardware, not calibrated physical optics.
Manual chest previews leave all lighting under the game's control.

## Table mechanism hookup

The photographs do not drive the chest. A table running D&D LE 1.11.0 must feed
back T1 (treasure), T2 (teeth) and T3 (closed) from signed motor output 403.
Keep this feedback independent of whether the topper window is visible. A
stopped or hidden renderer must never stop the mechanism's contact updates.

The example below is the original virtual mechanism used for the local v0.091
integration. It expects the table's `ForceOldRom` flag and `newerImage` probe:
`ForceOldRom = False` plus a nonempty probe selects 1.11.0. If a table chooses
profiles differently, replace that gate with its explicit verified profile
selection. Do not enable this model for an unqualified older ROM.

Merge the example into the active table script. Call `DNDInitTopper` once after
`KikiStartGame True`, and `DNDUpdateTopper` from one existing 10 ms mechanism
Timer. Do not add a second `ChangedServos` consumer or duplicate a Timer handler.
The model samples the current motor value and advances with `GameTime`, so a
paused simulation does not accumulate travel. Carry these scoped additions
forward when upgrading the table; never overlay a complete older table script.

```vbscript
' D&D LE 1.11.0 virtual topper. Motor 403 is signed demand, not an angle.
' T1=gold, T2=teeth, T3=closed. The table owns these contacts even with no window.
' Four position units/second follows the qualified headless service model;
' physical travel speed remains uncalibrated. GameTime stops motion when VPX pauses.
Dim DNDTopperEnabled, DNDTopperPosition, DNDTopperLastTick, DNDTopperHoldUntil
Dim DNDTopperGoldContact, DNDTopperTeethContact, DNDTopperClosedContact

Sub DNDInitTopper()
    DNDTopperEnabled = Not ForceOldRom And Len(newerImage) > 0
    If Not DNDTopperEnabled Then Exit Sub
    DNDTopperPosition = 0
    DNDTopperLastTick = GameTime
    DNDTopperHoldUntil = GameTime + 60
    DNDTopperGoldContact = False
    DNDTopperTeethContact = False
    DNDTopperClosedContact = True
    Controller.SetSwitchById "T1", False
    Controller.SetSwitchById "T2", False
    Controller.SetSwitchById "T3", True
End Sub

Sub DNDUpdateTopper()
    If Not DNDTopperEnabled Then Exit Sub
    DNDAdvanceTopper GameTime, CLng(Controller.Servo(403))
End Sub

Sub DNDAdvanceTopper(ByVal nowMs, ByVal demand)
    Dim elapsed, previous, gold, teeth, closed
    elapsed = nowMs - DNDTopperLastTick
    DNDTopperLastTick = nowMs
    If elapsed <= 0 Then Exit Sub
    If elapsed > 50 Then elapsed = 50
    If nowMs < DNDTopperHoldUntil Then Exit Sub
    previous = DNDTopperPosition
    DNDTopperPosition = DNDTopperPosition + Sgn(demand) * elapsed * 0.004
    If DNDTopperPosition > 1 Then DNDTopperPosition = 1
    If DNDTopperPosition < -1 Then DNDTopperPosition = -1
    If previous <> 0 And previous * DNDTopperPosition <= 0 Then
        ' Keep the middle contact visible long enough for the guest scan to stop.
        DNDTopperPosition = 0
        DNDTopperHoldUntil = nowMs + 60
    End If
    gold = DNDTopperPosition >= 1
    teeth = DNDTopperPosition <= -1
    closed = Abs(DNDTopperPosition) < 0.000001
    If gold <> DNDTopperGoldContact Then Controller.SetSwitchById "T1", gold
    If teeth <> DNDTopperTeethContact Then Controller.SetSwitchById "T2", teeth
    If closed <> DNDTopperClosedContact Then Controller.SetSwitchById "T3", closed
    DNDTopperGoldContact = gold
    DNDTopperTeethContact = teeth
    DNDTopperClosedContact = closed
End Sub
```

The four-position-units/second speed follows the headless service qualification
for D&D LE 1.11.0; physical travel speed is not calibrated. The brief center
contact dwell lets the game stop at closed while traversing between endpoints.
The table adapter's endpoint, reversal, dwell, stop, pause and long timer-gap
tests passed. Live VPX gameplay acceptance remains pending.

For acceptance, verify advancing physics first. Exercise treasure, teeth and
close in the game's topper service test, then accumulate letters during play.
Check that only the corresponding letters brighten, the correct chest state
appears, and the game stops each movement without a motor fault. Hide/reopen the
Topper window and verify that the table's contacts continue to update. Do not
infer correct game behavior from the simulated presentation preview alone.

## Manual topper preview

The local v0.091 table script defaults to `DNDTopperManualEnabled = False`.
Normal play leaves all preview keys untouched. For debugging only, set it to
`True` and restart the table:

| Key | Preview |
| --- | --- |
| `[` | Previous state |
| `]` | Next state |

The cycle is **Automatic → Closed → Treasure → Mimic → Automatic**; `[` runs
it backward. Holding a key does not repeat. Ctrl/Shift/Alt combinations pass
through without changing the preview. These are table play-event handlers,
not editor shortcuts or global hotkeys.

Edit `DNDTopperPreviousKey` (26) and `DNDTopperNextKey` (27) to rebind using
DirectInput scan codes, or set either to `0` to unassign it. Restart the table
after edits. Reserved game/service bindings are protected; duplicate preview
bindings keep the first assignment. Brackets are unassigned in the reviewed
VPX configuration, but check custom mappings and table-specific controls.
The old U/I/O/Y bindings are removed; O is VPX Debug Balls and T is mechanical
tilt, so neither is a suitable mnemonic preview default.

The matching plugin exposes `Controller.TopperPreviewState`: -1 automatic,
0 closed, 1 treasure, 2 mimic for this layout. Manual selections latch and use
the same smooth transitions. Letter lighting stays live, and the motor/contact
model continues updating normally. Returning to automatic restores the game's
current endpoint. Manual preview does not change game switches or scoring.
The plugin's `docs/examples/dnd-topper-preview.vbs` owns the reusable helper;
its first-line KeyDown/KeyUp hooks consume only enabled preview bindings.

## Adjusting the look

The current review preset sets `lightDarkening` to **0.195**, reducing the
original decorative darkening by 75%. Chest and lid RGB regions use `spread`
**2.4**, with a gradual falloff beyond their original rectangles. Letter
contrast remains controlled separately.

Both values live in `topper-layout.json`. Adjusting them does not require new
photographs or another plugin build: regenerate a preview, then restart the
table to reload its layout. Gadget exports its built-in copy on managed launches,
so keep desired defaults in the presentation resource too; distributing those
updated defaults requires a Gadget package. The source photographs stay intact.
