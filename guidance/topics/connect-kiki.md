# Connect a new or existing table to Kiki

Use this recipe when the exact game, edition and ROM version already have a
machine profile. It covers a blank VPX table, a conversion from another controller
or scripted rules, and an existing Kiki table needing integration repairs. It does
not add a machine profile. A profile in source is not proof that the installed
runtime contains it or that a physical table is complete.

Humans and AI agents follow the same steps and use the same
[bootstrap template](../../tools/vpx/examples/kiki-bootstrap.vbs), shown verbatim
in this topic's **Code** tab. The template is a starting point, not a playable
table. Its physical-state hook deliberately raises an error until implemented.
Read the [plugin controller guide](https://github.com/Kiki-pinball/kiki-vpx-plugin/blob/main/docs/table-script.md)
and `assets/kikicontroller.vbs` from the plugin version you are targeting. The
linked development guide is the API authority; this recipe applies that contract
to table construction. The plugin works directly in VPX without Gadget.

## 1. Establish the exact inputs

Record the ProfileId, edition, ROM/image version, manual revision, table path and
hash, plugin/runtime versions and hashes, and the loader actually used. Select
runtime source explicitly with `--kiki-src` or `KIKI_SOURCE_DIR` for the
[inventory tools](table-workflow.md#inventory-and-mapping-evidence). Do not infer
a source checkout or choose a profile from the table filename.

Make a device ledger: family, manual/service ID, purpose, VPX object, input event
or output callback, closed/open polarity or output units, feedback owner,
mapping evidence and verification status. Account for every input/output needed
by the table and identify missing geometry or profile support. Node addresses,
old ROM IDs and names such as `sw29` are not substitutes for verified mappings.
Motor and lamp IDs can share a numeral without identifying the same device.

Preserve the original `.vpx` and companion family. For an existing table, prepare
one versioned sibling using the [workflow](table-workflow.md#prepare-and-implement).
For a new table, save it in the intended table directory. In either case record
the actual table object name and whether VPX executes the embedded script or a
same-named `.vbs`; keep those copies aligned when delivering. Inspect inherited
handlers, controller loads, timers, ball helpers, physics and mechanical audio
before deciding what to replace.

## 2. Prepare the objects and installation

Enable Kiki in the table's same-named `.ini` or VPX settings:

```ini
[Plugin.Kiki]
Enable = 1
```

Stage the exact image using the plugin's
[installation and configuration instructions](https://github.com/Kiki-pinball/kiki-vpx-plugin/blob/main/README.md).
Keep the playable `.vpx` beside its `kiki/` folder and companions, not inside
a work subfolder. Use the bundled loader; check for a table-local
`kikicontroller.vbs` override, which takes precedence. Do not copy a donor loader.

| Starting point | Editor work before script integration |
| --- | --- |
| New table | Create one Timer item named `KikiTimer`, plus the actual playfield, sensors, mechanisms and saved Ball objects. The loader initializes its poll timer. |
| Existing table | Retain its `PinMAMETimer` or use `KikiTimer`, never both. Preserve unrelated physics/audio timers. Inspect custom timer handlers before changing them. |
| Either | Add or retain one output reader for lamps/GI/motors, with verified object mappings. Preserve protected VLM layers. Configure the ROM display and audio path separately. |

VBScript declarations do not create editor objects. Prefer saved editor Ball
objects and verify that extraction/assembly preserves them. Scripted cold-start
seeding is a documented compatibility fallback only, never an extra seed beside
saved balls. Keep the same physical balls through play and reset; use
[physical mechanics](table-mechanics.md) and the
[trough component](physical-trough-reference.md) for construction.

## 3. Add or merge the bootstrap

Copy the Code template once for a new table. In a port, merge each step into the
existing handler rather than appending duplicate declarations or Subs. Replace
`Table1` with the actual table name, `REPLACE_WITH_EXACT_PROFILE_ID` with the exact
ProfileId, and the sample ball size/mass with verified values.

| Location | What to add or replace |
| --- | --- |
| Top of script | Declare `BallSize`, `BallMass` and core options before `LoadKiki`, which evaluates them while loading core.vbs. Create `Kiki.Controller` once to inject the loader, then call `LoadKiki` once. Do not hide bootstrap errors with blanket error suppression. |
| Old controller setup | Remove `controller.vbs`, the old machine-script load, `LoadVPM`, old controller creation and external emulator startup. Retain working physics/audio/animation dependencies. `cGameName`, if used for table settings, is not the Kiki identity. |
| Callback registration | Register verified coil handlers after `LoadKiki`; implement every named Sub. Use `KikiAddSolenoid` for IDs above the core.vbs callback range, noting its polling limits. |
| `_Init` | Call `KikiInit Me`, then `KikiStartGame True`. Check `Controller.Running`, initialize physical helpers, publish actual occupied/rest contacts and register verified flipper EOS once. Retain sensor enablement from old startup code. |
| `_KeyDown` / `_KeyUp` | Keep local plunger/nudge/sound handling, then forward both edges to `vpmKeyDown` / `vpmKeyUp`. Remove duplicate cabinet writes and duplicate coil motion. Preserve calibrated ROM-driven flipper handlers. |
| `_Exit` | Call `KikiExit` from an existing exit handler and retain its other cleanup. If no handler exists, `KikiInit` supplies one. |

`KikiInit` only installs `KikiTick` when `MotorCallback` is empty. If an existing
callback owns it, compose that work and `KikiTick` into one callback called once
per poll. Otherwise EOS, high-driver polling and `vpmTimer` pacing can stop.
Review existing pause/unpause handlers too; the loader keeps them.

Implement `PublishTablePhysicalState` from the ledger and real occupancy/position
before removing its deliberate error. Include trough/lock/captive/shooter contacts
and host-owned rest/EOS state, with both open and closed values. Allow physical
settling where needed using actual sensors; a guessed delay or a coil firing is
not proof of occupancy. Do not report runtime-owned mechanism contacts.

**Explicit reset requires synchronization.** `KikiRestartGame`, called by the
default `keyReset` key-up path, performs Stop/Run and clears the switch mirror;
it also resets `vpmTimer`. The template republishes physical state afterward.
Rearm scheduled table work cleared by reset and preserve the existing balls.
Do not wait for new `Hit` events or an EOS angle change. A firmware-requested
reboot is different: the plugin replays its held-switch mirror. `Running` reports
runtime state, not completed ROM initialization; `KikiConnected` is not a live
readiness check.

## 4. Connect physical inputs and outputs

Use the ledger's IDs and real editor event names. These numbers are illustrative:
with verified objects `sw29` (held contact) and `sw33` (momentary target):

```vbscript
Sub sw29_Hit   : Controller.Switch(29) = True  : End Sub
Sub sw29_UnHit : Controller.Switch(29) = False : End Sub
Sub sw33_Hit   : Controller.PulseSwitch 33 : End Sub
```

True means contact closed, not universally a blocked opto. Use `_Spin` for a
spinner's tick and the actual event for each other object. Do not pulse through
`vpmTimer.PulseSw`. Cabinet roles come from the profile/key helpers; they can
resolve to numeric IDs, strings or no binding. Do not hard-code another game's
cabinet numbers or send a string to the numeric `Switch` property.

For a verified driver 3 and VPX `LeftFlipper`, the simplest output adapter is:

```vbscript
SolCallback(3) = "SolLFlipper"
Sub SolLFlipper(enabled)
    If enabled Then LeftFlipper.RotateToEnd Else LeftFlipper.RotateToStart
End Sub
```

Preserve an existing calibrated handler instead of replacing it with this basic
example. Use the [physics and sound adapters](vpw-physics-and-sound.md) when
applicable. Eject the occupied ball on the mapped firmware coil; an empty device
must not create a replacement. Register EOS with the verified manual ID via
`KikiAddFlipperEos`, once in initialization.

For optional immediate player response, follow [Fast flippers](fast-flippers.md).
It adds an adapter around the same calibrated callbacks, keeps switch/EOS
reporting and uses runtime permission with native fallback. A global preference
alone cannot make an unmodified table support it.

Give every change queue one owner. With `UseSolenoids = 1`, core.vbs owns
`ChangedSolenoids`; a second reader steals events. With table-owned lamps, use
`UseLamps = 0`. Also inspect inherited `GICallback` / `GICallback2`: either makes
core.vbs consume `ChangedGIStrings`, independently of `UseLamps`.

| Output | Handling |
| --- | --- |
| Lamps/GI | Change rows are two-dimensional `(row, 0)` ID and `(row, 1)` level, 0..255. Bulk `Lamps` / `GIStrings` snapshots are one-dimensional, indexed by ID. Normalize once for light State and preserve RGB channel caches. |
| Coils | Boolean callbacks observe Boolean edges; level callbacks can carry PWM. Check repeated-pulse requirements. High IDs use sampled `KikiAddSolenoid` edges, which can miss between-poll or same-level impulses. |
| Motors (`ChangedServos` / `Servo`) | Use motor IDs and the profile's value semantics: drive level or signed position, not a universal 0..255 intensity. |

`CoilMinPulseMs` filters short nonzero-duration pulses, not just proven self-tests.
Confirm that it does not hide a needed impulse. Follow the plugin guide for exact
API signatures, initial output paint and display/DOF configuration; do not infer
those contracts from a donor table.

## 5. Verify and report what is actually complete

Run [script/structure checks and embed/verify](table-workflow.md#verify-and-deliver)
with explicit current loader and VPX script references. Check every required
object and declaration, duplicate handlers, source/sidecar parity, installed ball
records, output coverage and single queue ownership. Keep the first startup error
visible rather than suppressing it and diagnosing later secondary errors.

For requested interactive testing, foreground VPX and verify advancing physics
(`GameTime`, ball samples or an unpause log). If paused, move focus away and back,
then recheck before diagnosing coils or mechanisms. The user owns gameplay testing
by default; deliver the normal table without automated coin/start/plunger or exit.

Verify cold start to attract/service state, intended display/audio, cabinet keys,
held/pulsed inputs, EOS, mapped outputs, same-ball serve/jam/shooter/drain, affected
locks/VUKs/multiball, explicit reset with occupied devices and clean exit/reopen.
Check ball IDs, positions and count, not count alone.

Keep a concise handoff beside the table: source and loaded versions/hashes,
mapping evidence, changed objects/handlers, static results, observed service and
gameplay results, provisional calibration, missing features and one next test per
unresolved item. An AI must label unrun checks as pending; a booting controller,
passing parser or unchanged ball count is not proof of playable integration.
