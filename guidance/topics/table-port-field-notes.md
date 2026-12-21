# First-port tooling observations

John Wick original-rules conversion, September 2026. User table assets and the
table-specific mapping ledger remain beside the local table, outside this repo.
This records reusable tooling findings, not a claim of successful gameplay.

## How to reuse this evidence

Read each observation with its date, table/version, affected objects and test
limits. Reproduce the symptom on the intended table before applying a numeric
setting. IDs, coordinates, kick strengths and helper names below belong to the
recorded case. They are not defaults for another title. An AI should cite the
specific observation and explain the matching geometry or API condition.

Route repeatable procedures through [physical mechanics](table-mechanics.md),
[the trough contract](physical-trough-reference.md) and
[script review](table-script.md#review-and-refactor). Keep failed candidates as
evidence; do not install them as recipes. The wireform section records a later
user-confirmed result for that route only, superseding the earlier pending-route
status without claiming multiball, coil-toggle or full-game acceptance.

For a new finding record: exact table/script and binary revisions; symptom;
measurement or log; proposed cause; change; before/after result; and untested
cases. Keep "observed", "inferred" and "pending" distinct. Add a reusable rule
only when the evidence supports it, with the remaining limits in the same section.

## Fixed during the attempt

- Inventory reads native editor Ball coordinates from `pos`.
- Layout anchors exclude parked flippers outside playfield bounds.
- CLI and imported port helpers share one `ToolError` identity, so normal failures
  produce actionable errors rather than Python tracebacks.
- The ball-lifecycle audit retains every replacement site and avoids treating a
  sound-helper argument or startup creation as physical-trough evidence.
- Authoring guidance explicitly prefers saved balls, actual trough occupancy and
  hidden collision geometry; timer/coil edges are not ball-position feedback.
- Visual Pinball upstream is an explicit authoring reference, with source and
  binary provenance separate from the packaged SDK pin.
- Geometry inventory includes collision objects and Primitive toy flags, so an
  existing visual guide's missing physics is visible before replacement work.

## Useful checks that caught real problems

- A runtime startup error came from treating 1D lamp/GI snapshots as 2D change
  rows. Separate handlers and a native VBScript harness cover both API shapes.
- Live ball-coordinate and native sensor logging revealed balls escaping the
  descending trough's incorrectly bounded ramp sidewalls. Reversing the ramp's
  control points and endpoint properties retained its floor shape and all six
  physical contacts through startup. Record actual occupancy and live count;
  initial editor positions alone are insufficient evidence.
- A user editor save had a compound-file layout vpxtool rejected. Preserve the
  saved file and compare all streams when repairing its container. Script embed
  now stages import, verification and script comparison before replacement,
  and refuses replacement if the original changed concurrently. Failure tests
  verify that an import cannot partially overwrite the delivered file.
- Playable test VPX files stay in the actual table directory, beside their
  relative resources. Extractions, backups and reports may live below it;
  changing the process working directory does not relocate table-relative data.

- Added the author's editor-layer rules and a reusable `layers` command. Its
  preview/report retains per-object reasons and original metadata, preserves
  protected VLM objects, and moves only Timer editor centers. The John Wick pass
  was compared item-for-item after assembly to confirm no gameplay edits.

- `check-script` found a missing flipper-distance helper in the source itself;
  preserving a source physics block alone did not preserve a working dependency
  set. The supplied VPW v1.7 script provided the missing math functions.
- The source already had connecting arch ramps. Inspecting geometry avoided
  carrying forward its destructive scripted lock transport.
- A floor cut was insufficient for an eject path: a solid apron wall also
  occupied it. Structural verification cannot certify physical circulation.

## Gaps exposed by the next gameplay attempt

- Reporting six occupied trough switches was too narrow for a functioning-table
  request. Coin/start still did not produce playable ball circulation. Startup
  evidence must remain distinct from serve, scoring, drain and next-ball tests.
- The conversion should have reused the proven physical trough before experimenting with new
  trough geometry. The default is now to adapt the complete suitable reference
  construction and document only the destination-specific departures. This does
  not claim the imported design has already passed John Wick gameplay tests.
- Naming donor tables was insufficient institutional memory. The reusable
  [physical trough component](physical-trough-reference.md) now bundles complete
  geometry, saved balls, bridge script, placement/clearance rules, provenance and
  integration data. Future conversions can generate it without either donor VPX.
  It preserves the proven same-ball kicker chain while replacing scripted seeding
  and synthetic jam pulses with native Ball objects and a physical trigger.
- Removing the original DMD script left all 42 `aDMD` flashers visible in the
  saved table. The ROM replaces original score presentation by default; inspect
  and disable its objects as well as its old timers, music and callouts.
- Original-rules initialization can leave playfield sensors disabled. A mapping
  ledger must include enabled/hit-event/collection settings and physical height,
  not just a generated event handler and plausible manual number.
- Sparse lamp responses exposed inadequate coverage accounting. Reconcile both
  the profile's devices and source objects, distinguish RGB channels from insert
  count, and implement authorized best guesses with their corroborating evidence.
- A reported gameplay slowdown needs real-time profiling. In one subsequent
  run, a transient 527 ms frame coexisted with a later approximately 87 FPS
  sample whose script cost was 0.9 ms. That sample does not identify the stall's
  cause and does not support calling all slowdown a script problem. Measure
  attract/gameplay, script, physics and renderer costs before tuning them.
- The rolling helper stopped inactive underground ball sounds every tick.
  Edge-gated sound stops and dirty visual updates avoid unnecessary work, but
  are not by themselves proof that the reported buzzing or stalls are solved.
- Native VPX 10.8.1 build 5871 rejected a Light.Color getter with `Variable uses
  an Automation type not supported in VBScript`. Computing RGB into a local
  variable and assigning that value to both Color and ColorFull worked. Keep a
  script-owned previous-color cache; validate property-read optimizations in
  VPX, since successful parsing and working setters do not validate getters.
- The 19:29 `physical-test-1.log` capture measured 324 underground ball impacts
  in its first simulated second, then roughly 72–75 per simulated second with
  maximum impact near 0.61 after the initial movement. An impact threshold of
  1 filters the later chatter samples while retaining larger impacts. This is
  evidence consistent with a mechanical buzz source, not listening verification.
  CaptureAttract advanced a game second in about 23–31 ms wall time, and several
  balls escaped the geometry in the same failed run; neither those rates nor
  the constant seven live balls establish normal performance or containment.
- A later physical serve/launch/drain trace exposed a narrower kicker capture
  zone than its saved radius suggests. VPX reduces a legacy non-fall-through
  radius-25 kicker to a 15-unit hit circle. A drained ball can sit against a
  guide outside that circle while looking close enough in the editor. Measure
  the live resting path and adjust the actual catch cup with preserved transfer
  clearance; do not manufacture a contact or replacement ball. Destination
  calibration remains separate from the unchanged donor component geometry.
- The crate/right-VUK review exposed three distinct geometry gaps: an entrance
  hole wider than its catch channel, a ball locked by a cup before reaching a
  nested occupancy Trigger, and a VUK kick too low to reach the return ramp with
  an obstructing underside above it. The reusable
  [capture and clearance rules](table-mechanics.md#capture-sensing-and-exit-clearance)
  now record the dimensions and construction checks. Cup-held switches should
  follow physical cup occupancy; a complete catchment and open exit route are
  required even if a stronger kick appears to solve the height calculation.
  This static diagnosis does not claim the repaired route has passed play tests.
- The next manual test reported a skill shot trapped beside the added right-VUK
  containment. A hidden guide must preserve all normal entrances and returns at
  their actual heights, not just contain the route being repaired. Inspect the
  existing native ramps and visual wireform's collision/toy flags before adding
  geometry; reuse a suitable collider and avoid overlapping collision shells.
  The user rejected the artificial VUK guide walls and deflector and requested
  the actual visible wireform provide the path. The replacement settings are
  recorded below; actual revised travel remains pending the user's play test.

These findings update the port/upgrade workflows without adding approval stages:
authorized candidate mappings should be implemented, tested and refined. Keep a
single useful ledger rather than repeatedly handing incomplete stages back to
the author as a completed result.

The user subsequently set manual VPX play testing as the default, reserving
automation for specifically requested or very tedious checks. Normal playable
tables must have no injected coin/start/plunger inputs or timed exit. Temporary
harnesses must be visibly separate, their behavior disclosed, and retired after
use. Static checks, generation and builds continue normally. A commissioning
harness can itself explain a closing window; do not attribute that exit to a
user Escape press without input evidence. Record known harness/tool stops and
leave an unknown cause unknown.

## Crate/right-VUK repair using the existing wireform

The active September 26 repair makes the visible `Primitive019` wire elbow
physical and retains the native downstream return. **Static mesh-fit and script
checks pass, and the user subsequently reported: "The wireform worked great."**
This confirms the route in the user's playtest; no instrumented ball-identity,
multiball or exhaustive entry-variant result was reported.
The settings below record the full repair and retained hidden transport without
requiring a donor table. The elbow mesh is the original
John Wick asset `coudeangledroit.obj`, retained rather than recreated.

Remove `KikiVukWestWall`, `KikiVukNorthWall`, `KikiVukSouthWall`,
`KikiVukEastWall` and `KikiVukDeflector` from the rejected candidate; add no
replacement upper guides. Its north wall at Y902..906/Z-230..280 stopped a
radius-25 skill-shot ball around Y877, before the legitimate hole at Y908.
Passing serialization and an occupancy/coil harness had not tested that entry.
The retained source `Wall014` and `Wall016` guide ground-level entry at Z0..50.

Coordinates are VPX units at playfield Z=0, with ball radius 25, table slope
6 degrees and effective gravity 1.7726047972. Ramp endpoint order below is the
saved first/bottom then last/top order; do not reverse points without also
reversing endpoint heights and widths. The retained hidden catchment uses
explicit physics overrides, zero scatter, no hit events or object timers, and
straight nonsmoothed points. Its collidable Walls have solid bottoms, elasticity
0.1 and friction 0.01. Put below-playfield components on `subway`, and the visible
elbow and return ramps on `ramp`; preserve protected VLM objects.

**Capture and floor.** Retain the crate opening X719..795/Y1212..1290 and the
right-VUK opening X774..834/Y908..968 in the collidable playfield mesh; the old
oversized right opening X766..875/Y900..985 is closed. No new hole or mesh
regeneration is needed for this wireform revision. Keep the obsolete
`KikiVukEntry` ramp noncollidable and hidden. The invisible, enabled `KikiRightVuk` kicker
is at (804,938), radius 23, hit height 40, hit accuracy 0.7, orientation 0,
nonlegacy mode and fall-through false. Its Surface is `KikiRightVukSurface`, an
invisible noncollidable Wall covering X774..834/Y908..968 with bottom -206 and
top -205; this supplies the cup height. The separate collidable Wall
`KikiVukCatchFloor` supplies support: bottom -206/top -205, ordered XY corners
(774,906), (774,968), (834,968), (834,906). It remains entirely below playfield.

**Full crate catchment.** `KikiCrateSubway` is a flat Ramp from A=(804,938),
Z=-205, width 60 to B=(757,1330), Z=-65, width 150; elasticity 0.1, friction
0.05, both ramp wall heights zero. Its extended footprint covers the entire
crate opening, including the rear edge plus ball-radius clearance. Enclose it
with three static Walls, all bottom -235/top -5. The following construction
gives their exact polygons without rounding a long coordinate list: let
L=sqrt(47²+392²), n=(392/L,47/L), t=(-47/L,392/L), and P+d*n mean a vector
offset of point P. Use the vertex order shown:

```text
KikiCrateGuideLeft:  A-32*n, B-77*n, B-75*n, A-30*n
KikiCrateGuideRight: A+30*n, B+75*n, B+77*n, A+32*n
KikiCrateGuideRear:  B-75*n, B-75*n+3*t, B+75*n+3*t, B+75*n
```

This ramp descends 140 units toward the upper playfield; the table slope costs
about 41 units of that drop. Keep the crate barrier controlled by firmware coil
8 and the crate's actual switch 32 independent of its commanded movement. The
existing assumption that each coil pulse toggles the barrier still needs its
own verification; repairing this transport does not prove that assumption.

**Visible elbow physics and fit.** Preserve `Primitive019`'s original mesh,
visible Metal appearance and `rot_and_tra` array `[90,0,0,0,0,0,0,0,180]`.
Set its position to (804.3802425,938.38942625,55) and size to (3.75,4,3.75).
Both `is_collidable=true` and `is_toy=false` are required: a toy Primitive has
no physics even with its collision flag enabled. Keep `use_3d_mesh=true`,
`collision_reduction_factor=0`, `overwrite_physics=true`, empty physics material,
elasticity 0.1, elasticity falloff 0, friction 0.05, scatter 0 and hit events off.

This is a uniform 1.25 enlargement of the original sizes (3,3.2,3), including
the bend's vertical clearance. The original transformed throat center was
(813.445866,936.350159), with nearest mesh 22.648 units away; the old cup axis
had only 15.237 clearance. Enabling that unchanged mesh would not fit a radius-25
ball. The new transform centers the lower throat over (804,938), keeps the rim
at Z55 above a ground ball's top Z50, and gives minimum sampled triangle clearance
28.1195 along the turn and 28.3365 at the outlet. These static distances establish
fit, not reliable dynamic passage.

**Existing return connection.** The elbow outlet is approximately
(879,937.415), center Z212.3. `Rampcoude` is now only a short flat Ramp from
(880,937.415) to (902,937.415), both floor Z170, width 60, sidewalls 50,
elasticity/friction 0.3, hidden and collidable. Its previous X840 start must
not remain under the bend: it obstructs the turning sphere. Preserve the source
`Wall036` outlet containment, a hidden collidable Wall at bottom Z170/top Z200,
elasticity 0.3, friction 0.1, scatter 5, nonsolid bottom and ordered XY polygon:
(864.1726,978.3742), (951.467,976.30145), (950.5399,892.6061),
(859.7933,895.2479), (860.0309,902.0505), (944.54236,899.6263),
(945.8289,971.95294), (864.66187,971.99506). This is existing return geometry,
not another added VUK enclosure.

For a self-contained downstream connection, the receiving `Ramp025` is a
two-wire Ramp, bottom/top heights 100/114, with these ordered smooth XY points:
(902.8225,1025.5996), (902.8225,900.1667), (902.8225,817.80804),
(902.8225,625.6008). Its continuation `Ramp026` has bottom/top heights 85/100
and ordered smooth points (773.32416,1446.6938), (859.4792,1385.2483),
(888.1876,1356.5925), (900.50543,1327.9537), (902.969,1299.6223),
(902.96906,1045.8748), (902.96906,1025.4452). Both are hidden and collidable,
width 60, collision sidewalls 62, visible wall heights 30, wire diameter 8,
wire distance X/Y 38/88, elasticity/friction 0.3 and zero scatter. Their points
have local Z=0; endpoint heights set the profile. This describes the destination
return geometry, not evidence that the repaired transition reaches it.
Do not also enable visual duplicates `Ramp028`/`Ramp029` or whole-table art
`Primitive011`; their overlapping collision would create a different mechanism.

**Physical switch and coil contract.** Disable the nested `KikiRightVukSw`
Trigger and remove its switch-31 authority. Capture can lock a ball before that
smaller Trigger receives Hit. Use the cup's native occupancy at startup, on Hit
and on UnHit, and keep the coil callback limited to ejecting an occupied cup:

```vbscript
SolCallback(12) = "KikiSolRightVuk"

Sub KikiReadRightVukOccupancy
    Controller.Switch(31) = (KikiRightVuk.BallCntOver > 0)
End Sub

Sub KikiRightVuk_Hit
    KikiReadRightVukOccupancy
End Sub

Sub KikiRightVuk_UnHit
    KikiReadRightVukOccupancy
End Sub

Sub KikiSolRightVuk(ByVal enabled)
    If enabled And KikiRightVuk.BallCntOver > 0 Then KikiRightVuk.Kick 0, 40, 88.9
End Sub
```

Call `KikiReadRightVukOccupancy` with the other native occupancy reads once the
controller and saved balls are ready. A coil request never clears switch 31;
physical departure does. Do not add creation, destruction, coordinate changes,
an exit ball or a synthetic sensor pulse.

The cup holds the center near Z-180. Direction 0 points north; speed 40 at
inclination 88.9 produces approximately VY=-0.768 and VZ=39.993. The small
northward component compensates table-slope drift before the ball enters the
wire throat; it is a launch setting, not a position correction. Actual play
must confirm this setting and the physical turn. Acceptance requires a normal
skill-shot approach with no new obstruction, then the same BallID through direct
VUK and crate entries, real switch-31 closure/release and coil-12 eject, the
visible elbow, return, normal play and drain with all seven native balls
conserved. Include slow and edge entries; reject rim strikes, bend stalls,
recapture or escape. The user owns these manual tests; normal builds contain
no automated input or timed exit.

## Next improvements, without making a port heavier

1. Preflight the selected vpxtool version and native Ball round-trip support;
   show its absolute path. PATH can select an older installed copy.
2. Report overlay coverage and missing anchors before attempting a layout fit.
   Offer the manual/object lane immediately instead of requiring a false fit.
3. Show embedded script version, supplied reference identity and exact binary
   hashes together. A stale installation manifest must not outweigh actual DLL
   hashes and the current build's provenance.
4. Offer explicit companion-file selection when the backglass/INI stem differs;
   retain conservative automatic matching.
5. Add a physical commissioning report: saved Ball records, occupied sensors,
   same-ball eject/drain paths, constant live count, multiball, restart, and empty
   coil firing. A clean static audit must never be labeled a passed play test.
6. Preserve a compact mapping ledger with confirmed, inferred and unresolved
   rows. Original-rules interpretations may need geometry work beyond a port.

## Read-only extraction from malformed storage

Use the reusable extraction command instead of rewriting a donor or destination
VPX when its compound-file allocation metadata is rejected:

```text
python tools/vpx/kiki_table.py --vpxtool <vpxtool.exe> extract <original.vpx> <new-extraction-folder> --no-media
python tools/vpx/kiki_table.py --vpxtool <vpxtool.exe> extract <original.vpx> <new-script.vbs> --script-only
```

Omit `--no-media` when a complete extraction with media is needed. Output must
be a fresh path. Normal vpxtool extraction runs first. Only a malformed FAT/DIFAT
diagnostic enables the optional Windows fallback, which uses pywin32 native
structured storage to create a temporary copy, verifies every storage/stream
payload and the unchanged source hash, then extracts from that copy. It never
repairs or overwrites the original. The verified copy and partial scratch output
are discarded after the final extraction is published, or on failure. A missing
optional dependency or a different error remains an actionable failure.

This is an inspection/export tool, not a reason to launch a temporary VPX or
require donor tables. The bundled physical-trough component remains usable
without either reference VPX.

## Maintained authoring home

These September 2026 findings originated during a plugin-repository authoring
trial. Gadget owns the reusable tools and construction data under `tools/vpx`.
Start with [Authoring principles](authoring-guide.md) in the shared guidance
library. The historical findings retain their original test limits. You can
use the guidance without the donor tables.
The plugin retains authority for installation and the
[controller API](https://github.com/Kiki-pinball/kiki-vpx-plugin/blob/main/docs/table-script.md).
