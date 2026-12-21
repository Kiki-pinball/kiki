# Integrating nFozzy physics and Fleep sounds

Use this guide when preserving or adding VPW-style physical behavior during a
Kiki conversion. Start by inventorying what the table already implements. A
working physics package is a connected system of script, editor objects,
materials, timers and audio assets; pasting its classes alone does not install it.

The source review below covers the supplied conversion document's 34 steps and
linked script. The Code tabs contain original integration examples, not a bundled
nFozzy/Fleep distribution. They require the dependencies listed in each file.
No sound recordings, calibration curves or donor table objects are included.

Use the four focused topics as parts of one integration: flippers, contacts,
timers and mechanical sounds. Record a dependency ledger before copying code:
selected package/version/hash; required definitions and initialization; editor
objects/collections; timer owner/rate; audio assets and rights; and acceptance
evidence. The source review at the end is historical evidence. Availability of
that attachment does not establish a current package or redistribution license.

If a package or asset is unavailable, preserve the table's working subsystem,
identify the specific missing dependency, and continue independent work. Do not
replace missing helpers with empty procedures or suppress their errors to claim
integration. These instructions apply equally to a human or an AI.

## Flipper physics

**Inputs and result.** Start with the actual flipper objects, a coherent physics
package, verified coil/EOS IDs and the table's existing callbacks. Finish with
one ROM-driven motion owner per flipper and a recorded dependency/test result.
The [timer topic](#timers-and-ball-tracking) and
[sound topic](#mechanical-sounds) supply the related contracts; the Code tab
alone does not initialize `LF`/`RF`, create triggers or install audio.

Choose one coherent, identifiable package from the applicable current VPW example
table. Record its release, source, author credits, reuse terms and local hash;
retain the same version's classes, math helpers and calibration. The supplied
document itself cautions that some recommendations are outdated. Its linked
script is a review reference, not evidence of the latest VPW release.

### Geometry and initialization

Measure the actual flipper base/end radii, length, rubber dimensions, pivot and
start/end angles. The source's dimension chart credits Apophis, dated 2024-04-25;
select the machine's actual part rather than assuming all flippers are identical.
Preserve asymmetric layouts. Signed right-flipper angles affect calculations;
do not mirror angles merely to make a comparison expression work.

Fit each polarity trigger around its flipper's swept area using the selected
package's construction reference. The supplied prose suggests temporary
13.5-unit-radius gauges and three degrees of extra travel while shaping the
trigger. Restore the real end angle and remove construction gauges afterward.
This is a construction recipe for that example, not a universal tolerance.
Check trigger height, surface and enabled state as well as its outline.

Initialize `LF`/`RF` and their `FlipperPolarity` dependencies once, then bind the
actual flippers and triggers with that version's `SetObjects`. The reviewed code
generates trigger Hit/UnHit procedures with `ExecuteGlobal`: adding another pair
by hand can duplicate or replace behavior. Its triggers track ball entry/exit;
they are not toggled on and off by the flipper keys as the prose suggests.
Keep only one active era-specific `InitPolarity` and one set of declarations.

Preserve `FlipperTricks`, `FlipperNudge`, live-catch counters, end-angle/state
variables, `FlippersD`, `FlipperCradleCollision` and the math utilities they use.
Follow the package's initialization order and timer contract. A `Pi`, `BallSize`
or `BallMass` duplicate is a declaration conflict; deleting necessary constants
until the table launches is not a repair.

### Cabinet input and ROM outputs

The ROM decides whether a flipper coil is energized. Keep cabinet key forwarding
through the current loader's `vpmKeyDown`/`vpmKeyUp`, after table-specific input
handling. A key handler must not call `LF.Fire` or `RotateToEnd` independently of
ROM output. Apply physics activation/deactivation in the actual coil callbacks
for the adapter shown here, so the press state follows the energized flipper.
Do not also call those helpers from the key handlers. The supplied document's key
advice and its linked code's solenoid comment differ on this ownership.

Bind the callbacks to verified flipper outputs using the current
[plugin contract](https://github.com/Kiki-pinball/kiki-vpx-plugin/blob/main/docs/table-script.md).
The example deliberately supplies no guessed coil IDs. Use normalized on/off
callbacks, not raw PWM samples. Check main/hold-coil behavior and EOS registration
for the machine. When energized, call `LF.Fire`/`RF.Fire` instead of also calling
`RotateToEnd`; return with `RotateToStart` when disabled. Preserve extra flippers
only when the real mechanism and mapping require them.

Merge collision handling into each existing `Flipper_Collide(parm)`: live-catch
correction, polarity reprocessing and the side-specific collision sound each
run once. Preserve the global ball-ball collision callback and its cradle
correction. Removing duplicate audio must not remove these physical corrections.

The [flipper adapter](../../tools/vpx/examples/vpw-flippers.vbs) implements these
boundaries. Add the chosen package's up/reflip/down sounds to those same coil
callbacks, with their attack-level and release-state dependencies. For a mirrored
pair, compare distance from each flipper's own end angle, not a left-hand signed
inequality reused on the right. No new universal reflip or EOS constants are
introduced here. The source labels its EOS guidance outdated; tune from the
current package and machine evidence, then test catches, transfers, tap passes,
reflips, held flippers and ROM-disabled input.

Before play, list each flipper's physical object, callback, main/hold driver,
EOS contact and feedback owner. Check that `SolCallback` normalization does not
turn PWM refresh into repeated attacks, and that a high-ID sampled callback can
represent the needed output behavior. In a live test, verify a held flipper stays
up, releases when the ROM disables it, and does not move from keys with ROM
output disabled. Check both sides, extra flippers, explicit reset while held and
ball contacts at tip and heel. Record physical results separately from mock
callback ordering; no universal tuning or playable-table claim follows from it.

## Contacts and slingshots

**Inputs and result.** Start with a collision/object inventory, the selected
dampener package, collection flags, switch IDs and sound anchors. Produce an
object-to-handler map in which collision, switch, correction, animation and sound
each have an owner. The Code tab requires initialized dampeners and sling
correction objects plus the [tracker timer](#timers-and-ball-tracking).

Inventory each actual collision surface separately from the visible art. Use
physics materials and object overrides deliberately: a `zCol_` name alone does
not establish the effective elasticity, friction or scatter. Compare the selected
package's material values. The source admits uncertainty about `zCol_Metal`
versus `zCol_MetalFO`; do not assign them interchangeably from their names.

Where a rubber mesh gives bad contact geometry, a shaped wall and round post
colliders can reproduce its intended contact surface. Disable the superseded
collider only after checking the replacement's footprint, height, surface and
ball clearance. Avoid doubled collision surfaces, gaps and blanket changes to
all original rubbers. Preserve protected VLM objects and follow
[editor layer guidance](table-layers.md). Assign new construction by its physical
role (`physics` for generic collidable primitives, the appropriate assembly for
other objects); invisibility and collidability are separate properties.

The source suggests a 50-unit wall height, 0.5 hit threshold, sling force around
4–5 and bumper force around 10–13. These are historical example settings, not
Kiki defaults. Measure the table's scale and ball path, compare effective physics,
and tune deliberately. Importing a similar-era table's complete physics settings
can change slope, gravity and working mechanisms at once; review property diffs
instead of accepting that as proof of correctness.

### Collection contract

Enable each required member's hit event and the collection's event delivery.
The source screenshot labels this **Fire events for this collection**. Inspect
**Suppress individual events for each member** too: suppressing a target's own
switch callback can silently break scoring. Otherwise an individual handler
and a collection handler may both play the same sound. Audit both routes.

| Collection role | Typical reviewed names | Ownership |
| --- | --- | --- |
| Contact audio | `Rubbers`, `Metals`, `Walls`, `Gates`, `Rollovers`, `Apron`, `Targets` | One material/contact sound per collision; retain switch logic separately. |
| Round rubber damping | `dPosts` | `RubbersD.Dampen` then the package's optional `TargetBouncer`. |
| Sleeve damping | `dSleeves` | `SleevesD.Dampen` and its own bounce coefficient. |
| Damping without added bounce | `NoTargetBouncer` | Dampen only; exclude these members from `dPosts`/`dSleeves`. |

An object can belong to an audio collection and a damping collection because
they do different jobs. It must not receive the same damping twice. Resolve
object/collection naming collisions with all references updated, rather than
blindly renaming every occurrence of a word. Collection Hit handlers take the
member index; the supplied `NoTargetBouncer_Hit` omits it, unlike its neighboring
handlers. The adapter includes `idx`.

### Sling direction and event order

The reviewed package uses `LS`/`RS` (`SlingshotCorrection`) and four invisible,
noncollidable markers: `EndPoint1LS`, `EndPoint2LS`, `EndPoint1RS`, `EndPoint2RS`.
Place them at the ends of each active sling edge, respecting the package's
endpoint ordering. Their positions matter, not their decorative shape. Check
the active edge's tangent against the posts and preserve non-sling dead zones.

Run `LS.VelocityCorrect ActiveBall` or `RS.VelocityCorrect ActiveBall` first in
the sling event, then retain the verified switch pulse, animation and sound.
The [contact adapter](../../tools/vpx/examples/vpw-contacts.vbs) accepts the
switch ID as an argument: supply it from manual/profile evidence. It does not
copy donor switch/DOF numbers. For ROM-driven mechanisms where collision and
coil actuation are separate events, report the contact at Hit and attach
actuation audio/animation to the actual coil owner instead of using the combined
sling adapter. Test end contacts, grazing hits and fast hits for doubled bounce,
airballs, absent switches and duplicate audio.

Acceptance includes a single contact and a rapid repeat on each collection role,
checking both its switch delivery and correction/audio count. Test members that
also have individual handlers and objects in overlapping collections. Verify
ordinary rubber contact without scoring still works. For a separated ROM-driven
sling, test contact with its coil disabled and subsequent coil actuation; native
sling impulse and a scripted coil impulse must not kick the same ball twice.
Target fall/reset and held-switch semantics are covered in
[targets and contact ownership](table-mechanics.md#targets-bumpers-and-spinners).

## Timers and ball tracking

**Inputs and result.** Inventory real editor Timers, package update procedures,
saved balls and the indexing used by every array. Produce one owner per update
and a lifecycle plan: initialization, normal tick, reset and exit. The Code tab
is a set of hooks to merge, not Timer objects or a replacement for the Kiki poll.

Create and enable the required editor Timer objects; a procedure name does not
create one. The linked package runs `Cor.Update` followed by `RollingUpdate` on
its 10 ms game timer and `RampRollUpdate` on a separate 100 ms ramp timer. Its
flipper tricks have a separate flipper timer. Retain the selected version's
rates and call order. A frame/render timer is not a substitute for the physics
sampling contract, and a 10 ms script timer is not VPX's physics timestep.

The document's short `GameTimer_Timer` example omits `Cor.Update`; the linked
script includes it. Without current pre-contact speed samples, dampeners cannot
compute their intended coefficient of restitution. Call the tracker once during
initialization after the saved balls are available, and continuously thereafter.
Avoid a second active `CorTimer` doing the same job. The
[timer adapter](../../tools/vpx/examples/vpw-timers.vbs) exposes initialization,
fast-update and ramp-update hooks for merging into existing handlers.

Keep [saved physical balls](table-mechanics.md#ball-lifetime-editor-placed-balls-preserved-through-play) and
their identities. `GetBalls` enumerates existing objects; it is not a reason to
create, destroy or replace them. Inventory circulating balls, captive balls and
pendulums separately. Establish which subset each algorithm needs. The source's
`tnob = 6` is an example, not the installed count for every game. Constants for
50-unit ball diameter and unit mass must agree with the saved ball properties;
declaring constants does not change those properties.

Distinguish three indexing contracts before resizing anything:

| Data | Index/key contract in the reviewed script | Required check |
| --- | --- | --- |
| `gBOT`, rolling/drop arrays and `BallRoll_` sound slots | Enumeration position | Enough slots/assets for the enumerated set; position is not a persistent identity. |
| `Cor.BallVel`, X/Y velocity arrays | `ball.ID` | Tracker storage covers the highest ID, even when IDs are sparse. |
| `RampBalls` occupancy | Allocated slots storing ball references/IDs, with bookkeeping at index zero | Capacity for simultaneous occupants; never assume its upper bound equals the largest ball ID. |

Do not blindly cache an enumeration forever or use its position as a ROM trough
switch number. A fixed saved-ball table may use a stable, explicit role registry;
otherwise refresh references at the lifecycle points required by its helpers.
The code example provides a read-only snapshot check that accepts sparse IDs and
rejects duplicate identities/count mismatches. It validates the entire saved
inventory; it does not decide which balls are circulating or resize package arrays.

For ramp audio, `WireRampOn True` selects the reviewed package's plastic/solid
ramp sound; `False` selects wire. Add a ball only when it enters the intended ramp
region, remove it with `WireRampOff` at exits and rollback paths, and explicitly
handle material transitions. Both helpers use `ActiveBall`, so call them from
ball events. Put exit detection where the ball really leaves the ramp, not where
the ROM scores a shot. Check multiball, failed climbs and transitions for leaked
loops. Audit legacy rolling timers before removing them: they may also update
shadows, drops or other animation that must survive.

For an explicit `KikiRestartGame`, the loader resets `vpmTimer`; native editor
Timers and jobs scheduled through `vpmTimer` are different. Identify which jobs
were cleared, rearm those that are required, and republish current physical
contacts. Do not rerun ball creation or duplicate package/coil registration.
On table exit, stop package-owned rolling/ramp loops and scheduled work through
the table's existing cleanup before its objects become invalid.

Validate zero balls as a diagnostic failure when the table expects saved balls,
the full installed population including captive balls, sparse IDs and simultaneous
ramp occupants. Compare updates at rest and in motion; no duplicate tracker loop,
stale reference, missing sound slot or leaked ramp occupant is acceptable. After
reset, check rolling and ramp entry/exit again without changing ball identities.

## Mechanical sounds

**Inputs and result.** Select a matching helper/asset package and list each
mechanical event's handler, sample family, physical anchor and audio/DOF owner.
The Code tab contains hooks for those handlers, not audio files or all events in
the table. Use [timers and ball tracking](#timers-and-ball-tracking) for loops and
ball references, and [flipper physics](#flipper-physics) for flipper callbacks.

Keep mechanical feedback distinct from ROM music, callouts and scoring. Select a
matching Fleep script and sound asset set, with source/credits/reuse terms recorded.
Inventory every literal and generated sample family, output routing, volume
control, positioning helper and event owner. Audio files are not included here;
an unresolved sound name is an incomplete integration, not an invitation to
invent a replacement name.

Retain `AudioPan`, `AudioFade`, pitch/volume helpers and the actual table width
and height references. Resolve `Table1` to the real editor table name. A wrong
table reference can break positioning; replacing `LoadEM` with another guessed
name does not establish a correct Kiki initialization path.

Review shared state as well as helper names. In the linked attachment,
`SoundFlipperUpAttackRight` assigns the right attack level but passes the left
level to playback. Resolve that asymmetry against the chosen package instead of
preserving it as a universal recipe.

### Event and asset coverage

The helper spellings below are from the supplied linked script. Confirm them
against the package actually chosen; they are not a stable plugin API.

| Event | Reviewed helper or code owner | Integration detail |
| --- | --- | --- |
| Rubber/metal/wall/gate/apron/rollover/standup contact | Corresponding collection handler and material sound selector | Preserve the object's switch event; dampening is a separate operation. |
| Drop target fall/reset | `SoundDropTargetDrop obj`, `RandomSoundDropTargetReset obj` | Call on actual fall/reset transitions; do not sound every animation tick. |
| Sling/bumper | `RandomSoundSlingshotLeft/Right anchor`, appropriate `RandomSoundBumper* bumper` | Keep the correct physical anchor and existing switch/animation owner. |
| Flipper up/reflip/down | `SoundFlipperUpAttack*`, `RandomSoundFlipperUp*`, `RandomSoundReflipUp*`, `RandomSoundFlipperDown*` | Preserve their shared attack/hit state; trigger on coil transitions and actual position. |
| Flipper collision | `LeftFlipperCollide parm`, `RightFlipperCollide parm` | Keep live catch and polarity reprocessing in the same event. |
| Ball-ball collision | Existing `OnBallBallCollision` | Preserve `FlipperCradleCollision` and one positional, velocity-scaled collision sample. |
| Playfield rolling/drop and ramp rolling | `RollingUpdate`, `RampRollUpdate`, entry/exit tracking | Retain loop stop conditions, material transitions and capacity checks. |
| Drain entry | `RandomSoundDrain drainAnchor` | Add audio to the physical drain/bridge event; never import the source's virtual `bsTrough.AddBall` recipe. |
| Trough release | `RandomSoundBallRelease kicker` | Use the physical release event with an actual ball; retain occupancy and switch timing. |
| Saucer entry/eject | `SoundSaucerLock`, `SoundSaucerKick scenario, cup` | Entry needs live `ActiveBall`; scenario 0 is empty, 1 occupied. Kick the existing ball only. |
| Plunger pull/release | `SoundPlungerPull`, `SoundPlungerReleaseBall`, `SoundPlungerReleaseNoBall` | Choose release variant from physical shooter occupancy; preserve existing plunger mechanics. |
| Spinner | `SoundSpinner spinner` | Add sound to each valid spin contact, retaining its switch pulse. |
| Coin/start/nudge | Existing loader/table input sound owner | Inspect `SCoin` and loader handling first; do not duplicate sounds or inject a second credit. |

Use `ActiveBall` only within a ball event. Delayed callbacks must retain a valid
ball reference or a static sound anchor, not whatever ball most recently fired an
unrelated event. For ramps and loops, stop the specific tracked ball's sound.

### One audio and DOF owner

Search both event handlers and sound helpers before replacing `PlaySound` calls.
The reviewed sling, bumper, flipper, ball-release and saucer helpers may call
`SoundFX(..., DOFContactors)` internally. Routing can select audio, feedback, or
both according to the installed core/DOF setup. Do not also issue an explicit
DOF event for that same actuation without checking who owns it. Retain intentional
table-specific DOF mappings; never copy donor numbers or indiscriminately remove
feedback. If explicit DOF remains the owner, adapt the audio helper accordingly.

The [sound adapter](../../tools/vpx/examples/vpw-sounds.vbs) demonstrates physical
drain/release hooks, occupied/empty cup ejection, plunger variants and ramp
entry/exit. Its cup helper is only for a simple single-ball kicker; retain the
table's existing bridge for more complex locks/VUKs/subways. Merge audio into
that bridge instead of installing a second coil handler. The adapter does not
create balls, fake occupancy, add switches or issue additional DOF commands.

Verify imported names, channel/position behavior, silence at rest, and absence
of duplicate hits. Listen with ROM audio and mechanical volume independently
controlled. Exercise empty coil tests, occupied ejects, multiball, ramp rollback,
target reset and release after a held flipper. Mock tests of these adapters prove
call order and guards; they do not validate sound assets, geometry or gameplay.

Record missing assets by the exact literal name or generated name range, with
the intended package as the source. Check the highest numbered rolling sample,
not just the first ball. Distinguish a missing sample, suppressed event, zero
volume and incorrect output routing before editing a helper. Exit/reopen and
reset tests must leave no orphaned loops or doubled initialization. Do not mark
audio accepted from a log-only or headless test; retain the listener's result.

## Diagnosis and acceptance

| Symptom | First evidence to inspect |
| --- | --- |
| `Atn2`, `FlippersD` or another helper undefined | Missing dependency, misspelling, duplicate/partial package; compare definitions and references. |
| Object required on `LF`/`RF` | Construction/init order, actual object names and `SetObjects` arguments. |
| `Cor.BallVel` subscript error | Whether `Cor.Update` ran, ID-indexed capacity, new/stale references; do not assume a math helper fixes it. |
| Rolling-array subscript error | Enumerated count versus slots, captive balls, count versus last-index convention. |
| Ball physically hits but switch/sound is absent | Hit flags, trigger height, collection suppression, event owner and switch mapping. |
| Silent ramp or endless ramp loop | `WireRampOn` material flag, real entry/exit/rollback coverage, occupancy capacity and assets. |
| Bad rebounds after import | Effective material/override values, doubled colliders, endpoint geometry, duplicate damping and tracker timing. |
| Flipper moves with ROM disabled | Direct key-driven movement or a second callback bypassing the ROM. |

Run structural and script checks with the targeted current loader and VPX
references, then report those separately from gameplay. Check saved ball count,
unique IDs and unchanged identity across serve/drain cycles. Validate each contact
and mechanism at low/high speed, with multiball and empty/occupied states where
applicable. For any authorized live test, verify advancing physics before judging
timing or sound. A headless parse/mock run cannot establish physical acceptance.

## Source review and coverage

Reviewed on 2026-10-07: [Converting a VPX table to nFozzy physics and Fleep sounds](https://docs.google.com/document/d/1s06sry2iVwCoePREdwhXcHLMguc2t4yecpFGikQDdtM/edit?tab=t.0),
including its nine illustrations and [linked code attachment](https://drive.google.com/file/d/1wPCcDOnclK-IpMuVaMLoW5oPUPQVuTlb/view).
The document presents personal conversion notes rather than an authoritative
release specification. A named document author, package release and redistribution
license were not established from those sources. Preserve upstream attribution
when selecting reusable packages; this review does not grant rights to their
scripts, media or tables. The original adapters here implement integration
boundaries; the external block and illustrations are not vendored.

| Source steps | Maintained guidance and code coverage |
| --- | --- |
| 1–2, 5, 24–26, 29–30, 32 | Flipper geometry, dependency/version selection, polarity triggers, ROM-owned callbacks and collision integration; flipper adapter. |
| 3–4, 6–7, 9–14, 19–23, 31 | Materials, replacement colliders, collections, damping, sling endpoints/order and qualified tuning; contact adapter. |
| 15–18, 27, 34 | Ball properties/counts/IDs, timer initialization/order, rolling capacity and ramp lifecycle; timer and sound adapters. |
| 8, 33 | Asset contract, all listed mechanical event families, positional audio, physical mechanisms and DOF ownership; sound and flipper adapters. |
| 28 | Dependency and runtime diagnostics tied to evidence, rather than generic error-message substitutions. |

Full package classes, calibration curves, media and editor construction are
still external dependencies. These examples have headless call-contract tests;
they are not a claim that a complete converted table has been playtested. Review
a table's actual implementation against these contracts before proposing changes.
