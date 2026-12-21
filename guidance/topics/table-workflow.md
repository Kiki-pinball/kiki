# Port and upgrade workflow

Run commands from the Gadget repository root. The
[tool reference](../../tools/vpx/README.md) owns CLI details. Select a current
`vpxtool` executable explicitly when PATH is ambiguous; Windows Git Bash can
resolve bare `vpxtool` to a non-Windows binary. Record its absolute path and
verify saved Ball records survive extraction and assembly before editing.
Examples use `python` for brevity; use the repository launcher
`./tools/run_python.ps1` in PowerShell or `./tools/run_python.sh` on POSIX when
selecting Python 3. `--vpxtool <path>` is a global option before the command.

Use `--kiki-src <selected-checkout>` for runtime-profile commands, or explicitly
set `KIKI_SOURCE_DIR`; the option wins. No source is inferred from the Gadget
checkout or its siblings. Verify the selected source's revision against the
applicable remote/version line and identify local changes. Record actual loaded
runtime/plugin hashes separately; a profile in source is not evidence it exists
in the installed runtime. Kiki owns profile changes; the
[plugin guide](https://github.com/Kiki-pinball/kiki-vpx-plugin/blob/main/docs/table-script.md)
owns its API and installation contract. Gadget does not build either dependency.

## Inventory and mapping evidence

Identify the exact profile ID, source table and companion family, factory manual
revision and game-image version. Preserve the originals. Audit before editing:

```text
python tools/vpx/kiki_table.py audit --workflow port <source.vpx>
python tools/vpx/kiki_table.py profile GAME/VERSION --kiki-src <selected-checkout>
python tools/vpx/kiki_table.py items <source.vpx>
python tools/vpx/kiki_table.py ledger <source.vpx> --profile GAME/VERSION --kiki-src <selected-checkout> --manual-text <manual.txt> --out <work-folder>/ledger.md
python tools/vpx/kiki_table.py layout <source.vpx> --profile GAME/VERSION --kiki-src <selected-checkout> --layout <ui_profile_firmware.json> --out <work-folder>/layout.md
python tools/vpx/kiki_table.py annotate <source.vpx> --out <work-folder>/annotations
```

Use `--workflow upgrade` for an existing Kiki integration. `--manual-text` and
`--layout` are optional evidence inputs, not substitutes for the selected
profile. `annotate` requires Pillow. Read manuals as documents: a text extraction
can shift table columns, so inspect the relevant page where alignment is unclear.

Inventory lifecycle/key/timer handlers, controller and machine-script loading,
Ball objects and positions, trough/captive balls, kickers and sensors, switch
events, callback wiring, lamps/GI/RGB/servos, displays, B2S/DOF and mechanical
audio. Include enabled state, hit height, hit events and collection delivery.
For Primitive collision, inspect Toy flags, transformed mesh and native ramps
as well as Collidable. Script-only inspection cannot prove saved balls exist.

Use one compact ledger beside the table, recording mapping, evidence, confidence,
coverage and a concrete next test. Suggested confidence labels:

| Label | Evidence |
| --- | --- |
| Confirmed | Manual, profile and observed table behavior agree. |
| Strong inference | At least two independent evidence lanes agree; no conflict. |
| Candidate | Useful evidence exists but corroboration or behavior is missing. |
| Unresolved | Evidence conflicts or the physical behavior is absent. |

Object names such as `sw29` and old ROM numbering are not proof of manual IDs.
Corroborate with geometry, labels, script assignments and observed behavior.
When best guesses are authorized, implement reasonable candidates with explicit
assumptions and refine them from tests. These stages do not create repeated
approval gates or justify stopping at a narrow commissioning draft.

Firmware layout overlays can help match unnamed objects. Inspect device coverage
before fitting; missing flippers or other anchors can make a plausible fit false.
Use manual/object evidence immediately when reliable anchors are absent. Add
explicit `--anchor Trigger1=switch:22` pairs only with corroboration; a residual
above roughly 20 table units was a useful warning in the reviewed attempts, not
a universal acceptance tolerance. `--image <overlay.png> --out-image <fit.png>`
supports visual inspection. A nearby gate is only a candidate for a ramp opto.

A profile lacking driver/lamp rows cannot drive IDs it does not know. Record the
gap and route machine-profile changes to Kiki, using Gadget's profile inspection
tools to collect evidence. A
reviewed emitted inventory may be supplied through `--rows` to profile/ledger/
layout for candidate planning; it does not make the installed runtime support
those rows. Check firmware node/group numbering against the manual before
accepting derived addresses. Record any required source, runtime, adapter and
table work separately.

## Prepare and implement

For a new table or a conversion targeting an existing machine profile, follow
[Connect a table to Kiki](connect-kiki.md) for required editor items, script
bootstrap, existing-handler migration, physical-state publication and reset.
Existing Kiki integrations use that same checklist to identify missing hooks.

Create one versioned sibling in the actual table directory:

```text
python tools/vpx/kiki_table.py prepare <source.vpx> <sibling.vpx>
```

Preparation refuses an existing destination and a table-local loader override.
It preserves the companion family and produces a script sidecar for editing;
review generated configuration as part of the table's selected display setup.
Honor the author's version policy and keep this output version through review.

For a new port, implement identity/lifecycle, saved balls, physical trough,
cabinet inputs and actual serve/drain path first, then complete the requested
inputs, outputs and mechanisms. Use the
[reusable trough](physical-trough-reference.md) when needed; neither donor table
is required. Preserve existing continuous transport and working physics. If an
original-rules source interprets the real machine loosely, identify which work
requires construction rather than just mappings. Missing art/mechanisms remain
visible gaps. An API-only upgrade does not silently authorize a geometry rebuild.

Follow [script integration practice](table-script.md) and the plugin's current
controller contract. Keep original physics/audio/animation blocks with their
dependencies; replace original game rules and display objects. Assemble reviewed
script fragments and preserved source slices through a manifest when useful:

```text
python tools/vpx/kiki_table.py assemble <work-folder>/manifest.json --out <sibling.vbs>
python tools/vpx/kiki_table.py check-script <sibling.vbs> --table <sibling.vpx> --loader <current-kikicontroller.vbs> --scripts-dir <VPX-Scripts-directory>
```

Add/rename game items through the editor or reviewed tools, never by pretending
VBScript declarations create native objects. The narrow `rename-item` and
`set-item-flag` commands verify their edits; apply them only to the prepared
sibling. `set-item-flag` uses VPX record IDs (for example Wall `CLDW` collision
and Primitive `COLD` collision / `ISTO` Toy); inspect the item type first.
Organize a prepared extraction with the [layer rules](table-layers.md), keeping
uncertain associations in `sort_me` and protected VLM objects unchanged.

Reconcile every manual/profile input and output with the source objects. Cover
cabinet roles, held/momentary switches, EOS/normally closed contacts, trough/jam/
shooter/captive/lock sensors, pulse/hold/PWM drivers, flippers, auto-plunger,
magnets, motors, gates, servos, lamps/GI/flashers/RGB, display and feedback.
Record intentional aliases and absent optional hardware. Inspect each output's
family: motor and lamp IDs can share numerals. One output queue has one reader.
Runtime-owned feedback and physical table-owned contacts must not compete.

## Verify and deliver

Start with lexical/dependency checking (`check-script --no-compile`) using the
selected loader, scripts directory and table. The optional Windows `cscript`
probe executes top-level script until it exits or fails; run it only for a
trusted draft and record its stopping error. It is not a VPX simulation.

```text
python tools/vpx/kiki_table.py embed <sibling.vpx> --script <sibling.vbs>
python tools/vpx/kiki_table.py verify --workflow port <sibling.vpx> --script <sibling.vbs> --loader <current-kikicontroller.vbs>
```

Use `--workflow upgrade` for upgrades. `workflow.existing-kiki` is expected in a
port audit after embedding the new integration. Explain every other remaining
finding against actual evidence; do not silently waive `balls.*` findings.
Verify VPX structure, embedded/sidecar equality, companion names, configuration
and the absence of a local loader override. These are static checks.

Retain the command, tool version, exit status and report for each check. An audit
exit of zero uses the configured findings threshold; warnings still need review.
`check-script` can also report sensor warnings without failing its exit status.
Do not use `--fail-on never` as acceptance. For each finding record fixed,
not applicable with evidence, or unresolved with a next test. Keep an unchanged
baseline extraction for object/collection/asset comparison; a script-only export
cannot establish geometry or saved-ball preservation.

The user owns real-time VPX gameplay tests. Deliver the normal sibling with no
injected coin/start/plunger input and no timed `QuitPlayer` logic. A specifically
requested or very tedious automated check uses a visibly separate harness with
disclosed actions and exit behavior; retire it after use. Record any known
harness/tool termination rather than inferring an Escape press from a close.

Collect cold-start/service evidence, then same-ball serve through jam to shooter,
launch, scoring, natural drain and next serve; include affected locks, VUKs,
multiball, empty-coil firings and restart with held balls. Geometry changes also
need all normal entrances and nearby shots at their actual heights. Check ball
IDs, count and positions, ROM display/audio and real-time performance. Occupied
trough switches, a running ROM and successful serialization are not full gameplay
evidence. Continue authorized fixes against concrete observations and retain
unresolved assumptions explicitly.

Before judging any live result, foreground the VPX player and verify advancing
`GameTime` or ball samples. If it is paused, move focus away and back and verify
advancement again. Recheck after dialogs or tool interactions. Measure elapsed
time in the intended real-time mode; an idle or accelerated simulation cannot
establish a ROM handshake timeout or normal performance.

Use a small acceptance table beside the delivered table:

| Scenario | Expected physical/input/output sequence | Observed result and evidence | Status |
| --- | --- | --- | --- |
| Cold load / service | Saved population settles; actual contacts agree with service display | Record table hash and trace/screenshot | Observed / failed / unrun |
| Serve / drain / next serve | Same ball passes real sensors and returns to storage | Record ball IDs, positions and contact edges | Observed / failed / unrun |
| Changed mechanism | Normal, repeated, empty/occupied and interrupted operation | Record output owner and physical response | Observed / failed / unrun |
| Explicit reset / exit | Republish current contacts; restore scheduled work; stop cleanly | Record held-ball state and first error, if any | Observed / failed / unrun |

These are scenario templates, not prefilled results. Add nearby routes for
geometry changes and intermediate/held levels for PWM or motor changes.

Report delivered paths, table/profile identity, selected source and actual
binary/loader provenance, static checks, user-confirmed tests and tests still
pending. Keep the table-specific mechanism record beside the table. Add reusable
findings to [mechanics](table-mechanics.md) or [field notes](table-port-field-notes.md).
