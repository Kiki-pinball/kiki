# Physical table mechanics and lighting

Use this guide when converting a table or reviewing an existing integration.
The factory manual and exact machine profile define device identity. The current
[plugin controller guide](https://github.com/Kiki-pinball/kiki-vpx-plugin/blob/main/docs/table-script.md) defines Kiki's API. Use the bundled
component as the physical trough reference. Modern VPW
examples supply broader mechanical patterns. References do not supply another
game's switch numbers, coil numbers, or Kiki startup and lighting code.

## Reference selection

Inspect the actual source, not just a filename or quoted conversation:

- **Visual Pinball upstream:** read the [authoring reference](vpinball-reference.md)
  first. Verify the latest applicable editor/physics/API implementation and the
  actual target binary. Prefer native editor features over older scripted
  substitutes; record source revision and tool compatibility in the port notes.
- **Physical trough.** Use the [self-contained trough component](physical-trough-reference.md).
  Its geometry, bridge script and placement contract preserve the useful
  design without requiring either donor VPX. Adapt placement and manual IDs as
  documented, preserving the working mechanism as a coherent unit. Its provenance
  records the examined versions; donor files are optional evidence when updating
  the component, never a prerequisite for using it. User-confirmed donor status
  is not a fresh test of an imported design on another table.
- **VPW ROM Example Table:** use the newest author-supplied/current example for
  mechanical construction, physics, sound and animation patterns. Read `ZINI`
  (initialization), `ZDRN` (physical trough) and `ZVUK` (VUKs/kickers), plus the
  physics sections relevant to the source table. The reviewed v1.7
  `ROM_example_table.vbs` has SHA-256
  `b28b01816736ef89862a50bdf4d4a20909410aa566f2d95ed118c66e4777edcd`.
  Its scripted seeding is a fallback, not the preferred current VPX design.
  It seeds six trough balls and a captive ball once, advances occupied kickers
  into vacancies, and retains each VUK's `ActiveBall` for ejection. This identifies
  the reviewed reference, not a permanent pin on the newest example.
- **Kiki non-VLM lighting:** inspect the newest available King Kong Kiki table,
  record its version/hash, and extract its embedded script. The reviewed local
  `King-Kong-v1.81.vpx` uses one reader per output queue, cached channel levels,
  dirty updates, `State = level / 255` and associated primitive illumination.
  Treat its device mapping and gains as table-specific. Do not transplant its
  error suppression, unused prototype routines or missing art/mechs as a general
  requirement. Availability of a newer reference must be checked each time.

Keep author-owned reference tables/scripts outside the repository. Record exact
versions, hashes, sections and paths in the local port notes; do not package their
payloads. If a requested reference is unavailable, report that gap and continue
only with explicitly identified evidence. A banner or attachment excerpt is not
the complete implementation.

## Ball lifetime: editor-placed balls, preserved through play

Prefer placing and saving all installed Ball objects in the VPX editor, including
separate captive balls. Let physical position, collisions and sensor contacts
determine occupancy. Scripts bridge those contacts and firmware-driven mechanisms
to Kiki rather than maintain ball life through creation/deletion or counters.
Keep the live ball objects alive for the table session. Normal
drains, serves, ball saves, locks, VUKs, scoops, subways, multiball and machine
restarts must neither destroy a ball nor create a replacement. Eject the actual
occupied ball only when its mapped firmware coil fires. An empty device can
produce a mechanical sound, but must not conjure a ball or switch occupancy.

Do not use virtual-ball helpers such as `cvpmTrough`, `cvpmBallStack` or a
`cvpmSaucer` implementation that destroys and recreates balls for new conversions.
Inspect helper semantics rather than assuming a familiar VPM API preserves ball
identity. Existing ports using them need an explicit migration finding. Retain
unrelated physics/animation helpers that do preserve the ball objects.

Scripted creation in cold table initialization is a compatibility fallback only
when editor placement cannot be used; record why and verify the installed count.
Never seed duplicates alongside saved Ball objects. Creation/deletion is a last
resort, not a substitute for missing geometry or an automatic recovery policy.
Creation inside a Start, drain, coil, timer, restart or recovery handler is a
review finding. Any author-requested diagnostic exception must remain separate
from gameplay and be disclosed. Do not add a hidden 'repair ball count' path.

## Troughs and drains

Start from the [bundled physical trough](physical-trough-reference.md).
It contains the complete geometry, script, placement and integration instructions;
the donor tables are not required. Reuse the working relationship between objects,
saved balls, sensors and eject behavior rather than copying an isolated kick
value. Add new construction only for a concrete destination constraint the
component cannot accommodate. Verify the adapted serve/drain path on the
destination; selecting a good base alone does not validate the result.

Check ramp sidewall collision heights as well as the floor. In the inspected
VPX 10.8.1 implementation (`Ramp::AddWallLineSeg`), a segment uses its first
height as the collision lower bound and its second height plus wall height as
the upper bound. A descending segment can leave a gap or collapse those bounds.
For a straight hidden ramp, author control points from the lower endpoint to
the higher endpoint, swapping endpoint heights/widths and left/right properties
to preserve its shape. The ball can still roll downhill in the opposite
direction. Verify containment after settling; an editor view alone misses this.

1. Inspect the actual walls, slopes, entrance, six/eight/etc. physical positions,
   exit path, jam opto and shooter lane. Record both installed ball count and
   separate captive-ball count. Object numbering alone is not the physical order.
2. Place saved Ball objects in the physical starting positions in the editor.
   Drive each switch from its physical sensor's `Hit`/`UnHit` or verified occupancy;
   on controller restart, resend that current state without reseeding balls.
   Verify initial contacts settle and are reported when the controller is ready;
   do not infer closed switches merely from the declared initial ball count.
   Check that every mapped sensor is enabled, at the correct surface/height,
   and reachable by the ball. In original-rules tables, the old start routine
   may have enabled triggers or hit events; replacing it must retain this
   physical setup. A correctly named event handler cannot activate a disabled
   object. Verify collection event delivery where collection handlers are used.
3. Preserve the working physical progression of the selected base, including
   real sensor contacts. The bundled component uses a
   documented 100 ms same-ball kicker chain; do not replace that proven design
   with unvalidated gravity geometry merely to remove its timer. Other troughs
   may already progress by gravity. For a kicker chain, use a real Timer item and require an
   occupied source and empty destination; use `.Kick` to advance the existing
   ball along the modeled trough. Other examples' 300 ms timers and kick values
   are not universal constants. Preserve event rearming, avoid
   two balls targeting the same vacancy while a transfer is in flight, and check
   that the timer cannot deadlock the last drain ball.
4. Map the trough coil to the exit-nearest occupied kicker. Let the ball traverse
   a real jam sensor and enter the shooter lane. Do not synthesize a jam pulse
   just because the coil fired. Distinguish a non-catching trigger from an exit
   kicker; a sensor must not accidentally trap a served ball.
5. Draining balls fall or roll into the physical entrance and advance toward the
   available position. Add missing geometry/sensors with `vpxtool` or the editor.
   Do not replace missing geometry with delete/create or position teleportation.

## VUKs, scoops, locks and subways

Prefer hidden physical subway routes for transport between locations. Below-table
geometry may differ from the real machine when concealed; it must still carry
the same ball through continuous collision geometry and real entry/exit sensors.
Use slopes and physical guides where possible; use firmware-driven actuators
where needed. Do not replace travel with coordinate teleportation, elapsed-time
occupancy, or a destroy/create pair.

Visible ball travel must follow the table's actual geometry. Inspect the existing
construction first: a wireform may have its own usable mesh or an invisible
native Ramp matching that visible path. Check `Collidable`/`is_collidable`, a
Primitive's `is_toy` flag, mesh shape and transforms, heights, and script overrides.
Enable or repair the appropriate existing geometry; remove or disable only
redundant collision shells. Do not add invisible walls or deflectors merely to
force a visible trajectory that the actual geometry does not support. Hidden
subways below the playfield remain appropriate for concealed transport.

Hidden containment must preserve every legitimate route through its area,
including skill shots, ground-level entries and elevated returns. Check the
swept ball volume at each route's height, not only the subway or ejection route
being repaired. A guide extended upward from below the playfield can block a
normal shot even though it improves containment below. Bound each wall to the
height needed and leave actual entry openings; include nearby unaffected shots
in the user's next manual test.

Model the real entrance/hole, floor, walls and exit elevation so the ball actually
falls into the device. In `Hit`, retain `ActiveBall` and assert the associated
switch; clear the reference and switch when the ball leaves. Keep one reference
per independently occupied device. A multiball lock needs actual storage capacity
and an ordered release path, not a counter plus a replacement-ball factory.

On the mapped coil edge, kick the captured ball or apply the calibrated horizontal
and vertical velocity to the retained ball. The VPW `ZVUK` example uses a small
clearance lift and `VelX`, `VelY`, `VelZ`; its lift clears collision geometry and
is not permission to teleport a ball to a distant exit. Verify capture/frozen-ball
semantics for the chosen kicker before using velocity-only ejection. Retain
physical switch occupancy until the ball leaves; a coil command is not proof of
ejection. Magnets retain/release existing balls on their actual energized state.

### Capture, sensing and exit clearance

For a switch that means **ball held in this cup**, use that physical kicker's
Hit/UnHit events and `BallCntOver` as the occupancy owner. A separate Trigger
inside the cup can remain untouched: the kicker may capture and lock the ball
before its center reaches the trigger. If the real machine needs a distinct
passage opto, place a non-catching sensor where the moving ball actually crosses
it before capture or after release. Do not manufacture the contact from a coil
edge or force it closed because a ball is expected there.

Cover the whole entrance aperture with a catch floor or physical funnel, then
guide the ball into the narrower subway. Compare the hole polygon with the
landing footprint at every edge and corner, including the ball radius and
horizontal entry motion. A centered channel narrower than the hole is not a
complete catchment. Its walls must join the entrance without an uncovered strip,
and the ball must encounter collision geometry throughout the transition.

Check a VUK's launch energy and its entire exit path separately. For a ball of
radius `r`, a return surface at height `h` requires the ball center to clear at
least `h + r`. A non-legacy cup at floor height `f` typically holds the center
near `f + r`; verify the actual captured position. Estimate the vertical rise
using the emitted vertical velocity and effective table gravity in consistent
VPX physics units, then allow clearance. Sufficient peak height alone is not
enough: the swept ball must emerge through an open mouth and pass onto the
return surface without hitting its underside, a lip, guide or ceiling. More
kick power cannot replace a missing opening or continuous physical exit.

The John Wick static review illustrates these independent failure modes:

- A radius-23 cup centered at (804,938) could capture an incoming ball near
  Y=961 before it reached a nested switch rectangle X=794..814, Y=918..958.
  Cup-owned occupancy avoids depending on an event a frozen ball cannot reach.
- Floor Z=-205 with a speed-32, 82-degree kick yielded an estimated peak center
  near Z=103; a return ramp at Z=170..172 required a radius-25 center above
  Z=195..197. The underside also obstructed a direct stronger upward kick.
- A crate hole X=719..795, Y=1212..1290 opened a 76-unit-wide entrance over a
  65-unit channel centered near X=757. The missing catchment at the opening
  edges needed geometry, not ball replacement or an occupancy workaround.

These are geometry/contact findings, not proof of a repaired gameplay cycle.
Record the destination aperture, capture zone, held-ball position, exit opening
and required return height with the mechanism so the construction is repeatable.

Record provisional travel times, directions, switch polarity and limits for motor
mechanisms. Never present timed synthetic feedback as verified physical behavior.
Do not inject runtime-owned virtual completion switches from the table.

## Targets, bumpers and spinners

Start with the device ledger and actual editor objects, including hit flags and
collection event delivery. Distinguish physical contact from actuation: a switch
reports the ball or target state, while the ROM output drives an active mechanism.
Use one handler chain per event, retaining physics, scoring contact, animation
and mechanical audio. The following are integration contracts, not calibrated
geometry or a bundled target-physics package.

| Device | Contact and actuation contract | Acceptance |
| --- | --- | --- |
| Momentary standup or rollover | Report the verified hit with `Controller.PulseSwitch`; preserve its contact physics and one sound owner. Use a held contact instead when the real switch stays closed. | Service sees a hit and release, including rapid repeat hits; no duplicate scoring contact from a collection. |
| Drop target / bank | Drive the switch from actual target down/up state with verified polarity. Reset through the mapped ROM coil and existing target reset helper; publish the reset contact state when the target physically resets. | Individual drops, full bank, reset while down, partial/interrupted reset and startup with a down target. |
| Bumper / active sling | Preserve switch sensing separately from the coil-driven impulse and sound. Inspect native force plus any scripted force so actuation is not applied twice. | Contact with output disabled, energized actuation, held/repeated commands, grazing contacts and one sound per intended event. |
| Spinner | Report each real `_Spin` event using the mapped momentary contact. Preserve direction/animation and one sound per valid spin. | Slow single turns and fast bursts; compare physical events with service response without adding timer-generated hits. |
| Passive gate | Ball contact and passive collision supply movement; a visual animation is not a coil output. | Passage and rollback with unchanged ball identity. |
| Powered gate / diverter | Apply the verified output semantics to one mechanism state. A pulse is not automatically a toggle; obtain the latch/hold contract first. | Rest, energized, intermediate travel, release/reset and balls approaching from each valid route. |

For simultaneous balls in a held sensor, do not unconditionally clear its switch
on the first `UnHit`. Recompute physical occupancy (for example `BallCntOver > 0`
where that object supports it) or use a verified per-ball contact registry. Check
the event timing in the targeted VPX build. Report both open and closed host-owned
contacts after startup settling and an explicit controller Stop/Run reset; a
retained target or ball may not generate a new Hit. Keep runtime-owned feedback
out of that replay. Do not use elapsed time or a coil command as proof of arrival.

## Motors, magnets and sensor-driven toys

Reuse verified hardware behavior by default when the controller family and command
protocol match. The new table supplies wiring, polarity, limits and geometry; do
not repeat firmware analysis solely because the title changed. Establish a concrete
missing contract before adding an emulator exception or table-specific workaround.

Hardware behavior belongs in the [SPIKE 2 implementation](https://github.com/Kiki-pinball/kiki/tree/main/systems/spike2). Do not copy wire-protocol descriptions into this guide or table scripts.
The [plugin controller guide](https://github.com/Kiki-pinball/kiki-vpx-plugin/blob/main/docs/table-script.md) owns plugin APIs, including
[simultaneous sensor inputs](https://github.com/Kiki-pinball/kiki-vpx-plugin/blob/main/docs/table-script.md#simultaneous-sensor-inputs).

| Physical family | Table-author responsibility |
| --- | --- |
| Pulse/hold linkage | Apply commands to jaw, finger, gate or kicker geometry; report host-owned arrival/contact when it occurs. Preserve hold/release/flick sequences and repeated impulses. |
| Magnet | Use level-sensitive callbacks where force depends on PWM; act on real nearby balls and release on de-energization. A DOF event is not ball physics. |
| Continuous cam | Follow full homing revolutions and endpoint dwell. A refresh does not imply a direction change. X-Men exposed the failure of clamping at the first endpoint. |
| Stepper / encoder / servo | Preserve signed position and output family. Map coordinates to measured or explicitly provisional geometry. Verify home, intermediate travel and limits. |
| Paired AC motor | Follow the runtime's envelope; two active motor channels need not mean H-bridge braking. The verified Beatles command enables rotation but does not specify RPM. |
| Passive angle sensor | Derive angle from physical rotation; send coherent samples with the batch API and follow configuration outputs. The node owns its threshold notification. |

Choose one feedback owner. If the runtime supplies cam or stepper contacts, do not
send competing table switches. If physical feedback is required, verify that the
adapter exposes the required external-ownership contract first. Another host having
a node-board API does not establish its availability to VBScript. Do not assume
`Controller.Switch(n)` reads runtime-generated contacts: verify the readback path
rather than basing animation on a host input mirror.

Keep motion, collisions, contacts and art coupled to one physical state where
practical. Moving a primitive or assigning a ramp's render height does not prove
that live collision geometry follows. Test balls against closed, open and
intermediate poses. X-Men's mouth enclosure and resting finger both blocked shots
despite plausible artwork. Keep disc physics and visual rotation consistent, and
do not mistake a helper's speed parameter for RPM.

Preserve known-good behavior while documenting it. User-confirmed working behavior
is historical evidence, not an unimplemented feature or a fresh automated test.
Physical calibration remains a separate claim.

## Mechanism record and regression scenarios

Store exact table versions and evidence beside the author-owned table, outside
this repository. Use one record per independently controlled mechanism:

```text
Title / edition / ROM / manual revision:
Table version + hash; embedded/sidecar script equality:
Loaded runtime and plugin revisions + hashes:
Mechanism family and existing reusable implementation:
Outputs: family, manual IDs, wires, units:
Inputs: IDs, wires, polarity, rest/home/intermediate states:
Feedback owner and startup procedure:
New runtime / profile / adapter / table work (separately):
Physics, collision and presentation model:
Service/gameplay scenarios, dates and evidence paths:
Previously working behavior confirmed by the user:
Measured calibration versus provisional parameters:
Known gaps and one concrete next test:
Documentation owners; local/integrated/distributed status:
```

Preserve scenarios for cold start/full homing, service motion, gameplay activation,
real ball passage/capture/release, and controller restart. Include repeated commands,
PWM refresh, overrun, interruption and frame-rate variation where relevant. Check
teardown releases magnets and leaves no stale occupancy. Compare ball identities
and counts as described above. Use isolated machine states for investigations;
retain failed runs and their explanation.

Record protocol support, mapping, adapter exposure, physical implementation, service
verification, gameplay verification and calibration separately. A profile entry or
passing service screen does not prove collision correctness. At completion, update
the mechanism record and owning documentation rather than leaving the only reusable
finding in conversation history.

## Kiki lighting and preserved table systems

Use the VPW example for modern physics, flipper corrections, target handling,
mechanical audio and animation. Preserve working source helpers and their
required objects/declarations; adapt assumptions such as virtual ball indices,
fixed locked-ball counts, sound slots and startup enablement to physical balls.
A blank source lacking samples/meshes is a visible limitation, not permission
to claim those systems were implemented.

When replacing original rules with a ROM, the ROM owns score presentation,
attract sequences, music and callouts. Remove the superseded script paths and
hide their saved display geometry, including digit/score flashers and text
collections. Preserve decorative art and mechanical sounds. A static old DMD
can remain visible even when none of its original timers are running.

Choose lighting for the table's actual construction. King Kong is a non-VLM
reference; do not impose its approach on a VLM table. For non-VLM Kiki lighting:

- Give each destructive `ChangedLamps`, `ChangedGIStrings` and `ChangedServos`
  queue one owner. Use `UseLamps = 0` when the table owns lamps; the VPW example's
  VPinMAME `UseLamps = 1` / PWM setup is not a drop-in Kiki configuration.
- Keep 0..255 levels, normalize once for `Light.State` (0..1), and preserve
  calibrated intensity/gain. Do not accidentally scale the same level twice.
  Choose the VPX fader deliberately; avoid stacking independent software fades
  over firmware fades without checking the result.
- Cache RGB component levels, update the complete color when a channel changes,
  and retain an explicit mapping for every channel. Update affected lights and
  primitives together; keep primitive illumination gain table-specific.
  Cache the computed color in script as well: some VPX builds accept Light.Color
  writes but reject its getter through VBScript Automation. Follow the
  [local RGB value pattern](table-script.md#lighting-and-script-dependencies) and native-test API
  optimizations instead of assuming getter/setter symmetry.
- Cache dirty state so a timer need not rewrite every lamp each tick. Preserve
  GI groups, flashers, lamp aliases and relevant fades. Missing artwork or optional
  cabinet/topper objects should be recorded as unrepresented outputs.
- Reconcile all profile outputs and all source inserts, GI and flashers. Record
  each mapping, alias, absent optional device or remaining gap; report coverage
  by device rather than mistaking RGB channel count for lit insert count.
  Use numbered objects as the first evidence lane when they agree with the
  manual/profile, corroborated by position and labels. Authorized best guesses
  should become tested candidate mappings, not a reason to leave the table
  mostly disconnected.
- Motor-kind output IDs and lamp IDs can share numerals. Follow the profile's
  output kind; do not interpret an LP-driven motor channel as a cabinet lamp.

### Initial paint, updates and reset

1. Record each visual device's output family, manual ID(s), channel order,
   destination objects, gain/fader and queue owner. Separate optional absent art
   from an unmapped required device. Motor IDs are a separate namespace.
2. For table-owned lamps use `UseLamps = 0`. Inspect `GICallback` and `GICallback2`
   independently: either can make core.vbs consume GI even when lamps are
   table-owned. Keep `ChangedSolenoids` with core.vbs when `UseSolenoids = 1`.
3. After the controller starts, paint from the one-dimensional `Lamps` and
   `GIStrings` arrays indexed by manual ID. Then let one active timer/callback
   consume each corresponding change queue. Guard `IsArray`; change rows use
   `(row, 0)` for ID and `(row, 1)` for level. An empty queue means no changes,
   not all outputs off. Render only mapped IDs; log unknown IDs for the ledger.
4. Keep persistent channel values for RGB. Update the changed channel, assemble
   the complete RGB value, and update every mapped alias/primitive from that same
   state. Normalize lamp/GI intensity once. Do not clear unchanged channels or
   apply lamp scaling to signed motor positions.
5. After explicit controller reset, invalidate cached visual values and repaint
   the snapshots, then continue polling. A held output may need repainting even
   when no new physical event occurs. Keep physical-state replay separate from
   visual repaint; neither creates balls nor invents switches.

Verify off, intermediate and full lamp/GI levels; independent RGB channels and
mixed colors; aliases; empty change queues; and reset while an output is lit.
Compare service output with the corresponding objects and check the first runtime
script error. Record VLM support separately: these non-VLM practices do not supply
a VLM bake/update pipeline or authorize changes to protected baked objects.

## Review and validation

The table audit reports virtual-ball helpers and ball-lifetime calls, with line
evidence. These are static review findings, not a full call-graph or ball-count
proof. Initialization wrappers and dynamically generated code need human review;
absence of a warning does not establish physical correctness.

Before handoff: compile-check, inspect the device/item ledger, verify the VPX
structure and embedded/sidecar equality, and record unresolved geometry and
mechanical assumptions. Preserve the original source and the author's chosen
versioning policy; when they authorize one version increase, revise that same
output version throughout the review.

The user owns VPX play testing by default. Prepare and statically verify a normal
manual test build, then collect their observations; these checks and builds need
no separate approval. Use a visibly separate automation harness only for a
specifically requested test or a narrowly scoped check that would be very tedious
manually. Disclose automated inputs and exit behavior, retire it after use, and
verify that the delivered table has neither automatic coin/start/plunger inputs
nor timed quit behavior. Report known harness/tool termination accurately; a
window closing does not establish that the user pressed Escape.

Test the VPX from its actual table directory. Check cold start, coin/start, physical
serve/jam/shooter/launch, scoring shots, natural drain and next serve, then
affected VUKs, locks, multiball returns, empty-coil firings and restart with held
balls. Compare physical IDs/count across these transactions; table reload
reconstructs the saved population (or runs the documented startup fallback).
Reconcile service switch/lamp/coil results and check display/audio. Keep static,
startup and full gameplay evidence distinct; occupied trough contacts alone do
not establish a functioning game.

Use real-time play for performance and audio diagnoses. Attract capture can
advance physics faster than wall-clock ROM execution. Compare attract and
gameplay frame times and VPX's script, physics and rendering breakdown before
choosing a fix. Aggregate optional callback/collision/timer counters once per
second, then disable them for normal play. Separate ROM-stream audio from table
mechanical audio during diagnosis; avoid repeatedly stopping inactive rolling
sounds or updating unchanged lights/shadows every tick. If contact chatter is
confirmed, tune the physical contact or a documented low-impact sound threshold
while preserving meaningful mechanism sounds and all switch/ball behavior.
