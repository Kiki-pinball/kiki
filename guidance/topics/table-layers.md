# Table editor layers

Apply these author-supplied rules to new tables and ports. Layer changes organize
the editor; do not change collisions, visibility, materials, scripts, collections
or physical placement. The sole placement change is the Timer layout below.

| Layer | Objects |
| --- | --- |
| `ramp` | Ramps and everything directly connected to them, including ramp switches. Separate overlapping ramps into `ramp_<name>` groups when useful; keep each group's attachments together. |
| `gi` | Anything belonging to a GI collection. |
| `flasher` | Flashers identified in the machine manual. |
| `prims` | Non-collidable primitives, including toy primitives with no physics. |
| `vr_cab` | VR cabinet primitives. |
| `vr_room` | Objects outside and not directly connected to the table. Establish that connection status; parked editor helpers are not automatically room objects. |
| `lights` | Lights that are neither flashers nor GI. |
| `subway` | Objects below z=0, including hidden transport and its sensors. |
| `main` | Collidable playfield-level VPX objects outside rubber/ramp collections; playfield-level plungers, switches and kickers; flippers; all Timers. |
| `gates` | Gates. |
| `pf_mesh` | `playfield_mesh`. |
| `targets` | Targets and their associated switches. |
| `physics` | Collidable primitives that are not ramps. |
| `shadows` | Objects used for shadows. |
| `sort_me` | Objects whose category or association is uncertain. |

**Do not touch anything in `VLM_Lightmaps` or `VLM_Visuals`.** This overrides all
other rules, including timer placement. Preserve their item files, layer names,
numeric layer slots, visibility and locked flags.

Put every other Timer on `main`, in a compact grid just outside the bottom-left
table limits. Change its editor center only; retain enabled state and interval.
Do not move game objects just because they have an attached timer.

## Overlapping rules

Use the protected-layer rule first. `playfield_mesh`, all Timers and flippers
have their explicit destinations. For the remaining objects, prefer a known
specific role (shadows, VR cabinet/room, actual below-playfield equipment, target
assemblies, gates, ramp assemblies, GI/manual flashers) over a generic type rule.
Collidable primitives use `physics` rather than the general playfield `main` rule.
Ordinary lights use `lights`; ordinary non-collidable primitives use `prims`.

Use physical placement, not a blindly tested origin: a target mesh anchored at
z=-10 may extend onto the playfield and still belongs with its target assembly.
For uncertain mesh bounds or mixed roles, retain the uncertainty in `sort_me`.
Record explicit associations and the reasons used; do not infer a manual flasher
solely from a VPX Flasher object or an old layer name. VPX Flashers also render
shadows, displays and other images.

Rubber collection membership excludes generic playfield objects from `main`.
The supplied rules do not specify a separate rubber destination: use a known
specific rule where applicable (e.g. ramp rubber, collidable primitive), otherwise
`sort_me` and record that gap. Do not silently invent a new rubber layer.

## Tooling

Inputs are a complete prepared extraction, the table bounds, collection roles
and reviewed object associations. Keep an unchanged extraction for comparison.
Before applying, review every `sort_me` decision and any explicit override;
uncertainty may remain visible there without blocking unrelated assignments.
Layer names are organizational conventions, not commands to enable physics.

Use a prepared extraction, never the original source extraction:

```text
python tools/vpx/kiki_table.py layers <draft-extraction> --rules layer-rules.json --report layer-report.json
python tools/vpx/kiki_table.py layers <draft-extraction> --rules layer-rules.json --report layer-report.json --apply
```

The first command previews. The second applies editor metadata and Timer center
changes. Both report a decision per item, category counts, and before/after data.
Assignments use exact extraction filenames because non-scriptable decals may
share names. Collection roles must name existing collections; manual and spatial
evidence remains the author's responsibility.

```json
{
  "collection_roles": {"aGiLights": "gi", "aBallShadow": "shadows"},
  "assignments": {
    "Ramp.Arch.json": {"layer": "ramp_arch", "reason": "Separate overlapping arch path"},
    "Light.Flash1.json": {"layer": "flasher", "reason": "Factory manual flasher callout, verified against object position"}
  }
}
```

Surface-linked ramp switches follow the ramp's assigned group automatically.
Other physical/visual attachments need a reviewed collection or explicit entry.
The tool does not classify room scenery solely from off-table coordinates.
After assembly, compare the re-extracted items: permit layer metadata and Timer
centers only; preserve protected objects byte-for-byte in the working extraction
and semantically through VPX serialization. Verify the embedded script still
matches and the original source is unchanged. Organization does not certify
physical gameplay.

Accept the edit only after comparing item count and identity, collection members,
script, assets, collision/visibility/hit flags, and saved Ball position/radius/mass
against the baseline. The allowed differences are layer metadata and unprotected
Timer centers. Protected VLM objects retain their original slots and flags even
when another rule requests a move. If an assembler rewrites JSON formatting,
compare parsed values as well as the untouched working files. Missing media in
a `--no-media` inspection export is not permission to build a stripped table.
