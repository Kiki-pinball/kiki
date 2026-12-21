# Table script integration practice

Optional [fast flippers](fast-flippers.md) require table-side key, coil, timer
and lifecycle hooks; the global preference alone does not change table scripts.

This is Gadget's authoring guidance. The plugin's
[controller guide](https://github.com/Kiki-pinball/kiki-vpx-plugin/blob/main/docs/table-script.md)
is the authority for loader lifecycle, API signatures, numbering, output data
shapes, display integration and callback semantics. Read the guide and loader
from the plugin revision actually targeted; do not copy a loader from a donor
table. The [workflow](table-workflow.md) describes Gadget's checks.

For an existing machine profile, start with
[Connect a table to Kiki](connect-kiki.md): it gives the ordered changes for a
new table or an existing-table conversion, with the maintained bootstrap and
explicit startup/reset/exit responsibilities. This reference covers the
surrounding integration practices.

## Table layout

Keep every VPX used for play or testing in the actual table directory, at the
same level as its `kiki/` directory and required companion files. Table-relative
resources are not relocated by changing the process working directory. Use
versioned sibling VPX files and record the exact launched path. Extractions,
reports, backups and script assembly parts can live in work subfolders.

```text
<table directory>/
  MyTable.vpx
  MyTable.vbs                  optional matching script sidecar
  MyTable.ini                  and the table's other matching companions
  kiki/
  work/                       extractions, notes and assembly inputs only
```

Preserve same-basename companions such as `.directb2s`, `.pov`, `.webp` and
`.scv`. Use explicit companion selection when names differ; do not guess a
backglass association. Resolve the profile/image identity using the current
plugin's installation contract and record the actual image version. Similar
version spellings do not establish that an image is discoverable or compatible.

For normal delivery, use the plugin-contributed loader with no table-local
`kikicontroller.vbs` override. Check the plugin log for the source actually used.
The table must contain the poll Timer game item required by the current loader;
script text alone does not create an editor object. Create or rename required
objects in the prepared table, preserving the original.

## Replace rules without dropping physical setup

Keep working flipper physics, mechanical sounds, target handling and animation
helpers with their dependencies. Remove superseded original rules, scoring,
attract logic, music and callouts. The ROM owns game presentation. Hide the old
display's saved digit/score flashers, text boxes and associated collections too:
disabling its timers does not make its static objects disappear. Preserve
decorative backglass art and use the intended ROM display path.

Inventory every init, key, pause, exit and timer handler before changing the
script. The old start routine may have enabled sensors or hit events. Retain
that physical setup: a correctly named handler cannot activate a disabled
object. Check height, surface, hit-event flags and collection delivery as well
as manual IDs. An API migration does not itself prove that the ball reaches a
sensor or that the firmware accepts its timing.

Declare `BallSize` and `BallMass` before `LoadKiki`. The loaded `core.vbs`
evaluates both immediately; later constants can fail with `Name redefined`
and leave all subsequent global arrays and helper objects uninitialized.
Repeated `OnPF`, `cor`, or collection errors can therefore be consequences of
the first startup failure. Inspect the first script error in the VPX log.

## Lighting and script dependencies

Read each destructive output queue through one owner. Preserve the plugin's
data shapes and 0..255 lamp/GI/coil levels; motor values follow their own drive or
position semantics. Use separate handlers for initial snapshots
and change rows. The field review found a startup abort when a one-dimensional
lamp/GI snapshot was handled as two-dimensional change rows.

For non-VLM lights, normalize intensity once, retain channel caches and dirty
updates, and update associated primitives together. Count device coverage rather
than treating each RGB channel as an insert. Record aliases and unrepresented
outputs. Follow [mechanics and lighting](table-mechanics.md#kiki-lighting-and-preserved-table-systems)
for construction-specific guidance; do not impose non-VLM techniques on VLM.

Cache computed colors in script. VPX 10.8.1 build 5871 accepted Light.Color
writes but rejected its getter through VBScript Automation. This local-value
pattern worked in that native run:

```vbscript
colorValue = RGB(redLevel, greenLevel, blueLevel)
lamp.Color = colorValue
lamp.ColorFull = colorValue
```

A successful parser run does not validate property getters or prove that
preserved blocks have all their helpers and declarations. Supply current
references when running the script checker:

```text
python tools/vpx/kiki_table.py check-script <draft.vbs> --table <table.vpx> --loader <current-kikicontroller.vbs> --scripts-dir <VPX-Scripts-directory>
```

`--loader` explicitly selects the plugin helper to scan; without it, loader
helper checking is not performed. `--scripts-dir` selects `core.vbs` and
`VPMKeys.vbs`; otherwise the tool looks upward from the table for the installed
`scripts/core.vbs`. Confirm what was found. Treat undeclared names and omitted
helper dependencies as blocking findings rather than suppressing errors.

## Physical and gameplay acceptance

Use [saved balls and physical mechanics](table-mechanics.md), including actual
occupancy, real jam passage and same-ball ejection. Use
[editor layers](table-layers.md) without altering protected VLM objects.
The user performs real-time VPX gameplay testing by default. Normal delivered
tables must contain no automated coin/start/plunger input or timed `QuitPlayer`
logic. A requested or very tedious automated check uses a visibly separate,
disclosed harness that is retired after use.

Record structural/script checks separately from cold start, service checks,
serve/score/drain cycles and user-confirmed gameplay. If a run closes, report a
known harness/tool termination; do not infer an Escape press without evidence.

## Review and refactor

Use this sequence for a nearly complete table, whether reviewing it manually or
with an AI. Inputs are the exact table and companion family, executed script,
target plugin loader, profile/manual mapping and any previous test evidence.
Preserve the source and prepare one versioned sibling before editing.

1. Capture the baseline: table/script hashes, saved ball inventory, object flags,
   collections, callbacks, timers, assets and first startup error if present.
   Distinguish user-confirmed behavior from behavior inferred from code.
2. Trace one affected event end to end: physical contact or firmware output,
   handler, helper, physics action, sensor update, audio and visual update.
   Inspect initialization, reset and exit as well as the normal path. Include
   dynamically generated handlers and helpers loaded from external scripts.
3. Record each finding with its object/procedure, evidence, expected behavior,
   consequence and a discriminating test. Mark hypotheses explicitly. Separate
   missing dependencies, wrong mapping, competing owners and bad geometry; they
   require different repairs.
4. Make the smallest coherent change that resolves the finding. Merge existing
   handlers; preserve ball identity, switch delivery, physics, sound and animation.
   Update all references when renaming an object or helper. Avoid broad physics
   retuning or a naming rewrite without a demonstrated need.
5. Run `check-script` with explicit loader and VPX script references, inspect its
   findings, then embed and verify script equality and VPX structure using the
   [workflow](table-workflow.md#verify-and-deliver). A successful exit does not
   mean every reported warning is resolved.
6. Compare the changed behavior and its neighboring routes against the baseline:
   cold start, normal event, empty/occupied or enabled/disabled state, repeated
   events, explicit controller reset, and exit/reopen as applicable. Record the
   actual table revision and whether each result is static, observed or unrun.

Deliver the sibling path, change/finding list, evidence paths and remaining
tests. An AI must not turn a planned author playtest into a passed result.
Keep working subsystems when they already meet the contract. For the lifecycle
and queue ownership details, use [Connect a table to Kiki](connect-kiki.md).

## Flipper physics

Inventory the table's existing flipper physics and its version before editing.
Preserve the full dependency chain: initialization, timer updates, key handlers,
flipper objects and supporting helpers. Compare it with the applicable supplied
example and current VPX documentation before proposing a replacement. Record
source, version, licensing and required editor properties alongside any reusable
boilerplate. Do not treat an isolated callback as a complete physics package.
Have the author check response, catches and transfers after changes.

Use [nFozzy integration guidance](vpw-physics-and-sound.md#flipper-physics) and the
[callback adapter](../../tools/vpx/examples/vpw-flippers.vbs) for ROM-owned coil
motion, polarity/collision wiring and dependency checks. The accompanying
[contact](vpw-physics-and-sound.md#contacts-and-slingshots) and
[timer](vpw-physics-and-sound.md#timers-and-ball-tracking) topics cover damping,
sling endpoints, speed sampling and saved-ball indexing. These are original,
headless contract-tested integration examples; a complete licensed physics
package, calibrated editor objects and table playtesting remain required.

## Mechanical sounds

Inventory existing mechanical sound helpers, event wiring and imported audio
assets. Preserve working flipper, bumper, slingshot, target, rolling, collision,
drain and mechanism sounds with their dependencies. Keep mechanical audio
separate from ROM-owned music, callouts and scoring. Reconcile hit/unhit, timer
and collision callbacks so each event reaches the intended helper once.
Reusable examples must identify required assets, names, licensing, initialization
and positioning helpers; code without those dependencies is incomplete. Ask the
author to test missing or duplicated sounds and ball-position behavior in play.

Use the [mechanical event matrix](vpw-physics-and-sound.md#mechanical-sounds) and
[sound adapter](../../tools/vpx/examples/vpw-sounds.vbs) for physical drain/release,
occupied/empty cups, plungers and ramp entry/exit. Inspect helpers for internal
`SoundFX`/DOF routing before adding another feedback call. The examples require
the documented matching helpers and licensed media; they do not bundle a complete
sound package or establish live audio acceptance.
