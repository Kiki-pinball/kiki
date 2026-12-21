---
name: upgrade-kiki-vpx-table
description: Upgrade or repair an existing Kiki-enabled Visual Pinball table with Gadget's authoring tools and the current plugin loader/API contract. Use for obsolete integration, breakage after a plugin/runtime update or a versioned refresh; use port-vpx-table-to-kiki for a first conversion.
---

# Upgrade a Kiki VPX table

Read applicable `AGENTS.md`, [authoring guide](../../../docs/vpx/authoring-guide.md),
[workflow](../../../docs/vpx/table-workflow.md) and
[script practice](../../../docs/vpx/table-script.md). Reconcile existing hooks
against [Connect a table to Kiki](../../../docs/vpx/connect-kiki.md), preserving
working code and merging handlers rather than appending a second bootstrap.
This is the same hookup recipe shown to human authors in Table Guidance. Read the
[plugin controller guide](https://github.com/Kiki-pinball/kiki-vpx-plugin/blob/main/docs/table-script.md)
and current loader for the targeted plugin revision; that repository owns API
behavior. Gadget owns these tools and authoring guidance. Do not rely on a
remembered API or a donor table's loader.

Inspect Git/table state and preserve unrelated changes. Keep the source family
immutable unless in-place replacement was requested. Prepare one versioned
sibling beside the table's `kiki/` and required companions; keep the same version
through review. Only extractions, reports and working scripts go in subfolders.
Record the exact VPX path and loaded binaries. Verify current applicable source
and the actual VPX/plugin/runtime installation independently.

Run commands from the Gadget repository root under `tools/vpx`. Runtime profile
inspection requires explicit `--kiki-src <checkout>` or `KIKI_SOURCE_DIR`, never
an inferred sibling. Helper checks use explicit `--loader <kikicontroller.vbs>`;
without it the plugin helper is not scanned. Consult
[Visual Pinball upstream guidance](../../../docs/vpx/vpinball-reference.md) for
editor features and round-trip support before choosing legacy script patterns.

Audit with `--workflow upgrade`, identify obsolete API/lifecycle/timer work,
queue ownership, configuration and valid existing behavior, then use the
workflow's prepare/check/embed/verify steps. Preserve table-specific mechanisms,
physics, lamps/GI/RGB, servos and sounds unless the requested fix requires a
targeted change. Use the plugin's current global controller, lifecycle, key,
display and B2S/DOF contract without creating parallel owners. Check the native
poll Timer exists; declarations do not create game items.

Reconcile manual/profile IDs and source objects using a compact confidence
ledger. Names and node addresses are not proof. Implement authorized candidates
with corroboration and record missing coverage. For an incomplete original-rules
conversion, remove superseded game rules/display/audio and hide saved score
objects too; preserve decorative art and mechanical audio. Verify physical sensor
enablement, hit height, hit flags and collection delivery after replacing old
startup code. Explain remaining audit findings instead of silently waiving them.

Apply [physical mechanics](../../../docs/vpx/table-mechanics.md) within scope:

- Preserve physical ball identity. Prefer saved editor balls, real occupancy and
  continuous hidden subways; verify extraction/embedding preserves Ball records.
  Scripted startup seeding is a documented fallback, never duplicate seeding.
  Treat virtual helpers and gameplay creation/destruction as migration findings.
  An API-only upgrade does not silently authorize a geometry rebuild.
- When trough work is authorized, use the complete
  [Deadpool/Ghostbusters component](../../../docs/vpx/physical-trough-reference.md).
  Its geometry, bridge and placement contract require no donor VPX; adapt manual
  IDs and placement as a unit and verify the destination separately.
- For geometry repairs, inspect visible mesh/native ramps, transforms,
  Collidable and Primitive Toy flags first. Repair the appropriate actual
  collider without duplicate shells or invisible guides forcing visible travel.
  Hidden below-playfield transport is valid. Preserve all normal entries and
  nearby shots at their actual heights. Coil/timer events are not occupancy.
- Follow [editor layers](../../../docs/vpx/table-layers.md); preserve both VLM
  layers untouched. Organization changes only layer metadata and non-protected
  Timer centers, placing those Timers on `main` outside the bottom-left limits.

The user owns VPX play testing by default. Continue static checks, builds and
packaging normally, then deliver a normal sibling without automated
coin/start/plunger input or timed `QuitPlayer`. Specifically requested or very
tedious automated checks use a separate, disclosed harness retired afterward.
Collect real-time cold-start, serve/jam/shooter/launch, scoring/drain/next-serve,
affected locks/multiball and restart observations, plus service coverage and ROM
display/audio. Compare ball IDs, positions and count. A running ROM or occupied
trough is not full gameplay evidence. Keep static results, user confirmations
and pending calibration separate. Measure script, physics and rendering costs
before attributing slowdown; a window close is not evidence of Escape.

Report delivered paths, profile ID, actual loader source and no local override,
structural/script equality checks, audit findings, whether VPX was launched,
user-confirmed behavior and pending tests. Keep table-specific evidence outside
the repository and add reusable lessons to Gadget's maintained references.

Record the guidance edition/topic revision or checkout commit used. Apply the
[review sequence](../../../docs/vpx/table-script.md#review-and-refactor) to each
affected subsystem: baseline, event/owner trace, evidenced finding, focused fix
and regression result. Consult only the relevant physics/audio, target/contact,
lighting or geometry sections after that inventory. Preserve compatible package
versions and identify missing dependencies explicitly; do not replace them with
no-op helpers. Include startup, explicit reset and exit in the comparison and
use the [acceptance record](../../../docs/vpx/table-workflow.md#verify-and-deliver)
to distinguish observed results from static checks and unrun tests.
