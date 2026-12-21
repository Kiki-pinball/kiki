/* TODO(PROPAGATE patches.image_cache_prewarm): added 2026-09-21 (ic-image-prewarm);
 * derived for DEADPOOL_LE/1.16.0; derive and qualify native background load
 * and idle retention here when this binary is next open. Disabled here. */

#include "games/spike2/MUNSTERS_LE/1.27.0/machine_profile.h"

/* The Munsters LE (munsters_le) 1.27.0 — Spike-2 bring-up. armhf ELF32 EXEC, base 0x8000;
 * code VA = fileoff + 0x8000, RW VA = fileoff + 0x10000.
 *
 * Identity is static here, not bootstrapped: the service manual's page footer reads
 * "THE MUNSTERS LE / PREMIUM MANUAL 500-55L2-01" and its PDF title is "L2 Operation and
 * Parts Manual", so the configuration/model code is L2 and the SKU is 500-55L2-01.
 * Reconfirm against the machine_configuration_number=<serial>-<CODE>-<mac> boot broadcast.
 *
 * 2018/2019 title — the OLDEST Spike-2 game in the manifest (Elvira3 1.13.0 = 2021 was
 * previously the oldest), so it sits outside the generation the bring-up playbook was
 * derived from. Two generation facts already established from the image:
 *   - node firmware is 1.19.0, not the 1.33.0 family every other Spike-2 profile carries;
 *   - the manual's node-board table (S3.1) lists nodes 0, 1, 8 (+8a/8b/8c) and 9 (+9a/9b)
 *     only: no node 4 QR reader (predates Insider Connected) and no node 10 SPI servo.
 * Both are carried by the nodebus sub-profile below, and both are confirmed at runtime:
 * the game boots through node commissioning to Guided Setup.
 *
 * Sub-profiles land per increment and stay NULL / *_verified = 0 until derived, so the
 * resolver always uses addresses from this ARMHF image.
 *
 * DERIVATION NOTE — why this profile is not a straight byte-twin port. The cross-game
 * whole-body twin (tools/portgen/twincheck.py) works for part of this binary and fails
 * for the rest: the factory-key query and the SD repair sequence twin at 20/20 and 7/7
 * against Deadpool LE 1.16.0, while the switch trio and the node classifier find NO twin
 * in either Deadpool or Godzilla LE 1.14.0. The failures are register-allocation
 * differences, not missing code -- the SD boot gate below is instruction-for-instruction
 * identical to Deadpool's apart from an r6/r7 swap, which is enough to break a masked
 * byte stream. So anchors here are derived by whichever method applies, and each records
 * how it was confirmed. Controls run before trusting any of it: the known Godzilla ->
 * Deadpool twin reproduces 14/14, and a Munsters self-twin resolves to itself. */

/* switch_anchors is deliberately ABSENT, and cannot be expressed for this title.
 *
 * Every other Spike-2 game reaches switch state through two fixed globals, which is what
 * machine_switch_anchors_t encodes: *(switch_count_ptr_va) is the count and
 * *(switch_array_ptr_va) is the array base. This 2019 SDK does it differently.
 * read_switch_state is at 0x334868 and reads:
 *
 *     obj = <method 0x1710b4>(static singleton 0x574b30)   // lookup keyed by *(0x52c788)
 *     count = obj[0x7c];  array = obj[0x78]
 *     state = array[index * 0x20 + 0x18]
 *
 * The singleton at 0x574b30 is a function-local static (guard 0x574d38, constructor
 * 0x17279c, __aeabi_atexit-registered), but 0x1710b4 does not return it -- it returns the
 * result of a runtime container lookup on it, so the object holding the array and count
 * has no statically known address. There is no flat VA that names either field, and the
 * struct has no object-pointer + field-offset form. Populating it with anything would be
 * a guess, so it stays fail-closed per "populated-but-wrong is what crashes".
 *
 * Switch input: what is measured, and what is still unknown.
 *
 * An earlier version of this comment claimed switch_anchors was why input fails. That was
 * WRONG and is retracted. Spike-2 switch state reaches the guest through
 * spike2_input_fill_node() via runtime_fill_inputs(), which does not depend on these
 * anchors; the translate_switch hook only installs when tracing or channel aliases are
 * configured. A Godzilla A/B that appeared to prove otherwise was a false positive.
 *
 * VERIFIED WORKING -- nodes 1, 8 and 9. A KIKI_ARM32_UART_TRACE run shows the guest
 * issuing switch scans (cmd 0x11) to 0x81/0x88/0x89 continuously, and holding a switch
 * flips exactly the right bit in the bytes it reads back, active-low:
 *     8-SW-24 Right Flipper -> byte 3 bit 0 (7f -> 7e)
 *     8-SW-25 Left Flipper  -> byte 3 bit 1 (7f -> 7d)
 *     1-SW-11 Start         -> byte 1 bit 3 (ff -> f7)
 * Independent confirmation that the manual-derived channel/bit values below are correct
 * on the wire.
 *
 * Node 0 (coin-door service/DIP/volume) is NOT on the node bus. Per
 * docs/platforms/spike/protocol.md it is local CPU-SPI on /dev/spidev1.0, whose
 * poll thread copies 8 RX bytes into a channel-0 wire buffer; switch bit K lives at
 * rx[K>>3] bit K&7, active-low. For this title:
 *     cpu_spi_switch_poll_thread   0x4353c4   (Godzilla 0x5b29a0; prologue identical)
 *     channel-0 switch buffer      0x640510   (Godzilla 0x84dec8)
 *     /dev/spidev1.0 string        0x4d7e58
 * The buffer was confirmed by the volume-encoder quadrature decoder at 0x435324 reading
 * rx[2] bits 2 and 3 -- exactly where 0-SW-18/19 land under that rule, which also
 * cross-checks the node-0 rows below. The SPI_IOC_MESSAGE setup is instruction-identical
 * to Godzilla's, including the 8-byte transfer length the runtime requires.
 *
 * INPUT IS PROVEN WORKING END TO END -- do not debug it further. The game's OWN logical
 * switch state tracks every injected press. Measured at each layer:
 *   SPI wire buffer 0x640510            tracks a node-0 press bit-exactly
 *   node-bus scan bytes the guest reads  track node 1/8/9 presses bit-exactly
 *   translate's cached image  obj+0x241  tracks the change
 *   per-switch registration gate obj+idx*8+4  non-zero for every real switch
 *   GAME LOGICAL STATE  obj+0x200+idx    0 -> 1 -> 0 exactly on press/release
 *                                        (Left Flipper 8-SW-25, Service Select 0-SW-8)
 * Guest trace over 80 s: translate 0x14c464 = 21848 hits for channels 0,1,8,9;
 * dispatch 0x14a16c increments on exactly our press and release edges;
 * read_switch_state 0x334868 = ZERO hits, i.e. dead on this title's live path -- which is
 * also why switch_anchors turned out to be irrelevant here.
 *
 * WHAT REMAINS is a game UI problem, not an input problem: Guided Setup does not act on
 * correct switch state. The consumer chain is now mapped end to end and the break is
 * measured to a single step. Menu navigation works like this:
 *
 *   MenuPageGuidedSetup::virtual_44  0x287fc0  draw. Delegates to the interactive handler
 *       FUN_003a252c only when DAT_005255cc != 0 or the readiness gate 0x14cc4c passes,
 *       and when *(uint8*)(0x5b9130 + 5) == 0. ALL THREE MEASURED PASSING.
 *   FUN_003a252c                     0x3a252c  renders rows, marking the highlighted one
 *       by comparing the loop counter against the selected index at menu_page + 0x30.
 *   FUN_00294b2c(page, delta)        0x294b2c  the ONLY writer of that index: computes
 *       (index + delta + count) % count, skipping disabled rows, then sets +0x34 dirty.
 *   page command queue               page+0x48..+0x58, drained by the switch at 0x294d70
 *       inside the page pump FUN_00295000. Vocabulary: 0=Back 1=Up 2=Down 3=Enter,
 *       i.e. exactly the four coin-door service buttons C12/C11/C10/C9.
 *   MenuPageGuidedSetup::virtual_56  0x2883fc  vtable slot +0x3c (r2 numbers virtual_N as
 *       byte offset N+4). Maps a 4-bit button mask onto FUN_00296108(page, 0..3), which
 *       enqueues. Many pages implement virtual_56 the same way.
 *
 * Guest trace at Guided Setup, with the draw as a live control (gs_draw 2899 -> 3052 while
 * pressing): virtual_56 = ZERO hits, FUN_00294b2c = ZERO hits. Nothing is ever enqueued,
 * so the highlight cannot move. Note FUN_00295000's uVar2 is NOT a button mask -- it is
 * MenuSystem::virtual_16 (0x1225f8), "is this page current", measured constantly 1.
 *
 * Upstream of that, the edge producer is FUN_0014a988, the scan gated on
 * DAT_005b7e58 && DAT_006030d8 (both measured non-zero). Per entry of the table at
 * &DAT_005b71ec it proceeds only when the entry's registration byte at +0x27 is set, then
 * sets a pending-event flag at (&DAT_005b7dd8)[channel] + 0xc1 + index (0x14ab18 stores 1;
 * FUN_0014c6b4 clears it on consumption). MEASURED over 80 s with presses:
 *     FUN_0014a988 entry        41454 hits   -- the scan runs constantly
 *     0x14aae4 (past the +0x27 gate)  ZERO   -- no entry is registered
 *     0x14ab18 (sets the flag)        ZERO
 *     (&DAT_005b7dd8)[0] + 0xc1 + 8   never sets, while obj+0x200+8 flips 0->1->0
 * ROOT CAUSE, VERIFIED END TO END. Guided Setup is navigated by the four coin-door
 * service buttons, and every press is inhibited by a global flag bit:
 *
 *   FUN_001c0fb4(id)  0x1c0fb4  tests bit id of *(0x5b9e48); 0x1c0f1c sets, 0x1c0ed4
 *                               clears, 0x1c0f64 set/clears. 78 call sites use it as a
 *                               general "is inhibit flag N set" query.
 *   FUN_0016d314(ctx, bit, x)   the service-button API, bit = 1/2/4/8. Its FIRST act is
 *                               "if (FUN_001c0fb4(3)) return;", so flag 3 gates all four
 *                               buttons before any state is touched.
 *   four button counters        Down 0x5b87e0  Up 0x5b87f4  Back 0x5b880c  Enter 0x5b8820
 *                               (count at +0, enable at +0xc; FUN_0016d2c0 clears all).
 *   menu tick FUN_00122d64      drains those counters and calls FUN_00122cd8(menu, bit)
 *                               -> FUN_002961b8 -> page->vtable[+0x3c](page, mask).
 *   virtual_56(page, mask)      0x2883fc here, base impl FUN_0027f134; maps bits 0..3 onto
 *                               FUN_00296108(page, 0..3), which pushes onto the page's
 *                               command deque at page+0x40..0x60.
 *   pump FUN_00295000           drains it at 0x294d70: 0=Back 1=Up 2=Down 3=Enter, with
 *                               1 and 2 calling FUN_00294b2c(page, -1/+1).
 *   FUN_00294b2c                the only writer of the selected index at page+0x30, which
 *                               FUN_003a252c reads to mark the highlighted row.
 *
 * MEASURED, with gs_draw as a live control proving the menu was running:
 *     btn_api  0x16d314  1, 2, 3, 4  -- exactly the C9 press/release, C10 press/release
 *     a_pass   0x16d334  ZERO        -- never gets past the FUN_001c0fb4(3) gate
 *     menu_btn, gs_buttons, nav_move ZERO
 *     probe inhibit_flags_b0 = 0x0c  -- bits 2 AND 3 set
 * So the switch layer, the node/SPI plumbing and the whole menu chain are all healthy;
 * one flag bit locks the machine out of its own service buttons.
 *
 * WHERE FLAG 3 COMES FROM. It is set only in FUN_000f6578 (<- FUN_00290470) and
 * FUN_002a4e80 (<- FUN_002a5278), both behind validation comparisons -- a checksum
 * (FUN_003719fc(buf, 0x5e) tested as local_92 != (ushort)~crc) and a strcmp. NOTHING
 * clears it: there is no caller of FUN_001c0ed4(3) or FUN_001c0f64(3, ...) anywhere in
 * the image, so once set it is permanent for the session. FUN_000f6578 also sets and
 * tests flag 2, which matches the observed 0x0c.
 *
 * RESOLVED. Traced with only the flag API armed, so all four flag operations survived the
 * ring: flag 3 is set from lr=0xf6698, i.e. the bl at 0xf6694 inside FUN_000f6578, and
 * flag 2 from 0xf6650. Nothing sets flag 3 from FUN_002a4e80 in a normal run. The guard
 * is that FUN_000f59f0 reads a 0x34-byte identity record from I2C slave 0x50 and
 * CRC-checks it; its read-failure path was traced running, so with no provisioned
 * identity EEPROM it returns 0 and the flag is armed. The SAME failure block also
 * requests display scene 8, the validation-error screen, which tears down the attract
 * scene and leaves the machine blank -- the dead controls and the black screen were one
 * bug. Fixed by the identity_validation_force_ok / _2 word patches (see the patch table),
 * which send each validation route to the function's own success path instead.
 *
 * WHY THE PATCH, AND NOT A SEEDED EEPROM. Checked to a conclusion, not assumed. The
 * runtime already emulates this: spike2_i2c serves /dev/i2c-1, slave 0x50 is a configured
 * EEPROM, and KIKI_ARM32_FS_TRACE shows the guest opening the device and the runtime
 * routing it, so neither a missing device nor a wrong device name is involved. Godzilla LE
 * 1.14.0 was then compared directly and is genuinely unaffected -- MEASURED, by running it
 * and moving its menu with C10 (highlight 510 -> 496 -> 473 -> 447, zero-drift control).
 * Yet Godzilla has the same descriptor table at 0x6a7590, the same flag API (0x4baff0 /
 * 0x4baf58), the same identity-validation-sets-flag-3 code at 0x4ba8d4..0x4ba8f8 with the
 * same 0x3a8/0x3c/0x32 constants, an identically-shaped runtime-written eeprom_50.bin, and
 * a button gate at 0x4d8b4c that is instruction-identical to ours at 0x16d31c. The single
 * divergence is the read: both call the same shaped i2c read (slave 0x50, length 0x34) in
 * the same validator, but Godzilla's succeeds and ours fails, and the two readers are not
 * twins (ours 0x4322ac/0x432084 with an 18-insn validator; Godzilla's 0x5af7ec with a
 * 34-insn validator taking an extra argument). So Godzilla's flag-3 setter never fires
 * because its identity read succeeds -- everything downstream of that read is identical.
 * Seeding a runtime-wide EEPROM fixture would therefore not be fixing what differs.
 *
 * ALSO RULED OUT -- the coin door. On real hardware the door must be open to use the
 * service buttons, and the manual notes the Cabinet Node must be present with CN10/CN12
 * connected. Neither governs this build: with the patch disabled and C24 (DC Sense) driven
 * to each state, btn_api still fired on every press while a_pass and nav_move stayed 0 in
 * all three conditions. The interlock is not wired to this inhibit.
 *
 * VERIFIED AFTER THE PATCH -- the whole chain runs on every press, and the highlight
 * moves on screen (zero-drift control region, rows 294 -> 378 -> 460 -> 543 -> 621 on
 * four Plus taps, back to 460 on two Minus taps):
 *     btn_api 0->1->2   a_pass 0->1->2   menu_btn 0->2->4   gs_buttons 0->2->4
 *     nav_move 0->2->4  (nav_move is the sole writer of the selected index)
 *
 * Retracted, do not re-derive from: switch_anchors being required for delivery; a
 * per-CHANNEL dispatch gate; the 0x5b9135 menu gate; and DAT_006030d8 being clear. All
 * were measured wrong. Probe before concluding. */

/* Node topology {0, 1, 8, 9} -- NOT the {0,1,4,8,9,10} Spike-2 baseline. The service
 * manual's node-board table (S3.1) lists only CPU node 0, Cabinet node 1, and the two
 * playfield 48V core-driver nodes 8 and 9 (with passive sub-boards 8a/8b/8c and 9a/9b,
 * which are not separately addressed slots). There is no node 4 QR reader -- this title
 * predates Insider Connected -- and no node 10 SPI servo. The running game agrees: its
 * boot screen reports "LOCATING NODE BOARDS 1 8 9", i.e. exactly this set minus the CPU.
 * Every chip_id below is present in this binary's own lpc_chip_vtable. */
static const machine_nodebus_slot_t munsters_le_1_27_0_nodebus_slots[] = {
    {0, 0x00140040u, NODEBUS_SLOT_ROLE_CPU_BRIDGE},
    {1, 0x042D502Bu, NODEBUS_SLOT_ROLE_PINNODE},
    {8, 0x042D502Bu, NODEBUS_SLOT_ROLE_PINNODE},
    {9, 0x042D502Bu, NODEBUS_SLOT_ROLE_PINNODE},
};

/* Nodebus. lpc_chip_vtable 0x4d6708, located by matching Deadpool's chip-id column:
 * 27 of its 28 records match value-for-value, and the key2 column agrees over the same
 * run. The table is genuinely SHORTER here -- Deadpool's record 27 (chip 0x411fd210,
 * key2 7) is absent, and Munsters' record 27 is already the .rodata string data that
 * follows Deadpool's record 28. So count is 27, not the 28 every other Spike-2 profile
 * carries; a newer chip type this 2019 title's firmware does not know.
 *
 * firmware_v encodes the loaded node firmware family 1.19.0 (v2 = 19 = 0x13), where
 * every other committed Spike-2 profile is 1.33.0 / 0x21. With firmware_v matching the
 * loaded records the default-version echo should classify nodes Ok on its own; this
 * family is untested, so treat a persisting node error as the first thing to re-check.
 *
 * node_status_ok_patch_va 0x149b14 is the `mov r3,#7` (0xe3a03007) of the classifier's
 * version-mismatch branch -- unique in this binary, guarded by a version-byte compare
 * (ldrb [sl,#0x1c] vs the expected byte) and surrounded by sibling writes of other status
 * values to the same [sl,#0x18] node-status field. The shim rewrites the low byte 0x07 ->
 * 0x02 so present nodes classify Ok instead of version-mismatch looping.
 *
 * The version-walk anchors (node_record_base_va / firmware_list_head_va /
 * node_send_counter_va) and slot_serials are movw/movt xref-invisible and SIGSEGV if
 * wrong, so they stay 0 / fail-closed unless a run proves the default path insufficient. */
/* TODO(PROPAGATE nodebus.factory_blocks): added 2026-09-01 (d3ed5606);
   derived for KING_KONG_LE/0.97.0; derive here when this binary is next open. */
/* TODO(PROPAGATE nodebus.lighting_applications): added 2026-10-13 (lighting-completeness);
   derived for DEADPOOL_LE/1.16.0 and four installed peer images; qualify
   exact applications and slot compatibility when this binary is next open. */
static const machine_nodebus_profile_t munsters_le_1_27_0_nodebus = {
    .node_status_ok_patch_va     = 0x149b14ULL,
    .lpc_chip_vtable_va          = 0x4d6708ULL,
    .lpc_chip_vtable_count       = 27,
    .lpc_chip_vtable_stride      = 0x1cULL,
    .lpc_chip_vtable_chip_id_off = 0x00ULL,
    .lpc_chip_vtable_key2_off    = 0x08ULL,
    .firmware_v1 = 0x01,
    .firmware_v2 = 0x13, /* 19 -> 1.19.0 */
    .firmware_v3 = 0x00,
    .firmware_v0 = 0x00,
    .populated_slots = munsters_le_1_27_0_nodebus_slots,
    .populated_slot_count = sizeof(munsters_le_1_27_0_nodebus_slots) /
                            sizeof(munsters_le_1_27_0_nodebus_slots[0]),
    .runtime_offsets_verified = 0,
};

/* Factory-Key DRM bypass. The factory-key query is the EEPROM-config reader
 * (slave 0x50, offset 0x40, length 0xc0) at 0x1d2f90 -- Deadpool's sub_2b1aa8 twin,
 * agreed on independently by twincheck find (20/20) and by scanning for the
 * mov r0,#0x50 / mov r1,#0x40 / mov r3,#0xc0 argument shape, whose four in-function
 * sites carry the same +0xc8/+0x60/+0x64 deltas in both binaries. Each BL caller is
 * patched -> mov r0,#1; bl_expected is the exact live BL word, so the applier
 * fail-closes on any mismatch. Munsters has SIX call sites where Deadpool, D&D and
 * King Kong each have five. */
static const machine_bl_patch_t munsters_le_1_27_0_factory_config_bl_sites[] = {
    {"factory_key_gate_1", 0x1226c4ULL, 0xeb02c231u},
    {"factory_key_gate_2", 0x1549c0ULL, 0xeb01f972u},
    {"factory_key_gate_3", 0x27e580ULL, 0xebfd5282u},
    {"factory_key_gate_4", 0x2a4ed8ULL, 0xebfcb82cu},
    {"factory_key_gate_5", 0x3a71c4ULL, 0xebf8af71u},
    {"factory_key_gate_6", 0x3a7b00ULL, 0xebf8ad22u},
};

/* SD-validation bypass. The error latch is the `ldrb r0,[r0,#5]; bx lr` accessor at
 * 0x18657c. Four accessors share that shape, so it is pinned by call-graph position as
 * the playbook requires, not by bytes: only 0x18657c has BL callers (three, exactly as
 * in Deadpool, where the three decoys likewise have none), and its caller at 0x287ff4
 * is the boot gate -- instruction-for-instruction identical to Deadpool's known gate at
 * 0x33bb70 down to the surrounding movt/ldr/cmp/beq, differing only by an r6/r7 swap.
 * The repair sequence at 0x186f70 and the game-start setter at 0x187640 sit at the same
 * offsets from the latch as Deadpool's (+0x9f4, +0x10c4 vs +0x10c0) and match their
 * twins instruction-for-instruction.
 *
 * Readers clear the BOOT loop only; the setter clears the lower validator object's
 * byte[5] on the game-start path. Both halves ship together -- see the playbook's
 * "reader vs setter" trap. */
static const machine_word_patch_t munsters_le_1_27_0_runtime_word_patches[] = {
    {"game_sd_validation_error_latch",    0x18657cULL, 0xe5d00005u, 0xe3a00000u},
    {"game_sd_validation_sequence_ret1",  0x186f70ULL, 0xe92d4010u, 0xe3a00001u},
    {"game_sd_validation_sequence_bx_lr", 0x186f74ULL, 0xe1a04000u, 0xe12fff1eu},
    {"game_sd_validation_error_setter",   0x187640ULL, 0xe3a03001u, 0xe3a03000u},
    /* Do not arm inhibit flag 3, which locks out all four coin-door service buttons.
     *
     * FUN_0016d314, the service-button API, opens with "if (FUN_001c0fb4(3)) return;",
     * so flag 3 gates Back/Minus/Plus/Select before any state is touched. Traced: the
     * button API is entered on every press/release edge, and never gets past that test.
     *
     * The flag is armed here, in FUN_000f6578, when the machine identity record does not
     * validate. FUN_000f59f0 reads 0x34 bytes from I2C slave 0x50 and CRC-checks them;
     * with no provisioned identity EEPROM the read fails (traced: its failure path runs),
     * it returns 0. The failure block that follows does TWO things, and both are fatal:
     * it arms inhibit flag 3 (locking the machine out of its own service menu, because
     * nothing in the image ever clears flag 3), and at 0xf6618 it requests display scene 8
     * -- the validation-error screen. Scene 8 is a normal scene switch, so activating it
     * tears down the attract scene and destroys the attract driver task with it. The
     * machine then sits in scene 8 forever with no attract and nothing drawn: the black
     * screen after Guided Setup is completed. Pressing a service button is the only exit,
     * which is exactly why walking the setup menu and saving appears to "work".
     *
     * FUN_000f6578 validates twice, at 0xf65cc and again at 0xf6674, and both failure
     * paths converge on the same flag-3 and scene-8 code. Patching a single bl inside the
     * second path therefore silenced one flag while leaving the scene request -- and the
     * black screen -- untouched.
     *
     * Force the FIRST validation onto its success path instead: at 0xf65d4 the
     * "beq <fail>" becomes an unconditional branch to 0xf6648, the ordinary OK path, which
     * arms flag 2 and returns. That is precisely what a machine holding a valid identity
     * record does, and it makes the whole failure block -- flag 3, the scene-8 request, and
     * the second validation attempt -- unreachable, so it replaces the narrower bl patch.
     *
     * Same class as the game_sd_validation_* patches above: an emulator with no provisioned
     * identity EEPROM cannot satisfy the check. The RIGHT long-term fix is still to supply a
     * valid identity record so FUN_000f59f0 succeeds honestly, but that record is 0x34 bytes
     * of dword-obfuscated data (FUN_0044a540 per dword, keyed from FUN_002bb94c) carrying a
     * "999" tag, a 0x32 type word and an inverted CRC-16 -- the key is machine-derived and
     * is not available to us, which is why the reference titles bypass this class of gate
     * rather than forging it.
     *
     * FUN_002a4e80 can also set flag 3; it was observed running once WITHOUT setting it,
     * so it is deliberately left alone. Re-check it if the flag ever returns. */
    {"identity_validation_force_ok", 0x0f65d4ULL, 0x0a000002u, 0xea00001bu},
    /* FUN_000f6578 validates on two routes and only ONE of them runs here. When the byte
     * at sp+7 is zero -- which is the case on this runtime -- 0xf65bc branches past the
     * first check entirely and validation happens at 0xf6674 instead. Both routes converge
     * on the same flag-3 + scene-8 failure block, so the gate has to be closed on each.
     * This is the route that actually executes; verified by the scene-8 request surviving
     * a patch applied only to the first one. Same one-word form: the failing "beq" becomes
     * an unconditional branch to 0xf66bc, whose "cmp r4,0 / bne 0xf6648" then reaches the
     * ordinary OK path with r4 = 1 as set at 0xf6670. */
    {"identity_validation_force_ok_2", 0x0f6680ULL, 0x0a000002u, 0xea00000du},
};

/* Frame timer. Required for boot on the portable runtime, not polish: the ARM32
 * timer_create emulation refuses any SIGEV_THREAD request whose callback/argument do
 * not match this profile, so with it absent the guest's timer_create returns -EINVAL,
 * glibc leaves timer_t uninitialized, and the following timer_settime dereferences the
 * garbage handle (observed: read of 0x80 via r0=0x7c, lr just past the bl at 0x33dcbc).
 * These two values are the guest's own arguments, read straight off the runtime's
 * KIKI_ARM32_TIMER_TRACE request line rather than derived statically -- the callback
 * lands in .text next to the setup site above, and the argument in the RW segment. */
static const machine_frame_timer_profile_t munsters_le_1_27_0_frame_timer = {
    .callback_va = 0x33c820ULL,
    .callback_argument_va = 0x5c2f68ULL,
    .verified = 1,
};

/* NO eeprom_marker_repairs. The Guided Setup completion-marker writer IS derived for this
 * title (0x18f5f8 -> EEPROM slave 0x50 offset 0x140, {state,2,cksum16_le}, read from this
 * binary's own mov r0,#0x50 / mov r1,#0x140 / mov r3,#4 / mov r5,#2), but shipping the
 * repair record ACTIVELY BROKE the machine and it is deliberately left out.
 *
 * Observed: with a marker record present, the first boot reaches Guided Setup, and every
 * later boot against that same state shows the version banner then a game-over screen and
 * goes black -- no setup, no attract. Deleting the state directory restores the setup
 * screen, and the fault returns on the next boot. The repair rewrites a marker the game
 * wrote as incomplete (state 1, valid checksum) into complete (state 2), so the game then
 * skips Guided Setup while holding no valid configuration.
 *
 * The playbook already warns this gate is "bypassed, not proven-solved" even on Godzilla.
 * It is also not needed for a fresh machine: the repair only fires on an existing
 * checksum-valid incomplete marker, so it can never shorten first-boot setup anyway.
 * Re-add only with a runtime proof that a completed marker leaves the game bootable. */

/* Read-only guest-memory probes, for diagnosing why injected switches are ignored.
 * The runtime caps this array at KIKI_PROFILE_PROBE_CAPACITY (32); exceeding it makes
 * kiki_runtime_get_profile_probes() fail wholesale rather than truncate. */
static const machine_profile_probe_t munsters_le_1_27_0_probes[] = {
    {"inhibit_flags_b0",        0x5b9e48ULL, {0, 0, 0}, 1, 1, 0, 0, 0, NULL, 0},
    {"render_loop_run_flag",    0x564b7dULL, {0, 0, 0}, 0, 1, 0, 0, 0, NULL, 0},
    {"render_scene_list_head",  0x603280ULL, {0, 0, 0}, 0, 4, 0, 0, 0, NULL, 0},
    {"disp_b5",                 0x623d5cULL, {0, 0xb5, 0}, 1, 1, 0, 0, 0, NULL, 0},
    {"disp_b0",                 0x623d5cULL, {0, 0xb0, 0}, 1, 1, 0, 0, 0, NULL, 0},
    {"disp_b1",                 0x623d5cULL, {0, 0xb1, 0}, 1, 1, 0, 0, 0, NULL, 0},
    {"disp_b2",                 0x623d5cULL, {0, 0xb2, 0}, 1, 1, 0, 0, 0, NULL, 0},
    {"cur_task_ptr",            0x603284ULL, {0, 0, 0}, 0, 4, 0, 0, 0, NULL, 0},
    {"list_head_ptr",           0x603280ULL, {0, 0, 0}, 0, 4, 0, 0, 0, NULL, 0},
    {"node1_addr",              0x603280ULL, {0, 0x84, 0}, 1, 4, 0, 0, 0, NULL, 0},
    {"switch_status_word",      0x5b7dccULL, {0, 0, 0}, 0, 4, 0, 0, 0, NULL, 0},
    {"menu_ready_value",        0x5b7f00ULL, {0, 0, 0}, 0, 4, 0, 0, 0, NULL, 0},
    {"menu_branch_5255cc",      0x5255ccULL, {0, 0, 0}, 0, 4, 0, 0, 0, NULL, 0},
    {"menu_block_byte5",        0x5b9135ULL, {0, 0, 0}, 0, 1, 0, 0, 0, NULL, 0},
    {"ui_flag_p4",              0x5b9134ULL, {0, 0, 0}, 0, 1, 0, 0, 0, NULL, 0},
    {"ui_flag_p6",              0x5b9136ULL, {0, 0, 0}, 0, 1, 0, 0, 0, NULL, 0},
    {"ui_flag_p7",              0x5b9137ULL, {0, 0, 0}, 0, 1, 0, 0, 0, NULL, 0},
    {"ui_flag_p8",              0x5b9138ULL, {0, 0, 0}, 0, 1, 0, 0, 0, NULL, 0},
    {"ui_word_p10",             0x5b9140ULL, {0, 0, 0}, 0, 4, 0, 0, 0, NULL, 0},
    {"ui_word_p14",             0x5b9144ULL, {0, 0, 0}, 0, 4, 0, 0, 0, NULL, 0},
    {"switch_event_enable",     0x6030d8ULL, {0, 0, 0}, 0, 1, 0, 0, 0, NULL, 0},
    {"switch_evt_arr_5b7e58",   0x5b7e58ULL, {0, 0, 0}, 0, 4, 0, 0, 0, NULL, 0},
    {"sw_state_idx0",           0x574b30ULL, {0x78, 0x18, 0}, 1, 1, 0, 0, 0, NULL, 0},
    {"ch0_obj",                 0x5b7e5cULL, {0, 0, 0}, 0, 4, 0, 0, 0, NULL, 0},
    {"ch8_obj",                 0x5b7e7cULL, {0, 0, 0}, 0, 4, 0, 0, 0, NULL, 0},
    {"ch0_cached_b1",           0x5b7e5cULL, {0, 0x241, 0}, 1, 1, 0, 0, 0, NULL, 0},
    {"alt_ch0_obj",             0x5b7dd8ULL, {0, 0, 0}, 0, 4, 0, 0, 0, NULL, 0},
};

static const machine_profile_probe_profile_t munsters_le_1_27_0_probe_profile = {
    .probes = munsters_le_1_27_0_probes,
    .probe_count = sizeof(munsters_le_1_27_0_probes) / sizeof(munsters_le_1_27_0_probes[0]),
    .verified = 1,
};

/* Diagnostic instruction trace over the menu-navigation chain recovered by static
 * analysis, innermost first. Each point is an ENTRY address, so the captured r0/r1 are
 * that function's first two arguments:
 *
 *   nav_move   FUN_00294b2c(menu_page, delta)  r1 = +1 down / -1 up. Writes the selected
 *              index at menu_page+0x30, sets the dirty byte +0x34 and a timestamp +0x38.
 *   nav_up     FUN_00294c20(menu_page)         tail-calls nav_move(page, -1).
 *   nav_down   FUN_00294c7c(menu_page)         tail-calls nav_move(page, +1).
 *   gs_buttons FUN_002883fc(menu_page, mask)   Guided Setup's button handler; r1 is a
 *              4-bit button mask (bits 0..3 -> FUN_00296108(page, 0..3)). Reached only
 *              through the vtable slot at 0x4bb2f0, so its caller is an indirect call.
 *   activate   FUN_00296108(menu_page, button) per-button action.
 *
 * The renderer FUN_003a252c reads menu_page+0x30 to mark the highlighted row, so a press
 * that never reaches nav_move can never move the highlight. Which of these fires on a
 * press localises the break to one link in the chain. */
static const machine_guest_trace_point_t munsters_le_1_27_0_trace_points[] = {
    /* Regression points for the identity-validation fix. A healthy boot requests scenes 6
     * and 1 only: a scene-8 request means the identity gate has failed again, and attract
     * will be torn down with it. att_scan/att_start climbing shows attract cycling items. */
    {"scene_req", 0x33d8ecULL, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0},
    {"att_scan",  0x025738ULL, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0},
    {"att_start", 0x02578cULL, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0},
};

static const machine_guest_trace_profile_t munsters_le_1_27_0_trace_profile = {
    .points = munsters_le_1_27_0_trace_points,
    .point_count = sizeof(munsters_le_1_27_0_trace_points) / sizeof(munsters_le_1_27_0_trace_points[0]),
    .verified = 1,
};

/* TODO(PROPAGATE patches.local_ic_word_patches): added 2026-08-31 (spike2-insider-connected);
   derived for KING_KONG_LE/0.97.0; derive here when this binary is next open. */
static const machine_patch_profile_t munsters_le_1_27_0_patch_profile = {
    .factory_config_bl_sites = munsters_le_1_27_0_factory_config_bl_sites,
    .factory_config_bl_site_count = sizeof(munsters_le_1_27_0_factory_config_bl_sites) /
                                    sizeof(munsters_le_1_27_0_factory_config_bl_sites[0]),
    .runtime_word_patches = munsters_le_1_27_0_runtime_word_patches,
    .runtime_word_patch_count = sizeof(munsters_le_1_27_0_runtime_word_patches) /
                                sizeof(munsters_le_1_27_0_runtime_word_patches[0]),
    .runtime_patches_verified = 1,
};

/* Inventory -- transcribed from the service manual's own reference tables, which are
 * the source of truth for this machine: S3.2 Driver Reference, S3.3 Switch Reference,
 * S3.4 Light Reference.
 *
 * The manual is not merely preferred here, it is the ONLY source: build_inventory.py
 * cannot read this binary at all ("could not detect master table"), the same 2019-SDK
 * restructuring that moved the switch array behind a runtime-looked-up singleton. That
 * also removes the usual board->node hazard -- the tool's fixed board->node table is
 * what needed runtime reconciliation on D&D and King Kong, whereas each row here is
 * anchored on the manual's own wire address (8-DR-1 / 8-SW-17 / 8-LP-31), which states
 * the node and per-node index directly. Parsed rows: 22 drivers, 80 switches, 124 lamps,
 * with no duplicate address or callout and every node in {0,1,8,9} -- the same topology
 * the nodebus profile declares and the game's node search reports.
 *
 * Node-0 service/DIP switches keep the manual's own C<N> callouts (C1..C24), which is
 * exactly the scheme the Qt switch grid expects, so the +1000 encoding fixup that older
 * binary-derived profiles need does not apply.
 *
 * sw_id_runtime is 0 for every switch: it is the guest's live enumeration index, is in
 * neither the manual nor the binary, and the kiki_switch_ids harvester needs the three
 * switch_event_* anchors this profile cannot supply. What that does and does not cost,
 * precisely -- the two directions differ:
 *   - DRIVING switches still works for every row. CommandWriter::sendSwitch routes on
 *     sw_id_runtime < 1 to a (channel, bit) command (`pulsecb`/`tapcb`) instead of the
 *     sw_id one, and both fields come from the manual's wire address. switchMapped()
 *     excludes only the C21-C23 jumper callouts, which this machine does not have.
 *   - REPORTING state outbound is what degrades. kiki_control_server's switch scan skips
 *     rows whose sw_id_runtime is 0, because its switch_change events and snapshots are
 *     keyed by sw_id, so a remote/VPX consumer sees no switch state from this profile
 *     until the ids are harvested.
 *
 * This is a LOWER-PLAYFIELD machine: the main trough is 6 positions + jam (8-SW-32..38)
 * and the lower playfield carries its own 2-position mini trough + jam (9-SW-37..39).
 * Both matter for ball accounting at game start. */

static const machine_driver_t munsters_le_1_27_0_drivers[] = {
    {"7", "1-DR-0", "Shaker Motor", 1, 0, MACHINE_DRIVER_MOTOR},
    {"33", "1-DR-2", "Coin Meter", 1, 2, MACHINE_DRIVER_DIGITAL},
    {"34", "1-DR-3", "Ticket Meter", 1, 3, MACHINE_DRIVER_DIGITAL},
    {"35", "1-DR-4", "Ticket Dispenser", 1, 4, MACHINE_DRIVER_DIGITAL},
    {"4", "8-DR-0", "Right Flipper", 8, 0, MACHINE_DRIVER_COIL},
    {"1", "8-DR-1", "Trough", 8, 1, MACHINE_DRIVER_COIL},
    {"6", "8-DR-2", "Right Slingshot", 8, 2, MACHINE_DRIVER_COIL},
    {"5", "8-DR-3", "Left Slingshot", 8, 3, MACHINE_DRIVER_COIL},
    {"2", "8-DR-4", "Auto Plunger", 8, 4, MACHINE_DRIVER_COIL},
    {"3", "8-DR-5", "Left Flipper", 8, 5, MACHINE_DRIVER_COIL},
    {"8", "8-DR-6", "Low P/F Left Flip", 8, 6, MACHINE_DRIVER_COIL},
    {"9", "8-DR-7", "Low P/F Right Flip", 8, 7, MACHINE_DRIVER_COIL},
    {"17", "8-DR-8", "Dragula Kicker", 8, 8, MACHINE_DRIVER_COIL},
    {"13", "9-DR-0", "Up Post", 9, 0, MACHINE_DRIVER_COIL},
    {"14", "9-DR-1", "Grandpa Eject", 9, 1, MACHINE_DRIVER_COIL},
    {"11", "9-DR-2", "Left Pop Bumper", 9, 2, MACHINE_DRIVER_COIL},
    {"12", "9-DR-3", "Right Pop Bumper", 9, 3, MACHINE_DRIVER_COIL},
    {"19", "9-DR-4", "Bottom Pop Bumper", 9, 4, MACHINE_DRIVER_COIL},
    {"28", "9-DR-5", "Low P/F Trough", 9, 5, MACHINE_DRIVER_COIL},
    {"15", "9-DR-6", "Trap Door-Spot", 9, 6, MACHINE_DRIVER_COIL},
    {"16", "9-DR-7", "Magnet", 9, 7, MACHINE_DRIVER_MAGNET},
    {"27", "9-DR-8", "Low P/F VUK", 9, 8, MACHINE_DRIVER_COIL},
};

static const machine_switch_t munsters_le_1_27_0_switches[] = {
    {"C1", "0-SW-0", "DIP 1", 0, 0, 0},
    {"C2", "0-SW-1", "DIP 2", 0, 1, 0},
    {"C3", "0-SW-2", "DIP 3", 0, 2, 0},
    {"C4", "0-SW-3", "DIP 4", 0, 3, 0},
    {"C5", "0-SW-4", "DIP 5", 0, 4, 0},
    {"C6", "0-SW-5", "DIP 6", 0, 5, 0},
    {"C7", "0-SW-6", "DIP 7", 0, 6, 0},
    {"C8", "0-SW-7", "DIP 8", 0, 7, 0},
    {"C9", "0-SW-8", "Service Select", 0, 8, 0, MACHINE_SWITCH_ROLE_SERVICE_SELECT},
    {"C10", "0-SW-9", "Service Plus", 0, 9, 0, MACHINE_SWITCH_ROLE_SERVICE_PLUS},
    {"C11", "0-SW-10", "Service Minus", 0, 10, 0, MACHINE_SWITCH_ROLE_SERVICE_MINUS},
    {"C12", "0-SW-11", "Service Back", 0, 11, 0, MACHINE_SWITCH_ROLE_SERVICE_BACK},
    {"C17", "0-SW-16", "Headphone Detect", 0, 16, 0},
    {"C18", "0-SW-17", "Headphone Kit Cable Detect", 0, 17, 0},
    {"C19", "0-SW-18", "Volume Encoder 1", 0, 18, 0},
    {"C20", "0-SW-19", "Volume Encoder 2", 0, 19, 0},
    {"C24", "0-SW-23", "DC Sense", 0, 23, 0},
    {"90", "1-SW-2", "Lockdown Button", 1, 2, 0, MACHINE_SWITCH_ROLE_LOCKBAR},
    {"103", "1-SW-8", "Ticket Notch", 1, 8, 0},
    {"93", "1-SW-11", "Start Button", 1, 11, 0, MACHINE_SWITCH_ROLE_START},
    {"94", "1-SW-12", "Tournament Start Button", 1, 12, 0, MACHINE_SWITCH_ROLE_TOURNAMENT},
    {"101", "1-SW-14", "Tilt Pendulum", 1, 14, 0, MACHINE_SWITCH_ROLE_TILT},
    {"96", "1-SW-16", "Left Coin", 1, 16, 0, MACHINE_SWITCH_ROLE_COIN_1},
    {"98", "1-SW-17", "Center Coin", 1, 17, 0, MACHINE_SWITCH_ROLE_COIN_2},
    {"97", "1-SW-18", "Right Coin", 1, 18, 0, MACHINE_SWITCH_ROLE_COIN_3},
    {"99", "1-SW-19", "Fourth Coin", 1, 19, 0, MACHINE_SWITCH_ROLE_COIN_4},
    {"100", "1-SW-20", "Fifth Coin", 1, 20, 0, MACHINE_SWITCH_ROLE_COIN_5},
    {"102", "1-SW-21", "Sixth Coin", 1, 21, 0, MACHINE_SWITCH_ROLE_COIN_6},
    {"104", "1-SW-22", "Slam Tilt", 1, 22, 0, MACHINE_SWITCH_ROLE_SLAM_TILT},
    {"32", "8-SW-8", "Shooter Lane-Upper", 8, 8, 0},
    {"40", "8-SW-10", "Target 3", 8, 10, 0},
    {"41", "8-SW-11", "Target 4", 8, 11, 0},
    {"31", "8-SW-12", "Lily Target (x2)", 8, 12, 0},
    {"11", "8-SW-16", "Left Flipper EOS", 8, 16, 0},
    {"1", "8-SW-17", "Left Outlane", 8, 17, 0},
    {"2", "8-SW-18", "Left Return Lane-Left", 8, 18, 0},
    {"5", "8-SW-19", "Right Return Lane", 8, 19, 0},
    {"6", "8-SW-20", "Right Outlane", 8, 20, 0},
    {"3", "8-SW-21", "Left Return Lane-Right", 8, 21, 0},
    {"28", "8-SW-22", "Dragula Target (x2)", 8, 22, 0},
    {"29", "8-SW-23", "Dragula Kicker", 8, 23, 0},
    {"10", "8-SW-24", "Right Flipper Button", 8, 24, 0, MACHINE_SWITCH_ROLE_FLIPPER_LOWER_RIGHT},
    {"9", "8-SW-25", "Left Flipper Button", 8, 25, 0, MACHINE_SWITCH_ROLE_FLIPPER_LOWER_LEFT},
    {"14", "8-SW-26", "Low P/F Right Flipper Button", 8, 26, 0},
    {"13", "8-SW-27", "Low P/F Left Flipper Button", 8, 27, 0},
    {"22", "8-SW-28", "Shooter Lane", 8, 28, 0},
    {"8", "8-SW-29", "Right Slingshot", 8, 29, 0},
    {"7", "8-SW-30", "Left Slingshot", 8, 30, 0},
    {"12", "8-SW-31", "Right Flipper EOS", 8, 31, 0},
    {"15", "8-SW-32", "Trough 6", 8, 32, 0},
    {"16", "8-SW-33", "Trough 5", 8, 33, 0},
    {"17", "8-SW-34", "Trough 4", 8, 34, 0},
    {"18", "8-SW-35", "Trough 3", 8, 35, 0},
    {"19", "8-SW-36", "Trough 2", 8, 36, 0},
    {"20", "8-SW-37", "Trough 1", 8, 37, 0},
    {"21", "8-SW-38", "Trough Jam", 8, 38, 0},
    {"39", "9-SW-8", "Kitty Target", 9, 8, 0},
    {"70", "9-SW-9", "Right Ramp Made", 9, 9, 0},
    {"59", "9-SW-10", "Grandpa Eject", 9, 10, 0},
    {"68", "9-SW-11", "Spot Opto", 9, 11, 0},
    {"69", "9-SW-12", "Left Ramp Made", 9, 12, 0},
    {"54", "9-SW-16", "Right Top Lane", 9, 16, 0},
    {"34", "9-SW-18", "Left Spinner", 9, 18, 0},
    {"37", "9-SW-19", "Target 1", 9, 19, 0},
    {"38", "9-SW-20", "Target 2", 9, 20, 0},
    {"45", "9-SW-21", "Herman Opto", 9, 21, 0},
    {"64", "9-SW-22", "Left Orbit", 9, 22, 0},
    {"65", "9-SW-23", "Right Orbit", 9, 23, 0},
    {"50", "9-SW-28", "Left Pop Bumper", 9, 28, 0},
    {"51", "9-SW-29", "Right Pop Bumper", 9, 29, 0},
    {"52", "9-SW-30", "Bottom Pop Bumper", 9, 30, 0},
    {"53", "9-SW-31", "Left Top Lane", 9, 31, 0},
    {"79", "9-SW-32", "Lower P/F Left Orbit Opto", 9, 32, 0},
    {"80", "9-SW-33", "Lower P/F Right Orbit Opto", 9, 33, 0},
    {"81", "9-SW-34", "Lower P/F VUK", 9, 34, 0},
    {"82", "9-SW-35", "Lower P/F Right Ramp", 9, 35, 0},
    {"83", "9-SW-36", "Lower P/F Machine Target", 9, 36, 0},
    {"84", "9-SW-37", "Lower P/F Trough Jam", 9, 37, 0},
    {"85", "9-SW-38", "Lower P/F Trough 1", 9, 38, 0},
    {"86", "9-SW-39", "Lower P/F Trough 2", 9, 39, 0},
};

static const machine_lamp_t munsters_le_1_27_0_lamps[] = {
    {"1", "1-LP-0", "Coin Enable", 1, 0, MACHINE_LAMP_DIGITAL},
    {"150", "1-LP-1", "Coin Door GI", 1, 1, MACHINE_LAMP_GI},
    {"2", "1-LP-2", "Start Button", 1, 2, MACHINE_LAMP_FEATURE},
    {"3", "1-LP-3", "Tournament Start", 1, 3, MACHINE_LAMP_FEATURE},
    {"5", "1-LP-4", "Lockdown Button-G", 1, 4, MACHINE_LAMP_RGB_G},
    {"4", "1-LP-5", "Lockdown Button-R", 1, 5, MACHINE_LAMP_RGB_R},
    {"6", "1-LP-7", "Lockdown Button-B", 1, 7, MACHINE_LAMP_RGB_B},
    {"151", "8-LP-0", "Bottom GI-WHT", 8, 0, MACHINE_LAMP_GI},
    {"152", "8-LP-1", "Bottom GI-GRN", 8, 1, MACHINE_LAMP_GI},
    {"25", "8-LP-3", "Shoot Again", 8, 3, MACHINE_LAMP_FEATURE},
    {"14", "8-LP-4", "Right Return Lane", 8, 4, MACHINE_LAMP_FEATURE},
    {"15", "8-LP-5", "Right Outlane", 8, 5, MACHINE_LAMP_FEATURE},
    {"175", "8-LP-6", "Lower P/F Flash Left", 8, 6, MACHINE_LAMP_FLASHER},
    {"176", "8-LP-7", "Lower P/F Flash Right", 8, 7, MACHINE_LAMP_FLASHER},
    {"20", "8-LP-8", "Lilly Level 3", 8, 8, MACHINE_LAMP_FEATURE},
    {"17", "8-LP-9", "Munster Madness", 8, 9, MACHINE_LAMP_FEATURE},
    {"18", "8-LP-10", "Herman Level 3", 8, 10, MACHINE_LAMP_FEATURE},
    {"21", "8-LP-11", "Spot Level 3", 8, 11, MACHINE_LAMP_FEATURE},
    {"23", "8-LP-12", "2X", 8, 12, MACHINE_LAMP_FEATURE},
    {"24", "8-LP-13", "3X", 8, 13, MACHINE_LAMP_FEATURE},
    {"22", "8-LP-14", "Grandpa Level 3", 8, 14, MACHINE_LAMP_FEATURE},
    {"19", "8-LP-15", "Raven Level 3", 8, 15, MACHINE_LAMP_FEATURE},
    {"30", "8-LP-16", "Super Jackpot", 8, 16, MACHINE_LAMP_FEATURE},
    {"32", "8-LP-17", "(D)RAGULA", 8, 17, MACHINE_LAMP_FEATURE},
    {"33", "8-LP-18", "D(R)AGULA", 8, 18, MACHINE_LAMP_FEATURE},
    {"34", "8-LP-19", "DR(A)GULA", 8, 19, MACHINE_LAMP_FEATURE},
    {"35", "8-LP-20", "DRA(G)ULA", 8, 20, MACHINE_LAMP_FEATURE},
    {"36", "8-LP-21", "DRAG(U)LA", 8, 21, MACHINE_LAMP_FEATURE},
    {"37", "8-LP-22", "DRAGU(L)A", 8, 22, MACHINE_LAMP_FEATURE},
    {"38", "8-LP-23", "DRAGUL(A)", 8, 23, MACHINE_LAMP_FEATURE},
    {"28", "8-LP-24", "Add-A-Ball", 8, 24, MACHINE_LAMP_FEATURE},
    {"78", "8-LP-25", "Target 1", 8, 25, MACHINE_LAMP_FEATURE},
    {"46", "8-LP-26", "Eddie Left Orbit", 8, 26, MACHINE_LAMP_FEATURE},
    {"47", "8-LP-27", "Left Orbit Jackpot-R", 8, 27, MACHINE_LAMP_RGB_R},
    {"48", "8-LP-28", "Left Orbit Jackpot-G", 8, 28, MACHINE_LAMP_RGB_G},
    {"49", "8-LP-29", "Left Orbit Jackpot-B", 8, 29, MACHINE_LAMP_RGB_B},
    {"29", "8-LP-30", "5x Dragula", 8, 30, MACHINE_LAMP_FEATURE},
    {"11", "8-LP-31", "Left Outlane", 8, 31, MACHINE_LAMP_FEATURE},
    {"12", "8-LP-32", "Left Return Lane-Left", 8, 32, MACHINE_LAMP_FEATURE},
    {"13", "8-LP-33", "Left Return Lane-Right", 8, 33, MACHINE_LAMP_FEATURE},
    {"95", "8-LP-34", "Left Ramp BB Lock 1", 8, 34, MACHINE_LAMP_FEATURE},
    {"96", "8-LP-35", "Left Ramp BB Lock 2", 8, 35, MACHINE_LAMP_FEATURE},
    {"97", "8-LP-36", "Left Ramp BB Lock 3", 8, 36, MACHINE_LAMP_FEATURE},
    {"98", "8-LP-37", "Left Ramp BB SPOT", 8, 37, MACHINE_LAMP_FEATURE},
    {"51", "8-LP-38", "Left Ramp Jackpot-R", 8, 38, MACHINE_LAMP_RGB_R},
    {"52", "8-LP-39", "Left Ramp Jackpot-G", 8, 39, MACHINE_LAMP_RGB_G},
    {"53", "8-LP-40", "Left Ramp Jackpot-B", 8, 40, MACHINE_LAMP_RGB_B},
    {"79", "8-LP-41", "Target 2", 8, 41, MACHINE_LAMP_FEATURE},
    {"55", "8-LP-42", "Herman Jackpot-R", 8, 42, MACHINE_LAMP_RGB_R},
    {"56", "8-LP-43", "Herman Jackpot-G", 8, 43, MACHINE_LAMP_RGB_G},
    {"57", "8-LP-44", "Herman Jackpot-B", 8, 44, MACHINE_LAMP_RGB_B},
    {"58", "8-LP-45", "Herman 1", 8, 45, MACHINE_LAMP_FEATURE},
    {"59", "8-LP-46", "Herman 2", 8, 46, MACHINE_LAMP_FEATURE},
    {"60", "8-LP-47", "Herman 3", 8, 47, MACHINE_LAMP_FEATURE},
    {"166", "8-LP-48", "Herman Spotlight Flash", 8, 48, MACHINE_LAMP_FLASHER},
    {"162", "8-LP-49", "Spot Ramp Flash", 8, 49, MACHINE_LAMP_FLASHER},
    {"89", "8-LP-50", "(S)POT", 8, 50, MACHINE_LAMP_FEATURE},
    {"90", "8-LP-51", "S(P)OT", 8, 51, MACHINE_LAMP_FEATURE},
    {"91", "8-LP-52", "SP(O)T", 8, 52, MACHINE_LAMP_FEATURE},
    {"92", "8-LP-53", "SPO(T)", 8, 53, MACHINE_LAMP_FEATURE},
    {"86", "8-LP-54", "Top Lane Left", 8, 54, MACHINE_LAMP_FEATURE},
    {"87", "8-LP-55", "Top Lane Right", 8, 55, MACHINE_LAMP_FEATURE},
    {"154", "9-LP-0", "Top GI-WHT", 9, 0, MACHINE_LAMP_GI},
    {"155", "9-LP-1", "Top GI-GRN", 9, 1, MACHINE_LAMP_GI},
    {"160", "9-LP-3", "Dragula Flash", 9, 3, MACHINE_LAMP_FLASHER},
    {"161", "9-LP-4", "Lily Flash", 9, 4, MACHINE_LAMP_FLASHER},
    {"165", "9-LP-5", "Herman Flash", 9, 5, MACHINE_LAMP_FLASHER},
    {"163", "9-LP-6", "Grandpa Flash", 9, 6, MACHINE_LAMP_FLASHER},
    {"43", "9-LP-8", "LIL(Y)", 9, 8, MACHINE_LAMP_FEATURE},
    {"42", "9-LP-9", "LI(L)Y", 9, 9, MACHINE_LAMP_FEATURE},
    {"41", "9-LP-10", "L(I)LY", 9, 10, MACHINE_LAMP_FEATURE},
    {"40", "9-LP-11", "(L)ILY", 9, 11, MACHINE_LAMP_FEATURE},
    {"62", "9-LP-12", "Extra Ball", 9, 12, MACHINE_LAMP_FEATURE},
    {"63", "9-LP-13", "Grandpa's Lab", 9, 13, MACHINE_LAMP_FEATURE},
    {"64", "9-LP-14", "Munster Madness Arrow", 9, 14, MACHINE_LAMP_FEATURE},
    {"81", "9-LP-15", "Target 3", 9, 15, MACHINE_LAMP_FEATURE},
    {"67", "9-LP-16", "Right Ramp Jackpot-R", 9, 16, MACHINE_LAMP_RGB_R},
    {"68", "9-LP-17", "Right Ramp Jackpot-G", 9, 17, MACHINE_LAMP_RGB_G},
    {"69", "9-LP-18", "Right Ramp Jackpot-B", 9, 18, MACHINE_LAMP_RGB_B},
    {"168", "9-LP-19", "Left Pop Flash", 9, 19, MACHINE_LAMP_FLASHER},
    {"169", "9-LP-20", "Right Pop Flash", 9, 20, MACHINE_LAMP_FLASHER},
    {"170", "9-LP-21", "Bottom Pop Flash", 9, 21, MACHINE_LAMP_FLASHER},
    {"171", "9-LP-22", "Pop Flash", 9, 22, MACHINE_LAMP_FLASHER},
    {"80", "9-LP-23", "Kitty", 9, 23, MACHINE_LAMP_FEATURE},
    {"164", "9-LP-24", "Grandpa Eject Flash", 9, 24, MACHINE_LAMP_FLASHER},
    {"101", "9-LP-25", "Right Ramp Spot", 9, 25, MACHINE_LAMP_FEATURE},
    {"102", "9-LP-26", "Right Ramp Marilyn", 9, 26, MACHINE_LAMP_FEATURE},
    {"73", "9-LP-27", "Right Orbit Jackpot-R", 9, 27, MACHINE_LAMP_RGB_R},
    {"74", "9-LP-28", "Right Orbit Jackpot-G", 9, 28, MACHINE_LAMP_RGB_G},
    {"75", "9-LP-29", "Right Orbit Jackpot-B", 9, 29, MACHINE_LAMP_RGB_B},
    {"72", "9-LP-30", "Eddie Right Orbit", 9, 30, MACHINE_LAMP_FEATURE},
    {"82", "9-LP-31", "Target 4", 9, 31, MACHINE_LAMP_FEATURE},
    {"125", "9-LP-32", "Lower P/F Right Orbit Circle", 9, 32, MACHINE_LAMP_FEATURE},
    {"122", "9-LP-33", "Lower P/F Right Orbit Arrow-R", 9, 33, MACHINE_LAMP_RGB_R},
    {"123", "9-LP-34", "Lower P/F Right Orbit Arrow-G", 9, 34, MACHINE_LAMP_RGB_G},
    {"124", "9-LP-35", "Lower P/F Right Orbit Arrow-B", 9, 35, MACHINE_LAMP_RGB_B},
    {"118", "9-LP-36", "Lower P/F Right Ramp", 9, 36, MACHINE_LAMP_FEATURE},
    {"119", "9-LP-37", "Lower P/F Right Ramp", 9, 37, MACHINE_LAMP_FEATURE},
    {"120", "9-LP-38", "Lower P/F Right Ramp", 9, 38, MACHINE_LAMP_FEATURE},
    {"121", "9-LP-39", "Lower P/F Right Ramp Circle", 9, 39, MACHINE_LAMP_FEATURE},
    {"177", "9-LP-40", "Lower P/F Machine Flash (X2)", 9, 40, MACHINE_LAMP_FLASHER},
    {"157", "9-LP-41", "Lower P/F GI", 9, 41, MACHINE_LAMP_GI},
    {"114", "9-LP-42", "Lower P/F VUK Arrow-R", 9, 42, MACHINE_LAMP_RGB_R},
    {"115", "9-LP-43", "Lower P/F VUK Arrow-G", 9, 43, MACHINE_LAMP_RGB_G},
    {"116", "9-LP-44", "Lower P/F VUK Arrow-B", 9, 44, MACHINE_LAMP_RGB_B},
    {"117", "9-LP-45", "Lower P/F VUK Circle", 9, 45, MACHINE_LAMP_FEATURE},
    {"110", "9-LP-46", "Lower P/F Left Orbit Arrow-R", 9, 46, MACHINE_LAMP_RGB_R},
    {"111", "9-LP-47", "Lower P/F Left Orbit Arrow-G", 9, 47, MACHINE_LAMP_RGB_G},
    {"112", "9-LP-48", "Lower P/F Left Orbit Arrow-B", 9, 48, MACHINE_LAMP_RGB_B},
    {"113", "9-LP-49", "Lower P/F Left Orbit Circle", 9, 49, MACHINE_LAMP_FEATURE},
    {"135", "9-LP-50", "Lower P/F Left Digit-g", 9, 50, MACHINE_LAMP_FEATURE},
    {"133", "9-LP-51", "Lower P/F Left Digit-e", 9, 51, MACHINE_LAMP_FEATURE},
    {"134", "9-LP-52", "Lower P/F Left Digit-f", 9, 52, MACHINE_LAMP_FEATURE},
    {"132", "9-LP-53", "Lower P/F Left Digit-d", 9, 53, MACHINE_LAMP_FEATURE},
    {"129", "9-LP-54", "Lower P/F Left Digit-a", 9, 54, MACHINE_LAMP_FEATURE},
    {"131", "9-LP-55", "Lower P/F Left Digit-c", 9, 55, MACHINE_LAMP_FEATURE},
    {"130", "9-LP-56", "Lower P/F Left Digit-b", 9, 56, MACHINE_LAMP_FEATURE},
    {"143", "9-LP-57", "Lower P/F Right Digit-g", 9, 57, MACHINE_LAMP_FEATURE},
    {"141", "9-LP-58", "Lower P/F Right Digit-e", 9, 58, MACHINE_LAMP_FEATURE},
    {"142", "9-LP-59", "Lower P/F Right Digit-f", 9, 59, MACHINE_LAMP_FEATURE},
    {"140", "9-LP-60", "Lower P/F Right Digit-d", 9, 60, MACHINE_LAMP_FEATURE},
    {"137", "9-LP-61", "Lower P/F Right Digit-a", 9, 61, MACHINE_LAMP_FEATURE},
    {"139", "9-LP-62", "Lower P/F Right Digit-c", 9, 62, MACHINE_LAMP_FEATURE},
    {"138", "9-LP-63", "Lower P/F Right Digit-b", 9, 63, MACHINE_LAMP_FEATURE},
};

/* Coin-door interlock. 0-SW-23 "DC Sense" is the interlock the CPU-SPI image carries at
 * rx[2] bit 7 (protocol.md). Active-low, so the all-open rest image reads it OPEN = coin
 * door ajar, and the game prints "* 48V DISABLED *" over Guided Setup for the whole run.
 * Holding it closed clears that banner, verified on screen. A cabinet with the door shut
 * rests CLOSED, so it belongs here rather than being left to the generic name rule. */
static const char *const munsters_le_1_27_0_rest_closed_switch_ids[] = {
    "C24",  /* DC Sense - coin door interlock, closed when the door is shut */
    NULL,
};

const machine_profile_t munsters_le_1_27_0_profile = {
    .profile_id = "MUNSTERS_LE/1.27.0",
    /* TODO(PROPAGATE startup): added 2026-12-08 (startup-readiness);
     * derived for GODZILLA_LE/1.16.0 and BATMAN_66/1.14.0; verify exact
     * lifecycle hooks and scalar/queue gates before enabling here. */
    .startup = NULL,
    .game_id = "MUNSTERS_LE",
    .game_version = "1.27.0",
    .platform = "spike2",
    .guest_abi = "armhf",
    .display_title = "MUNSTERS_LE 1.27.0",
    .game_dir_name = "munsters_le",
    .stern_model_code = "L2",
    .stern_game_number = "500-55L2-01",
    .machine_configuration_code = "L2",
    .netbridge_version = "0.5.0",
    .node_firmware_version = "1.19.0",
    .switches = munsters_le_1_27_0_switches,
    .switch_count = sizeof(munsters_le_1_27_0_switches) / sizeof(munsters_le_1_27_0_switches[0]),
    .rest_closed_switch_ids = munsters_le_1_27_0_rest_closed_switch_ids,
    /* TODO(PROPAGATE drivers.motor_position_feedback): added 2026-09-08 (1a60cd37);
     * derived for VENOM_LE/1.07.0; verify DC cam mechanisms and derive the
     * mapping here when this binary is next open. Fail closed until then. */
    .motor_position_feedback = NULL,
    .motor_position_feedback_count = 0,
    .drivers = munsters_le_1_27_0_drivers,
    .driver_count = sizeof(munsters_le_1_27_0_drivers) / sizeof(munsters_le_1_27_0_drivers[0]),
    .lamps = munsters_le_1_27_0_lamps,
    .lamp_count = sizeof(munsters_le_1_27_0_lamps) / sizeof(munsters_le_1_27_0_lamps[0]),
    .frame_timer = &munsters_le_1_27_0_frame_timer,
    .nodebus = &munsters_le_1_27_0_nodebus,
    .patches = &munsters_le_1_27_0_patch_profile,
    .profile_probes = &munsters_le_1_27_0_probe_profile,
    .guest_trace = &munsters_le_1_27_0_trace_profile,
    /* TODO(PROPAGATE nodebus.motor_block_switch_targets): added 2026-09-28
     * (30e13e07); derived for BATMAN_66/1.14.0; derive here when this binary
     * is next open (a motor-block Configure naming 0x40|switch home/away
     * bytes, visible with KIKI_TRACE_MOTOR=1, means 1). */
    .motor_block_switch_targets = 0,
};
