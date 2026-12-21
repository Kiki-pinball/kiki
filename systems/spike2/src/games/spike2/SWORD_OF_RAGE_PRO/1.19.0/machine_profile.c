/* patches.image_cache_prewarm: DERIVED AND QUALIFIED 2026-09-23. The
 * propagation marker that stood here is discharged -- not silenced -- by
 * the six rows now carried in sword_of_rage_pro_1_19_0_local_ic_word_patches,
 * where the full provenance lives. Summary of the discharge:
 *
 *  - CONTROL: DEADPOOL_LE/1.16.0, whose extracted image was verified to be the
 *    exact ELF its own derivation names (SHA-256 3266c93ddac2f8dc...), and all
 *    6 of its committed expected-words reproduce from that file (6/6). An
 *    earlier note here said this was "blocked on the control" because no
 *    Deadpool root was available; the image was supplied on 2026-09-23 and the
 *    blocker is gone.
 *  - MAPPING: eight candidate owning functions each twin UNIQUELY into this
 *    image and agree on one constant delta per region (+0xd1ffc scene-cache,
 *    -0xf10b0 stb_image); every mapped site holds the same instruction word.
 *  - THE COMPANION WAS VERIFIED, NOT ASSUMED: `mov r5,r0` is present at the
 *    twin of Deadpool 0x536ab0, and both literal loads resolve through one
 *    shared pool word to one BSS cell -- 0x6c55ac HERE versus Deadpool
 *    0x7575ec. A different address, read out of this binary.
 *  - QUALIFIED AT RUNTIME: the word applier is all-or-nothing and guard
 *    checked, and the run logs "local IC presentation/cache policy applied ...
 *    (8 guarded sites)" -- up from 2 -- with no guard failure, so every
 *    expected word matched live. The guest then ran past 70 s with no abort,
 *    assert, SIGABRT or unmapped access; attract rendered semantic text; and a
 *    game started normally (BALL 1, PLAYER 1 and 2, credits decrementing, ball
 *    accounting VALID 6/6, node-8 trough eject firing).
 *
 * ONE THING REMAINS UNMEASURED, and it is a tuning constant rather than an
 * address: the idle-retention tick count is Deadpool's measured 8960. See the
 * patch block for why that must be re-measured before it is called tuned for
 * this title. */

#include "games/spike2/SWORD_OF_RAGE_PRO/1.19.0/machine_profile.h"

/* Black Knight: Sword of Rage PRO 1.19.0 -- Stern Spike 2 (armhf ELF32 EXEC).
 * Exact ELF SHA-256 prefix 550fb064f88e5c30 (6357896 bytes), from
 * games/sword_of_rage_pro/game of the sword_of_rage_pro-1_19_0 image.
 *
 * INCREMENT 1 ONLY -- FAIL-CLOSED SCAFFOLD. This profile carries identity and
 * nothing else: every runtime sub-profile is NULL and every *_verified flag is
 * 0, so the runtime walks no address from this title. That is the documented
 * safe state (an un-derived VA is zero-checked and skipped; a wrong VA
 * SIGSEGVs or silently runs the wrong code). It is registered now so that
 * exact-id selection pins it: shim_machine_profile_by_game_dir would otherwise
 * bind /games/sword_of_rage_pro/game to a sibling profile and run that
 * profile's VAs against this binary.
 *
 * REFERENCE FOR THE WORK THAT FOLLOWS: the committed SWORD_OF_RAGE_LE/1.19.0
 * profile, whose ELF (a66303b42e27a938, 6379420 bytes) is also on disk. That
 * pairing is the strongest control shape the bring-up guide asks for -- every
 * value a derivation must reproduce is already written down in the LE's
 * machine_profile.c.
 *
 * WHAT MAY NOT BE CARRIED FORWARD FROM THE LE:
 *  - No address. The Pro is a distinct build of a distinct SKU (500-55N1-01 vs
 *    the LE/Premium 500-55N2-01/N3); the binaries differ in size and hash, so
 *    every function moved. Each anchor must be a unique whole-body masked twin
 *    found in THIS binary (tools/portgen/twincheck.py, armhf), with its data
 *    anchor read at the same instruction offset inside the twin, after the
 *    same resolver reproduced the LE's committed value as a control.
 *  - No inventory row. The Pro is a physically different machine from the LE
 *    (no upper playfield, different mech complement), so switches, drivers and
 *    lamps are derived from this binary with build_inventory.py and then put
 *    through the physical-address validation gate in
 *    tools/profilegen/README.md before promotion. Generated matrix-group and
 *    node numbers are candidates, not wiring facts.
 *
 * WHAT IS CONFIRMED BY INSPECTION OF THIS IMAGE (not assumed from the LE):
 * netbridge-0_5_0.hex and the complete 1.33.0 node .hex family both ship in
 * this image, matching the LE's peripheral firmware versions.
 *
 * FIRST BOOT REACHED 2026-09-23 (stage4_runtime_bootstrap, this exact image):
 * create/load/start/stop/reload all PASS, the runtime stays RUNNING for the
 * bounded gate with an empty last_error, syscall progress advances, the guest
 * brings up its own video threads, ~30 fps is published and there is no guest
 * fault. The gate still reports FAIL overall because no lamp, coil or audio
 * output crosses the ABI -- correct at this increment, since nodebus,
 * switch_anchors and the device inventory are all still unset. The node bus is
 * probed and answers absent_node, which is what an undeclared populated_slots
 * set looks like.
 *
 * LOAD GATE, MEASURED 2026-09-23 -- now CLEARED by the derived patch block
 * below; recorded because it is not in the guide and cost a boot to find.
 * kiki_spike2_apply_profile_patches (src/platforms/spike2/kernel/spike2_patches.c)
 * rejects any Spike-2 profile whose .patches is NULL or whose
 * runtime_patches_verified is 0, and kiki_runtime_load turns that rejection into
 * a hard failure. So on the current portable runtime a Spike-2 profile needs a
 * verified patch block with at least one planned site before it can load at all.
 * Measured with stage4_runtime_bootstrap: with .patches NULL this profile FAILED
 * "load and guard-patch", while SWORD_OF_RAGE_LE/1.19.0 on its own image PASSED
 * the same step as the control. Note that new-game.md's increment 1 ("mirror the
 * Godzilla 1.13.0 stub", every sub-profile NULL) predates that gate --
 * GODZILLA_LE/1.13.0 is now the only committed Spike-2 profile with no .patches.
 * That is why the factory-key patch block below had to be derived before this
 * title could boot at all, rather than being left for a later increment.
 *
 * Identity codes: N1 is the Pro manual's own SKU table (500-55N1-01, manual
 * 780-50N1-00), and the game's own boot broadcast agrees --
 * machine_configuration_number=000000-N1-000000000000, observed in this run's
 * ic_server.log on 2026-09-23. Two independent sources now give N1. The serial
 * is still the factory-blank 000000. Reconfirm this value
 * if a registered (non-000000) run ever appears. This is the same standing as
 * D&D's X9. */

/* ---- Increment 1 derivation, 2026-09-23. Reference: the committed
 * SWORD_OF_RAGE_LE/1.19.0 profile and its on-disk ELF (a66303b42e27a938).
 * Every resolver below was validated CONTROL-FIRST: it had to reproduce the
 * LE's own committed value from the LE ELF before it was trusted on the Pro.
 * The two binaries are distinct builds, so nothing here is an LE address. ---- */

/* frame_timer -- required before the portable runtime will run a Spike-2 title
 * at all (the ARM32 timer_create emulation refuses a SIGEV_THREAD request whose
 * callback/argument do not match the profile).
 *
 * Derived from this binary's own timer_create call site, the same way the LE's
 * was. The callback is a unique full-body twin of the LE's 0x11caf0 (38/38
 * insns) at 0x1c6c04, and dxref finds it formed at exactly ONE site in each
 * binary -- LE 0x11e0f8, Pro 0x1c820c -- which is the control for the method.
 * The enclosing timer_create function is itself a unique full-body twin
 * (LE 0x11e084 -> Pro 0x1c8198, 50/50 insns), and the two anchors sit at the
 * SAME instruction offsets inside it in both editions, in the same registers:
 *   +0x70  r12  movw/movt  LE 0x654bd8  ->  Pro 0x62f110   sigev_value.sival_ptr
 *   +0x74  r3   movw/movt  LE 0x11caf0  ->  Pro 0x1c6c04   sigev_notify_function
 * CONFIRMED AT RUNTIME 2026-09-23 with KIKI_ARM32_TIMER_TRACE=1. The guest's
 * own timer_create request carried exactly these two values and was accepted:
 *   [arm32-timer] request  notify=2 callback=001c6c04 argument=0062f110
 *   [arm32-timer] create   id=1 callback=001c6c04 argument=0062f110
 *   [arm32-timer] settime  interval_ns=16666667 armed=1   (60 Hz)
 * followed by repeating deliver/callback-complete pairs. This is no longer a
 * static derivation. */
static const machine_frame_timer_profile_t sword_of_rage_pro_1_19_0_frame_timer = {
    .callback_va = 0x1c6c04ULL,
    .callback_argument_va = 0x62f110ULL,
    .verified = 1,
};

/* Switches that read CLOSED at rest. The node-0 "DC Sense" coin-door interlock
 * is active-low, so an all-open rest image reads as DOOR AJAR and the game
 * prints "* 48V DISABLED *" for the whole run -- no 48V means no coils and no
 * game start. The guide calls this a check to run on ANY title before
 * concluding anything about input, and the committed LE rests the same switch.
 * This binary carries the identical row: C25 / 0-SW-23 / COIN DOOR INTERLOCK,
 * which the Pro manual lists as cabinet switch C24 "DC Sense". */
/* Drivers this game holds energized from a coildef fire until an explicit wire
 * release, so their fires must NOT be auto-expired as pulses. Carried from
 * SWORD_OF_RAGE_LE/1.19.0, which measured all three on the wire during a real
 * session; this profile's rows are identical to the LE's in address, manual id,
 * name and kind, so the same hold behaviour applies:
 *
 *   9-DR-0 LEFT/RIGHT GATE  -- skill-shot gate selector. LE saw fire then
 *     release 1.551 s later, four times, identical to the millisecond, on a
 *     14.58 s cycle -- an order of magnitude past the default pulse.
 *   9-DR-5 SHIELD           -- the shield downpost's 23-800 coil. Fire, explicit
 *     release 236 ms later, cycling about every 500 ms; longest span 2.08 s.
 *   9-DR-7 MAGNET           -- the playfield magnet (part 511-5065-ND).
 *     Re-asserted every 0.584 s with no release between, released 65 ms after
 *     the last re-assert: ~1.23 s energized per grab.
 *
 * PROVENANCE, stated plainly: the timings above are the LE's measurements, not
 * this title's. What is verified here is that the three driver rows are the
 * same hardware at the same wire addresses. The field itself carries no timing
 * -- it only tells the runtime not to expire these fires -- so the carried
 * evidence supports exactly the claim being made. The LE's own caveat still
 * applies to both profiles: one game with limited play, so these spans are what
 * the mechs were seen to do, not proof of their maximum, and a driver whose
 * hold path was never exercised would not appear. Re-measure when adding a
 * mech. */
static const char *const sword_of_rage_pro_1_19_0_game_held_driver_addresses[] = {
    "9-DR-0", "9-DR-5", "9-DR-7", NULL};

static const char *const sword_of_rage_pro_1_19_0_rest_closed_switch_ids[] = {
    "C25", /* COIN DOOR INTERLOCK (manual C24 "DC Sense") -- else * 48V DISABLED * */
    NULL,
};

/* ======================= Device inventory =======================
 * Derived from THIS binary with tools/profilegen/build_inventory.py (master
 * table 0x60f004, n=245; lamp obj 0x60d554, driver obj 0x60d0b4, switch obj
 * 0x60e218). The tool was validated CONTROL-FIRST on the committed LE: every
 * committed LE address reproduced (lamps 135/135, switches 64/64, drivers
 * 22/23), with names 100%% and the only diffs being that profile's own known
 * hand edits (its Flail Motor rows). The Pro censuses smaller than the LE on
 * every class -- 245 vs 271 master records, 133 vs 147 lamps, 73 vs 82
 * switches -- which is what a Pro without the LE's upper playfield should do.
 *
 * PHYSICAL-ADDRESS VALIDATION GATE (tools/profilegen/README.md) -- status:
 *
 * DRIVERS: RECONCILED against the manual AND against runtime traffic. The
 * harness's `driver-commands` snapshot retained 61 raw driver commands, every
 * one addressed to node 8 or node 9 and none to node 10 -- independent
 * confirmation of the board-to-node mapping below, which the gate warns must
 * never be taken on the tool's word. Manual reconciliation follows.
 *
 * DRIVERS: RECONCILED against this machine's own service manual. Black Knight
 * Pro manual 500-55N1-01 (manual number 780-50N1-00), section 3.2 Driver
 * Reference, page 12. All 16 playfield/cabinet rows agree with the manual on
 * BOTH the Node column and the Address column: Trough 8-DR-1, Auto Plunger
 * 8-DR-4, Left Flipper 8-DR-5, Right Flipper 8-DR-0, Left Slingshot 8-DR-3,
 * Right Slingshot 8-DR-2, Shaker Motor 1-DR-0, Shield VUK 8-DR-8, Left Pop
 * 9-DR-2, Right Pop 9-DR-3, Bottom Pop 9-DR-4, Magnet 9-DR-7, Left/Right Gate
 * 9-DR-0, Shield 9-DR-5, Castle VUK 9-DR-1, Right 3 Bank Drop 8-DR-6, plus the
 * three node-1 digital outs 1-DR-2/3/4. This is the gate's node-mapping check
 * done on evidence, not on the assumption that another ARM title's map applies.
 *
 * CORRECTION APPLIED -- two generated rows were REMOVED, on three independent
 * grounds each: {"36","10-DR-6","HEAD UP/DOWN"} and
 * {"37","10-DR-7","HEAD LEFT/RIGHT"}. (1) The Pro manual's Driver Reference
 * ENDS at ID 35 (Ticket Dispenser); there is no ID 36/37 and no node-10 entry
 * anywhere in it. (2) The live node census on 2026-09-23 shows node 10
 * answering absent_node with no 0x11 output traffic, while 1/8/9 each take 36
 * output frames. (3) The committed LE profile likewise excludes node-10 rows.
 * The moving Black Knight head is Premium/LE hardware; one game binary serves
 * several editions, so its driver table names mechs this cabinet does not have.
 *
 * GAME START: REACHED 2026-09-23. The cause was CREDITS, not the profile.
 *
 * Deriving radium_text made the machine legible, and it answered the question
 * immediately -- attract was rendering "CREDITS 0" next to the coin pricing
 * "1/1.00 3/2.00". new-game.md lists "no credits / not free play" among its red
 * herrings ("Set Free Play; rarely this"); on this title it was the actual
 * cause, and every earlier symptom follows from it. A machine with no credits
 * does not light its START BUTTON lamp, because it is not inviting a start.
 * That is why 1-LP-2 and 1-LP-0 always timed out.
 *
 * Proved by driving it end to end on the LEFT COIN switch (manual id 106):
 *   CREDITS 0 -> CREDITS 1/2 -> a full credit, whereupon attract gives way to
 *   "CHOOSE YOUR MODE OF PLAY / STANDARD / NORMAL PLAY /
 *    USE FLIPPERS TO CHANGE / START TO SELECT"
 *   and a START press (manual id 103) commits it:
 *   "BALL 1 / PLAYER 1 / CREDITS 3 1/4", with PLAYER 2..4 offering PRESS START.
 * Node 8 then fires 8-DR-1, the trough eject, repeatedly
 * ("node=8 cmd=0x40 ... 40 01") -- the game asking for ball 1. It repeats
 * because this harness does not simulate the ball physically leaving the
 * trough, so the position switch never opens; the request itself is the point.
 *
 * So the earlier conclusion that Start was "blocked" was wrong in its premise.
 * Nothing in this profile was suppressing it. The two defects found while
 * chasing it were real and are fixed on their own merits -- the coin-door
 * interlock rest state (C25) and the missing guided-setup EEPROM marker -- but
 * neither was the cause.
 *
 * HISTORICAL, the bounded reasoning before radium_text existed: Worked through the
 * guide's "Diagnosing a game that won't start (Spike-2)" order on 2026-09-23:
 *  - Coin-door interlock: FIXED here, and that fix is verified on the wire.
 *    rest_closed_switch_ids now holds C25, and channel 0's rest image reads
 *    "ff ff 7f ff ff ff ff ff" -- byte 2 bit 7 clear, i.e. 0-SW-23 closed --
 *    where it previously read all-0xff (door ajar, "* 48V DISABLED *").
 *  - Gate A, ball accounting: SATISFIED at the switch layer. All six trough
 *    positions rest closed (assert-switch 15..20 all pass; channel 8 byte 4 =
 *    0xc0, bits 0-5 clear) and TROUGH JAM correctly rests open. A 6-position
 *    trough holds the whole ball complement, so there is no lock/vault to seed.
 *  - Settle: the system is quiet. Driver traffic held flat at 76 commands
 *    across a 150 s settle, which is the guide's healthy sign, not a ball
 *    search. Pressing Start after the settle added ZERO new driver commands.
 *  - Credits: WORKING. A LEFT COIN pulse fires the coin meter --
 *    "node=1 cmd=0x40 ... 40 02" is 1-DR-2 COIN METER -- so coins register.
 *  - Gate B, SD validation: the setter patch is present and guarded, and no
 *    validation banner is implicated because the game never accepts Start.
 *
 * What is actually blocking: THE GAME IS NOT INVITING A START. Neither the
 * START BUTTON lamp (1-LP-2, manual id 2) nor COIN ENABLE (1-LP-0, id 1) is
 * ever driven -- wait-output LAMP 2 and LAMP 1 both time out. The guide's first
 * red herring is "it IS in attract, the blinking Start lamp is the invitation";
 * here that lamp is dark, so the machine is not in a startable state.
 *
 * UPDATE 2026-09-23, after deriving start_diag and adding the EEPROM marker.
 * Two hypotheses were tested and BOTH are now excluded:
 *   - Ball accounting. Measured, not inferred: `start-diagnostics` returns
 *     installed 6, summed 6, reconciled true, status VALID. Gate A is closed.
 *   - Guided Setup not persisting. The marker repair was missing and has been
 *     added; it demonstrably fires and the guest reads back the completed
 *     state. That was a real defect, and fixing it did NOT light the lamp.
 * With both excluded and the lamp still dark after commissioning, what remains
 * is the operator/validation side: whether the personality bitmap was applied,
 * and whether this machine has credits or Free Play set. The guide lists Free
 * Play as a rare-but-real cause and says to just set it -- which needs the
 * service menu, and this title still cannot show one because radium_text is
 * NULL. So the next step for game start is to derive radium_text, and there is
 * now a strong basis for it: FOUR locally extractable titles commit one
 * (BEATLES_DIAMOND/1.29.0, JAMES_BOND_60TH_LE/1.11.0, KING_KONG_LE/0.97.0,
 * UNCANNY_XMEN_LE/0.98.0), so the resolver can be proven against a known answer
 * several times before it is pointed at this binary.
 *
 * CORRECTION (2026-09-23): an earlier draft of this comment said start_diag was
 * conditional on the machine being "otherwise startable" and should not be
 * populated. That inverts the guide. new-game.md makes start_diag conditional on
 * START ACTUALLY BEING BLOCKED -- which is this machine's state -- and its FIRST
 * instruction once blocked is "read the live state, don't guess" by populating
 * machine_start_diag_profile_t and reading the three logged lines: [game_phase],
 * [personality] APPLIED/EMPTY, and the [ball_accounting] device walk. Two of the
 * guide's checks, "personality not applied" and Gate A's installed-vs-summed
 * count, are simply NOT ANSWERABLE without it, and both were reasoned about from
 * lamp behavior instead. That was the wrong method.
 *
 * So start_diag IS owed here, and there is a strong control for part of it:
 * SWORD_OF_RAGE_LE/1.19.0 commits installed_balls_va 0x5de94c, derived from two
 * independent ball-count accessors twinned against Deadpool, reading 6 -- which
 * its six-position trough accounts for entirely, exactly as this Pro's does.
 * Derive the Pro's counterpart the same way rather than assuming the LE's VA.
 * phase_mask_va has cross-game controls (GODZILLA_LE/1.15.0 0x7b96a6);
 * personality_bitmap_va has exactly one anywhere in the tree
 * (DUNGEONS_AND_DRAGONS_LE/1.01.0 0x7f30e4), so it is the weakest-supported
 * field and needs the most care. All of this needs the extracted Pro root, which
 * was not reachable in the 2026-09-23 session; that is the blocker, not a
 * judgement that the subsystem is unwarranted.
 *
 * VERIFICATION CHECKLIST, the two items that needed the tools rather than
 * reasoning (new-game.md "Verification checklist"), both run 2026-09-23:
 *
 * compare.py vs this binary -- CLEAN, with every difference a decision this
 * profile documents:
 *   lamps   121/121 address and name. The 2 id/kind diffs are 9-LP-3/9-LP-4
 *           FLAIL MOTOR A0/A1, deliberately id-less MACHINE_LAMP_DIGITAL
 *           because the Motor Reference's ids 1/2 would collide with Light
 *           Reference ids 1/2. 12 built-only rows are node-10 topper hardware,
 *           excluded on four independent grounds recorded above.
 *   drivers 19/20 address, id, name and kind. The 1 "MISSING" is 9-MTR-A, the
 *           node-motor-block entity the generator cannot emit. 2 built-only are
 *           node-10.
 *   switches 56/56 address, id and name on everything it parses.
 *
 * TOOL LIMITATION worth knowing before reading that switch line as a shortfall:
 * compare.py reports "committed=56 built=73" on this profile, but nothing is
 * missing. It parses only 6-field switch rows, and 17 rows here carry a 7th
 * MACHINE_SWITCH_ROLE_* field. 56 + 17 = 73, and the 17 it cannot parse are
 * exactly the rows it then lists as "built-only" (0-SW-8..11 service buttons,
 * 1-SW-11 START, and the rest of the cabinet set). Any profile carrying switch
 * roles will under-report the same way.
 *
 * switch-translation at runtime -- confirms three committed switch_anchors
 * values against the live guest, not just against the file:
 *   channel_state_base   6659268 = 0x659cc4  == channel_idle_base_va
 *   channel_state_stride 160     = 0xa0      == channel_idle_stride
 *   translate_address    2300748 = 0x231b4c  == translate_switch_va
 * and the per-channel arithmetic holds: channel 9 traces at 0x65a264, which is
 * base + 9 * 0xa0 exactly.
 *
 * DISPLAY: attract renders and animates. The harness's pixel-level checks pass
 * without needing radium_text -- "wait-display" reports a nonblack frame and
 * "wait-display-active" reports advancing nonblack pixels, with drained=3
 * nonblack=3 distinct=3. Published/presents/captures ran to ~2516 with errors=0
 * at ~30 fps on this software-rendered headless host. Note display-text is NOT
 * available for this title ("unsupported by this verified game profile"):
 * radium_text is NULL here, as it is in the committed LE, so semantic display
 * assertions are unavailable and pixel-level checks are the ones that work.
 *
 * SECOND DISPLAY: none. The conclusion stands but the EVIDENCE behind it was
 * wrong and is corrected here. The port-version skill says to count
 * MODE_SETCRTC calls in shim_game.log, and an earlier note read this title's
 * zero such lines as proof of a single screen. The Spike-2 DRM
 * path (src/kernel/drm.c) services the same ioctl without emitting the line, so
 * zero occurrences is the only possible outcome here and proves nothing.
 * The real Spike-2 evidence is the runtime's own display enumeration:
 * `display-count` returns 1 on this title. secondary_display therefore stays
 * NULL (by omission) and no second-display work is owed.
 *
 * UI DEVICE-TEST LAYOUT (ui_profile_firmware.json): NOT APPLICABLE to this
 * title, verified rather than skipped. extract_device_layout.py needs a
 * playfield overlay image named by ui_profile.json, and a whole-root search of
 * this extracted image finds NO playfield asset of any kind. Uncanny X-Men LE
 * 0.98.0, which does carry a committed layout, ships
 * assets/nuk/images/TestMode/*_playfield_scaled.png; the 2019 Black Knight image
 * ships nothing equivalent. That is why ui_profile.json here declares an empty
 * image list, why the committed SWORD_OF_RAGE_LE/1.19.0 does the same and has no
 * ui_profile_firmware.json either, and why James Bond 007 60th LE 1.11.0 is in
 * the same position. Not an omission; the source assets do not exist.
 *
 * SWITCHES: RECONCILED against section 3.3 Switch Reference (pages 14-17).
 * Extraction is coordinate-based (pdfplumber word boxes grouped by baseline),
 * because this table's columns do not align row-to-row in linear text order --
 * a naive read pairs an id with a neighbouring row's address. The extractor was
 * validated CONTROL-FIRST on the LE manual against the committed LE profile:
 * 64/64 ids agreed. Applied here: 56 manual ids, 56/56 ADDRESS AGREEMENT, with
 * no manual id missing from the profile and no numeric profile id missing from
 * the manual. The remaining 17 rows are the C-prefixed cabinet/service block.
 *
 * LAMPS: RECONCILED against section 3.4 Light Reference (pages 18-22, which
 * runs past the section heading). Same validated extractor; the LE control
 * agreed 130/130. Applied here: 116/116 ADDRESS AGREEMENT on Light Reference
 * rows, with every manual id present.
 *
 * TWO id-space notes, both the behaviour game_profile.h documents rather than
 * errors. (1) The Motor Reference restarts its ids at 1, so its "Flail Motor
 * A0/A1" collided with Light Reference 1 "Coin Enable" and 2 "Start Button";
 * that is resolved in the driver array below. (2) Twelve generated node-10 lamp
 * rows were REMOVED on the same four grounds as the node-10 drivers: ids
 * 200/201/202/203/207/208/210-215 (FLAME PANEL X2, FACE-R/G/B, LEFT+RIGHT EYE,
 * LEFT+RIGHT SIDE 1-3). They are absent from this manual's Light Reference,
 * node 10 answers absent_node with zero output traffic in the live census, and
 * the committed LE profile carries no such ids either. That is the lit Black
 * Knight head, which this cabinet does not have.
 *
 * SWITCH ROLES: build_inventory.py does not emit machine_switch_t.role, and
 * runtime_machine_catalog requires every populated profile to classify its
 * cabinet switches (start, tilt, coin 1, the four service buttons, both lower
 * flipper buttons). The 17 roles the committed LE assigns were applied here
 * only where this binary's OWN emitted row matches the LE on all three of
 * manual_id, address and name -- all 17 matched. The LE's 18th role,
 * FLIPPER_UPPER_RIGHT on 8-SW-26, has no counterpart in this inventory, which
 * is correct: the Pro has no upper playfield flipper.
 *
 * Note this profile KEEPS the node-0 service/DIP rows (C1-C12, C17, C18) that
 * the committed LE omits. They carry their own manual ids and runtime ids from
 * this binary, and the bring-up checklist tests that the service buttons
 * navigate Guided Setup, so dropping them would be copying an LE gap.
 *
 * sw_id_runtime is the 1-based class-1 master-table order the tool emits for
 * Spike 2. VALIDATED against the committed LE: 82/82 of its sw_id values
 * reproduce exactly. Spike 2 emits no switch dump during startup,
 * so the static master-table order validated against a committed Spike-2
 * reference IS the gate, not a substitute for it.
 *
 * KNOWN, SHARED WITH THE LE -- the playtest harness warns "profile reuses COIL
 * manual id 1 for 'TROUGH' and 'Flail Motor'; 'Flail Motor' is unaddressable".
 * Driver Reference id 1 is Trough and Motor Reference id 1 is the flail, and
 * game_profile.h says the two id spaces collide by design with kind keeping
 * them apart. That works for the emit path but not for the harness's
 * by-manual-id addressing. The committed LE carries the identical pair, so this
 * profile matches its reference rather than diverging unilaterally; whether a
 * driver-space Motor Reference id needs its own namespace is a shared question.
 *
 * RUNTIME EVIDENCE, 2026-09-23. With this inventory attached the bootstrap gate
 * went from 21 PASS / 8 FAIL to 28 PASS / 1 FAIL, and both output assertions
 * flipped to PASS: "real lamp or GI level or event crosses the output ABI" and
 * "an active coil event crosses the coil ABI". The coil events decode to the
 * manual-reconciled ids -- id 7 (Shaker Motor) fired value=42 duration=120,
 * then ids 18 (Magnet), 19 (Left/Right Gate) and 22 (Shield). Those are exactly
 * the mechs the Pro manual's Driver Reference names at those ids, so the driver
 * rows are confirmed by the game requesting them, not only by the manual.
 * 0x11 output frames reach slots 1, 8 and 9 (36 each) and no other slot.
 *
 * The one remaining gate failure is "non-silent primary guest PCM is produced
 * and drained". NOT a gap in this profile, but the cause is NOT yet established.
 * The PCM path itself is healthy (produced=7200 consumed=7200, zero overruns
 * and underruns); every sample is simply silence.
 *
 * CORRECTED 2026-09-23. An earlier note here blamed the missing H.264 decoder:
 * stage4_runtime_bootstrap never sets KIKI_RUNTIME_FLAG_VIDEO_DECODE, so it
 * reports missing=/dev/kiki-video. That explanation is WRONG. Re-run through
 * tools/playtest/kiki_playtest.py --video, with openh264.dll placed beside the
 * runtime DLL so the decoder's sibling fallback finds it, and video decodes
 * fully -- enabled=1 backend=1 packets=1739 decoded=1734 uploads=1723 errors=0
 * drops=0/0/0 -- while audio stays exactly as silent: drained=7200 nonzero=0
 * peak=0. Working video does not produce audio here.
 *
 * What IS established is that this is not specific to this title.
 * SWORD_OF_RAGE_LE/1.19.0 -- a committed profile whose recorded milestone is
 * attract and limited play -- behaves identically under the same harness with
 * video decoding (3466 frames, 0 errors) and byte-identical audio counters
 * (drained=7200 nonzero=0 peak=0).
 *
 * THE HARDWARE VOLUME CONTROL IS RULED OUT, measured 2026-09-23. The guest does
 * turn the codec down -- the audio-control log shows SGTL5000 userspace volume
 * 139, and spike_audio_gain_levels() computes 10^((139-192)/40) = 0.0473, which
 * matches the logged speaker_gain exactly -- but that is attenuation, not a
 * mute (the LINE switch reads 1, and the mute path needs volume 0 or switch 0).
 * A KIKI_AUDIO_TAP=1 run settles it: audio_tap.pcm captures the guest's
 * submitted PCM BEFORE any gain is applied, and across all 7200 frames it is
 * peak=0, nonzero=0 -- pure digital silence. audio_output_tap.pcm (post-gain)
 * is identically zero. The gain never had anything to attenuate; the guest is
 * submitting silence.
 *
 * RESOLVED 2026-09-23 -- the cause was the PRE-COMMISSIONING STATE, and there is
 * no audio defect in this profile. Driving the live instance through
 * tools/playtest/scenarios/stern_guided_setup.yaml and re-reading the harness
 * immediately afterwards:
 *   before Guided Setup : produced=7200    drained=7200  nonzero=0     peak=0
 *   after  Guided Setup : produced=226200  drained=16384 nonzero=8832  peak=1212
 * The machine plays no attract audio while it is sitting in Guided Setup; once
 * commissioned it produces real PCM. The measured peak also confirms the gain
 * path end to end: 1212 / 0.0473 = 25616 pre-gain amplitude against a 32767 full
 * scale, i.e. a normal-level signal being attenuated by the codec volume exactly
 * as spike_audio_gain_levels() computes it.
 *
 * Three hypotheses were tested and only the third survived: (1) missing H.264
 * decoder -- disproved, video decodes 1734 frames with 0 errors while audio
 * stays silent; (2) the hardware volume control -- disproved, the pre-gain
 * KIKI_AUDIO_TAP capture is all zeros; (3) pre-commissioning state -- confirmed
 * above. The bootstrap gate's audio row fails only because that harness never
 * commissions the machine. ============================================== */

static const machine_switch_t sword_of_rage_pro_1_19_0_switches[] = {
    {"C1", "0-SW-0", "DIP 1", 0, 0, 17},
    {"C2", "0-SW-1", "DIP 2", 0, 1, 18},
    {"C3", "0-SW-2", "DIP 3", 0, 2, 19},
    {"C4", "0-SW-3", "DIP 4", 0, 3, 20},
    {"C5", "0-SW-4", "DIP 5", 0, 4, 21},
    {"C6", "0-SW-5", "DIP 6", 0, 5, 22},
    {"C7", "0-SW-6", "DIP 7", 0, 6, 23},
    {"C8", "0-SW-7", "DIP 8", 0, 7, 24},
    {"C9", "0-SW-8", "SERVICE SELECT", 0, 8, 25, MACHINE_SWITCH_ROLE_SERVICE_SELECT},
    {"C10", "0-SW-9", "SERVICE PLUS", 0, 9, 26, MACHINE_SWITCH_ROLE_SERVICE_PLUS},
    {"C11", "0-SW-10", "SERVICE MINUS", 0, 10, 27, MACHINE_SWITCH_ROLE_SERVICE_MINUS},
    {"C12", "0-SW-11", "SERVICE BACK", 0, 11, 28, MACHINE_SWITCH_ROLE_SERVICE_BACK},
    {"C17", "0-SW-16", "HEADPHONE DETECT", 0, 16, 29},
    {"C18", "0-SW-17", "HEADPHONE KIT CABLE DETECT", 0, 17, 30},
    {"C19", "0-SW-18", "VOLUME ENCODER 1", 0, 18, 31},
    {"C20", "0-SW-19", "VOLUME ENCODER 2", 0, 19, 32},
    {"C25", "0-SW-23", "COIN DOOR INTERLOCK", 0, 23, 33},
    {"100", "1-SW-2", "LOCKDOWN BUTTON", 1, 2, 34, MACHINE_SWITCH_ROLE_LOCKBAR},
    {"114", "1-SW-8", "TICKET NOTCH", 1, 8, 35},
    {"103", "1-SW-11", "START BUTTON", 1, 11, 36, MACHINE_SWITCH_ROLE_START},
    {"104", "1-SW-12", "TOURNAMENT START BUTTON", 1, 12, 37, MACHINE_SWITCH_ROLE_TOURNAMENT},
    {"111", "1-SW-14", "TILT PENDULUM", 1, 14, 38, MACHINE_SWITCH_ROLE_TILT},
    {"106", "1-SW-16", "LEFT COIN", 1, 16, 39, MACHINE_SWITCH_ROLE_COIN_1},
    {"108", "1-SW-17", "CENTER COIN", 1, 17, 40, MACHINE_SWITCH_ROLE_COIN_2},
    {"107", "1-SW-18", "RIGHT COIN", 1, 18, 41, MACHINE_SWITCH_ROLE_COIN_3},
    {"109", "1-SW-19", "FOURTH COIN", 1, 19, 42, MACHINE_SWITCH_ROLE_COIN_4},
    {"110", "1-SW-20", "FIFTH COIN", 1, 20, 43, MACHINE_SWITCH_ROLE_COIN_5},
    {"112", "1-SW-21", "SIXTH COIN", 1, 21, 44, MACHINE_SWITCH_ROLE_COIN_6},
    {"113", "1-SW-22", "SLAM TILT", 1, 22, 45, MACHINE_SWITCH_ROLE_SLAM_TILT},
    {"23", "8-SW-8", "SHOOTER LANE 2", 8, 8, 46},
    {"26", "8-SW-9", "LOWER LEFT 2 BANK TARGET BOTTOM", 8, 9, 47},
    {"27", "8-SW-10", "LOWER LEFT 2 BANK TARGET TOP", 8, 10, 48},
    {"33", "8-SW-11", "RIGHT 3 BANK DROP TOP", 8, 11, 49},
    {"34", "8-SW-12", "RIGHT 3 BANK DROP MIDDLE", 8, 12, 50},
    {"35", "8-SW-13", "RIGHT 3 BANK DROP BOTTOM", 8, 13, 51},
    {"11", "8-SW-16", "LEFT FLIPPER EOS", 8, 16, 52},
    {"1", "8-SW-17", "LEFT OUTLANE", 8, 17, 53},
    {"2", "8-SW-18", "LEFT RETURN LANE", 8, 18, 54},
    {"5", "8-SW-19", "RIGHT RETURN LANE", 8, 19, 55},
    {"6", "8-SW-20", "RIGHT OUTLANE", 8, 20, 56},
    {"60", "8-SW-21", "SHIELD VUK", 8, 21, 57},
    {"59", "8-SW-23", "SHIELD TARGET", 8, 23, 58},
    {"10", "8-SW-24", "RIGHT FLIPPER BUTTON", 8, 24, 59, MACHINE_SWITCH_ROLE_FLIPPER_LOWER_RIGHT},
    {"9", "8-SW-25", "LEFT FLIPPER BUTTON", 8, 25, 60, MACHINE_SWITCH_ROLE_FLIPPER_LOWER_LEFT},
    {"22", "8-SW-28", "SHOOTER LANE", 8, 28, 61},
    {"8", "8-SW-29", "RIGHT SLINGSHOT", 8, 29, 62},
    {"7", "8-SW-30", "LEFT SLINGSHOT", 8, 30, 63},
    {"12", "8-SW-31", "RIGHT FLIPPER EOS", 8, 31, 64},
    {"15", "8-SW-32", "TROUGH 6", 8, 32, 65},
    {"16", "8-SW-33", "TROUGH 5", 8, 33, 66},
    {"17", "8-SW-34", "TROUGH 4", 8, 34, 67},
    {"18", "8-SW-35", "TROUGH 3", 8, 35, 68},
    {"19", "8-SW-36", "TROUGH 2", 8, 36, 69},
    {"20", "8-SW-37", "TROUGH 1", 8, 37, 70},
    {"21", "8-SW-38", "TROUGH JAM", 8, 38, 71},
    {"66", "9-SW-8", "TOP LANE LEFT", 9, 8, 72},
    {"67", "9-SW-9", "TOP LANE CENTER", 9, 9, 73},
    {"68", "9-SW-10", "TOP LANE RIGHT", 9, 10, 74},
    {"53", "9-SW-11", "FLAIL MOTOR OPTO 1", 9, 11, 75},
    {"54", "9-SW-12", "FLAIL MOTOR OPTO 2", 9, 12, 76},
    {"64", "9-SW-14", "RIGHT ORBIT", 9, 14, 77},
    {"44", "9-SW-16", "CASTLE SPINNER", 9, 16, 78},
    {"47", "9-SW-17", "LEFT SPINNER", 9, 17, 79},
    {"48", "9-SW-18", "LEFT ORBIT", 9, 18, 80},
    {"50", "9-SW-19", "FLAIL OPTO ENTER", 9, 19, 81},
    {"51", "9-SW-20", "FLAIL RAMP EXIT OPTO", 9, 20, 82},
    {"56", "9-SW-22", "CENTER TARGET", 9, 22, 83},
    {"58", "9-SW-23", "SHIELD OPTO", 9, 23, 84},
    {"55", "9-SW-27", "FLAIL OPTO MID", 9, 27, 85},
    {"70", "9-SW-28", "LEFT POP BUMPER", 9, 28, 86},
    {"71", "9-SW-29", "RIGHT POP BUMPER", 9, 29, 87},
    {"72", "9-SW-30", "BOTTOM POP BUMPER", 9, 30, 88},
    {"45", "9-SW-31", "CASTLE VUK", 9, 31, 89},
};

static const machine_driver_t sword_of_rage_pro_1_19_0_drivers[] = {
    {"1", "8-DR-1",  "TROUGH", 8, 1, MACHINE_DRIVER_COIL},
    {"2", "8-DR-4",  "AUTO PLUNGER", 8, 4, MACHINE_DRIVER_COIL},
    {"3", "8-DR-5",  "LEFT FLIPPER", 8, 5, MACHINE_DRIVER_COIL},
    {"4", "8-DR-0",  "RIGHT FLIPPER", 8, 0, MACHINE_DRIVER_COIL},
    {"5", "8-DR-3",  "LEFT SLINGSHOT", 8, 3, MACHINE_DRIVER_COIL},
    {"6", "8-DR-2",  "RIGHT SLINGSHOT", 8, 2, MACHINE_DRIVER_COIL},
    {"7", "1-DR-0",  "SHAKER MOTOR", 1, 0, MACHINE_DRIVER_MOTOR},
    {"10", "8-DR-8",  "SHIELD VUK", 8, 8, MACHINE_DRIVER_COIL},
    {"12", "9-DR-2",  "LEFT POP BUMPER", 9, 2, MACHINE_DRIVER_COIL},
    {"13", "9-DR-3",  "RIGHT POP BUMPER", 9, 3, MACHINE_DRIVER_COIL},
    {"14", "9-DR-4",  "BOTTOM POP BUMPER", 9, 4, MACHINE_DRIVER_COIL},
    {"18", "9-DR-7",  "MAGNET", 9, 7, MACHINE_DRIVER_MAGNET},
    {"19", "9-DR-0",  "LEFT/RIGHT GATE", 9, 0, MACHINE_DRIVER_COIL},
    {"22", "9-DR-5",  "SHIELD", 9, 5, MACHINE_DRIVER_COIL},
    {"24", "9-DR-1",  "CASTLE VUK", 9, 1, MACHINE_DRIVER_COIL},
    {"26", "8-DR-6",  "RIGHT 3 BANK DROP", 8, 6, MACHINE_DRIVER_COIL},
    {"33", "1-DR-2",  "COIN METER", 1, 2, MACHINE_DRIVER_DIGITAL},
    {"34", "1-DR-3",  "TICKET METER", 1, 3, MACHINE_DRIVER_DIGITAL},
    {"35", "1-DR-4",  "TICKET DISPENSER", 1, 4, MACHINE_DRIVER_DIGITAL},
    /* The twin flail is a position-controlled motor, not a coil, and it is NOT
     * in the Driver Reference. The Pro manual's section 3.5 MOTOR REFERENCE
     * lists it as two rows -- ID 1 "Flail Motor A0" (9-LP-3) and ID 2 "Flail
     * Motor A1" (9-LP-4), node 9 CN14, part 520-5338-00 (Dual Motor Driver) --
     * because those are that board's two Phase-A drive halves, not two motors.
     * The CPU never toggles them. VERIFIED ON THE WIRE for THIS binary on
     * 2026-09-23: all four motor-block opcodes appear addressing node 9 motor 0
     * -- 0x51 configure (inner_len=21), 0x55 go (target=75), 0x56 stop, 0x52
     * status -- so the node board runs the H-bridge locally. The profile
     * therefore carries ONE mech entity at the wire the game addresses, with the
     * manual's first Motor Reference ID, and the two LP drive halves above are
     * left id-less so they never publish. dr_idx is the motor index in that
     * block, so it repeats 9-DR-0's index; the kind separates a mech from a
     * coil (same convention as the LE's flail and Ghostbusters LE's Slimer). */
    {"1", "9-MTR-A", "Flail Motor", 9, 0, MACHINE_DRIVER_MOTOR},
};

static const machine_lamp_t sword_of_rage_pro_1_19_0_lamps[] = {
    {"", "0-LP-0",  "BACKBOX GI", 0, 0, MACHINE_LAMP_GI},
    {"1", "1-LP-0",  "COIN ENABLE", 1, 0, MACHINE_LAMP_DIGITAL},
    {"2", "1-LP-2",  "START BUTTON", 1, 2, MACHINE_LAMP_FEATURE},
    {"3", "1-LP-3",  "TOURNAMENT START", 1, 3, MACHINE_LAMP_FEATURE},
    {"4", "1-LP-5",  "LOCKDOWN BUTTON-R", 1, 5, MACHINE_LAMP_RGB_R},
    {"5", "1-LP-4",  "LOCKDOWN BUTTON-G", 1, 4, MACHINE_LAMP_RGB_G},
    {"6", "1-LP-7",  "LOCKDOWN BUTTON-B", 1, 7, MACHINE_LAMP_RGB_B},
    {"11", "8-LP-56",  "LEFT OUTLANE", 8, 56, MACHINE_LAMP_FEATURE},
    {"12", "8-LP-57",  "LEFT RETURN LANE", 8, 57, MACHINE_LAMP_FEATURE},
    {"13", "8-LP-3",  "KICKBACK", 8, 3, MACHINE_LAMP_FEATURE},
    {"14", "8-LP-4",  "SHOOT AGAIN", 8, 4, MACHINE_LAMP_FEATURE},
    {"15", "8-LP-61",  "RIGHT RETURN LANE", 8, 61, MACHINE_LAMP_FEATURE},
    {"16", "8-LP-62",  "RIGHT OUTLANE", 8, 62, MACHINE_LAMP_FEATURE},
    {"18", "8-LP-49",  "(K)NIGHT", 8, 49, MACHINE_LAMP_FEATURE},
    {"19", "8-LP-48",  "K(N)IGHT", 8, 48, MACHINE_LAMP_FEATURE},
    {"20", "8-LP-47",  "KN(I)GHT", 8, 47, MACHINE_LAMP_FEATURE},
    {"21", "8-LP-46",  "KNI(G)HT", 8, 46, MACHINE_LAMP_FEATURE},
    {"22", "8-LP-45",  "KNIG(H)T", 8, 45, MACHINE_LAMP_FEATURE},
    {"23", "8-LP-44",  "KNIGH(T)", 8, 44, MACHINE_LAMP_FEATURE},
    {"24", "8-LP-60",  "MAGNA-SAVE", 8, 60, MACHINE_LAMP_FEATURE},
    {"26", "8-LP-41",  "LIGHTNING BOLT 1-R", 8, 41, MACHINE_LAMP_RGB_R},
    {"27", "8-LP-42",  "LIGHTNING BOLT 1-G", 8, 42, MACHINE_LAMP_RGB_G},
    {"28", "8-LP-43",  "LIGHTNING BOLT 1-B", 8, 43, MACHINE_LAMP_RGB_B},
    {"29", "8-LP-38",  "LIGHTNING BOLT 2-R", 8, 38, MACHINE_LAMP_RGB_R},
    {"30", "8-LP-39",  "LIGHTNING BOLT 2-G", 8, 39, MACHINE_LAMP_RGB_G},
    {"31", "8-LP-40",  "LIGHTNING BOLT 2-B", 8, 40, MACHINE_LAMP_RGB_B},
    {"32", "8-LP-35",  "LIGHTNING BOLT 3-R", 8, 35, MACHINE_LAMP_RGB_R},
    {"33", "8-LP-36",  "LIGHTNING BOLT 3-G", 8, 36, MACHINE_LAMP_RGB_G},
    {"34", "8-LP-37",  "LIGHTNING BOLT 3-B", 8, 37, MACHINE_LAMP_RGB_B},
    {"35", "8-LP-32",  "LIGHTNING BOLT 4-R", 8, 32, MACHINE_LAMP_RGB_R},
    {"36", "8-LP-33",  "LIGHTNING BOLT 4-G", 8, 33, MACHINE_LAMP_RGB_G},
    {"37", "8-LP-34",  "LIGHTNING BOLT 4-B", 8, 34, MACHINE_LAMP_RGB_B},
    {"38", "8-LP-29",  "LIGHTNING BOLT 5-R", 8, 29, MACHINE_LAMP_RGB_R},
    {"39", "8-LP-30",  "LIGHTNING BOLT 5-G", 8, 30, MACHINE_LAMP_RGB_G},
    {"40", "8-LP-31",  "LIGHTNING BOLT 5-B", 8, 31, MACHINE_LAMP_RGB_B},
    {"41", "8-LP-26",  "LIGHTNING BOLT 6-R", 8, 26, MACHINE_LAMP_RGB_R},
    {"42", "8-LP-27",  "LIGHTNING BOLT 6-G", 8, 27, MACHINE_LAMP_RGB_G},
    {"43", "8-LP-28",  "LIGHTNING BOLT 6-B", 8, 28, MACHINE_LAMP_RGB_B},
    {"44", "8-LP-23",  "LIGHTNING BOLT 7-R", 8, 23, MACHINE_LAMP_RGB_R},
    {"45", "8-LP-24",  "LIGHTNING BOLT 7-G", 8, 24, MACHINE_LAMP_RGB_G},
    {"46", "8-LP-25",  "LIGHTNING BOLT 7-B", 8, 25, MACHINE_LAMP_RGB_B},
    {"47", "8-LP-20",  "LIGHTNING BOLT 8-R", 8, 20, MACHINE_LAMP_RGB_R},
    {"48", "8-LP-21",  "LIGHTNING BOLT 8-G", 8, 21, MACHINE_LAMP_RGB_G},
    {"49", "8-LP-22",  "LIGHTNING BOLT 8-B", 8, 22, MACHINE_LAMP_RGB_B},
    {"50", "8-LP-17",  "LIGHTNING BOLT 9-R", 8, 17, MACHINE_LAMP_RGB_R},
    {"51", "8-LP-18",  "LIGHTNING BOLT 9-G", 8, 18, MACHINE_LAMP_RGB_G},
    {"52", "8-LP-19",  "LIGHTNING BOLT 9-B", 8, 19, MACHINE_LAMP_RGB_B},
    {"53", "8-LP-14",  "LIGHTNING BOLT 10-R", 8, 14, MACHINE_LAMP_RGB_R},
    {"54", "8-LP-15",  "LIGHTNING BOLT 10-G", 8, 15, MACHINE_LAMP_RGB_G},
    {"55", "8-LP-16",  "LIGHTNING BOLT 10-B", 8, 16, MACHINE_LAMP_RGB_B},
    {"56", "8-LP-11",  "LIGHTNING BOLT 11-R", 8, 11, MACHINE_LAMP_RGB_R},
    {"57", "8-LP-12",  "LIGHTNING BOLT 11-G", 8, 12, MACHINE_LAMP_RGB_G},
    {"58", "8-LP-13",  "LIGHTNING BOLT 11-B", 8, 13, MACHINE_LAMP_RGB_B},
    {"59", "8-LP-8",  "LIGHTNING BOLT 12-R", 8, 8, MACHINE_LAMP_RGB_R},
    {"60", "8-LP-9",  "LIGHTNING BOLT 12-G", 8, 9, MACHINE_LAMP_RGB_G},
    {"61", "8-LP-10",  "LIGHTNING BOLT 12-B", 8, 10, MACHINE_LAMP_RGB_B},
    {"63", "8-LP-58",  "LEFT 2 BANK TARGET-BOTTOM", 8, 58, MACHINE_LAMP_FEATURE},
    {"64", "8-LP-59",  "LEFT 2 BANK TARGET-TOP", 8, 59, MACHINE_LAMP_FEATURE},
    {"66", "9-LP-41",  "CASTLE LIGHTNING BOLT-R", 9, 41, MACHINE_LAMP_RGB_R},
    {"67", "9-LP-42",  "CASTLE LIGHTNING BOLT-G", 9, 42, MACHINE_LAMP_RGB_G},
    {"68", "9-LP-43",  "CASTLE LIGHTNING BOLT-B", 9, 43, MACHINE_LAMP_RGB_B},
    {"69", "9-LP-44",  "KNIGHT MODE", 9, 44, MACHINE_LAMP_FEATURE},
    {"70", "9-LP-45",  "ADD-A-BALL", 9, 45, MACHINE_LAMP_FEATURE},
    {"72", "9-LP-56",  "LEFT ORBIT LIGHTNING BOLT 1-R", 9, 56, MACHINE_LAMP_RGB_R},
    {"73", "9-LP-57",  "LEFT ORBIT LIGHTNING BOLT 1-G", 9, 57, MACHINE_LAMP_RGB_G},
    {"74", "9-LP-58",  "LEFT ORBIT LIGHTNING BOLT 1-B", 9, 58, MACHINE_LAMP_RGB_B},
    {"75", "9-LP-30",  "LEFT ORBIT LIGHTNING BOLT 2-R", 9, 30, MACHINE_LAMP_RGB_R},
    {"76", "9-LP-31",  "LEFT ORBIT LIGHTNING BOLT 2-G", 9, 31, MACHINE_LAMP_RGB_G},
    {"77", "9-LP-32",  "LEFT ORBIT LIGHTNING BOLT 2-B", 9, 32, MACHINE_LAMP_RGB_B},
    {"79", "9-LP-27",  "FLAIL LIGHTNING BOLT-R", 9, 27, MACHINE_LAMP_RGB_R},
    {"80", "9-LP-28",  "FLAIL LIGHTNING BOLT-G", 9, 28, MACHINE_LAMP_RGB_G},
    {"81", "9-LP-29",  "FLAIL LIGHTNING BOLT-B", 9, 29, MACHINE_LAMP_RGB_B},
    {"82", "9-LP-23",  "FLAIL ARROW 1", 9, 23, MACHINE_LAMP_FEATURE},
    {"83", "9-LP-40",  "FLAIL ARROW 2", 9, 40, MACHINE_LAMP_FEATURE},
    {"85", "9-LP-24",  "CENTER TARGET LIGHTNING BOLT-R", 9, 24, MACHINE_LAMP_RGB_R},
    {"86", "9-LP-25",  "CENTER TARGET LIGHTNING BOLT-G", 9, 25, MACHINE_LAMP_RGB_G},
    {"87", "9-LP-26",  "CENTER TARGET LIGHTNING BOLT-B", 9, 26, MACHINE_LAMP_RGB_B},
    {"88", "9-LP-22",  "CENTER TARGET ARROW 1", 9, 22, MACHINE_LAMP_FEATURE},
    {"89", "9-LP-15",  "CENTER TARGET ARROW 2", 9, 15, MACHINE_LAMP_FEATURE},
    {"91", "9-LP-19",  "SHIELD LIGHTNING BOLT-R", 9, 19, MACHINE_LAMP_RGB_R},
    {"92", "9-LP-20",  "SHIELD LIGHTNING BOLT-G", 9, 20, MACHINE_LAMP_RGB_G},
    {"93", "9-LP-21",  "SHIELD LIGHTNING BOLT-B", 9, 21, MACHINE_LAMP_RGB_B},
    {"94", "9-LP-12",  "RIGHT LOCK", 9, 12, MACHINE_LAMP_FEATURE},
    {"95", "9-LP-13",  "EXTRA BALL", 9, 13, MACHINE_LAMP_FEATURE},
    {"96", "9-LP-14",  "MYSTERY", 9, 14, MACHINE_LAMP_FEATURE},
    {"98", "9-LP-16",  "SHIELD TARGET LIGHTNING BOLT-R", 9, 16, MACHINE_LAMP_RGB_R},
    {"99", "9-LP-17",  "SHIELD TARGET LIGHTNING BOLT-G", 9, 17, MACHINE_LAMP_RGB_G},
    {"100", "9-LP-18",  "SHIELD TARGET LIGHTNING BOLT-B", 9, 18, MACHINE_LAMP_RGB_B},
    {"101", "9-LP-11",  "LIGHT LOCK", 9, 11, MACHINE_LAMP_FEATURE},
    {"103", "9-LP-48",  "RIGHT ORBIT LIGHTNING BOLT 1-R", 9, 48, MACHINE_LAMP_RGB_R},
    {"104", "9-LP-49",  "RIGHT ORBIT LIGHTNING BOLT 1-G", 9, 49, MACHINE_LAMP_RGB_G},
    {"105", "9-LP-50",  "RIGHT ORBIT LIGHTNING BOLT 1-B", 9, 50, MACHINE_LAMP_RGB_B},
    {"106", "9-LP-51",  "RIGHT ORBIT LIGHTNING BOLT 2-R", 9, 51, MACHINE_LAMP_RGB_R},
    {"107", "9-LP-52",  "RIGHT ORBIT LIGHTNING BOLT 2-G", 9, 52, MACHINE_LAMP_RGB_G},
    {"108", "9-LP-53",  "RIGHT ORBIT LIGHTNING BOLT 2-B", 9, 53, MACHINE_LAMP_RGB_B},
    {"110", "9-LP-10",  "RIGHT 3 BANK DROP-TOP", 9, 10, MACHINE_LAMP_FEATURE},
    {"111", "9-LP-9",  "RIGHT 3 BANK DROP-MID", 9, 9, MACHINE_LAMP_FEATURE},
    {"112", "9-LP-8",  "RIGHT 3 BANK DROP-BOTTOM", 9, 8, MACHINE_LAMP_FEATURE},
    {"115", "9-LP-33",  "TOP LANE-(W)AR", 9, 33, MACHINE_LAMP_FEATURE},
    {"116", "9-LP-34",  "TOP LANE-W(A)R", 9, 34, MACHINE_LAMP_FEATURE},
    {"117", "9-LP-35",  "TOP LANE-WA(R)", 9, 35, MACHINE_LAMP_FEATURE},
    {"120", "9-LP-2",  "FLAME PANEL", 9, 2, MACHINE_LAMP_FEATURE},
    {"125", "9-LP-59",  "KNIGHT LEFT EYE", 9, 59, MACHINE_LAMP_FEATURE},
    {"126", "9-LP-60",  "KNIGHT RIGHT EYE", 9, 60, MACHINE_LAMP_FEATURE},
    {"127", "9-LP-61",  "KNIGHT MASK-R", 9, 61, MACHINE_LAMP_RGB_R},
    {"128", "9-LP-62",  "KNIGHT MASK-G", 9, 62, MACHINE_LAMP_RGB_G},
    {"129", "9-LP-63",  "KNIGHT MASK-B", 9, 63, MACHINE_LAMP_RGB_B},
    {"150", "1-LP-1",  "COIN DOOR GI", 1, 1, MACHINE_LAMP_GI},
    {"151", "8-LP-0",  "BOTTOM GI-RED", 8, 0, MACHINE_LAMP_GI},
    {"152", "8-LP-1",  "BOTTOM GI-WHT", 8, 1, MACHINE_LAMP_GI},
    {"154", "9-LP-0",  "TOP GI-RED", 9, 0, MACHINE_LAMP_GI},
    {"155", "9-LP-1",  "TOP GI-WHT", 9, 1, MACHINE_LAMP_GI},
    {"160", "8-LP-2",  "BOTTOM ARCH FLASH (2X)", 8, 2, MACHINE_LAMP_FLASHER},
    {"163", "8-LP-50",  "CENTER FLASH", 8, 50, MACHINE_LAMP_FLASHER},
    {"165", "9-LP-46",  "LEFT ORBIT FLASH", 9, 46, MACHINE_LAMP_FLASHER},
    {"166", "9-LP-54",  "CASTLE SPINNER FLASH", 9, 54, MACHINE_LAMP_FLASHER},
    {"170", "9-LP-36",  "LEFT POP BUMPER", 9, 36, MACHINE_LAMP_FEATURE},
    {"171", "9-LP-37",  "RIGHT POP BUMPER", 9, 37, MACHINE_LAMP_FEATURE},
    {"172", "9-LP-38",  "BOTTOM POP BUMPER", 9, 38, MACHINE_LAMP_FEATURE},
    {"", "9-LP-3",  "FLAIL MOTOR A0", 9, 3, MACHINE_LAMP_DIGITAL},
    {"", "9-LP-4",  "FLAIL MOTOR A1", 9, 4, MACHINE_LAMP_DIGITAL},
};

/* Switch-subsystem anchors, derived by SET INTERSECTION (the offset-drift-immune
 * method), control-first.
 *
 * Both functions are unique full-body twins of the LE's, with the insn counts
 * this SDK generation always shows: read_switch_state 0x17b9a4 -> 0x230fb0
 * (14/14) and translate_switch 0x17c540 -> 0x231b4c (103/103). Sibling ordering
 * holds (read < translate) and the gap is 0xb9c, the same constant Godzilla,
 * D&D, Deadpool and the LE all carry.
 *
 * The intersection rule was validated on the LE first and reproduced all three
 * of its committed anchors exactly: the address formed in BOTH functions is
 * switch_array_ptr (LE 0x654bf4), the one formed in read_switch_state ONLY is
 * switch_count_ptr (LE 0x657bf8). Applied here:
 *   read_switch_state  forms {0x6693bc @ +0x08, 0x659ca0 @ +0x18}
 *   translate_switch   forms {0x659ca0 @ +0x04, 0x65b0b0, 0x65bc98}
 *   intersection -> switch_array_ptr 0x659ca0;  read-only -> count 0x6693bc
 * Same instruction offsets and same registers as the LE, ret at +0x34 in both.
 *
 * channel_idle_base = switch_array_ptr + 0x24 and channel_idle_stride 0xa0 are
 * not taken on the fleet constant alone: a word-by-word compare of the two
 * translate_switch bodies is 99/103 IDENTICAL, and the only four differing words
 * are two movw/movt address halves (+0x04, +0x28) and two branch targets (+0x1c,
 * +0x15c). Every arithmetic immediate -- the folds and the stride math -- is
 * therefore byte-identical between the editions, so the LE's proven relation
 * carries to this binary's own array pointer. 0x659ca0 + 0x24 = 0x659cc4.
 *
 * switch_ok_gate_va left 0 for the LE's recorded reason: the twin returns a
 * fault code, not a 1=OK boolean.
 *
 * CONFIRMED AT RUNTIME 2026-09-23 via the playtest harness, so verified = 1 now
 * rests on a live run and not only on the static twin bar. `switch-translation`
 * reports this profile's own values back from the guest:
 *   channel_state_base 6659268 = 0x659CC4  (channel_idle_base_va)
 *   channel_state_stride 160   = 0xA0      (channel_idle_stride)
 *   translate_address 2300748  = 0x231B4C  (translate_switch_va)
 * With tracing on, 10336 translate calls were observed across channels 0, 1, 8
 * and 9 -- exactly the declared populated slots -- and every traced channel
 * address lands on base + channel*0xA0:
 *   ch0 0x659cc4   ch1 0x659d64   ch8 0x65a1c4   ch9 0x65a264
 * That proves the +0x24 fold and the 0xA0 stride on the machine, not just in the
 * disassembly. Every entry reports source_valid and previous_valid true, i.e. no
 * logical/raw mismatch, which is this platform's form of the guide's
 * dump_switches idle check. Spot assertions also pass by manual id and name:
 * 103 start button, 111 tilt pendulum and 106 left coin all read open at rest. */
/* SUB-PROFILE FIELD AUDIT -- switch_anchors, per the port-version skill's
 * completed-audit rule. Compared 2026-09-24 against GODZILLA_LE/1.16.0. Four
 * fields it or its siblings populate are left zero here:
 *
 *   switch_event_enqueue_va, switch_event_dispatch_va, switch_event_schedule_va
 *     -- these three feed linux_config.switch_event_*_address and a vadump
 *     diagnostic line; they exist to drive SWITCH-EVENT TRACING. Zero leaves
 *     that optional trace inactive and touches nothing else: the switch path
 *     proper runs off switch_array_ptr / switch_count_ptr / channel_idle_base /
 *     read_switch_state / translate_switch, all of which ARE derived here and
 *     were confirmed against the live guest (`switch-translation` returns
 *     channel_state_base 0x659cc4, stride 0xa0, translate 0x231b4c, with
 *     channel 9 tracing at base + 9*stride). Only 6 of 35 committed Spike-2
 *     profiles set them, and SWORD_OF_RAGE_LE/1.19.0 -- the same machine --
 *     does not.
 *
 *   switch_ok_gate_va -- 0 in EVERY locally extractable Spike-2 profile
 *     (Beatles, JB 60th, King Kong, X-Men, both Sword of Rage). The sibling
 *     ordering rule in tools/portgen/README.md that names it
 *     (switch_ok_gate < read_switch_state < translate_switch) does not apply here.
 *
 * None of the four is required for switch parity, which is evidenced instead by
 * the live anchors above and by the inventory reconciliation recorded below. */
static const machine_switch_anchors_t sword_of_rage_pro_1_19_0_switch_anchors = {
    .switch_array_ptr_va  = 0x659ca0ULL,
    .switch_count_ptr_va  = 0x6693bcULL,
    .channel_idle_base_va = 0x659cc4ULL,
    .channel_idle_stride  = 0xa0ULL,
    .read_switch_state_va = 0x230fb0ULL,
    .translate_switch_va  = 0x231b4cULL,
    .switch_ok_gate_va    = 0,
};

/* Nodebus commissioning. Derived from THIS binary, control-first.
 *
 * node_status_ok_patch_va 0x233058 -- found two independent ways that agree,
 * and then confirmed live: the word at 0x233058 reads e3a03007 (`mov r3,#7`),
 * the applier's expected guard, and the 2026-09-23 run loaded with .nodebus
 * attached. The word applier is all-or-nothing, so a load that succeeds proves
 * every guard in the set matched, this one included.
 * (1) The README's signature classifier (`mov r3,#7` whose `str r3,[rN,#0x18]`
 * is followed by a branch, with a register-register `cmp` within 5 insns back;
 * the decoy writes +0x1c instead) returns EXACTLY ONE site per binary. Run
 * against the LE first as the control it reproduced its committed 0x2ea2f8.
 * (2) The enclosing writer is a unique 129/129 full-body twin
 * (LE 0x2ea278 -> Pro 0x232fd8) and the site sits at +0x80 inside it in BOTH
 * editions. 0x232fd8 + 0x80 = 0x233058. The runtime byte-guards this write
 * (0x07 -> 0x02 only if the live byte is 0x07), so a wrong VA fails closed.
 *
 * lpc_chip_vtable_va 0x592210 -- by content scan, not by address. The chip-id
 * column is hardware-constant, so the LE's 28 ids were read at its committed
 * 0x596c68 (stride 0x1c) and strided-searched in the Pro: exactly ONE candidate,
 * and all 28 entries match the LE's byte for byte. Count/stride/offsets are
 * therefore carried as structural constants with that content proof.
 *
 * populated_slots {0, 1, 8, 9} -- from the Pro service manual's own node-board
 * section (NODE 0 CPU, NODE 1 cabinet, NODE 8, NODE 9; 8a/8b/9a are serial
 * sub-node extensions, not separate bus addresses). The LE/Premium manual lists
 * the identical complement. chip_ids are the hardware part ids for those node
 * types, the same values the LE carries and present in this binary's own
 * verified vtable.
 *
 * SLOT 4 / QR READER -- SETTLED BY THE RUN, 2026-09-23. The LE declares slot 4
 * as NODEBUS_SLOT_ROLE_QR_READER, and neither manual's node-board section lists
 * it, so it was left out and the question put to a live census
 * (KIKI_LOG_NODEBUS=1). The census is unambiguous: 0x11 output frames go ONLY to
 * slots 1, 8 and 9 (36 each), and the 0xf9/0xfc key traffic that a QR reader
 * would carry ALSO goes only to 1, 8 and 9. Slot 4 sees nothing but 0xff
 * discovery probes and answers absent_node, exactly like the empty slots
 * 2/3/5/6/7/10-31. This Pro's software drives no QR-reader slot, so the omission
 * is now evidence-backed rather than provisional. Slots 1, 8 and 9 answer
 * discovery as spike2_synth, i.e. they commission.
 *
 * So the stock machine's populated slots carry no QR role; the reader is
 * declared as the optional kit slot below (fitted by default since 2026-10-09),
 * which is how this title meets the offline release-readiness gate's QR
 * requirement.
 *
 * runtime_offsets_verified stays 0: the board-to-node reconciliation and the
 * per-slot V0 firmware bytes still need wire evidence, per the guide. */
/* radium_text -- the semantic display path, and with it `display-text`, the
 * service menu, and any real answer to "why is Start blocked". Derived
 * 2026-09-23 against FOUR locally extractable controls, every one of which the
 * resolver reproduced exactly before it was pointed at this binary.
 *
 * Only two of this struct's fields are per-binary. name_string_offset 0x10,
 * text_string_offset 0xc0 and render_enabled_offset 0xb2 are byte-identical in
 * BEATLES_DIAMOND/1.29.0, JAMES_BOND_60TH_LE/1.11.0, KING_KONG_LE/0.97.0 and
 * UNCANNY_XMEN_LE/0.98.0 -- four titles spanning 2018 to 2025 -- as is the
 * 32-byte render_signature, which is simply the opening bytes of render_va.
 *
 * render_va 0x3e65b0 -- found by searching this image for that shared
 * signature. CONTROL: the identical search returns a SINGLE hit in each of the
 * four committed titles, and each hit is that title's committed render_va:
 *     BEATLES 0x40fa28, JB60 0x46aed8, KONG 0x639800, XMEN 0x4ae4c8.
 * Four for four, unique every time. The hit here is likewise unique.
 *
 * vtable_address_point_va 0x5d6500 -- the vtable holding render_va as a method
 * slot. In all four controls the image contains EXACTLY ONE pointer-sized word
 * equal to render_va, in a writable segment, and the committed address point
 * sits a constant 0x9c below it:
 *     BEATLES 0x53c4ec-0x9c=0x53c450   JB60 0x591514-0x9c=0x591478
 *     KONG    0x80b67c-0x9c=0x80b5e0   XMEN 0x5f05a4-0x9c=0x5f0508
 * This image has the same single pointer site, 0x5d659c, giving
 * 0x5d659c-0x9c=0x5d6500. The invariant delta across four unrelated titles is
 * what makes this a rule rather than a coincidence.
 *
 * frame_boundary_va stays 0: layout 0 clears its staging frame afterward and
 * may leave this zero on Spike 2 to use frame_timer.callback_va, which this
 * profile has verified. */
static const machine_radium_text_profile_t sword_of_rage_pro_1_19_0_radium_text = {
    .render_va = 0x3e65b0ULL,
    .vtable_address_point_va = 0x5d6500ULL,
    .name_string_offset = 0x10u,
    .text_string_offset = 0xc0u,
    .render_enabled_offset = 0xb2u,
    .render_signature = {
        0xf0, 0x47, 0x2d, 0xe9, 0xb2, 0x30, 0xd0, 0xe5,
        0x04, 0x8b, 0x2d, 0xed, 0x54, 0x44, 0x9f, 0xe5,
        0x00, 0x00, 0x53, 0xe3, 0x04, 0x40, 0x8f, 0xe0,
        0x50, 0xd0, 0x4d, 0xe2, 0x02, 0x00, 0x00, 0x1a,
    },
    .verified = 1,
};

static const machine_nodebus_slot_t sword_of_rage_pro_1_19_0_nodebus_slots[] = {
    {0, 0x00140040u, NODEBUS_SLOT_ROLE_CPU_BRIDGE},
    {1, 0x042D502Bu, NODEBUS_SLOT_ROLE_PINNODE},
    {8, 0x042D502Bu, NODEBUS_SLOT_ROLE_PINNODE},
    {9, 0x042D502Bu, NODEBUS_SLOT_ROLE_PINNODE},
};

/* Insider Connected QR reader -- OPTIONAL hardware, fitted by default.
 *
 * A Pro does not ship with a QR reader; it is an aftermarket addition via an
 * official Stern kit. So the reader is real hardware this cabinet CAN carry, but
 * is not part of its stock configuration, which is exactly the case the offline
 * release-readiness gate covers when it says to declare the reader in
 * populated_slots "or an appropriate optional slot".
 *
 * Declared here with enabled_by_default = 1 (since 2026-10-09). Local Insider
 * Connected login reaches Radium only as QR-reader node-bus traffic, and no host
 * can switch this slot on (see LIMITATION below): with the stock default of 0, an
 * IC-online cabinet running this title never answered a login request, while
 * every Spike 2 title that declares its reader logs in. spike2_uart.c's
 * optional_slot_enabled() falls through to enabled_by_default whenever
 * feature == NODEBUS_OPTIONAL_FEATURE_NONE, so the slot is now enumerated as if
 * the kit were fitted. The live census of the stock machine (slot 4 took
 * discovery probes only and answered absent_node) is the kit-NOT-fitted row
 * below; restore 0 if the kit gets its own optional-feature bit.
 *
 * What this changes: runtime_has_qr_reader() (kiki_runtime.c) searches
 * optional_slots as well as populated_slots, so the exact profile now carries
 * the NODEBUS_SLOT_ROLE_QR_READER role the gate requires, and
 * KIKI_RUNTIME_FLAG_QR_READER_DISCONNECTED is no longer refused at load.
 *
 * Slot 4 and chip_id 0x00140040 are the same official Stern reader the LE
 * declares as populated; that chip id is present in this binary's own verified
 * lpc_chip_vtable. enable_config_key is host-facing metadata (declared by the
 * profile, consumed by a host UI, not by src/) so the Gadget can expose the kit
 * as a per-cabinet toggle, the same way D&D LE exposes its Mimic Chest Topper.
 *
 * PROVEN FUNCTIONAL 2026-09-23 by an enabled_by_default = 0 / 1 A/B (1 is the
 * committed default since 2026-10-09). Slot 4 wire behaviour:
 *   kit NOT fitted (stock machine)     : 19 resp_err absent_node
 *   kit fitted, no disconnect flag     : 26 resp + 12 noreply  <- reader answers
 *   kit fitted + QR_DISCONNECTED       : 19 resp_err absent_node
 * That is exactly what the gate specifies -- enumeration omits the declared QR
 * node and direct traffic reports it absent -- so the slot number, chip id and
 * role here are right, not merely well-formed.
 *
 * With the kit fitted by default, KIKI_RUNTIME_FLAG_QR_READER_DISCONNECTED is a
 * real disconnect on the wire (the third row above), as it is on the LE.
 *
 * LIMITATION, stated plainly: with feature = NODEBUS_OPTIONAL_FEATURE_NONE the
 * kit is not switchable through the runtime optional-feature mask -- only the
 * topper has a feature bit today. Giving the QR kit its own bit means adding one
 * to the public KIKI_RUNTIME_OPTIONAL_FEATURE_* surface, which is a
 * cross-consumer change (VPX plugin at its pin, Gadget's vendored ABI header)
 * and is deliberately NOT done here on one title's behalf. */
static const machine_nodebus_optional_slot_t
sword_of_rage_pro_1_19_0_optional_nodebus_slots[] = {
    {
        .slot = {4, 0x00140040u, NODEBUS_SLOT_ROLE_QR_READER},
        .package_id = "stern_insider_qr_reader_kit",
        .label = "Insider Connected QR Reader (aftermarket kit)",
        .enable_config_key = "nodebus_sor_pro_qr_reader",
        .enabled_by_default = 1,
        .feature = NODEBUS_OPTIONAL_FEATURE_NONE,
        .identity = NODEBUS_OPTIONAL_IDENTITY_NONE,
        .factory = NODEBUS_OPTIONAL_FACTORY_NONE,
        .signing = NODEBUS_OPTIONAL_SIGNING_ZERO,
    },
};

/* nodebus.factory_blocks: DOES NOT APPLY to this title. Marker discharged
 * 2026-09-23 by recording the reason, which game_profile.h explicitly allows
 * ("a profile without that marker records why the feature does not apply").
 * It is NOT silenced -- the feature is absent from this machine, on three
 * independent lines of evidence:
 *
 *  1. No board to answer for. The block is read from an SPI mech board by
 *     logical node. KING_KONG_LE/0.97.0 declares
 *     {10, 0x2C40102Bu, NODEBUS_SLOT_ROLE_SPI_SERVO}; this title declares
 *     nodes 0/1/8/9 only, as CPU_BRIDGE and PINNODE, with no SPI_SERVO role
 *     anywhere. There is no node for a factory block to be keyed to.
 *  2. No calibration path in the binary. game_profile.h describes the symptom
 *     of a missing block as the mech reporting "needs calibration" every boot.
 *     King Kong's image carries 24 "calibrat" strings, including "Kong Mech -
 *     Topper Device - Calibration needed" and "Press 'Select' for Kong Mech
 *     Calibration"; this image carries ZERO, and no "SKK"-style three-char key.
 *     The UI for the feature does not exist here.
 *  3. Not a fleet feature. KING_KONG_LE/0.97.0 is the ONLY profile in the whole
 *     tree with a populated factory_blocks array. Every other Spike-2 title
 *     carries the marker with the field NULL.
 *
 * This title's one position-controlled mech is the twin flail, which is
 * commanded through the node MOTOR block (carried as 9-MTR-A) and is not an SPI
 * servo board, so it needs no factory/calibration block. Leave NULL. */
/* SUB-PROFILE FIELD AUDIT -- nodebus. The port-version skill requires that,
 * before an exact profile is called complete, every field of every attached
 * sub-profile be inventoried against the strongest earlier profile, and that
 * any remaining zero carry "an explicit verified reason: no current consumer,
 * provenance-only by contract, or non-applicability to this title".
 *
 * Audited 2026-09-24 against GODZILLA_LE/1.16.0, the strongest Spike-2 nodebus.
 * SEVEN fields it populates are left unset here:
 *     node_record_base_va, node_record_stride, firmware_list_head_va,
 *     slot_versions / slot_version_count, slot_serials / slot_serial_count
 *
 * REASON (non-applicability, not oversight). The first three exist solely to
 * gate kiki_runtime_spike2_probe_firmware_version(), which walks guest memory
 * to read each node's firmware version at runtime; the function fail-closes to
 * 0 when any of them is absent, so the runtime falls back to the firmware bytes
 * this profile DECLARES (firmware_v1/v2/v3/v0 = 0x01/0x21/0x00/0x00 = 1.33.0).
 * That fallback is not a guess: the machine's own SERVICE MENU reports
 * "Nodebus: 1.33.0", read off a pixel capture, so the declared value matches
 * what the title reports about itself. slot_versions and slot_serials are
 * per-slot OVERRIDES of that global fallback, wanted only when a slot differs
 * from it; every node here answers the same 1.33.0, so there is nothing to
 * override.
 *
 * Corroboration that this is the family's normal state rather than a shortfall:
 * SWORD_OF_RAGE_LE/1.19.0, the same machine, leaves all seven unset too, and
 * GODZILLA_LE/1.16.0 itself carries runtime_offsets_verified = 0 despite
 * populating them. Deriving them would buy a live firmware probe this title
 * does not need; it would not change any behaviour observed here. */
/* TODO(PROPAGATE nodebus.lighting_applications): added 2026-10-13 (lighting-completeness);
   derived for DEADPOOL_LE/1.16.0 and four installed peer images; qualify
   exact applications and slot compatibility when this binary is next open. */
static const machine_nodebus_profile_t sword_of_rage_pro_1_19_0_nodebus = {
    /* Spike-2 send-counter gate (the port-version skill requires this before a
     * port is called complete). This addresses 32 little-endian uint32_t
     * counters, one per logical node; a missing or wrong RVA makes the runtime
     * echo zero in the 0xff status reply, which the ROM reads as a stale node
     * and answers with continuous driver-rule resends. Uncanny X-Men LE 0.98.0
     * is the recorded case.
     *
     * ECHO VERIFIED AFTER GAME-START SETTLE, 2026-09-24. Deriving the RVA is
     * only half of what the port-version skill asks: it also requires checking
     * raw node-bus traffic after attract AND game-start settle, because a wrong
     * count shows up as continuous driver-rule resends or node revalidation --
     * "all drivers appearing to fire and initialization never settling".
     * Game start was not reachable until this session, so that half was
     * outstanding. Measured with KIKI_LOG_NODEBUS=1, booting to attract,
     * starting a two-player game, then holding:
     *   - The 0xff census runs ONCE, at +12.4 to +14.6 s, over nodes 1/8/9
     *     (populated) and 4/12/13/14 (probed). It NEVER repeats -- through game
     *     start and 65 s of play there is no second census, so there is no node
     *     revalidation loop.
     *   - Driver commands go 272 -> 286 across 40 s of play, i.e. 14 in 40 s,
     *     while UART writes climb 61187 -> 91027 (about 750/s). Polling
     *     continues normally while driver traffic stays flat: the signature of
     *     a settled bus, not of rule resends. (Most of those 14 are the trough
     *     eject retrying, since the harness does not move the ball out.)
     *   - node-stats reports observation_drops 0, blocked_writer_count 0,
     *     observation_resynchronization_required 0.
     *
     * WHAT WAS NOT DONE, stated plainly: the echoed counter BYTE itself was not
     * read back. The reply ring retains only cmd=0x11 switch polling by the
     * time it can be queried, and the census log records "cmd=0xff inner_len=2"
     * without the payload. So this is behavioural verification -- every symptom
     * of a wrong count is absent under the exact conditions the skill names --
     * rather than a direct read of the echo. Do not upgrade the wording to
     * claim the byte was inspected.
     *
     * Neither Sword of Rage profile had this derived, so the CONTROL is a
     * different title that has both an on-disk ELF and a committed value:
     * UNCANNY_XMEN_LE/0.98.0 (0x6e1d0c). The counter table is formed by the
     * 0x80-byte clear routine, and the resolver reproduced X-Men's committed
     * value exactly at +0x00 of its clear function 0x4f1e38.
     *
     * The twin here is 0x429f20, and the match is about as tight as armhf gets:
     * 16 of its 18 words are BYTE-IDENTICAL to X-Men's, and the only two that
     * differ are the branch target at +0x0c and the literal-pool word at +0x10
     * -- which is the answer itself (X-Men 0x006e1d0c, here 0x006c5174). Both
     * functions have the same shape: ldr-literal at +0x00, a second at +0x28,
     * ret at +0x44. Each binary forms its own base at exactly ONE site.
     * 0x6c5174 sits in a writable PT_LOAD (va 0x5d5000, memsz 0xf0f84) with the
     * whole 0x80-byte table inside it.
     *
     * CONFIRMED ON THE WIRE 2026-09-23 by A/B, which is what this gate actually
     * asks for. Counting 0x41 CoilConfig frames after attract settles:
     *   without node_send_counter_va : 8 per slot on nodes 8 and 9
     *                                  (two independent runs, both 8)
     *   with it                      : 3 per slot on nodes 8 and 9
     * The ROM was resending driver rules because the 0xff status reply echoed
     * zero instead of the guest's per-node send count; with the real counter the
     * revalidation stops. That is the Uncanny X-Men symptom, reproduced and then
     * removed here. */
    .node_send_counter_va        = 0x6c5174ULL,
    .node_status_ok_patch_va     = 0x233058ULL,
    .lpc_chip_vtable_va          = 0x592210ULL,
    .lpc_chip_vtable_count       = 28,
    .lpc_chip_vtable_stride      = 0x1cULL,
    .lpc_chip_vtable_chip_id_off = 0x00ULL,
    .lpc_chip_vtable_key2_off    = 0x08ULL,
    .firmware_v1 = 0x01,
    .firmware_v2 = 0x21, /* 33 -> 1.33.0, read from this image's node .hex family */
    .firmware_v3 = 0x00,
    .firmware_v0 = 0x00,
    .populated_slots = sword_of_rage_pro_1_19_0_nodebus_slots,
    .populated_slot_count = sizeof(sword_of_rage_pro_1_19_0_nodebus_slots) /
                            sizeof(sword_of_rage_pro_1_19_0_nodebus_slots[0]),
    .optional_slots = sword_of_rage_pro_1_19_0_optional_nodebus_slots,
    .optional_slot_count = sizeof(sword_of_rage_pro_1_19_0_optional_nodebus_slots) /
                           sizeof(sword_of_rage_pro_1_19_0_optional_nodebus_slots[0]),
    .runtime_offsets_verified = 0,
};

/* Factory-Key DRM bypass -- the 5 BL callsites to this binary's public
 * factory-key query twin at 0x267558, each patched -> mov r0,#1.
 *
 * The callee is a unique full-body twin of the LE's 0x379084 (20/20 insns) and
 * reads the same config EEPROM window, verified by reading its own body:
 * `mov r0,#0x50` (e3a00050), `mov r1,#0x40` (e3a01040), `mov r3,#0xc0`
 * (e3a030c0) at +0x08/+0x0c/+0x10.
 *
 * blscan.py was validated first by reproducing the LE's five committed sites
 * and bl_expected words EXACTLY from the LE ELF, then run here. The site count
 * is 5, matching both the LE and the documented modern Spike-2 fleet constant.
 * bl_expected is the exact live BL word at each site, so a wrong derivation
 * fails the applier's guard rather than patching something else. */
static const machine_bl_patch_t sword_of_rage_pro_1_19_0_factory_config_bl_sites[] = {
    {"factory_key_gate_1", 0x219e6cULL, 0xeb0135b9u},
    {"factory_key_gate_2", 0x231f38ULL, 0xeb00d586u},
    {"factory_key_gate_3", 0x236770ULL, 0xeb00c378u},
    {"factory_key_gate_4", 0x31be78ULL, 0xebfd2db6u},
    {"factory_key_gate_5", 0x36c690ULL, 0xebfbebb0u},
};

/* SD/game-validation bypass + IC banner suppression. Both halves ship, per the
 * playbook's reader-vs-setter rule: the readers clear the BOOT gate, the setter
 * clears the lower validator object's error byte at GAME START. Derived
 * control-first; every offset below first reproduced the LE's committed value
 * from the LE ELF before it was read here.
 *
 * error latch 0x365eb0 -- pinned by CALL-GRAPH position, not byte-twinning (the
 * accessor is `ldrb r0,[r0,#5]; bx lr`, far too generic to twin). The boot gate
 * twins uniquely (LE 0x19c228 -> 0x175828, 70/70 insns, and chunkfind votes 2/2
 * with the head byte-identical for all 70). The bl at gate+0x18 is the latch:
 * on the LE that rule yields its committed 0x390198 exactly; here it yields
 * 0x365eb0, whose body reads e5d00005 / e12fff1e -- the expected accessor shape.
 * Cross-checked structurally: the latch has THREE bl callers in each edition.
 *
 * repair sequence 0x3668a4 = latch + 0x9f4, the offset the LE's committed
 * 0x390b8c sits at, and the words there are e92d4010 (push) / e1a04000 --
 * identical to the LE's.
 *
 * setter 0x366f70 = latch + 0x10c0, the offset the LE's committed 0x391258 sits
 * at. The site reads `mov r3,#1` (e3a03001) followed by `strb r3,[r4,#5]`
 * (e5c43005) -- the same instruction pair writing the same +5 byte the latch
 * reads.
 *
 * banner bit 0x20f4bc / banner gate 0x35aea4 -- the four patches above clear the
 * validation STATE, but Deadpool, Beatles and the LE all still showed "GAME
 * VALIDATION ERROR - #3 UPDATE SD CARD" until two more landed, and this binary
 * carries the same overlay machinery. The raiser twins uniquely
 * (LE 0x2e295c -> 0x20f414, 42/42 insns) and the bit site sits at the SAME
 * offset in both, +0xA8, reading the identical `mov r4,#0x200` (e3a04c02).
 *
 * The gate is pinned by structural correspondence, exactly as the LE pinned
 * its own. Scanning both binaries for `bl <raiser>` yields FOURTEEN call sites
 * in each. The NetInterlockSwitchOverlay cluster keeps its exact spacing and
 * argument order in both -- arg 3, arg 4, arg 0, arg 1 at +0x0 / +0x3c / +0x168
 * / +0x54:
 *   arg 3   LE 0x2cc76c   here 0x35ae68
 *   arg 4   LE 0x2cc7a8   here 0x35aea4   <- the gate
 *   arg 0   LE 0x2cc910   here 0x35b00c
 *   arg 1   LE 0x2cc964   here 0x35b060
 * -- and the five OTHER arg-4 raise sites outside the cluster match one-for-one
 * in count (LE 0x169a8c/0x26be70/0x26c9a0/0x26cfb4/0x3616f4; here
 * 0x1fe5f4/0x1ff124/0x1ff738/0x250c0c/0x2c64bc). Bit 0x200 has only
 * presentational readers, so suppressing it does not touch the guided-setup
 * gate or gameplay.
 *
 * Every `expected` word below was read live from THIS binary, so a wrong
 * derivation fails the applier's guard rather than patching something else.
 *
 * CONFIRMED AT RUNTIME 2026-09-23. The word applier is all-or-nothing, so a
 * successful load proves every guard in the set matched. Exercised in all three
 * modes against this exact image:
 *   default        -> loads; 28 PASS / 1 FAIL (the FAIL is audio PCM).
 *   FACTORY_INVALID-> "[spike2-patches] factory config forced invalid for
 *                     SWORD_OF_RAGE_PRO/1.19.0 (12 applied, 0 already applied)"
 *                     -- 5 factory-key BL + 6 runtime words + 1 node_status = 12,
 *                     every guard matched, and the machine still starts and runs.
 *   IC_ONLINE      -> "[spike2-patches] local IC presentation/cache policy
 *                     applied ... (2 guarded sites)" plus "[ic] Insider
 *                     Connected cloud enabled"; both local-IC arms applied.
 * QR_DISCONNECTED is REFUSED at load ("active profile has no QR-reader node
 * role"). That is the correct fail-closed result for this title, not a defect:
 * the node census proved this Pro drives no QR slot. */
static const machine_word_patch_t sword_of_rage_pro_1_19_0_runtime_word_patches[] = {
    {"game_sd_validation_error_latch",    0x365eb0ULL, 0xe5d00005u, 0xe3a00000u},
    {"game_sd_validation_sequence_ret1",  0x3668a4ULL, 0xe92d4010u, 0xe3a00001u},
    {"game_sd_validation_sequence_bx_lr", 0x3668a8ULL, 0xe1a04000u, 0xe12fff1eu},
    {"game_sd_validation_error_setter",   0x366f70ULL, 0xe3a03001u, 0xe3a03000u},
    {"insider_connected_validation_banner_gate", 0x35aea4ULL, 0xebfad15au, 0xe1a00000u},
    {"insider_connected_validation_banner_bit",  0x20f4bcULL, 0xe3a04c02u, 0xe3a04000u},
};

/* Local-IC-only arg-0/arg-1 arms of the already-verified overlay raiser at
 * game_base + 0x20f414, at the same +0x60 / +0x6c offsets the LE uses and
 * carrying the identical words. Forced-offline mode leaves both arms intact. */
/* Image-cache prewarm + its mandatory PNG-decoder thread-safety companion.
 * Derived 2026-09-23 against DEADPOOL_LE/1.16.0, the only title in the tree
 * that carries this. The reference image was checked first: its ELF hashes to
 * SHA-256 3266c93ddac2f8dc..., exactly the hash Deadpool's own comment names as
 * the source of its derivation, and all SIX of its committed expected-words
 * read back from that file unchanged (6/6). Only then was anything read here.
 *
 * Site mapping is by full-body function twin, and the twins corroborate each
 * other. Eight candidate owning functions (both the human-recorded starts from
 * Deadpool's comment and findfunc's heuristic starts) each twin UNIQUELY into
 * this image, and they agree on one constant delta per region:
 *     scene-cache region  +0xd1ffc   (0x2b2d68->0x384d64, 0x2b2e38->0x384e34,
 *                                     0x2b6190->0x38818c, 0x2b6624->0x388620,
 *                                     0x2b3a98->0x385a94, 0x2b3ae8->0x385ae4)
 *     stb_image region    -0xf10b0   (0x536a7c->0x4459cc, 0x536aa4->0x4459f4)
 * Every mapped site then holds the SAME instruction word as its Deadpool
 * counterpart, register allocation and literal-pool displacement included --
 * which is the whole premise of twinning shared SDK code.
 *
 * The stb companion was verified structurally, not assumed:
 *   - `mov r5,r0` (0xe1a05000) is present at the twin of Deadpool's 0x536ab0,
 *     so r5 holds the zbuf `a` across the function and `add rX,r5,#0x20`
 *     addresses this decoder's own z_length. Without that the rewrite is wrong.
 *   - Both literal loads resolve through ONE shared pool word to ONE BSS cell:
 *     Deadpool pool 0x536cb8 -> 0x7575ec (the z_codelength its comment names),
 *     and HERE pool 0x445c08 -> 0x6c55ac. A DIFFERENT address, which is the
 *     proof this was read out of this binary rather than carried over. One
 *     shared code-length huffman table means the same latent race is present,
 *     so these two rows are mandatory alongside the prewarm, not optional.
 *
 * They live in the local-IC list for the same reason Deadpool's do: the prewarm
 * is what creates the sustained decode concurrency, and forced-offline mode
 * keeps the original instructions.
 *
 * CARRIED, NOT MEASURED -- the idle-retention constant. 0x2300 (8960 ticks)
 * is Deadpool's pick, chosen there from measured first-IC-screen timing on
 * THAT title (~26-49 s spread; 3600 ticks expired too early). The instruction
 * and register are confirmed here, but the tick count is a tuning policy, not a
 * derived address, and it has NOT been measured on this machine. Re-measure
 * before treating it as tuned for this title. */
static const machine_word_patch_t sword_of_rage_pro_1_19_0_local_ic_word_patches[] = {
    {"ic_not_registered_notification", 0x20f474ULL, 0x03a04040u, 0x03a04000u},
    {"ic_offline_notification", 0x20f480ULL, 0x03a04080u, 0x03a04000u},
    {"image_cache_idle_retention",       0x384e3cULL, 0xe352003cu, 0xe3520c23u},
    {"image_cache_request_initial_load", 0x3888ecULL, 0xe5cb3010u, 0xe3a03001u},
    {"image_cache_pending_no_error",     0x3888f0ULL, 0xe5cb3011u, 0xe1cb31b0u},
    {"image_cache_wake_initial_worker",  0x385b30ULL, 0xea000002u, 0xe5c430e8u},
    {"stbi_codelength_build_per_zbuf",   0x445a88ULL, 0xe59f0178u, 0xe2850020u},
    {"stbi_codelength_decode_per_zbuf",  0x445ac0ULL, 0xe59f1140u, 0xe2851020u},
};

static const machine_patch_profile_t sword_of_rage_pro_1_19_0_patch_profile = {
    .factory_config_bl_sites = sword_of_rage_pro_1_19_0_factory_config_bl_sites,
    .factory_config_bl_site_count = sizeof(sword_of_rage_pro_1_19_0_factory_config_bl_sites) /
                                    sizeof(sword_of_rage_pro_1_19_0_factory_config_bl_sites[0]),
    .runtime_word_patches = sword_of_rage_pro_1_19_0_runtime_word_patches,
    .runtime_word_patch_count = sizeof(sword_of_rage_pro_1_19_0_runtime_word_patches) /
                                sizeof(sword_of_rage_pro_1_19_0_runtime_word_patches[0]),
    .local_ic_word_patches = sword_of_rage_pro_1_19_0_local_ic_word_patches,
    .local_ic_word_patch_count = sizeof(sword_of_rage_pro_1_19_0_local_ic_word_patches) /
                                 sizeof(sword_of_rage_pro_1_19_0_local_ic_word_patches[0]),
    .runtime_patches_verified = 1,
};

/* Guided Setup completion marker. This was MISSING until 2026-09-23 and is a
 * live suspect for the blocked Start below -- the marker is what makes a
 * "started but not committed" Guided Setup survive a restart. Without it the
 * machine can re-enter setup forever, never commission, and never invite a
 * start.
 *
 * Provenance, stated honestly. The constants are NOT derived from this binary.
 * They are identical in all 29 committed Spike-2 profiles -- every title from
 * BATMAN_66/1.14.0 through TMNT_LE/1.59.0, including SWORD_OF_RAGE_LE/1.19.0,
 * the same game and the same version as this one -- as {slave 0x50, offset
 * 0x0140, payload_len 2, state_index 1, checksum_index 2, incomplete 1,
 * complete 2, cksum16_le ones-complement}. The LE's comment records that its
 * shape was read out of its own binary at writer twin 0x25aac0, so the fleet
 * constant is confirmed at least once inside this exact game and version.
 *
 * Why adopting it without a per-binary twin is acceptable here, where a bare
 * VA would not be: these are I2C EEPROM data constants, not code addresses, and
 * kiki_runtime_spike2_repair_eeprom_markers is fail-safe by construction. It
 * bounds-checks the offset against SPIKE2_I2C_EEPROM_SIZE, then refuses to
 * write unless the marker is ALREADY in incomplete_state AND its stored
 * checksum already matches what it recomputes. A wrong offset therefore no-ops;
 * it cannot corrupt the EEPROM the way a wrong code VA SIGSEGVs.
 *
 * TARGET-CONFIRMED AT RUNTIME, 2026-09-23. This no longer rests on the fleet
 * constant. Driving stern_guided_setup.yaml and then restarting on the same
 * state directory produced, with KIKI_LOG_NODEBUS=1:
 *
 *   [eeprom_50] repaired marker guided_setup_done @0x0140 state 1->2
 *               checksum fffe->fffd
 *   [eeprom_50] READ @0x0140 len=4  first8=00 02 fd ff
 *
 * Three things are proved by the guest's own behaviour, which is stronger
 * evidence than a static writer twin because it is the real consumer:
 *   - offset 0x140 on slave 0x50 is right for THIS binary -- the guest reads
 *     exactly that address on its own initiative;
 *   - the payload shape is right -- the guest reads back {00, 02, fd, ff},
 *     i.e. state byte at index 1 and a little-endian checksum at index 2;
 *   - the checksum kind is right -- 0xffff-(0x00+0x01)=0xfffe before the repair
 *     and 0xffff-(0x00+0x02)=0xfffd after, matching both logged values.
 * The repair fired at +0.032 s on load, before the guest booted, which is the
 * designed ordering. Guided Setup persistence therefore WORKS on this title.
 *
 * Note what it did NOT fix: with the marker repaired and ball accounting
 * reconciled, the START BUTTON lamp is still never driven. So the incomplete
 * marker was a real defect worth closing, but it is not the cause of the
 * blocked Start. See the GAME START note above. */
/* start_diag -- the guide's FIRST step once Start is blocked ("read the live
 * state, don't guess"). Derived 2026-09-23 from the extracted Pro root, every
 * method validated against a KNOWN committed value first.
 *
 * installed_balls_va 0x5da8a4 -- TWO independent accessors agree, and the
 * method reproduces two separate controls end to end:
 *   - The LE commits 0x5de94c and records that its two ball-count accessors sit
 *     at 0x321ef8 (24 insns) and 0x321ffc (30 insns), forming the anchor at
 *     +0x20 and +0x00 respectively. dxref on the LE returns exactly those two
 *     sites (0x321f18, 0x321ffc) -- the recorded provenance reproduces.
 *   - CONTROL 1 (cross-binary twin): twinning those two LE functions into
 *     BEATLES_DIAMOND/1.29.0 gives 0x1fb8c4 (24/24) and 0x1fb9c8 (30/30), and
 *     the same +0x20/+0x00 offsets land on 0x1fb8e4 and 0x1fb9c8 -- both
 *     forming Beatles' COMMITTED 0x540870. The resolver is therefore proven on
 *     a known answer before being pointed at this binary.
 *   - TARGET: the same two LE functions twin uniquely into this image at
 *     0x26e1cc (24 insns) and 0x26e2d0 (30 insns); +0x20 and +0x00 both form
 *     0x5da8a4. Two independent references agreeing is the confirmation
 *     tools/portgen/README.md asks for.
 *   - VALUE CHECK: the byte reads 6, in a file-backed writable segment. The
 *     controls read back correctly at the same time (LE 6, Beatles 4), so the
 *     reader is not fabricating. Six matches this machine's six-position trough
 *     (Trough 1..6) exactly.
 *
 * device_table_va 0x5f6b40 -- from find_ball_devices.py, whose structural
 * anchor (name "INVALID" sentinel at index 0, "TROUGH" at index 1, stride 0x28)
 * is exact rather than suggestive. CONTROL: run first against Beatles, where it
 * returns 0x559f8c with device_first=1/device_last=2 -- byte-for-byte that
 * title's committed values. On this binary it walks 4 devices:
 *     [0] INVALID (sentinel)  [1] TROUGH  [2] AUTO PLUNGER
 *     [3] CASTLE VUK          [4] SHIELD VUK
 * The LE walks 5, adding MULTIBALL LOCKUP -- the expected Pro/LE difference.
 *
 * WHAT THIS SETTLES: Gate A. 6 balls installed, and all six trough positions
 * rest closed (channel 8 byte 4 = 0xc0), so the trough alone accounts for the
 * whole complement and CASTLE VUK / SHIELD VUK correctly rest EMPTY. There is
 * no lock or vault owed a seeded ball here. An earlier note asserted this from
 * the trough size alone; it is now derived. Gate A is satisfied, so the blocked
 * Start below is NOT ball accounting.
 *
 * CONFIRMED LIVE 2026-09-23 -- find_ball_devices.py asks for exactly this check
 * ("device_first/device_last are not statically proven; boot with these values
 * and check the start diagnostic reconciles installed vs summed"). Booting this
 * profile and issuing `start-diagnostics` returns:
 *
 *   status VALID, profile_verified true, observed_device_count 4,
 *   ball_accounting: installed 6, summed 6, reconciled TRUE
 *     [1] TROUGH       count 6  state_flags 0x00  last_event 22
 *     [2] AUTO PLUNGER count 0  state_flags 0x10
 *     [3] CASTLE VUK   count 0  state_flags 0x10
 *     [4] SHIELD VUK   count 0  state_flags 0x10
 *
 * Every derived field is exercised by that one call: the table base resolves,
 * the stride/name/count offsets read real names and counts, device_first..last
 * walks the right range, and installed_balls_va agrees with the summed walk.
 * installed == summed with reconciled true is the guide's own definition of
 * ball accounting being settled.
 *
 * phase_mask_va 0x66590a -- DERIVED, on FOUR independent references across TWO
 * reference titles. It began as a lone unconfirmed candidate from Beatles
 * (0x1b298+0xf8 -> 0x1af10+0xf8), which was below the two-agreeing-refs bar and
 * so was NOT committed at the time. The DUNGEONS_AND_DRAGONS_LE/1.01.0 image
 * settled it: three separate D&D functions that each form its committed
 * 0x863cea twin uniquely into this binary and all three form the same value --
 *     D&D 0x50a79c +0x40 -> 0x35458c +0x40
 *     D&D 0x5254d8 +0x10 -> 0x3486d4 +0x10
 *     D&D 0x525cb0 +0x24 -> 0x348eac +0x24
 * -- agreeing with the independent Beatles candidate exactly. Note new-game.md
 * still lists the phase VALUE among its red herrings ("Don't chase the phase
 * value"); this field feeds the [game_phase] diagnostic line, it does not gate
 * anything.
 *
 * personality_bitmap_va 0x65b1f8 -- DERIVED as base+4.
 * DUNGEONS_AND_DRAGONS_LE/1.01.0 commits the only value of this field anywhere
 * in the tree (0x7f30e4) and its image is now available. The field is NOT
 * formed directly: a whole-image scan finds ZERO movw+movt or literal-pool
 * sites for 0x7f30e4, and the raw pointer appears nowhere. It is reached as a
 * structure base plus an offset -- the base 0x7f30e0 is formed 11 times, and
 * 0x7f30e0 + 4 reproduces D&D's committed value.
 *
 * The owning function twins cleanly and the twin is structurally identical, not
 * merely similar: D&D 0x2cb604 (71 insns) -> 0x2327bc here, with every anchor
 * at the same offset, in the same register, of the same kind, and the same body
 * length (ret at +0x118 in both):
 *     +0x0c  r8  movw+movt   D&D 0x7f30e0   PRO 0x65b1f4   <- the base, twice
 *     +0x2c      ldr-literal D&D 0x7f30e8   PRO 0x65b1fc   <- base+8, both
 *     +0x48  r3  movw+movt   D&D 0x609518   PRO 0x46f2c0
 *     +0x54  r9  movw+movt   D&D 0x7f30e0   PRO 0x65b1f4   <- the base again
 *     +0xa0  r12 movw+movt   D&D 0x72b7c4   PRO 0x5f14b4
 * Two independent sites inside the twin agree on the base, and the third
 * address confirms the same +8 layout offset-for-offset. Base 0x65b1f4 + 4 =
 * 0x65b1f8, which lands in a writable BSS segment exactly as D&D's does.
 *
 * HONEST LIMIT: unlike installed_balls_va, this rests on a SINGLE reference
 * title, because D&D is the only profile that commits the field. The base+4
 * rule reproduces D&D's own committed answer, which is the available control,
 * but there is no second title to cross-check it against.
 *
 * BOTH CONFIRMED LIVE 2026-09-23. Booting this profile and issuing
 * `start-diagnostics` now returns valid_fields ['phase','personality',
 * 'ball_accounting'] where it previously returned ball_accounting alone:
 *
 *   status VALID, profile_verified true
 *   phase_mask   16  (0x0010)   [and 0 once a game is in progress, so the
 *                                 cell tracks game state rather than sitting
 *                                 at a constant -- a further live check]
 *   personality  applied TRUE, words [0x6c9ac0, 0x776798]
 *   ball_accounting installed 6, summed 6, reconciled true
 *
 * The phase reading is the strongest independent check available for that
 * field: new-game.md documents mask 0x0010 as the NORMAL ATTRACT PHASE (it
 * quotes D&D's own value while warning not to chase it), and this binary reads
 * exactly 0x0010 in attract. A wrong VA would return arbitrary memory, not the
 * one documented value. personality applied=TRUE likewise answers the guide's
 * "personality not applied" red herring directly -- it rules it out, which was
 * impossible before this field existed. */
static const machine_start_diag_profile_t sword_of_rage_pro_1_19_0_start_diag = {
    .phase_mask_va = 0x66590aULL,
    .personality_bitmap_va = 0x65b1f8ULL,
    .installed_balls_va = 0x5da8a4ULL,
    .device_table_va = 0x5f6b40ULL,
    .device_stride = 0x28,
    .device_obj_off = 0x00,
    .device_count_off = 0x17,
    .device_name_off = 0x1c,
    .device_first = 1,
    .device_last = 4,
    .device_update_va = 0,
    .device_increment_va = 0,
    .device_decrement_va = 0,
    .device_tick_va = 0,
    .verified = 1,
};

static const machine_eeprom_marker_repair_t
sword_of_rage_pro_1_19_0_eeprom_marker_repairs[] = {
    {
        .tag = "guided_setup_done",
        .slave = 0x50,
        .offset = 0x0140,
        .payload_len = 2,
        .state_index = 1,
        .checksum_index = 2,
        .incomplete_state = 1,
        .complete_state = 2,
        .checksum_kind = MACHINE_EEPROM_MARKER_CHECKSUM16_LE_ONES_COMPLEMENT_BYTES,
    },
};

/* ===================== Offline release-readiness =====================
 * Gate: docs/platforms/spike/guides/offline-release-readiness.md.
 * Run 2026-09-23 against this exact image. NOT PASSED -- blocked, not failed.
 *
 * PASSED:
 *  - IC_ONLINE baseline retained: ic_online=1, "[ic] Insider Connected cloud
 *    enabled", 28 PASS / 1 FAIL.
 *  - IC left unset: runtime-options reports ic_online=0 and cabinet-local
 *    service stays up.
 *  - Factory invalid alone, from a CLEAN state directory: start succeeds and
 *    "[spike2-patches] factory config forced invalid ... (12 applied, 0 already
 *    applied)" appears.
 *  - Factory invalid again on that SAME existing state directory: identical
 *    result, so the run does not depend on deleting persistent state.
 *
 *  - QR disconnected alone: loads and logs "[spike2-uart] QR reader forced
 *    disconnected for SWORD_OF_RAGE_PRO/1.19.0". Resolved by declaring the
 *    reader as an OPTIONAL slot -- a Pro carries no reader from the factory but
 *    can take an official aftermarket kit, which is the "or an appropriate
 *    optional slot" case the gate names. See the optional-slot block above,
 *    including the wire A/B proving enumeration and disconnect both work.
 *    With the stock default (kit absent) the flag is a no-op on the wire.
 *  - Factory invalid + QR disconnected together, from a CLEAN state directory
 *    and again from that same EXISTING state: both markers appear in both runs,
 *    28 PASS / 1 FAIL each, no dependence on deleting persistent state.
 *
 * UPDATE 2026-09-23, after radium_text made the display readable:
 *
 *  - OFFLINE ATTRACT VARIANT: RESOLVED, and the answer is that there ISN'T one.
 *    Attract text was sampled 22 times in each of two runs, baseline versus
 *    factory-invalid, and reduced to unique lines: 27 lines each, and the two
 *    sets are IDENTICAL. Forcing factory config invalid does not change what
 *    this title renders in attract. That is a finding, not a gap -- the gate
 *    asks that the title still reach its intended attract, and it does.
 *
 *  - PLAYABLE FLOW UNDER THE OFFLINE GATES: PASSES. With BOTH
 *    factory_config_invalid=1 AND qr_reader_disconnected=1 active in the same
 *    run (markers "[spike2-patches] factory config forced invalid ... (14
 *    applied, 0 already applied)" and "[spike2-uart] QR reader forced
 *    disconnected"), the machine reaches attract and a game starts normally:
 *      START -> "CREDITS 2 1/4 / BALL 1 / PLAYER 1", a second START adds
 *      PLAYER 2, and node 8 fires 8-DR-1 ("node=8 cmd=0x40 ... 40 01"),
 *      the trough eject serving ball 1.
 *    Credits decrement 3 1/4 -> 2 1/4 -> 1 1/4 as expected. No nag blocks play.
 *
 * STILL OPEN, and each for a specific reason:
 *  - Service menu reporting factory configuration invalid. STILL OPEN, but the
 *    earlier note here was WRONG about why, and the correction matters because
 *    it said this needed hardware.
 *
 *    It does not. The service menu RENDERS FINE and can be captured: the
 *    playtest harness's `cap <index> <file.png>` writes the framebuffer, and
 *    the menu photographs cleanly at 1920x1080. What the menu does not do is
 *    publish radium SEMANTIC TEXT, which is why display-text returns an empty
 *    item list -- it draws its own bitmap UI instead. An empty display-text is
 *    therefore not evidence of a stalled or blocked screen, and must not be
 *    read as one.
 *
 *    Two things needed to get in, both recorded so they are not rediscovered:
 *      * A short pulse on SERVICE SELECT does nothing. A HELD press works --
 *        `sw C9 1; sleep 1; sw C9 0`. Pulses of 60-120 ms were ignored.
 *      * The top screen is an info page ("Press 'Select' to continue"); a
 *        second held Select enters the menu proper, which opens on SWITCH TEST
 *        with soft keys TEST / MAIN / NEXT / PREV / QUIT.
 *
 *    The top info screen independently CONFIRMS three committed values, read
 *    off the machine's own display rather than derived:
 *        000000-N1-000000000000   -> machine_configuration_code "N1"
 *        Nodebus: 1.33.0          -> node_firmware_version "1.33.0"
 *        Bridge:  0.05.0          -> netbridge_version "0.5.0"
 *    plus Game V1.19.0, CPU "Spike 2".
 *
 *    WHAT IS ACTUALLY LEFT, and the real obstacle. Stepping ONE menu item is
 *    not currently possible through this harness:
 *      * `pulse C9 250` and `pulse C9 600` never register at all -- a bare
 *        pulse does not service the runtime, so the guest never samples the
 *        switch.
 *      * `sw C9 1; sleep 0.3; sw C9 0` does not register either.
 *      * `sw C9 1; sleep 1; sw C9 0` DOES register -- and one second is long
 *        enough to AUTO-REPEAT, so a single "press" walks several items deep.
 *        That is why SWITCH TEST looked like the first entry when it is several
 *        presses in, and why BACK then exits straight to attract (back always
 *        exits the menu from anywhere; select re-enters).
 *    So the blocker is press granularity, not the soft-key mapping and not
 *    visibility. A sub-second serviced press is what is missing.
 *
 *    HOW A COMPARABLE TITLE CLEARED THE SAME GATE. BEATLES_DIAMOND/1.29.0's
 *    notes (docs/platforms/spike2/games/beatles/README.md) record the evidence
 *    standard, and it is pixel captures, not semantic text: "Semantic display
 *    capture is partial, so pixel captures are required for this overlay." Its
 *    retained offline evidence is offline-attract.png and offline-play.png from
 *    a combined factory-invalid / QR-disconnected / IC-offline run that "reached
 *    attract and game start". The equivalent captures for THIS title were taken
 *    2026-09-24 under all three flags together and show:
 *      offline-attract.png -- attract high-score rotation, credits and pricing,
 *        with NO Insider Connected login invitation and no not-registered or
 *        offline banner. That is the gate's "intentional offline variant that
 *        does not invite a player to log in".
 *      offline-play.png    -- BALL 1 / PLAYER 1 in play, credits decremented,
 *        players 2-4 offering PRESS START / INSERT COINS, again with no banner.
 *    For contrast the IC-ONLINE service-menu capture DOES carry the Insider
 *    Connected QR panel, so the offline suppression is visibly doing something
 *    rather than the panel being absent in both.
 *  - IC OFFLINE: RESOLVED. It could not previously be exercised because
 *    tools/playtest/kiki_playtest.py hardcoded `flags = FLAG_IC_ONLINE | ...`
 *    while kiki_runtime.c computes `runtime->flags = config->flags |
 *    environment_flags`, a strict OR -- so KIKI_RUNTIME_OPTIONS can set a bit
 *    but never clear one the caller set. That was a TOOLING limit, not a
 *    profile gap. The harness now takes --ic-offline.
 *
 * EACH CONDITION SEPARATELY -- the gate asks for "separately and together",
 * and all three were re-run alone against the current build on 2026-09-23:
 *   factory invalid alone  -> factory_config_invalid=1 qr=0 ic_online=1,
 *                             "factory config forced invalid ... (20 applied)"
 *   QR disconnected alone  -> factory=0 qr_reader_disconnected=1 ic_online=1,
 *                             "[spike2-uart] QR reader forced disconnected"
 *   IC offline alone       -> factory=0 qr=0 ic_online=0. Here the EVIDENCE IS
 *                             AN ABSENCE, and deliberately so: no "[ic] Insider
 *                             Connected cloud enabled" line and no local-IC
 *                             patch line, because forced-offline applies
 *                             neither. Cabinet-local services stay up.
 * All three booted clean.
 *
 * ALL THREE CONDITIONS TOGETHER -- THE GATE PASSES. 2026-09-23, one run with
 * factory_config_invalid=1, qr_reader_disconnected=1 AND ic_online=0:
 *     runtime-options: effective=0x0000000c ... ic_online=0
 *     [spike2-patches] factory config forced invalid ... (12 applied)
 *     [spike2-uart]    QR reader forced disconnected
 *   attract renders semantic text; a game starts (BALL 1, PLAYER 1 and 2,
 *   credits 3 1/4 -> 1 1/4); ball accounting VALID 6/6; no abort or assert.
 * That is the gate's requirement -- all three modelled independently, and the
 * title still reaches its intended offline attract and playable flow.
 *
 * THE applied_count RULE -- stated as a rule, because quoting a snapshot of it
 * has now been wrong twice. applied_count is NOT the factory-site count. It
 * aggregates every guarded site in the pass, and it MOVES with IC mode and with
 * the size of local_ic_word_patches:
 *
 *     applied_count = 12  +  (local_ic_word_patch_count in local-IC mode,
 *                             else 0)
 *
 * Measured on this binary: 12 with ic_online=0 (no local-IC line at all), and
 * 20 with ic_online=1 alongside "local IC presentation/cache policy applied ...
 * (8 guarded sites)" -- 20-12 = 8, the list size. Before the six image-cache
 * prewarm rows were added the same runs read 12 and 14, with a list size of 2.
 * An earlier note guessed radium_text explained a 12->14 change; it did not,
 * and a later note then quoted 14 as though it were fixed, which the prewarm
 * rows immediately invalidated. Read the rule, not a number.
 *    Guided Setup input delivery DID verify through
 *    tools/playtest/scenarios/stern_guided_setup.yaml: the runtime reached
 *    RUNNING and the harness resolved both controls through THIS profile's
 *    roles -- Service Minus -> C11, Service Select -> C9 -- and delivered both
 *    pulses. That scenario's own note applies: playback success does not prove
 *    the selection was accepted or persisted. ========================= */

/* The twin flail (node 9 motor-block selector 0) runs straight off gear motor
 * 041-5145-02, "Flail GEARMOTOR 24VDC, 500 RPM" (vendor listing for flail
 * motor assembly 511-1089-00). Its 1:1 timing belt (two 16-tooth pulleys,
 * Twin Flail Tower 500-1127-02, operations manual 500-55N1-01 p44) turns the
 * flail at the motor's speed, so a full-power turn is 60000 / 500 = 120 ms.
 * Scaled by power / 255, this matches the countdown the game sends with every
 * captured Home/Away/Go. The pinnode firmware stops the motor (status 0x0040)
 * when that many node-clock ticks pass without its watchdog opto closing
 * (docs/platforms/spike2/hardware/node-timebase.md for the clock), and the
 * game sets it to 31250 / power ms at either clock (Home 0x5a: 347 at 1000 Hz,
 * 444 at 1280 Hz; Go 0x28: 781 and 999). That is one turn at 120 * 255 /
 * power = 30600 / power ms, within 2 percent. The rated speed is unloaded.
 *
 * The flail is a spinner (spike2_uart.c): its flag (535-1899-00, manual p44)
 * has two tabs 180 degrees apart, read by FLAIL MOTOR OPTO 1 / 2 (9-SW-11 /
 * 9-SW-12) about 90 degrees apart (opto board drawing, p32). The game parks it
 * with Go 0x4b (opto 1) at boot and alternates Go 0x4b / 0x4c in play. The
 * angles are a declaration, not firmware data: opto 1 = OPEN (arms level,
 * position 25/75, the VLM rest bake), opto 2 = CLOSED (a quarter turn on,
 * 0/50, a mace hanging in the ramp lane; owner's choice, 2026-11-27). Each
 * opto reads closed within 4 units (14 degrees) of a tab centre. */
static const machine_motor_block_pacing_t sword_of_rage_pro_1_19_0_motor_block_pacing[] = {
    {9, 0, 120, 2, {11, 12}, {25, 0}, 2, 4},
};

/* Exact queue allocation/insert/remove/worker proof: STARTUP_READINESS.md. */
static const machine_event_queue_profile_t sword_of_rage_pro_1_19_0_event_queue = {
    .queue_state_va = 0x664d48ULL,
    .queue_state_size = 0xd8, /* Minimum span through the free pointer. */
    .head_ptr_off = 0x0,
    .current_ptr_off = 0x4,
    .tail_ptr_off = 0xd0,
    .free_ptr_off = 0xd4,
    .entry_size = 0xf0,
    .entry_id_off = 0x0,
    .entry_flags_off = 0x2,
    .entry_previous_off = 0x80,
    .entry_next_off = 0x84,
    .entry_ticks_off = 0x88,
    .verified = 0x1,
};

/* Exact-image static startup witnesses; qualification is recorded in STARTUP_READINESS.md.
 * See STARTUP_READINESS.md. Completion requires witnessed normal return. */
static const machine_startup_profile_t sword_of_rage_pro_1_19_0_startup = {
    .game_sha256 = "550fb064f88e5c30190b6f07d5f6dba1e1d6b441a592c51c1e06198152290c83",
    .initialization_entry_va = 0x2322fcULL,
    .initialization_entry_instruction = 0xe92d4070u,
    .node_initialization_entry_va = 0x234be8ULL,
    .node_initialization_entry_instruction = 0xe92d43f0u,
    .root_entry_va = 0x26e614ULL,
    .root_entry_instruction = 0xe92d4ff0u,
    .root_return_va = 0x26e84cULL,
    .root_return_instruction = 0xe8bd8ff0u,
    .root_continuation_va = 0x344724ULL,
    .root_continuation_instruction = 0xe8bd8010u,
    .root_return_sp_adjust = -36,
    .root_return_saved_lr_off = 32,
    .node_flags_va = 0x65b290ULL,
    .node_state_va = 0x65b374ULL,
    .boot_complete_va = 0x65b1e4ULL,
    .factory_bitmap_pointer_va = 0x65b1f8ULL,
    .bitmap_size = 9,
    .verified = 1,
};

const machine_profile_t sword_of_rage_pro_1_19_0_profile = {
    .profile_id = "SWORD_OF_RAGE_PRO/1.19.0",
    .startup = &sword_of_rage_pro_1_19_0_startup,
    .event_queue = &sword_of_rage_pro_1_19_0_event_queue,
    .game_id = "SWORD_OF_RAGE_PRO",
    .game_version = "1.19.0",
    .platform = "spike2",
    .guest_abi = "armhf",
    .display_title = "SWORD_OF_RAGE_PRO 1.19.0",
    .game_dir_name = "sword_of_rage_pro",
    .stern_model_code = "N1",        /* Pro manual SKU table: 500-55N1-01 */
    .stern_game_number = "500-55N1-01",
    /* CONFIRMED from the game's own identity broadcast, 2026-09-23. new-game.md
     * names that broadcast the dependable source: the game emits
     * machine_configuration_number=<serial>-<CODE>-<mac> in its IC requests,
     * and the middle token is the code. Every run of this image in this session
     * -- about 35 of them, across factory-valid and factory-invalid, IC online
     * and offline, QR connected and disconnected -- emitted
     *     machine_configuration_number=000000-N1-000000000000
     * with no variation. It also agrees with the Pro manual's SKU table
     * (500-55N1-01), so broadcast and manual corroborate each other.
     *
     * ONE CAVEAT KEPT: every observation is at the FACTORY-BLANK serial
     * (000000). new-game.md warns to prefer the registered-serial broadcast
     * because the two can differ on some titles. No registered serial
     * was available here. The agreement with the manual SKU is what makes N1
     * safe to treat as settled rather than provisional. */
    .machine_configuration_code = "N1",
    .netbridge_version = "0.5.0",
    .node_firmware_version = "1.33.0",
    /* Inventory stays unset: switches/drivers/lamps and their counts are
     * derived from THIS binary with build_inventory.py and must clear the
     * physical-address validation gate in tools/profilegen/README.md before
     * promotion. switch_anchors, nodebus, start_diag and the rest also remain
     * zero-initialized by omission -- populate them one increment at a time,
     * each proven before its flag is set. */
    .switches = sword_of_rage_pro_1_19_0_switches,
    .switch_count = sizeof(sword_of_rage_pro_1_19_0_switches) /
                    sizeof(sword_of_rage_pro_1_19_0_switches[0]),
    .rest_closed_switch_ids = sword_of_rage_pro_1_19_0_rest_closed_switch_ids,
    .game_held_driver_addresses = sword_of_rage_pro_1_19_0_game_held_driver_addresses,
    .drivers = sword_of_rage_pro_1_19_0_drivers,
    .driver_count = sizeof(sword_of_rage_pro_1_19_0_drivers) /
                    sizeof(sword_of_rage_pro_1_19_0_drivers[0]),
    /* drivers.motor_position_feedback: DOES NOT APPLY to this title. Marker
     * discharged 2026-09-23 by recording the reason, which game_profile.h
     * allows. The flail IS a position-controlled mech -- that was never in
     * doubt -- but it is not the KIND of mech this subsystem models, and the
     * distinction is the whole point.
     *
     * machine_motor_position_feedback_t models a CAM-SWITCH motor: a DC motor
     * the CPU pulses through a DRIVER, whose position the host infers from cam
     * switches. Its consumer says so -- spike2_input.c "Cam-switch motors
     * (machine_motor_position_feedback_t)". VENOM_LE/1.07.0, the reference, is
     * exactly that: its Transform Mech is {"22","9-DR-0","Left Mech Motor"},
     * a DC motor on driver 9-DR-0 with cam switches 84/85/87.
     *
     * The twin flail is NOT driven that way. The CPU never toggles its H-bridge
     * halves (9-LP-3 / 9-LP-4, "FLAIL MOTOR A0/A1", node 9 CN14 pins 6/5, part
     * 520-5338-00 Dual Motor Driver). It commands the mech through the NODE-BUS
     * MOTOR BLOCK and the node board runs the H-bridge locally:
     *     0x51 Configure  0x52 Status  0x53 Home
     *     0x54 Away       0x55 Go      0x56 Stop      -> node 9, motor 0
     * SWORD_OF_RAGE_LE/1.19.0 verified all six ON THE WIRE, spike2_uart.h
     * carries the frames, and spike2_uart.c's spike2_decode_motor_command()
     * decodes, replies to and ACTUATES them. The modelled position already
     * publishes through the 9-MTR-A row in drivers[] above. The mech is
     * modelled -- through the correct subsystem, not this one.
     *
     * Note 0x53 Home and 0x54 Away are the two named ends, matching this
     * image's own AD_FLAIL_POWER_AWAY / AD_FLAIL_POWER_AT_FLIPPERS adjustments.
     *
     * TWO WRONG TURNS, recorded so they are not repeated:
     *  - The apparent structural parallel to VENOM (both "slot 9, index 0") is
     *    COINCIDENTAL NUMBERING. Venom's 0 is a driver index on 9-DR-0; the
     *    flail's 0 is the motor index inside the node motor block on 9-MTR-A.
     *    Same digits, different address spaces.
     *  - The firmware strings "Flail motor position out of range" / "position
     *    switch" / "target switch", and the POWER_AT_FLIPPERS / POWER_AWAY /
     *    POWER_SEEK adjustments, prove only that the mech is POSITION-
     *    CONTROLLED. They say nothing about which side drives it, and
     *    position-controlled was never the question. Do not re-open this on
     *    that evidence.
     *
     * The flail hardware is identical on SWORD_OF_RAGE_LE/1.19.0 -- same five
     * switches, addresses, manual ids, 9-MTR-A driver and A0/A1 pair -- so the
     * same discharge applies there, where the wire evidence was gathered. */
    .motor_position_feedback = NULL,
    .motor_position_feedback_count = 0,
    .lamps = sword_of_rage_pro_1_19_0_lamps,
    .lamp_count = sizeof(sword_of_rage_pro_1_19_0_lamps) /
                  sizeof(sword_of_rage_pro_1_19_0_lamps[0]),
    .switch_anchors = &sword_of_rage_pro_1_19_0_switch_anchors,
    .switch_anchors_verified = 1,
    .frame_timer = &sword_of_rage_pro_1_19_0_frame_timer,
    .radium_text = &sword_of_rage_pro_1_19_0_radium_text,
    .nodebus = &sword_of_rage_pro_1_19_0_nodebus,
    .patches = &sword_of_rage_pro_1_19_0_patch_profile,
    .eeprom_marker_repairs = sword_of_rage_pro_1_19_0_eeprom_marker_repairs,
    .eeprom_marker_repair_count =
        sizeof(sword_of_rage_pro_1_19_0_eeprom_marker_repairs) /
        sizeof(sword_of_rage_pro_1_19_0_eeprom_marker_repairs[0]),
    .start_diag = &sword_of_rage_pro_1_19_0_start_diag,
    /* TODO(PROPAGATE nodebus.motor_block_switch_targets): added 2026-09-28
     * (30e13e07); derived for BATMAN_66/1.14.0; derive here when this binary
     * is next open (a motor-block Configure naming 0x40|switch home/away
     * bytes, visible with KIKI_TRACE_MOTOR=1, means 1). */
    .motor_block_switch_targets = 0,
    .motor_block_pacing = sword_of_rage_pro_1_19_0_motor_block_pacing,
    .motor_block_pacing_count = sizeof(sword_of_rage_pro_1_19_0_motor_block_pacing) /
                                sizeof(sword_of_rage_pro_1_19_0_motor_block_pacing[0]),
};
