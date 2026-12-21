# VPX table authoring tools

Gadget owns the reusable porting, upgrade, inspection, layer organization, and
physical-trough authoring tools in this directory. The separately installed VPX
plugin owns its controller helper, runtime, and sidecars. These developer CLIs
do not fetch, build, install, or replace those components. Gadget's native
application does not require Python or these scripts.

Read [Authoring principles](../../docs/vpx/authoring-guide.md) and the relevant port or
upgrade workflow before changing a table. All examples run from the Gadget
repository root, using the repository's portable Python launcher. PowerShell
uses `tools/run_python.ps1`; macOS and Linux use `tools/run_python.sh`.

## Inputs and dependencies

The core tools and unit tests use Python 3.10 or newer and the standard library.
Additional dependencies are optional and used only by their named operations:

| Dependency | Used by |
| --- | --- |
| `vpxtool`, selected by `--vpxtool PATH` or the executable on `PATH` | VPX extraction, object inventory, structural verification, preparation, embedding, and BIFF edits |
| Pillow (`python -m pip install Pillow`) | `annotate` and `layout --image` image output |
| pywin32, Windows only (`python -m pip install pywin32`) | Read-only structured-storage recovery when vpxtool rejects malformed FAT/DIFAT metadata |
| Windows Script Host `cscript` | The optional `check-script` parse probe; `--no-compile` keeps the lexical checks portable |

`.vbs` audit, table-free `check-script --no-compile`, draft assembly, layer
organization of an existing extraction, explicit profile inspection, and
physical-trough generation do not require vpxtool. `cscript` runs the supplied
draft until it exits or reaches a runtime error; it is not an isolated parser.
Use it only with a trusted draft. The lexical checks do not execute VBScript.

For a `GAME/VERSION` profile, set `KIKI_SOURCE_DIR` to the intended Kiki checkout,
or pass an explicit `--kiki-src PATH`. The command-line path takes precedence.
There is no sibling-checkout, plugin-repository, or `external/` fallback.
Alternatively, pass the path to a particular `machine_profile.c` directly;
this reads only that supplied file. Profiles and firmware layouts are read-only
inputs. A Gadget source build does not require any Kiki checkout.

`check-script --loader PATH` and `verify --loader PATH` select an explicit current
plugin `kikicontroller.vbs` reference. Gadget does not bundle that helper. If no
reference is supplied, the tools report that it was not scanned or recorded.
A missing explicitly selected reference is an error. `check-script --scripts-dir
PATH` selects the installed VPX scripts directory (`core.vbs`, `VPMKeys.vbs`);
without it, the tool searches parent directories of the selected table for
`scripts/core.vbs`. Supply the installed paths when the table is in a separate
library. These reference files are inspected, never copied over the table.

## Commands

```powershell
# Script-only read-only audit, with a machine-readable report.
.\tools\run_python.ps1 tools/vpx/kiki_table.py audit C:/Tables/Draft.vbs --workflow port --json

# Explicit runtime profile selection (or set $env:KIKI_SOURCE_DIR).
.\tools\run_python.ps1 tools/vpx/kiki_table.py profile EXAMPLE_LE/1.0 --kiki-src C:/Source/Kiki --json

# Read-only extraction; output must be a new path.
.\tools\run_python.ps1 tools/vpx/kiki_table.py --vpxtool C:/Tools/vpxtool.exe extract C:/Tables/Original.vpx C:/Authoring/original --no-media

# Create a versioned sibling and its working script without overwriting files.
.\tools\run_python.ps1 tools/vpx/kiki_table.py prepare C:/Tables/Original.vpx C:/Tables/Example-0.001.vpx --dry-run

# Compare helper names and object references, without running the script.
.\tools\run_python.ps1 tools/vpx/kiki_table.py check-script C:/Tables/Example-0.001.vbs --table C:/Tables/Example-0.001.vpx --scripts-dir C:/VPX/Scripts --loader C:/References/kikicontroller.vbs --no-compile
```

Run `kiki_table.py --help` or `kiki_table.py COMMAND --help` for the complete
arguments. `--vpxtool` is a global option, before the command.

| Command | Purpose and writes |
| --- | --- |
| `audit` | Read-only port/upgrade script and timer audit; `--json` returns findings and evidence |
| `extract` | Read-only extraction into a fresh folder, or `--script-only` into a new `.vbs`; recovery uses a verified temporary copy |
| `prepare` | Create a non-overwriting versioned table family, companion files, default INI if needed, and working `.vbs`; supports `--dry-run` |
| `embed` | Stage script import into a temporary table, verify byte equality, then replace the prepared table; optional sidecar removal |
| `verify` | Verify VPX structure, optional embedded-script equality, local-loader conflicts, and script audit; optional loader reference SHA-256 |
| `profile` | Read a profile and optional inventory rows (`--rows`); supports `--json` |
| `items` | Read typed game items and collections; supports `--json` |
| `ledger` | Generate switch, driver, lamp, and GI candidate ledgers; optional `--out` writes Markdown |
| `layout` | Fit firmware test-mode positions to table objects, report candidate matches, optionally write JSON or an image |
| `rename-item` | Patch one uniquely identified NAME record in place, then verify; use a prepared table copy |
| `set-item-flag` | Patch one unambiguous boolean BIFF record in place, then verify; use a prepared table copy |
| `check-script` | Check helper name collisions, identifiers, saved sensor flags, and optional Windows script parsing |
| `annotate` | Write labelled playfield image tiles to the selected output directory |
| `assemble` | Write a draft script from ordered manifest parts and verbatim source slices |
| `layers` | Generate an editor organization report; changes extraction files only with `--apply` |

For `audit` and `verify`, `--fail-on` defaults to `error`.

| Findings after a completed check | `error` | `warning` | `never` |
| --- | --- | --- | --- |
| No findings | 0 | 0 | 0 |
| Warnings only | 0 | 1 | 0 |
| At least one error | 2 | 2 | 0 |

An operation that raises `ToolError` also returns 2, even with `never`.
Check the report or error message to distinguish that case from error findings.
Other commands return a nonzero status on failure.

Audits are conservative evidence
checks, not proof of live mechanics or a completed play cycle.

Temporary inspection data uses the operating system's temporary directory, so
read-only installations and arbitrary working directories are supported.
Transactional extraction/import staging stays beside its destination so the
final rename stays on one filesystem. Keep all user-owned table families,
images, ROMs, extracted assets, reports, and generated components outside the
repository or in explicitly ignored task output.

### Choose the operation by the artifact you need

| Need | Operation | Check before proceeding |
| --- | --- | --- |
| Inspect a script | `audit` or `check-script --no-compile` | Retain findings; lexical checks do not execute the table or inspect missing editor objects. |
| Inspect editor objects | `extract --no-media` and `items` | Use this as inspection evidence, not a complete reassembly input. |
| Change geometry/layers | Complete extraction of a prepared sibling, then editor/tool assembly | Include media, preserve protected objects, and compare the re-extracted result. `layers --apply` changes the extraction only. |
| Combine script fragments | `assemble` | Output is a `.vbs`, not a `.vpx`; it does not merge editor objects or import assets. |
| Deliver a script change | `embed`, then `verify --script ...` | Confirm the exact launched VPX and companion sidecar contain the intended script. |
| Add a physical trough | `kiki_trough.py build`, then the documented object/script merge | Output is a component, not a playable table or automatic importer. |

Use each selected executable's `--help` for its exact extraction/assembly syntax;
do not confuse vpxtool's table assembly with this tool's script assembly. Save the
command, absolute inputs/outputs, reference hashes, exit status and report beside
the table. `check-script` reports some sensor findings as warnings without a
failing status. A successful command is evidence only for the operation it ran;
the author resolves its findings and records unrun checks separately.

## Physical trough component

```powershell
.\tools\run_python.ps1 tools/vpx/kiki_trough.py build --out C:/Authoring/trough --switches '15,16,17,18,19,20' --jam-switch 21
```

The command writes `geometry.json`, `trough.vbs`, and `integration.json` from
the [bundled mechanical specification](templates/physical-trough/geometry.json).
It contains no source VPX, media, ROM, or game image. The specification preserves
its source attribution and validation limits. Six distinct trough switch IDs
plus a distinct jam switch are required; `--x-offset` and `--y-offset` translate
all component geometry together. Six saved Ball objects seed inventory, physical
occupancy drives switches, and the adapted jam sensor still needs commissioning.
Review the placement contract and verify serve, launch, scoring, and return in
the destination table before treating the component as playable.

Use a fresh generation directory: rerunning `build` overwrites its three files.
Defaults 15–20 and 21 are illustrative IDs, not profile detection. Supply reviewed
destination IDs and use the [merge procedure](../../docs/vpx/physical-trough-reference.md#generate-the-component).
Only X/Y translation is supported; placement metadata retains base coordinates.
The current bridge uses instantaneous cup occupancy without in-flight destination
reservation. Repeated serves and simultaneous returns remain destination tests.

## Script, physics and sound integration examples

The [hookup recipe](../../docs/vpx/connect-kiki.md) supplies the bootstrap.
The [nFozzy/Fleep guide](../../docs/vpx/vpw-physics-and-sound.md) documents the
source review and editor/package contracts for four original adapters:

- [Kiki bootstrap](examples/kiki-bootstrap.vbs): new/existing-table lifecycle,
  key forwarding, explicit reset synchronization and a required physical-state
  hook. Follow [Connect a table to Kiki](../../docs/vpx/connect-kiki.md).
- [Flippers](examples/vpw-flippers.vbs): ROM-owned motion and collision ordering.
- [Fast flippers](examples/kiki-fast-flippers.vbs): optional immediate player
  input around existing callbacks; see [the integration contract](../../docs/vpx/fast-flippers.md).
- [Contacts](examples/vpw-contacts.vbs): damping collections and sling correction.
- [Timers](examples/vpw-timers.vbs): tracker/rolling order and saved-ball checks.
- [Sounds](examples/vpw-sounds.vbs): physical mechanisms and ramp audio lifecycle.

These files supply the corresponding Table Guidance Code tabs. Merge their hooks
with existing handlers; they are not automatically installed and do not bundle
the external physics classes, calibration, objects or audio recordings. Native
Windows contract tests execute these exact files with synthetic dependencies,
without launching VPX or controlling the desktop:

```powershell
.\tools\run_python.ps1 -m unittest discover -s tools/tests -p 'test_vpw_guidance_examples.py'
.\tools\run_python.ps1 -m unittest discover -s tools/tests -p 'test_guidance_library.py'
.\tools\run_python.ps1 -m unittest discover -s tools/tests -p 'test_kiki_bootstrap_example.py'
```

The native adapter test requires Windows `cscript`; it is skipped on hosts
without it. Catalog/source checks remain portable. Neither proves gameplay.

## Validation

```powershell
.\tools\run_python.ps1 -m compileall -q tools/vpx
.\tools\run_python.ps1 -m unittest discover -s tools/vpx -p 'test_*.py'
```

The suite retains the source authoring tests, using synthetic table records and
scripts, and adds Gadget migration coverage for explicit source/helper inputs,
execution from an unrelated working directory, commands with no vpxtool
dependency, and cleanup of portable scratch directories. No user table or ROM
is required, and tests do not launch VPX. The optional Windows storage test is
skipped when pywin32 is unavailable.
