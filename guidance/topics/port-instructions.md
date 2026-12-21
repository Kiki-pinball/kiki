---
name: port-vpx-table-to-kiki
description: Port a Visual Pinball table that does not yet use Kiki using Gadget's table-authoring tools, physical mechanics guidance and evidence-backed manual/profile mappings. Use upgrade-kiki-vpx-table for an existing Kiki integration.
---

# Port a VPX table to Kiki

Read the applicable `AGENTS.md`, [authoring guide](../../../docs/vpx/authoring-guide.md),
[workflow](../../../docs/vpx/table-workflow.md) and
[script practice](../../../docs/vpx/table-script.md). When the exact machine
profile already exists, follow [Connect a table to Kiki](../../../docs/vpx/connect-kiki.md)
and its maintained bootstrap for script edits and state synchronization. These
are the same Guidance/Code sources shown to human authors. The
[plugin controller guide](https://github.com/Kiki-pinball/kiki-vpx-plugin/blob/main/docs/table-script.md)
and the selected current plugin loader own API behavior. Gadget owns this
authoring workflow; it does not infer, fetch or build Kiki source.

Run commands from the Gadget repository root under `tools/vpx`. For profile
inventory, explicitly select `--kiki-src <checkout>` or `KIKI_SOURCE_DIR`.
For helper checks, pass the current plugin `--loader <kikicontroller.vbs>`;
absence means that helper reference is not scanned. Verify current applicable
source and actual loaded VPX/plugin/runtime binaries separately. Consult the
[Visual Pinball reference](../../../docs/vpx/vpinball-reference.md) before
choosing older example-table patterns. Record reference versions and hashes.

Preserve the source and companion family. Prepare one versioned sibling in the
actual table directory beside `kiki/` and relative resources; only extractions,
reports and assembly inputs belong in work subfolders. Honor the author's
version policy across review edits and record the exact playable VPX path.

Audit and inventory before editing. Identify the exact profile/image/manual
revision, saved balls, source mechanics, lifecycle, object enablement and
input/output coverage. Keep one ledger of confirmed, inferred, candidate and
unresolved mappings. Use factory-manual reference IDs, corroborated by profile,
geometry, labels and behavior; object names and node addresses are not proof.
Implement authorized candidate mappings with disclosed evidence. Do not turn
implementation stages into repeated permission requests or a partial handoff
when a functioning table is requested. Identify concrete blockers early.

Start with lifecycle, cabinet input, saved balls and actual serve/drain travel,
then finish the requested mappings and mechanisms. Follow
[physical mechanics](../../../docs/vpx/table-mechanics.md):

- Prefer saved editor Ball objects; verify the chosen tools preserve them. Keep
  their identity through play and restart. Startup seeding is a documented
  fallback only, never an extra seed. Inspect virtual helpers for hidden
  destruction/creation; no normal-gameplay replacement, teleport or count repair.
- Start trough work from the complete
  [Deadpool/Ghostbusters component](../../../docs/vpx/physical-trough-reference.md).
  It requires no donor VPX. Preserve its geometry, same-ball vacancy progression,
  sensors and placement contract as a unit, map destination IDs and record changes.
- Inspect actual visible meshes/native ramps, transforms, Collidable and Primitive
  Toy flags before adding physics. Repair suitable existing colliders and avoid
  overlapping shells or invisible guides that force visible travel. Hidden
  below-playfield subways are appropriate. Preserve every legitimate entry.
- Report physical occupancy and eject the actual occupied ball on the firmware
  coil. An empty coil, elapsed timer or animation endpoint is not ball presence.
  Keep runtime feedback ownership separate from table contacts.

Preserve physics, animation and mechanical audio with their dependencies. The ROM
replaces original game rules, score display, music and callouts; hide superseded
display objects too. Keep decorative art. Check sensor enablement, hit height,
hit flags and collection delivery previously owned by original start logic.
Account for all inputs, outputs and source inserts; preserve queue ownership,
RGB grouping and lighting levels using the current plugin contract.

Follow [editor layers](../../../docs/vpx/table-layers.md). Never alter
`VLM_Lightmaps` or `VLM_Visuals`, including flags and slots. Organization may
change layer metadata and non-protected Timer editor centers only; place those
Timers on `main` just outside the bottom-left table limits. Keep uncertainty
in `sort_me`.

Use the workflow's assemble/check/embed/verify commands. Explain all audit
findings; structural checks cannot prove physical play. The user owns VPX
gameplay testing by default. Deliver normal manual-test builds without injected
coin/start/plunger input or timed `QuitPlayer`. Specifically requested or very
tedious automation uses a visibly separate, disclosed harness retired afterward.
Static checks and builds continue without redundant approval. Collect real-time
serve/jam/shooter/launch, scoring/drain/next-serve, affected mechanisms and restart
evidence. Record ball IDs, positions and count. Distinguish static success,
service tests, user-confirmed gameplay and pending calibration. Report known
tool/harness stops; a closed window does not establish a user Escape press.

Keep table-specific notes beside the table and reusable lessons in Gadget docs.
No donor tables, ROMs or private assets belong in the repository. Report delivered
paths, profile, loader/binary provenance, completed checks and concrete next tests.

Record the guidance edition/topic revision or checkout commit used. Select only
the affected [physics/audio topics](../../../docs/vpx/vpw-physics-and-sound.md),
[target/contact contracts](../../../docs/vpx/table-mechanics.md#targets-bumpers-and-spinners)
and [lighting procedure](../../../docs/vpx/table-mechanics.md#initial-paint-updates-and-reset)
after inventory. For each subsystem account for required objects/assets, event
and queue owners, startup/reset/exit behavior, and an acceptance scenario. Read
the Code tab's dependency note as part of the example; a callback is not a package.
Use the [acceptance record](../../../docs/vpx/table-workflow.md#verify-and-deliver)
for results. Mark unexecuted scenarios as unrun and missing assets/API exposure
as specific gaps; do not substitute no-op helpers or synthetic occupancy.
