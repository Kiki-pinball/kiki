# Visual Pinball authoring reference

[Visual Pinball upstream](https://github.com/vpinball/vpinball) is the authority
for editor features, table objects, physics and script APIs. Consult it before
choosing an implementation from an older example table. The Kiki
[plugin controller guide](https://github.com/Kiki-pinball/kiki-vpx-plugin/blob/main/docs/table-script.md) owns Kiki integration; the
[mechanics guide](table-mechanics.md) owns our authoring preferences.

## Source selection and freshness

Use an explicitly selected checkout via `VPINBALL_SOURCE_DIR`, or read upstream
directly. Do not infer a sibling checkout, clone automatically, or treat the
plugin's build reference as the latest authoring reference. The plugin owns its
source selection policy; it is not changed by this authoring workflow.

Before using a feature, compare the selected checkout with the applicable
upstream branch, inspect local changes, and record the revision used:

```text
git -C <VPINBALL_SOURCE_DIR> status --short --branch
git -C <VPINBALL_SOURCE_DIR> rev-parse HEAD
git -C <VPINBALL_SOURCE_DIR> ls-remote origin refs/heads/master
```

If the user selects a release line, compare with that line instead. Read the
current applicable revision; do not silently use a stale checkout. Record the
actual VPX executable path, version and hash separately: current source does not
prove the installed binary has a feature. Verify that the selected editor and
extraction/embedding tools preserve the objects before rewriting a table.

Make this a small compatibility check on a disposable sibling: extract with the
selected tool, assemble without intentional edits using that tool's documented
command, re-extract, and compare saved Ball properties, objects, collections,
script and required media. Record tool paths/versions and any semantic differences.
Do not assume byte-identical VPX containers after serialization. If the installed
editor or serializer cannot represent a required object, report the exact missing
capability and use a compatible tool before editing the deliverable.

The source links below are navigation to upstream, while the recorded revision
identifies the historical inspection. Resolve the same paths at your selected
revision before making a new implementation claim; a moving branch link is not
evidence of what an older binary does.

## Editor-placed physical balls (preferred)

Place the installed balls, including captive balls, as Ball objects in the VPX
editor and save them in the table. Set their physical position, radius and mass.
Use real trough/storage geometry and physical sensors. Let gravity, collisions,
and mechanisms move the same balls through play. Script bridges report actual
sensor occupancy to Kiki and apply firmware outputs to mechanisms; they do not
manufacture ball presence or maintain a replacement-ball lifecycle.

The upstream 10.8.1 changelog documents editor-created balls. At revision
`4af5b22de98a73d2a743a92bc943cef918691af7` (upstream master checked 2026-09-26),
the implementation evidence is:

| Source | What to inspect |
| --- | --- |
| [Changelog](https://github.com/vpinball/vpinball/blob/master/docs/Changelog.txt) | Editor creation/editing of balls; changes since an example was authored. |
| [Ball implementation](https://github.com/vpinball/vpinball/blob/master/src/parts/ball.cpp) | `Ball::Save` / `Load` preserve position (`VCEN`), radius (`RADI`) and mass (`MASS`); `CopyForPlay` copies them; `PhysicSetup` registers the collider. |
| [Player](https://github.com/vpinball/vpinball/blob/master/src/core/player.cpp) | The setup loop registers saved `eItemBall` parts in `m_vball` before starting the table script. |
| [Editor Ball part](https://github.com/vpinball/vpinball/blob/master/src/ui/win/parts/BallWinUIPart.cpp) | Ball placement and editor representation. |
| [Script API](https://github.com/vpinball/vpinball/blob/master/docs/Script%20API%20Reference.md) | Supported ball, trigger and kicker APIs; distinguish physical events from commands. |

This revision records inspected evidence, not a permanent latest-version pin.
Recheck upstream when authoring. The supplied VPW ROM example remains useful for
physics, sounds and mechanisms, but its scripted startup seeding does not override
the editor-placed-ball preference.

Inventory saved Ball objects and their initial locations alongside switches and
mechanisms. Absence of `CreateBall` in a script is expected for this design; it
does not mean balls are missing. Conversely, script analysis alone cannot prove
that saved balls or a physical trough exist. Confirm that the chosen tools
understand Ball records and preserve them through an extract/write round trip;
if they do not, use a compatible current editor/tool and report the limitation.

Keep ball creation/destruction as a last resort with a documented reason.
Startup-only scripted seeding is a compatibility fallback when editor placement
cannot be used, never an additional seed on top of saved balls. Normal gameplay
must preserve the physical population. See the mechanics guide for hidden
subways, occupancy/restart handling and physical validation.
