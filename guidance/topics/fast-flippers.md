# Fast flippers

Fast flippers let an opted-in table react to a player's button press and release
before the corresponding emulator coil callback arrives. The game still receives
every switch edge and controls permission through its native flipper rule. This
is a latency option; it does not repair lost switch events or trough sensing.

## Player settings

Close VPX before changing an INI. Back up the file first. Changes take effect at the next launch. Fast flippers are off by default.

The public VPX setting is `[Plugin.Kiki] FastFlippers = 0|1`. A table INI value
overrides the global VPX value; removing the table key restores inheritance.
An explicit On stays an override even if the global value currently matches.
Folder-named INIs may affect multiple table versions. The preference also works
when launching VPX directly. No environment variable is required.

On is a request, not a claim of support. Tables without the adapter continue
using their existing game coil callbacks. An adapter falls back when the runtime
does not expose a qualified rule. Older runtime engines remain usable.

## Table contract

Use the current plugin's `KikiFastFlipper` helper, documented in its
[controller guide](https://github.com/Kiki-pinball/kiki-vpx-plugin/blob/main/docs/table-script.md).
The loader is plugin-contributed; do not copy it into the table directory.
Record the plugin/runtime revisions used, since published packages may predate
this helper. A table using the class requires a plugin containing it.

1. Verify each button switch and driver against the selected machine profile.
   Create one adapter per supported flipper and initialize it with the manual
   switch ID, driver ID and the existing Boolean physics callback name.
2. Keep `vpmKeyDown` / `vpmKeyUp` forwarding every button edge. Also call the
   adapter's `Key True` / `Key False` from those handlers. It does not send those
   edges itself. Release runs immediately, including when admission is busy.
3. Route every Boolean coil callback for that flipper through `Coil enabled`.
   Do not also call the original physics callback directly. The adapter calls
   that callback once per visible edge, preserving calibrated physics, nFozzy
   ball capture, animation, mechanical sounds and DOF ownership.
4. Call `Update` from an existing frequently running physics timer, including
   while the button is held. Permission changes must be observed without a new
   key or coil edge. Keep existing EOS reporting through `KikiAddFlipperEos`.
5. Call `Reset` on pause, controller restart/reset and exit. It drops local
   motion and releases an outstanding button switch. Resume requires fresh
   physical input; do not infer a held key from a cached coil level.

There must still be exactly one consumer of `ChangedSolenoids` or `CoilEvents`.
The adapter reads neither queue. A table-owned PWM dispatcher converts its
flipper output to Boolean and routes it through the adapter; preserve its other
outputs. With core.vbs dispatch, point `SolCallback` at a small wrapper calling
the adapter. Use the existing `UseSolenoids` mode; changing it to 2 is not the
Kiki opt-in mechanism.

The first runtime capability covers simple held-button rules on qualified plain
LPC1313 nodes. It observes configured switch references and driver inhibition,
startup/recovery and receive state. Conditional, delayed, staged or multi-input
rules fall back. Explicit CPU-owned drives use game outputs. A busy observation
may reuse a known permission for at most 50 ms; explicit disarm is immediate.
This observes the latest runtime state, not a future guest decision.

Do not substitute ball count, attract lighting, last coil level, or a guessed
game-memory address for this gate. Multi-coil, staged, upper, or custom flippers
need their own reviewed integration. Preserve native game control where the
adapter cannot faithfully represent the table's motion.

## Example integration and acceptance

The initial local integration targets one game version: left switch **9** /
driver **3**, right switch **10** / driver **4**, EOS **11** / **12**. It routes
through the existing `SolLFlipper` and `SolRFlipper` handlers and the existing
flipper timer. These IDs are profile evidence, not universal Stern mappings.

The Code tab provides an original integration template. Merge it into existing
handlers; do not replace a table's calibrated flipper implementation or timers.
Synthetic tests verify arbitration and fallback. Destination playtesting remains
required and is owned by the user:

- Compare Off, global On with inheritance, table Off, and table On.
- Tap, hold, release, alternate rapidly and press both sides together. Check for
  duplicate sounds, delayed re-raising, missed releases, EOS and partial flips.
- Hold a button through drain/ball end, tilt, game over and service transitions.
  Verify game disable, service coil tests, restart, pause/resume and exit/reopen.
- Confirm an unmodified table still uses normal game control with global On.
- Check trough/drain separately; fast flippers do not establish reliable input
  delivery or physical sensor contact.

Record exact loaded binaries and table hashes, settings, observed behavior and
unrun checks. Passing source tests does not establish playability or a measured
latency improvement.
