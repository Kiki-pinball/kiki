# Reusable physical trough

This six-ball mechanism includes geometry, saved Ball objects, a script bridge
and an integration contract. No donor table is required. Validate the mechanism
in the destination table before using it in a release.

The maintained construction is in
[`geometry.json`](../../tools/vpx/templates/physical-trough/geometry.json), and its script
is in [`bridge.vbs.template`](../../tools/vpx/templates/physical-trough/bridge.vbs.template).
The JSON contains complete object properties and vertex coordinates, including
the placement and clearance contract. It is the numerical authority if this
guide's rounded description differs. It contains mechanical data, not donor
artwork, audio, ROM images or a copy of either table.

The source table recorded in the geometry file has SHA-256
`4e9c8dd7356ff04160c241072ad3259cc62bad1db2ad3ed06e8c2c4fbe4f6da9`,
inspected 2026-09-26. Deadpool's corresponding physical vacancy progression
corroborates the 100 ms timer and 57-degree transfer/eject pattern; its switch
numbers differ and are not copied into another title. The JSON records the
source object names and script sections plus every intentional adaptation.

## Generate the component

Before generation, confirm a six-position shallow trough is suitable: destination
manual/profile switch and coil IDs, ball diameter/mass, drain approach, shooter
entrance and floor clearance. The six generated balls are the circulating set
for this component; inventory captive/other balls separately. If replacing an
existing trough, plan which old balls, objects and handlers are superseded so
the merged table has one population and one progression owner.

From the Gadget repository root:

```text
python tools/vpx/kiki_trough.py build --out <work-folder>/trough --switches '15,16,17,18,19,20' --jam-switch 21
```

The output contains `geometry.json`, `trough.vbs` and `integration.json`. Six
switch IDs are ordered **rear to front**, meaning drain-nearest to eject-nearest.
Supply destination manual/profile IDs; the stable object names are not proof of
their assigned switch numbers. The seventh ID is the real jam sensor. Resolve
the trough coil separately from the destination profile. John Wick's example
uses switches 15–20, jam 21 and coil 1; other titles can differ.

Generation creates working artifacts only. Merge their game items and script
into the destination extraction, assemble a sibling VPX in the actual table
directory, and verify embedded/sidecar equality. Only extractions, generated
parts and reports belong in working subfolders; a VPX used for testing stays
beside the table's relative resources.

The generator overwrites its three output files when rerun at the same path.
Use a fresh working directory or preserve reviewed local adaptations first.
Its `geometry.json` is a component specification, not a complete vpxtool table
extraction. `kiki_table.py assemble` assembles script text; it does not import
these editor objects or build a VPX.

Merge through the VPX editor or a reviewed extraction/assembly procedure:

1. Keep a complete baseline extraction, including media, and work on a copy.
2. Inventory all 18 component objects by name, type and role. Resolve collisions
   such as an existing `Drain` before importing. Update both geometry references
   and generated event names together; do not silently overwrite an unrelated item.
3. Preserve every object's data, saved ball properties and required geometry.
   Apply the common X/Y translation only. Retain original provenance/reference
   coordinates: the generated placement metadata still describes the base;
   `integration.json` records the translation to apply when reading it.
4. Merge the generated script, register the verified coil once, and wire startup,
   settled occupancy and explicit-reset synchronization. Remove only replaced
   trough code, saved balls and intersecting geometry after accounting for them.
5. Assemble with the selected compatible editor/tool, then re-extract. Compare
   object types/properties, saved balls, collections, media and script against
   the intended merge. Run structural verification and the destination tests below.

There is no automatic component-to-table importer in this generator. If an
extraction format differs from the bundled object data, adapt it explicitly or
use the editor; renaming this JSON to a table file cannot perform that conversion.

## Mechanical arrangement

The base coordinates are for a 952 by 2115 VPX-unit playfield.
Its physical storage positions run diagonally toward the right shooter lane.
The following centers are before any placement translation:

| Role / stable object | X | Y |
| --- | ---: | ---: |
| Drain | 442.98434 | 2042.552 |
| Rear cup / KikiTroughCup15 | 510.46576 | 2004.7236 |
| KikiTroughCup16 | 570.9088 | 1970.8755 |
| KikiTroughCup17 | 635.38116 | 1932.9978 |
| KikiTroughCup18 | 697.0226 | 1895.4103 |
| KikiTroughCup19 | 754.63446 | 1858.2899 |
| Front cup / KikiTroughEject | 815.625 | 1827.875 |

The cups are invisible, enabled physical kickers: radius 25, hit height 40,
scatter 0, hit accuracy 0.9, legacy capture enabled and fall-through disabled.
Drain uses the same radius and hit height with hit accuracy 0.7. The empty
surface name anchors this design to the playfield plane at Z=0. Captured balls
remain the actual physical Ball objects; legacy capture is not a virtual-ball
inventory.

The saved radius is not the capture radius: in the inspected VPX implementation,
`Kicker::PhysicSetup` multiplies a legacy, non-fall-through kicker's radius by
0.6. These radius-25 cups therefore have a 15-unit capture circle. Ensure the
ball's actual center path enters that inner circle at the correct height; a ball
resting within 25 units of the editor circle is not sufficient evidence.

The component bundles the surrounding floor, guides, jam sensor, six saved Ball
objects and the real `KikiTroughAdvance` Timer. Preserve their full geometry and
flags, not just the centers in this table. Keep unrelated captive balls separate
and do not introduce six more script-created balls alongside the saved six.

There are 18 bundled objects: three walls, seven kickers including Drain, six
Ball objects, one Trigger and one Timer. This is the donor's **shallow physical
kicker chain**, not a newly invented passive gravity trough. Native startup and
the physical jam sensor are explicit improvements to the original script.

| Part | Dimensions and physics |
| --- | --- |
| Saved balls | Radius 25, mass 1, one at each cup center, initial center Z=26; capture settles them into the existing cup. |
| KikiTroughFloor | Top Z=-0.01, bottom Z=-1; elasticity 0.25, friction 0.2; four vertices cover approximately X=4.3952..952.3952, Y=1654.7106..2112.7104. |
| KikiTroughUpperGuide | Z=0..200; elasticity 0.3, friction 0.02; exact eight-point outline in JSON. |
| KikiTroughLowerGuide | Z=0..200; elasticity 0.45, friction 0.2; exact twenty-point outline includes drain approach and shooter cradle. |
| KikiJam | Enabled invisible non-catching Trigger; rectangle X=850..858, Y=1790..1845; center (854,1817.5), surface Z=0, hit height 50, shape `none`. The polygon defines its sensing volume. |
| KikiTroughAdvance | Disabled at load, interval 100 ms, editor center (-70,2160) on `main`. Physical events arm it. |

The reference environment used table slope 6.5 degrees and gravity 1.7629848.
These are recorded calibration inputs, not permission to replace a destination's
whole-table physics silently. Differences require travel/return checks with the
destination settings.

## Placement and clearance

Only an X/Y translation is supported by the generator:

```text
python tools/vpx/kiki_trough.py build --out <work-folder>/trough --switches '15,16,17,18,19,20' --jam-switch 21 --x-offset 0 --y-offset 0
```

For a target front-cup center `(targetX, targetY)`, use
`xOffset = targetX - 815.625` and `yOffset = targetY - 1827.875`. The generator
adds these same offsets to every object center, saved Ball position and every
polygon vertex. Z, dimensions, materials/physics values and kick directions
remain unchanged. Translate the placement contract's reference points by the
same offsets when comparing them with destination objects.

Do not scale or rotate only the row of cups. That changes ball-to-guide spacing,
capture tolerances and the meaning of the kick angle. A rotation, different ball
diameter, different storage count or deep negative-Z installation requires a
separately specified and tested variant; it is not an extra parameter of this
component. Keep the default ball radius and all clearances from the JSON.

For every segment, clearance concerns the whole ball, not only its center:
evaluate a swept sphere of radius 25 along the intended path. A 50-unit opening
has no nominal lateral margin; avoid tangency with existing walls, apron solids,
plunger guides, floor meshes or posts. Preserve the bundled channel width and
clearance rather than narrowing it to fit artwork. Decorative primitives may
cover this concealed mechanism if they are non-collidable.

The outlet at X=864.0779 spans Y=1782.1082..1847.7177, about 65.61 units tall;
it admits the 50-unit ball with nominal margin. The shooter reference point is
(902.8239,1894.3406). The lower guide already includes the downstream cradle at
Y=1920.5443..1930.5444. A compatible right shooter-lane boundary and parked
plunger remain destination responsibilities; do not add a second cradle on top
of the bundled one. At rest, jam must be clear both for the front-cup ball and
for a ball parked in that shooter lane.

This shallow component requires a **continuous floor** from Drain through the
cups and outlet. It needs no playfield-mesh hole. Restore any old trough/drain
cutouts that would interrupt that floor, while preserving unrelated VUK/scoop
holes. The destination's drain mouth and shooter entrance must agree with this
contract. Remove or reshape only obsolete collision geometry
that intersects the replacement; a visible hole in artwork is not a physical
opening. A playfield-mesh hole alone is insufficient if a solid apron wall still
crosses the eject trajectory. Do not cut or replace protected VLM objects as a
side effect of a trough installation.

If the drained ball rests against a destination guide outside the 15-unit
capture circle, measure that resting center and make a small, recorded physical
catch-cup adjustment while preserving clearance and transfer to the rear cup.
Do not report a drain switch artificially or replace the uncaptured ball. In
one John Wick accelerated test, the ball rested at approximately
(473.27,2033.55), 31.6 units from the donor Drain. A destination-only proposed
Drain center (462,2042) put it about 14.1 units away and remained about 61.2 units
from the rear cup. This illustrates the calculation; it is not a universal
coordinate or a claim that the repeat test has passed. The bundled donor
coordinates remain unchanged until a general revision is justified.

## Script and event contract

Merge the generated script once and remove superseded trough/drain/jam handlers.
Review name collisions before merging game items. Integrate these entry points:

| Entry point | Responsibility |
| --- | --- |
| `KikiTroughInit` | Initialize local drain delay and report physical occupancy after controller startup. |
| `KikiTroughReadOccupancy` | Resend current cup/jam occupancy after startup settling or controller restart. It does not change balls. |
| `KikiTroughServe(enabled)` | Map the destination trough coil to this callback; on energization, eject the occupied front cup. |
| `KikiTroughAdvance_Timer` | Generated physical vacancy progression; requires the actual Timer game item. |

For a destination whose trough coil is manual ID 1:

```vbscript
SolCallback(1) = "KikiTroughServe"

' In Table1_Init, after the normal Kiki controller initialization/start:
KikiTroughInit
```

A saved ball can enter its cup after Table1_Init runs. Use the generated Hit/UnHit
events as the primary contact source and resend one settled occupancy snapshot
after controller startup, using an existing initialization timer if needed.
Resend actual contacts after a controller restart without reseeding balls.
On explicit Stop/Run reset, also inspect any startup or delayed work scheduled
through `vpmTimer`, which the loader resets. The component's native
`KikiTroughAdvance` Timer is separate; retain its physical progression and pending
drain deadline. Do not call cold initialization merely to republish occupancy.
`Controller.GetRuntimeSwitchState` can lag a queued input; compare native contact
and runtime state in real-time play before declaring a mismatch.

The preserved progression is explicit:

1. Any cup arrival or departure updates its mapped switch from `BallCntOver > 0`
   and schedules the 100 ms advancement timer.
2. The timer disables itself before transferring balls so later physical events
   can rearm it. It examines vacancies from the front toward the rear. A transfer
   requires an empty destination and occupied immediate source; that source
   kicks the same ball with `Kick 57, 10`.
3. A drain arrival sets an earliest transfer time of `GameTime + 400`. The timer
   waits until that delay has elapsed and the rear cup is empty, then calls
   `Drain.Kick 57, 10`. A blocked drain rearms the timer instead of losing its
   final ball when no new event arrives.
4. An energized trough coil calls `KikiTroughEject.Kick 57, 20` only when occupied.
   The cup's physical departure releases its contact; the ball then crosses the
   separate non-catching jam sensor and continues into the shooter lane.

VPX's horizontal kick convention makes 57 degrees point toward increasing X and
decreasing Y: the normalized direction is approximately `(0.83867, -0.54464)`.
There is no added vertical launch angle in these calls. The original transfer
and eject speeds are 10 and 20 VPX kick units; retain these with the supplied
geometry until a destination-specific calibration establishes a change.

The donor scripts seeded balls and pulsed the jam switch in the coil callback.
Those two legacy policies are deliberately not part of this reusable component:
all six balls are saved editor objects, and jam Hit/UnHit reports actual passage.
There is no runtime creation, destruction, coordinate relocation, synthetic jam
pulse or ball-count repair. A full trough cannot manufacture an additional ball;
an empty coil firing cannot manufacture occupancy.

**Transfer limit to verify.** The current bridge checks cup occupancy at each
100 ms pass; it does not reserve a destination while a ball is between cups.
Generation and synthetic tests do not prove that a second transfer cannot reach
an in-flight destination under altered timing or geometry. Preserve the base
spacing/speeds, test repeated serves and simultaneous returns, and record any
overlap. If observed, repair the physical progression/transfer ownership with
real arrival/departure evidence; do not hide it with synthetic switch closures.

## Failure lessons retained with the design

- **Keep physical containment visible in evidence.** A constant live ball count
  can include balls falling thousands of units below the table. Record IDs,
  positions and contacts, not count alone. Native trigger membership can become
  stale after a ball falls vertically out of an incorrectly constructed region.
- **Keep the Z=0 base coherent.** The failed John Wick ramp-based redesign had
  below-floor geometry that looked plausible in the editor but leaked balls.
  Moving a proven cup row below the table without its floor, guide and exit
  contract is another design, not a faithful reuse.
- **Ramp direction affects collision bounds.** In the inspected VPX 10.8.1
  `Ramp::AddWallLineSeg`, endpoint heights influence lower/upper wall bounds.
  A descending authoring segment can expose a gap. For a hidden straight ramp,
  lower-to-higher control-point order with correspondingly swapped endpoint and
  side properties preserves its shape while balls still travel downhill. This
  is a separate-ramp lesson, not an instruction to replace the bundled guides.
- **Enable the physical objects.** Correct event code cannot activate a disabled
  sensor, incorrect hit height or disabled collection event. Original-rule start
  routines may have owned those flags; retain the required setup when replacing
  the rules.
- **Treat sound chatter separately from contact truth.** The failed test recorded
  about 72–75 low-energy underground impacts per simulated second, near maximum
  speed 0.61 after initial movement. A sound threshold of 1 filtered those samples
  without suppressing switch events. This supported a chatter hypothesis, not
  listening verification or approval of the failed geometry.
- **Use real-time gameplay for ROM timing and performance.** Attract capture can
  advance a simulated second in tens of milliseconds while Kiki runs on wall
  time. Fast capture helps reveal geometry escapes; it does not prove ROM
  start/serve handshakes, normal frame time, switch delivery or audio quality.

## Destination acceptance

The generated component is a reproducible construction, not a passed destination
test. The user performs real-time VPX play testing by default. Deliver a normal
build and use their results for the following acceptance steps; do not insert
automatic inputs or a timed exit to run them silently. Any specifically
requested or very tedious automated check uses a visibly separate, disclosed
harness that is retired afterward. Complete a physical cycle before describing
a table as playable:

- Cold load: all six saved balls remain contained and occupy the expected six
  contacts after settling. No duplicate script seeds; captive balls accounted
  for separately. The ROM service screen agrees with actual occupancy.
- Coin/start: the mapped coil ejects the actual front ball, front occupancy
  clears, jam activates then clears through real passage, and the same ball
  reaches the shooter lane. Empty-coil firing changes no ball count or contact.
- Launch and scoring: manual/autoplunger reaches the playfield; switch-controlled
  shots work and firmware advances the game rather than remaining in ball search.
- Natural drain and next serve: the same ball reaches Drain, waits when storage
  is blocked, advances through real vacancies, and is available for the next
  serve. Include the last returning ball so no disabled timer leaves it stranded.
- Repeated serves and multiball returns: no duplicated incoming transfer, trapped
  ball, permanently closed jam, dropped occupancy or escaped ball. IDs/count
  remain stable throughout; inspect positions as well as count.
- Controller restart with held balls: resend current physical occupancy and
  preserve every existing ball. Check attract/gameplay audio and frame timing
  with diagnostics disabled after testing.

Record the component revision, IDs, offsets, collision edits and observed
results beside the destination table. Keep a concrete failure and next test if
any acceptance step fails. New repeatable findings belong in this component's
data/script/placement contract so the next conversion does not need donor files
or conversation history to recover them.
