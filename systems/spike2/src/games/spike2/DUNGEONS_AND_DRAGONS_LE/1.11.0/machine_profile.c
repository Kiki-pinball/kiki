/* Dungeons & Dragons LE 1.11.0, ARM32 non-PIE; native ELF RVAs, load bias 0.
 * Game SHA256: 2696f6800b4f192bf3edb5d5978a0bcd5bce474ea02f2952deeace5d90926a64.
 * In-progress version port from LE 1.10.0. Binary Ninja decompilation and
 * control-first tools/portgen comparisons derive the addresses below.
 * Switch reader/translator, queue allocator/linker and ball-device readers
 * preserve their layouts. Node status clear/send/check use 0x8887e4, 32 words.
 * Timer registration 0x4d95f4 supplies callback 0x4d7fcc and argument 0x7f5858.
 * Radium Text's vtable still owns render at +0x9c; enabled/text/name offsets
 * remain 0xb2/0xc0/0x10. The chip lookup now has 27 rows of 0x20 bytes
 * (1.10.0 had 28 rows of 0x1c); both target lookup functions prove the bounds.
 * SD latch 0x507318 is independently called by boot gate 0x4c3164 and
 * 0x3574f0. Every patch guard was checked against this exact target ELF.
 * The character-reply insertion and refresh callees are independently
 * relocated; the previous image's trampoline address is not reusable.
 *
 * Physical inventory, rest-state policy and mechanism defaults originate in
 * the 1.10.0 profile. That version's runtime/physical claims do not qualify
 * this version. Node firmware is now 1.41.0; exact decoded hashes below are
 * independently qualified by original-instruction arithmetic, UART, driver
 * and nominal-frame comparisons; 1.41 replies remain silent.
 * Headless commissioning, saved-state restart and causal first-ball serve
 * reached Ball 1 with nonzero PCM and zero loss counters on 2026-10-29.
 * Copied 1.10.0 campaigns survived a complete three-ball game and cold restart.
 * Full physical VPX acceptance remains open; see PORT-1.11.0.md for evidence.
 */

/* Rule research ledger: Mimic Mania, 2026-11-01 (static, not runtime hooks).
 * Exact LE 1.11.0 ELF/hash above; all locations are native ELF RVAs.
 * Do not subtract the first PT_LOAD address 0x8000 or assume a live base.
 * Python 3.14.3, pyelftools 0.33, Capstone 5.0.7; investigation started at
 * Kiki 3783ce290172d1c4155f78f35aae2c971e5cecb1. See the versioned rule doc
 * docs/platforms/spike2/games/dungeons-and-dragons/RULE_STRUCTURE_1_11_0.md.
 *
 * Identity: cmimic_mania_rule RTTI 0x65f390, primary vtable address point
 * 0x65f278, crule ancestry; constructor 0x1b205c installs it at
 * 0x1b2074..0x1b2084. Initialization 0x1b8194..0x1b81a8 constructs rule ID14.
 * cmimic_mania RTTI 0x65ec04, vtable 0x65ea18, cmode_mball ancestry;
 * initialization 0x1b8164..0x1b8170 calls constructor 0x1a8a0c with mode ID13.
 * ctreasure RTTI 0x664f14, vtable 0x664e30; event slot +0xac -> 0x1f619c.
 *
 * Shared progress: count 0x7df838, integrity byte 0x7df83c. Getter 0x1b1d90
 * checks the complement of the four-byte sum (helper 0x35fdd8); mismatch
 * clears/repairs at 0x1b1dbc..0x1b1dd8. Updater 0x1b20e8 rejects registry
 * object 6 word +8 == 11 at 0x1b20f4..0x1b2104, then count >12 at
 * 0x1b2108..0x1b2110. At 0x1b21a0..0x1b21d4 it increments and repairs
 * integrity; 0x1b21d8..0x1b21e8 calls readiness setter 0x1b2098 if new
 * count >12. This proves the 12->13 transition and saturation on this path.
 * Setter invokes mode13 slot +0xc0 then writes rule + player_index +0x5b=1.
 * Player index getter 0x380334 reads byte 0x721360; adjacent setter bounds1..4.
 * Initialization method 0x1b1de0 tail 0x1b1f78..0x1b1fa0 clears/reconstructs
 * addressed-player readiness from shared count >12. Its outer lifetime is open.
 *
 * Invocation/reset: handler 0x1b2294 requires readiness, event r2=0x10000,
 * r3=0 and an additional predicate. It clears the player byte at0x1b22e8,
 * invokes mode13 slot +0xc8, then clears count/repairs integrity at
 * 0x1b22fc..0x1b2320. This is a mode-invocation path, not proof of ball delivery.
 * Reset helper 0x1b2030 also clears count/integrity; outer callers remain open.
 * Global progress and player readiness are distinct. Disk persistence is not
 * proved by these addresses; across-game machine ownership is documented.
 *
 * Treasure route: event method 0x1f619c requires r2=1,r3=0 and +0x2b0 !=30,
 * then tail-calls 0x1f5cb4. This route requires helper 0x31de88==0 at
 * 0x1f5cdc..0x1f5ce4 and object1 helper 0x1df054!=0 at0x1f5f70..0x1f5f80;
 * 0x1f5f84..0x1f5f8c obtains rule14 and calls its updater. Do not identify
 * those guards as topper/Competition merely from the official rule wording.
 * No Deadpool virtual-slot meanings or 1.10.0 addresses were imported.
 */

/* Rule research ledger: trinket shops, 2026-11-01 (static; no runtime hooks).
 * Exact LE 1.11.0 hash above; native ELF RVAs. Analysis base
 * 6877a6e07d8d2d91e9cadf897d87e99f9a23db1f; Python 3.14.3,
 * pyelftools 0.33, Capstone 5.0.7. See TRINKET_SHOPS_1_11_0.md in the
 * owning D&D documentation for accepted rules, model predictions and limits.
 *
 * cfizmo RTTI 0x64d064, vtable 0x64cfa8; item metadata 0x64cbb0,
 * 31 x 28 bytes: ID/category, small/medium bytes +8/+9, price/eligible/action
 * at +0xc/+0x10/+0x14. Trinket ID26 row 0x64ce88 -> price 0xa420c,
 * predicate 0xa38e4 -> rule19/0x1f8cc4, action 0xa38f8 -> 0x1fa6b0.
 * Mystery ID25 row 0x64ce6c -> price 0xa45f8, true predicate 0xa3024,
 * action 0xa4b6c. Generator 0xa6da0 resets RNG channel4 via 0xccbac,
 * clears 7x4 stock +0x90..+0xfc to31, calls chooser 0xa4d70 for each slot.
 * Big pool 4,6,22,23,24,25,26 and medium pool18,19,20,21,27,28,29 are
 * globally unique; small entries avoid in-row category matches, ID15 has
 * triple weight (0xa508c..0xa50c8). Choice uses 0xccd68 at0xa4f54.
 * Shop entry 0xa6f94 calls generation at0xa7018. Price/inventory do not
 * influence placement. Selection 0xa3c0c skips insufficient gold/false
 * predicates; 0xa3dc8 accepts any eligible affordable stock; 0xa4a38 flags
 * ineligible slots, not proof of physical removal from the menu.
 * Display follow-up:0xa5b44..0xa5be4 copies all4stockIDs plus exit30 before
 * filtering.0xa60d0 computes price;0xa60f4 status2 ->0xa6174..0xa61cc uses
 * text0x100c SOLD OUT; gold<price at0xa6108 ->0xa67f0..0xa6844 uses0x100d
 * OVER COST. Both reach0xa6118..0xa614c COST:%u (text0x100e). English
 * lookup0x736660 ->language record ->first-string pointer verified. No extra
 * spawn probability or campaign-completion gate recovered in these paths.
 *
 * Town join: 0xa3bdc uses current state getter0x19d0f4, bounds14..20,
 * table0x64cf14=[1,0,2,4,5,6,3]. Same getter at0x1e0754 selects names
 * through0x662ee8..0x662efc for14..19; default0x63e364 is Darkhold.
 * Within bounded shop domain indices0..6 name Westgate, Arabel, Greenest,
 * Darkhold, Kobold Mining Town, Dragonspear Castle, Gauntlgrym.
 * Mode catalog0x66312c is a different index space, not this join.
 *
 * ctrinkets RTTI0x665470, vtable0x6650b0. Eligibility0x1f8cc4..0x1f8d08
 * rejects 0xc0fdc ->0x31de88 (Competition), object6 word+8==3 (co-op),
 * and count>11 from0x1f89b0. Competition is adjustment97 at0x728068,
 * label pointer0x728080, or playerflag17 via0x4d71ac; flag names0x70fc14.
 * cgame_play_modes init0xcb8fc assigns mode3 and flag19 at0xcba38..0xcba54
 * into runtime row0x79b0c8+0x60; flag19 names FG_PLAYER_COOP_MODE_ACTIVE.
 * Ownership0x1f8978 reads player property via0x4adc4c, value>=1. Count
 * traverses100 records0x7191ac stride12: ID0..99/effect0..20/property44..143.
 * Price0xa420c=min(5000+250*owned,9500), then half if0xa4104 succeeds.
 * Generic escalation0xa3b78 instead uses Fizmo+player*4+0x1a8, repeated
 * floor(price*11/10), cap9500; paid path0xa4768..0xa4788 increments it.
 * Trinket price bypasses it. Initializer0xa393c clears this count and
 * per-player flags0x160..0x184; manager0x1b5870 dispatches rule slot+0x80.
 * Outer Fizmo reset lifetime remains open. Trinket action sets +player+0x184;
 * no eligibility reader proved, so no once-per-game cap inferred. Purchase
 * cleanup0xa4800 sets +player+0x188; readiness0xa3e58 rejects it. Relight open.
 *
 * Mystery candidates0x64cf30..0x64cf88 include26 at0x64cf74. Selector
 * 0xa4bb8 calls predicates, not prize prices;0xa4c88 calls RNG(channel4,
 * pool size, force_nondeterministic=1), then0xa4cd8 invokes selected action.
 * Anti-repeat reveal means no fixed uniform trinket probability asserted.
 * Item chooser0x1fa4e4..0x1fa698 draws two unowned IDs via RNG channel11,
 * removes first before second draw, scans/wraps for different effect with
 * 100-step bound. Stores IDs+0x64/+0x68;0x1f8b38 -> award0x1f89f0.
 *
 * Calendar: cgame_random RTTI0x6502cc, vtable0x64fc58. Seed0xcc904 uses
 * normalized days since2022-08-07, (days/7+2)%320, table0x64fcf4, then
 * CRC32 0x5cfa08 on LE year with opening-January previous-year correction.
 * Date normalization0xcc4d4 subtracts5/6hours with DST calendar branches;
 * reader uses gettimeofday/localtime, not proof of the host/player timezone.
 * Validity0x4ba664 accepts hardware/checksum/year>2024/month1..12 OR
 * server-time receipt flag0x79b678+0xac. Seed refresh0xccacc,
 * callback0xccb2c registered event160 at0xcd2c8..0xcd2e0; date setter
 * 0x4baee4 emits that event at0x4bb024. Initial seed computed0xccfcc.
 * Fill0xcc9cc uses constant0xf1d8d383 for Competition/flag0; flag1 uses
 * stored calendar seed. New-game0x4a7344 emits77 at0x4a73d4; registration
 * 0x4d6e30 ->callback0x4d6930 ->listener slot+0x3c ->device manager0x7277c
 * ->device slot+0x18 ->0xccb44 fills from cached seed, resets player cursors.
 * Start routine0x4a7414 calls this initializer at0x4a74f0/0x4a75a0/0x4a7630.
 * Automatic weekly refresh on an uninterrupted machine remains unproved.
 * TinyMT32-like initialization0x5d43b4, stream-fill loop0xcca34, length table
 * 0x6501f4 (25 entries): shop4 length50, trinket11 length10. Accessor0xccc1c,
 * wrapper0xccd68, channel reset0xccbac; invalid calendar can use global RNG.
 */

/* Calendar source follow-up -- DUNGEONS_AND_DRAGONS_LE/1.11.0 (2026-11-01).
 * Server handler 0x2bf484 reads "datetime" (0x67d254); nonempty check
 * 0x2bf59c-0x2bf5a8, receipt sets singleton 0x79b678 + 0xac at 0x2bf5c0,
 * then calls clock setter 0x4baee4 at 0x2bf5c8. No seed payload in this path.
 * Validity 0x4ba664 ORs hardware validity with receipt flag at 0x4ba6e4-
 * 0x4ba6f0. RTC probe result 0x84bf94, status/checksum 0x84bf98-0x84bf9a;
 * /dev/i2c-1 slave 0x68, year since 2000 > 24 and month 1..12.
 * Reader 0x4ba5d0 uses 32-bit gettimeofday/localtime; wrapper 0x4bae1c
 * returns zero when invalid. Normalizer 0xcc4d4 stores validity at random
 * object + 0x20c (0xcc4f4); invalid date through 0xcc87c makes 0xcc904
 * return seed zero. Accessor 0xccc1c, fallback 0xcccbc-0xcccec, selects
 * global RNG for invalid-calendar ordinary play, not a fixed week-zero stream.
 * Setter 0x4baee4 accepts 2000..2099 (reject 0x4bb034), emits event 160
 * at 0x4bb024. Editor validator 0x4ba63c, callers 0x44c2f8/0x44c368,
 * has the same range. Leap helper 0xcc36c implements Gregorian 4/100/400;
 * day difference 0xcc624/0xcc87c. Arithmetic forecasts do not qualify the
 * 32-bit live clock beyond 2038. Normal synchronization follow-up below.
 *
 * Continued-operation follow-up: net update 0x2cf97c uses monotonic-ms
 * 0x423944, delta capped at60000, calls retry0x2b6c7c at0x2cf9ec.
 * Retry accepts connection states3..5, exits on receipt+0xac or pending+0xad,
 * accumulates +0xb0 and queues event31 after >59999ms, then resets accumulator.
 * Constructor0x2b78e0 clears receipt; response0x2bf5c0 sets it. These are the
 * only object+0xac writes found in net region0x2b3000..0x2d1000.
 * AgentFullyConfigured event8 handler0x2cf538 -> initial request0x2b885c
 * has the same receipt/pending guards. Event names table0x67acb8;
 * states0x67ab28 name3 CommsDisabled,4 CommsEnabled,5 MachineRegistration.
 * Event31 handler0x2cf288 -> request0x2ccb18; explicit0x2b6334 bypasses
 * receipt but no direct caller/raw pointer reference recovered. Thus normal
 * retry ceases after success; not ongoing weekly synchronization.
 * Seed0xcc904 direct calls only0xccad4(refresh),0xccfe4(construction).
 * Refresh0xccacc stores+8, calls fill0xcc9cc withflag0 at0xccae8 (fixed
 * seed), resets cursors. Newgame0xccb44 usesflag1 (cached calendar seed).
 * Setter emits160 synchronously via0x31df78; earlier listeners may stop
 * propagation. Do not claim active-game streams are unaffected by clock sets.
 * Other direct setter call sites:0x30dcd0,0x356b54,0x4bb0e8,0x4c4140,
 * 0x4c42bc. Adjustment helper0x4bb08c called0x378a28 with +/-3600s;
 * countdown0x3788e4..0x378908, expiry0x378a00. Full exceptional scheduling
 * remains open; none of these establishes routine Sunday seed recomputation.
 */

/* Shop forecast adapter -- DUNGEONS_AND_DRAGONS_LE/1.11.0.
 * SHA256: 2696f6800b4f192bf3edb5d5978a0bcd5bce474ea02f2952deeace5d90926a64.
 * Read-only calculator anchors, native ELF RVAs; no runtime fields:
 * calendar_seed_table 0x64fcf4
 * random_stream_table 0x6501f4
 * shop_item_table 0x64cbb0
 * Shapes/semantics are established in the trinket-shop ledger above.
 */

/* This title retains its in-game image decoder. */

#include "games/spike2/DUNGEONS_AND_DRAGONS_LE/1.11.0/machine_profile.h"

static const machine_switch_t dungeons_and_dragons_le_1_11_0_switches[] = {
    {"C1", "0-SW-0", "DIP 1", 0, 0, 17},
    {"C2", "0-SW-1", "DIP 2", 0, 1, 18},
    {"C3", "0-SW-2", "DIP 3", 0, 2, 19},
    {"C4", "0-SW-3", "DIP 4", 0, 3, 20},
    {"C5", "0-SW-4", "DIP 5", 0, 4, 21},
    {"C6", "0-SW-5", "DIP 6", 0, 5, 22},
    {"C7", "0-SW-6", "DIP 7", 0, 6, 23},
    {"C8", "0-SW-7", "DIP 8", 0, 7, 24},
    {"C9", "0-SW-8", "Service Select", 0, 8, 25, MACHINE_SWITCH_ROLE_SERVICE_SELECT},
    {"C10", "0-SW-9", "Service Plus", 0, 9, 26, MACHINE_SWITCH_ROLE_SERVICE_PLUS},
    {"C11", "0-SW-10", "Service Minus", 0, 10, 27, MACHINE_SWITCH_ROLE_SERVICE_MINUS},
    {"C12", "0-SW-11", "Service Back", 0, 11, 28, MACHINE_SWITCH_ROLE_SERVICE_BACK},
    {"C17", "0-SW-16", "Headphone Detect", 0, 16, 29},
    {"C18", "0-SW-17", "Headphone Kit Cable Detect", 0, 17, 30},
    {"C19", "0-SW-18", "Volume Encoder 1", 0, 18, 31},
    {"C20", "0-SW-19", "Volume Encoder 2", 0, 19, 32},
    {"C24", "0-SW-23", "Coin Door Power Interlock", 0, 23, 33},
    {"90", "1-SW-2", "Action Button", 1, 2, 34, MACHINE_SWITCH_ROLE_LOCKBAR},
    {"103", "1-SW-8", "Ticket Notch", 1, 8, 35},
    {"93", "1-SW-11", "Start Button", 1, 11, 36, MACHINE_SWITCH_ROLE_START},
    {"94", "1-SW-12", "Tournament Start Button", 1, 12, 37, MACHINE_SWITCH_ROLE_TOURNAMENT},
    {"101", "1-SW-14", "Tilt Pendulum", 1, 14, 38, MACHINE_SWITCH_ROLE_TILT},
    {"96", "1-SW-16", "Left Coin", 1, 16, 39, MACHINE_SWITCH_ROLE_COIN_1},
    {"98", "1-SW-17", "Center Coin", 1, 17, 40, MACHINE_SWITCH_ROLE_COIN_2},
    {"97", "1-SW-18", "Right Coin", 1, 18, 41, MACHINE_SWITCH_ROLE_COIN_3},
    {"99", "1-SW-19", "Fourth Coin", 1, 19, 42, MACHINE_SWITCH_ROLE_COIN_4},
    {"100", "1-SW-20", "Fifth Coin", 1, 20, 43, MACHINE_SWITCH_ROLE_COIN_5},
    {"102", "1-SW-21", "Sixth Coin", 1, 21, 44, MACHINE_SWITCH_ROLE_COIN_6},
    {"104", "1-SW-22", "Slam Tilt", 1, 22, 45, MACHINE_SWITCH_ROLE_SLAM_TILT},
    {"40", "8-SW-10", "Dragon Target Left", 8, 10, 46},
    {"41", "8-SW-11", "Dragon Target Center", 8, 11, 47},
    {"42", "8-SW-12", "Dragon Target Right", 8, 12, 48},
    {"37", "8-SW-13", "Left Eject", 8, 13, 49},
    {"24", "8-SW-15", "Up Right Flipper EOS", 8, 15, 50},
    {"11", "8-SW-16", "Left Flipper EOS", 8, 16, 51},
    {"1", "8-SW-17", "Left Outlane", 8, 17, 52},
    {"2", "8-SW-18", "Left Return Lane", 8, 18, 53},
    {"5", "8-SW-19", "Right Return Lane", 8, 19, 54},
    {"6", "8-SW-20", "Right Outlane", 8, 20, 55},
    {"30", "8-SW-21", "Hidden Passage", 8, 21, 56},
    {"31", "8-SW-22", "Secret Door Target", 8, 22, 57},
    {"10", "8-SW-24", "Right Flipper Button", 8, 24, 58, MACHINE_SWITCH_ROLE_FLIPPER_LOWER_RIGHT},
    {"9", "8-SW-25", "Left Flipper Button", 8, 25, 59, MACHINE_SWITCH_ROLE_FLIPPER_LOWER_LEFT},
    {"14", "8-SW-26", "Up Right Flipper Button", 8, 26, 60, MACHINE_SWITCH_ROLE_FLIPPER_UPPER_RIGHT},
    {"13", "8-SW-27", "Shooter Lane-Upper", 8, 27, 61},
    {"22", "8-SW-28", "Shooter Lane", 8, 28, 62},
    {"8", "8-SW-29", "Right Slingshot", 8, 29, 63},
    {"7", "8-SW-30", "Left Slingshot", 8, 30, 64},
    {"12", "8-SW-31", "Right Flipper EOS", 8, 31, 65},
    {"15", "8-SW-32", "Trough 6", 8, 32, 66},
    {"16", "8-SW-33", "Trough 5", 8, 33, 67},
    {"17", "8-SW-34", "Trough 4", 8, 34, 68},
    {"18", "8-SW-35", "Trough 3", 8, 35, 69},
    {"19", "8-SW-36", "Trough 2", 8, 36, 70},
    {"20", "8-SW-37", "Trough 1", 8, 37, 71},
    {"21", "8-SW-38", "Trough Jam", 8, 38, 72},
    {"77", "9-SW-0", "Left Orbit", 9, 0, 73},
    {"78", "9-SW-1", "Left Loop", 9, 1, 74},
    {"79", "9-SW-2", "Right Loop", 9, 2, 75},
    {"80", "9-SW-3", "Top Right Orbit", 9, 3, 76},
    {"65", "9-SW-8", "Dungeon Left Target", 9, 8, 77},
    {"66", "9-SW-9", "Dungeon Right Target", 9, 9, 78},
    {"68", "9-SW-11", "Critical Hit Target", 9, 11, 79},
    {"70", "9-SW-13", "Spinner Opto", 9, 13, 80},
    {"71", "9-SW-14", "Top VUK", 9, 14, 81},
    {"72", "9-SW-15", "Dragon Jaw", 9, 15, 82},
    {"48", "9-SW-16", "Dragon Hold Stack", 9, 16, 83},
    {"56", "9-SW-17", "Dungeon Opto-Upper", 9, 17, 84},
    {"57", "9-SW-18", "Dungeon Opto-Lower", 9, 18, 85},
    {"58", "9-SW-19", "Cube Enter Opto", 9, 19, 86},
    {"59", "9-SW-20", "Bottom Right Orbit Opto", 9, 20, 87},
    {"60", "9-SW-21", "Center Ramp Opto", 9, 21, 88},
    {"61", "9-SW-22", "Right Ramp Opto", 9, 22, 89},
    {"62", "9-SW-23", "Left Ramp Opto", 9, 23, 90},
    {"44", "9-SW-28", "Dragon Hold 1", 9, 28, 91},
    {"45", "9-SW-29", "Dragon Hold 2", 9, 29, 92},
    {"46", "9-SW-30", "Dragon Hold 3", 9, 30, 93},
    {"47", "9-SW-31", "Dragon Hold 4", 9, 31, 94},
    {"50", "10-SW-0", "Dragon LR Away", 10, 0, 95},
    {"51", "10-SW-1", "Dragon LR Home", 10, 1, 96},
    {"52", "10-SW-2", "Dragon UD Home", 10, 2, 97},
    {"", "9-SW-32", "Magnet Virtual CB", 9, 32, 98},
    {"", "9-SW-63", "Virtual Up Post Reflex", 9, 63, 99},
    {"", "10-SW-11", "Dragon LR Reset Detected", 10, 11, 100},
    {"", "10-SW-15", "Dragon UD Reset Detected", 10, 15, 101},

    {"T1", "12-SW-4", "Topper Gold", 12, 4, 102},
    {"T2", "12-SW-5", "Topper Teeth", 12, 5, 103},
    {"T3", "12-SW-6", "Topper Closed", 12, 6, 104},
};

static const machine_switch_anchors_t dungeons_and_dragons_le_1_11_0_switch_anchors = {
    .switch_array_ptr_va = 0x7f6344ULL,
    .switch_count_ptr_va = 0x8471a4ULL,
    .channel_idle_base_va = 0x7f6368ULL,
    .channel_idle_stride = 0xa0ULL,
    .read_switch_state_va = 0x31e654ULL,
    .translate_switch_va = 0x31f1f0ULL,
    /* ARM32 uses
     * switch storage and pipeline anchors directly. */
    .switch_ok_gate_va = 0,
    /* Exact-image twins and BN register/entry layout inspection; diagnostic only. */
    .switch_event_enqueue_va = 0x31f2fcULL,
    .switch_event_dispatch_va = 0x31ef58ULL,
    .switch_event_schedule_va = 0x31eec4ULL,
};

static const machine_frame_timer_profile_t
dungeons_and_dragons_le_1_11_0_frame_timer = {
    .callback_va = 0x4d7fccULL,
    .callback_argument_va = 0x7f5858ULL,
    .proc_dispatch_va = 0x465d38ULL,
    .verified = 1,
};

static const machine_radium_text_profile_t
dungeons_and_dragons_le_1_11_0_radium_text = {
    .render_va = 0x56d344ULL,
    .vtable_address_point_va = 0x70cb78ULL,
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

static const machine_nodebus_slot_t dungeons_and_dragons_le_1_11_0_nodebus_slots[] = {
    {0,  0x00140040u, NODEBUS_SLOT_ROLE_CPU_BRIDGE},
    {1,  0x042D502Bu, NODEBUS_SLOT_ROLE_PINNODE},
    {4,  0x00140040u, NODEBUS_SLOT_ROLE_QR_READER},
    {7,  0x2C40102Bu, NODEBUS_SLOT_ROLE_WS2812NODE},
    {8,  0x2C40102Bu, NODEBUS_SLOT_ROLE_PINNODE},
    {9,  0x2C40102Bu, NODEBUS_SLOT_ROLE_PINNODE},
    {10, 0x2C40102Bu, NODEBUS_SLOT_ROLE_SPI_SERVO},
};

static const machine_nodebus_optional_slot_t
dungeons_and_dragons_le_1_11_0_optional_nodebus_slots[] = {
    {
        .slot = {12, 0x2C40102Bu, NODEBUS_SLOT_ROLE_PINNODE},
        .package_id = "dnd_mimic_topper",
        .label = "Mimic Chest Topper",
        .enable_config_key = "nodebus_dnd_topper",
        .enabled_by_default = 0,
        .feature = NODEBUS_OPTIONAL_FEATURE_TOPPER,
        .identity = NODEBUS_OPTIONAL_IDENTITY_NONE,
        .factory = NODEBUS_OPTIONAL_FACTORY_NONE,
        .signing = NODEBUS_OPTIONAL_SIGNING_ZERO,
        .output_index_mask = 0x00ffu,
    },
};

/* No synthesized factory calibration block: target 0x4aacc4 copies the
 * 64-byte record and checks its magic for only two direct callers,
 * MenuPageNodeBoardTest (0x42a5c8) and MenuPageNbdBaseImage (0x5384b8).
 * Neither reads calibration fields; both collect invalid-board warnings.
 * The writer 0x4aad90 has no incoming calls or data references. Keep missing
 * factory data visible to the guest; Dragon calibration uses its own path. */

static const machine_nodebus_lighting_application_t dungeons_and_dragons_le_1_11_0_nodebus_lighting[] = {
    {1, "da4dae9192680559ad3cef3b2a18cfcce9e919f38a56b69539a9ebbdccd23f68"},
    {8, "56f3848aaa3c4f8d21492770d5c1e577643223c4997b31b3b9688535bccd07f5"},
    {9, "56f3848aaa3c4f8d21492770d5c1e577643223c4997b31b3b9688535bccd07f5"},

    {7, "c0ac8aa1b9171d98e61bf7c5610c558e1a1b5802a0f774f409ab80a703513a4a"},
};

/* Execute target header transform 0x5ceed8 and version reader 0x5cf7b4
 * on the exact bundled images, with 1.10.0/1.37.0 as a control. V0 is
 * the application type, not the trailing version component. The generic
 * runtime reader reaches stage 4 but cannot follow this heap-backed list;
 * explicit versions preserve the measured FE identity without claiming
 * successful generic discovery or qualifying a native board model. */
static const machine_nodebus_slot_version_t dungeons_and_dragons_le_1_11_0_node_versions[] = {
    {1, 1, 41, 0, 1},  /* pinnode */
    {4, 1, 41, 0, 3},  /* node4 */
    {7, 1, 41, 0, 5},  /* ws2812node */
    {8, 1, 41, 0, 1},  /* pinnode */
    {9, 1, 41, 0, 1},  /* pinnode */
    {10, 1, 41, 0, 13}, /* tmc5041node */
    {12, 1, 41, 0, 4},  /* optional coil4node; exact FE handler 0x2878 */
};

static const machine_nodebus_profile_t dungeons_and_dragons_le_1_11_0_nodebus = {
    .lighting_applications = dungeons_and_dragons_le_1_11_0_nodebus_lighting,
    .lighting_application_count = sizeof(dungeons_and_dragons_le_1_11_0_nodebus_lighting) / sizeof(dungeons_and_dragons_le_1_11_0_nodebus_lighting[0]),

    /* sub_384238 indexes 32 records; sub_384268 scans active +0x0c.
     * The classifier sub_4a8d0c uses key1 +0x58 and chip-table key2 +8;
     * sub_398454 follows the firmware list through next +0x3c.
     * These are static anchors; runtime reader qualification is separate. */
    .node_record_base_va        = 0x842030ULL,
    .node_record_stride         = 0xe0ULL,
    .node_record_active_off     = 0x0cULL,
    .firmware_list_head_va      = 0x844404ULL,
    .node_send_counter_va       = 0x8887e4ULL,
    .node_status_ok_patch_va     = 0x4a8fbcULL,
    .lpc_chip_vtable_va          = 0x6b47d4ULL,
    .lpc_chip_vtable_count       = 27,
    .lpc_chip_vtable_stride      = 0x20ULL,
    .lpc_chip_vtable_chip_id_off = 0x0ULL,
    .lpc_chip_vtable_key2_off    = 0x8ULL,
    .firmware_v1 = 0x01,
    .firmware_v2 = 0x29,
    .firmware_v3 = 0x00,
    .firmware_v0 = 0x00,
    .slot_versions = dungeons_and_dragons_le_1_11_0_node_versions,
    .slot_version_count = sizeof(dungeons_and_dragons_le_1_11_0_node_versions) /
                          sizeof(dungeons_and_dragons_le_1_11_0_node_versions[0]),
    .populated_slots = dungeons_and_dragons_le_1_11_0_nodebus_slots,
    .populated_slot_count = sizeof(dungeons_and_dragons_le_1_11_0_nodebus_slots) /
                            sizeof(dungeons_and_dragons_le_1_11_0_nodebus_slots[0]),
    .optional_slots = dungeons_and_dragons_le_1_11_0_optional_nodebus_slots,
    .optional_slot_count = sizeof(dungeons_and_dragons_le_1_11_0_optional_nodebus_slots) /
                           sizeof(dungeons_and_dragons_le_1_11_0_optional_nodebus_slots[0]),
    .runtime_offsets_verified = 0,
};

static const machine_bl_patch_t dungeons_and_dragons_le_1_11_0_factory_config_bl_sites[] = {
    {"factory_key_gate_1", 0x2aa4f4ULL, 0xeb087a1eu},
    {"factory_key_gate_2", 0x3807d0ULL, 0xeb052167u},
    {"factory_key_gate_3", 0x398d4cULL, 0xeb04c008u},
    {"factory_key_gate_4", 0x42c22cULL, 0xeb0272d0u},
    {"factory_key_gate_5", 0x4e41fcULL, 0xebff92dcu},
};

static const machine_word_patch_t dungeons_and_dragons_le_1_11_0_runtime_word_patches[] = {
    {"game_sd_validation_error_latch", 0x507318ULL, 0xe5d00005u, 0xe3a00000u},
    {"game_sd_validation_sequence_ret1", 0x507d0cULL, 0xe92d4010u, 0xe3a00001u},
    {"game_sd_validation_sequence_bx_lr", 0x507d10ULL, 0xe1a04000u, 0xe12fff1eu},
    {"game_sd_validation_error_setter", 0x5083d8ULL, 0xe3a03001u, 0xe3a03000u},
};

static const machine_word_patch_t dungeons_and_dragons_le_1_11_0_local_ic_word_patches[] = {
    {"image_cache_idle_retention", 0x515c94ULL, 0xe352003cu, 0xe3520c23u},
    {"image_cache_request_initial_load", 0x519744ULL, 0xe5cb3010u, 0xe3a03001u},
    {"image_cache_pending_no_error", 0x519748ULL, 0xe5cb3011u, 0xe1cb31b0u},
    {"image_cache_wake_initial_worker", 0x516988ULL, 0xea000002u, 0xe5c430e8u},
    {"stbi_codelength_build_per_zbuf", 0x5e13f0ULL, 0xe59f0178u, 0xe2850020u},
    {"stbi_codelength_decode_per_zbuf", 0x5e1428ULL, 0xe59f1140u, 0xe2851020u},
    {"ic_not_registered_notification", 0x396f3cULL, 0x03a04040u, 0x03a04000u},
    {"ic_offline_notification", 0x396f48ULL, 0x03a04080u, 0x03a04000u},

    /* After a character reply, refresh player slots 1..4. The exact-image
     * .plt/.text alignment gap at 0x176c8..0x176ff supplies guarded storage. */
    {"dnd_reload_reply", 0x2c53f0ULL, 0xeaffffaau, 0xeaf548b4u},
    {"dnd_reload_176c8", 0x176c8ULL, 0x00000000u, 0xe92d407fu},
    {"dnd_reload_176cc", 0x176ccULL, 0x00000000u, 0xe3a00007u},
    {"dnd_reload_176d0", 0x176d0ULL, 0x00000000u, 0xeb016d79u},
    {"dnd_reload_176d4", 0x176d4ULL, 0x00000000u, 0xe1a04000u},
    {"dnd_reload_176d8", 0x176d8ULL, 0x00000000u, 0xe3a05001u},
    {"dnd_reload_176dc", 0x176dcULL, 0x00000000u, 0xe1a00004u},
    {"dnd_reload_176e0", 0x176e0ULL, 0x00000000u, 0xe1a01005u},
    {"dnd_reload_176e4", 0x176e4ULL, 0x00000000u, 0xeb02dfc1u},
    {"dnd_reload_176e8", 0x176e8ULL, 0x00000000u, 0xe2855001u},
    {"dnd_reload_176ec", 0x176ecULL, 0x00000000u, 0xe3550005u},
    {"dnd_reload_176f0", 0x176f0ULL, 0x00000000u, 0xbafffff9u},
    {"dnd_reload_176f4", 0x176f4ULL, 0x00000000u, 0xe8bd407fu},
    {"dnd_reload_176f8", 0x176f8ULL, 0x00000000u, 0xea0ab6e8u},
};

static const machine_patch_profile_t dungeons_and_dragons_le_1_11_0_patch_profile = {
    .factory_config_bl_sites = dungeons_and_dragons_le_1_11_0_factory_config_bl_sites,
    .factory_config_bl_site_count = sizeof(dungeons_and_dragons_le_1_11_0_factory_config_bl_sites) /
                                    sizeof(dungeons_and_dragons_le_1_11_0_factory_config_bl_sites[0]),
    .runtime_word_patches = dungeons_and_dragons_le_1_11_0_runtime_word_patches,
    .runtime_word_patch_count = sizeof(dungeons_and_dragons_le_1_11_0_runtime_word_patches) /
                                sizeof(dungeons_and_dragons_le_1_11_0_runtime_word_patches[0]),
    .local_ic_word_patches = dungeons_and_dragons_le_1_11_0_local_ic_word_patches,
    .local_ic_word_patch_count = sizeof(dungeons_and_dragons_le_1_11_0_local_ic_word_patches) /
                                 sizeof(dungeons_and_dragons_le_1_11_0_local_ic_word_patches[0]),
    .runtime_patches_verified = 1,
};

static const machine_eeprom_marker_repair_t dungeons_and_dragons_le_1_11_0_eeprom_marker_repairs[] = {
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

static const char *const dungeons_and_dragons_le_1_11_0_device_names[] = {
    "TROUGH", "AUTO PLUNGER", "TOP VUK", "LEFT EJECT",
    "DRAGON LOCK", "DRAGON JAM", "VAPOR BALLS REMOVED",
    "DRAGON LOCK LOADER",
};

static const machine_start_diag_profile_t dungeons_and_dragons_le_1_11_0_start_diag = {
    .phase_mask_va = 0x83969aULL,
    /* Exact target 0x4d6f9c allocates a five-byte bitmap and stores its heap
     * pointer at 0x84d0d4. The current diagnostic field reads eight INLINE
     * bytes, so the older base+4 convention would report two pointers as bits.
     * Leave this incompatible readback absent rather than inventing a bitmap. */
    .personality_bitmap_va = 0,
    .installed_balls_va = 0x715788ULL,
    .device_table_va = 0x735f48ULL,
    .device_stride = 0x28,
    .device_obj_off = 0x00,
    .device_count_off = 0x17,
    .device_name_off = 0x1c,
    .device_first = 1,
    .device_last = 8,
    .device_names = dungeons_and_dragons_le_1_11_0_device_names,
    .device_name_count = sizeof(dungeons_and_dragons_le_1_11_0_device_names) /
                         sizeof(dungeons_and_dragons_le_1_11_0_device_names[0]),
    /* Target handler and its two count stores preserve the diagnostic register contract. */
    .device_update_va = 0x3642f4ULL,
    .device_increment_va = 0x364734ULL,
    .device_decrement_va = 0x3647a0ULL,
    /* Clears pending 0x10, scans this row and dispatches its physical callbacks. */
    .device_tick_va = 0x360bb4ULL,
    .verified = 1,
};

static const machine_event_queue_profile_t dungeons_and_dragons_le_1_11_0_event_queue = {
    .queue_state_va = 0x849e98ULL,
    .queue_state_size = 0xd8,
    .head_ptr_off = 0x00,
    .current_ptr_off = 0x04,
    .tail_ptr_off = 0xd0,
    .free_ptr_off = 0xd4,
    .entry_size = 0x140,
    .entry_id_off = 0x00,
    .entry_flags_off = 0x02,
    .entry_previous_off = 0x80,
    .entry_next_off = 0x84,
    .entry_ticks_off = 0x88,
    .verified = 1,
};

static const machine_profile_probe_t dungeons_and_dragons_le_1_11_0_probes[] = {
    {
        .tag = "ball_devices_ready",
        .root_va = 0x840a46ULL,
        .width = 1,
    },

    {
        .tag = "dragon_lock_accounted",
        .root_va = 0x736010ULL,
        .offsets = {0, 0x1a},
        .dereference_count = 1,
        .width = 1,
    },
};

static const machine_profile_probe_profile_t dungeons_and_dragons_le_1_11_0_probe_profile = {
    .probes = dungeons_and_dragons_le_1_11_0_probes,
    .probe_count = sizeof(dungeons_and_dragons_le_1_11_0_probes) /
                   sizeof(dungeons_and_dragons_le_1_11_0_probes[0]),
    .verified = 1,
};

/* Opt-in read-only trace points at exact target function entries. Their
 * readers and register contracts also establish the diagnostic anchors above.
 * Zero filter masks retain every hit only when a host selects these tags. */
static const machine_guest_trace_point_t dungeons_and_dragons_le_1_11_0_trace_points[] = {
    { .tag = "switch_translate", .address = 0x31f1f0ULL },
    { .tag = "ball_device_update", .address = 0x3642f4ULL },
};

static const machine_guest_trace_profile_t dungeons_and_dragons_le_1_11_0_guest_trace = {
    .points = dungeons_and_dragons_le_1_11_0_trace_points,
    .point_count = sizeof(dungeons_and_dragons_le_1_11_0_trace_points) /
                   sizeof(dungeons_and_dragons_le_1_11_0_trace_points[0]),
    .verified = 1,
};

static const char *const dungeons_and_dragons_le_1_11_0_rest_closed_switch_ids[] = {
    "44",
    "45",
    "46",
    "51",
    /* The chest starts shut. The host's first position report must not
     * create a switch transition that cancels boot fast-forward. */
    "T3",
    "C1", "C2", "C3", "C4", "C5", "C6", "C7", "C8",
    NULL,
};

static const char *const dungeons_and_dragons_le_1_11_0_rest_open_switch_ids[] = {
    "15",
    NULL,
};

static const machine_driver_t dungeons_and_dragons_le_1_11_0_drivers[] = {
    {"1", "8-DR-1", "Trough", 8, 1, MACHINE_DRIVER_COIL},
    {"2", "8-DR-4", "Auto Plunger", 8, 4, MACHINE_DRIVER_COIL},
    {"3", "8-DR-5", "Left Flipper", 8, 5, MACHINE_DRIVER_COIL},
    {"4", "8-DR-0", "Right Flipper", 8, 0, MACHINE_DRIVER_COIL},
    {"5", "8-DR-3", "Left Slingshot", 8, 3, MACHINE_DRIVER_COIL},
    {"6", "8-DR-2", "Right Slingshot", 8, 2, MACHINE_DRIVER_COIL},
    {"7", "1-DR-0", "Shaker Motor", 1, 0, MACHINE_DRIVER_MOTOR},
    {"8", "8-DR-6", "Shield", 8, 6, MACHINE_DRIVER_COIL},
    {"9", "8-DR-7", "Up Right Flipper", 8, 7, MACHINE_DRIVER_COIL},
    {"10", "8-DR-8", "Left Eject", 8, 8, MACHINE_DRIVER_COIL},
    {"11", "9-DR-6", "Up Post", 9, 6, MACHINE_DRIVER_COIL},
    {"12", "9-DR-3", "Dragon VUK", 9, 3, MACHINE_DRIVER_COIL},
    {"13", "9-DR-0", "Diverter", 9, 0, MACHINE_DRIVER_COIL},
    {"14", "9-DR-5", "Up/Down Ramp", 9, 5, MACHINE_DRIVER_COIL},
    {"15", "9-DR-2", "Magnet", 9, 2, MACHINE_DRIVER_MAGNET},
    {"16", "9-DR-7", "Dungeon", 9, 7, MACHINE_DRIVER_COIL},
    {"18", "9-DR-8", "Top VUK", 9, 8, MACHINE_DRIVER_COIL},
    {"33", "1-DR-2", "Coin Meter", 1, 2, MACHINE_DRIVER_DIGITAL},
    {"34", "1-DR-3", "Ticket Meter", 1, 3, MACHINE_DRIVER_DIGITAL},
    {"35", "1-DR-4", "Ticket Dispenser", 1, 4, MACHINE_DRIVER_DIGITAL},

    {"401", "10-MTR-A", "Dragon Lt/Rt Stepper", 10, 0, MACHINE_DRIVER_SERVO},
    {"402", "10-MTR-B", "Dragon Up/Dn Stepper", 10, 1, MACHINE_DRIVER_SERVO},

    {"403", "12-MOTOR-2", "Mimic Chest Topper Motor", 12, 2, MACHINE_DRIVER_MOTOR},
};

static const machine_lamp_t dungeons_and_dragons_le_1_11_0_lamps[] = {
    {"", "0-LP-0",  "BACKBOX GI", 0, 0, MACHINE_LAMP_GI},
    {"1", "1-LP-0",  "Coin Enable", 1, 0, MACHINE_LAMP_DIGITAL},
    {"2", "1-LP-2",  "Start Button", 1, 2, MACHINE_LAMP_FEATURE},
    {"3", "1-LP-3",  "Tournament Start", 1, 3, MACHINE_LAMP_FEATURE},
    {"4", "1-LP-5",  "Action Button-R", 1, 5, MACHINE_LAMP_RGB_R},
    {"5", "1-LP-4",  "Action Button-G", 1, 4, MACHINE_LAMP_RGB_G},
    {"6", "1-LP-7",  "Action Button-B", 1, 7, MACHINE_LAMP_RGB_B},

    {"350", "1-LP-9",  "Shooter Knob-R", 1, 9, MACHINE_LAMP_RGB_R},
    {"351", "1-LP-10", "Shooter Knob-G", 1, 10, MACHINE_LAMP_RGB_G},
    {"352", "1-LP-11", "Shooter Knob-B", 1, 11, MACHINE_LAMP_RGB_B},
    {"11", "8-LP-47",  "Left Outlane", 8, 47, MACHINE_LAMP_FEATURE},
    {"12", "8-LP-48",  "Left Return Lane", 8, 48, MACHINE_LAMP_FEATURE},
    {"13", "8-LP-51",  "Right Return Lane", 8, 51, MACHINE_LAMP_FEATURE},
    {"14", "8-LP-52",  "Right Outlane", 8, 52, MACHINE_LAMP_FEATURE},
    {"16", "8-LP-49",  "Shield", 8, 49, MACHINE_LAMP_FEATURE},
    {"17", "8-LP-50",  "Shoot Again", 8, 50, MACHINE_LAMP_FEATURE},
    {"22", "8-LP-41",  "White 1-R", 8, 41, MACHINE_LAMP_RGB_R},
    {"23", "8-LP-42",  "White 1-G", 8, 42, MACHINE_LAMP_RGB_G},
    {"24", "8-LP-43",  "White 1-B", 8, 43, MACHINE_LAMP_RGB_B},
    {"25", "8-LP-8",  "Orange 2-R", 8, 8, MACHINE_LAMP_RGB_R},
    {"26", "8-LP-9",  "Orange 2-G", 8, 9, MACHINE_LAMP_RGB_G},
    {"27", "8-LP-10",  "Orange 2-B", 8, 10, MACHINE_LAMP_RGB_B},
    {"28", "8-LP-44",  "Greenest-R", 8, 44, MACHINE_LAMP_RGB_R},
    {"29", "8-LP-45",  "Greenest-G", 8, 45, MACHINE_LAMP_RGB_G},
    {"30", "8-LP-46",  "Greenest-B", 8, 46, MACHINE_LAMP_RGB_B},
    {"31", "8-LP-11",  "Blue 2-R", 8, 11, MACHINE_LAMP_RGB_R},
    {"32", "8-LP-12",  "Blue 2-G", 8, 12, MACHINE_LAMP_RGB_G},
    {"33", "8-LP-13",  "Blue 2-B", 8, 13, MACHINE_LAMP_RGB_B},
    {"34", "8-LP-38",  "Blue 1-R", 8, 38, MACHINE_LAMP_RGB_R},
    {"35", "8-LP-39",  "Blue 1-G", 8, 39, MACHINE_LAMP_RGB_G},
    {"36", "8-LP-40",  "Blue 1-B", 8, 40, MACHINE_LAMP_RGB_B},
    {"37", "8-LP-35",  "West Gate-R", 8, 35, MACHINE_LAMP_RGB_R},
    {"38", "8-LP-36",  "West Gate-G", 8, 36, MACHINE_LAMP_RGB_G},
    {"39", "8-LP-37",  "West Gate-B", 8, 37, MACHINE_LAMP_RGB_B},
    {"40", "8-LP-14",  "Dark Hold-R", 8, 14, MACHINE_LAMP_RGB_R},
    {"41", "8-LP-15",  "Dark Hold-G", 8, 15, MACHINE_LAMP_RGB_G},
    {"42", "8-LP-16",  "Dark Hold-B", 8, 16, MACHINE_LAMP_RGB_B},
    {"43", "8-LP-17",  "Orange 1-R", 8, 17, MACHINE_LAMP_RGB_R},
    {"44", "8-LP-18",  "Orange 1-G", 8, 18, MACHINE_LAMP_RGB_G},
    {"45", "8-LP-19",  "Orange 1-B", 8, 19, MACHINE_LAMP_RGB_B},
    {"46", "8-LP-20",  "White 2-R", 8, 20, MACHINE_LAMP_RGB_R},
    {"47", "8-LP-21",  "White 2-G", 8, 21, MACHINE_LAMP_RGB_G},
    {"48", "8-LP-22",  "White 2-B", 8, 22, MACHINE_LAMP_RGB_B},
    {"49", "8-LP-23",  "Kobold Mining Town-R", 8, 23, MACHINE_LAMP_RGB_R},
    {"50", "8-LP-24",  "Kobold Mining Town-G", 8, 24, MACHINE_LAMP_RGB_G},
    {"51", "8-LP-25",  "Kobold Mining Town-B", 8, 25, MACHINE_LAMP_RGB_B},
    {"52", "8-LP-26",  "Purple 2-R", 8, 26, MACHINE_LAMP_RGB_R},
    {"53", "8-LP-27",  "Purple 2-G", 8, 27, MACHINE_LAMP_RGB_G},
    {"54", "8-LP-28",  "Purple 2-B", 8, 28, MACHINE_LAMP_RGB_B},
    {"55", "8-LP-32",  "Arabel-R", 8, 32, MACHINE_LAMP_RGB_R},
    {"56", "8-LP-33",  "Arabel-G", 8, 33, MACHINE_LAMP_RGB_G},
    {"57", "8-LP-34",  "Arabel-B", 8, 34, MACHINE_LAMP_RGB_B},
    {"58", "8-LP-29",  "Purple 1-R", 8, 29, MACHINE_LAMP_RGB_R},
    {"59", "8-LP-30",  "Purple 1-G", 8, 30, MACHINE_LAMP_RGB_G},
    {"60", "8-LP-31",  "Purple 1-B", 8, 31, MACHINE_LAMP_RGB_B},
    {"62", "8-LP-56",  "New Character 1", 8, 56, MACHINE_LAMP_FEATURE},
    {"63", "8-LP-64",  "New Character 2", 8, 64, MACHINE_LAMP_FEATURE},
    {"64", "8-LP-91",  "New Character 3", 8, 91, MACHINE_LAMP_FEATURE},
    {"66", "8-LP-57",  "Ritual", 8, 57, MACHINE_LAMP_FEATURE},
    {"67", "8-LP-65",  "Undermountain", 8, 65, MACHINE_LAMP_FEATURE},
    {"68", "8-LP-95",  "Rescue King", 8, 95, MACHINE_LAMP_FEATURE},
    {"69", "8-LP-66",  "Blue 3-R", 8, 66, MACHINE_LAMP_RGB_R},
    {"70", "8-LP-67",  "Blue 3-G", 8, 67, MACHINE_LAMP_RGB_G},
    {"71", "8-LP-68",  "Blue 3-B", 8, 68, MACHINE_LAMP_RGB_B},
    {"72", "8-LP-61",  "Dragonspear Castle-R", 8, 61, MACHINE_LAMP_RGB_R},
    {"73", "8-LP-62",  "Dragonspear Castle-G", 8, 62, MACHINE_LAMP_RGB_G},
    {"74", "8-LP-63",  "Dragonspear Castle-B", 8, 63, MACHINE_LAMP_RGB_B},
    {"75", "8-LP-58",  "Orange 3-R", 8, 58, MACHINE_LAMP_RGB_R},
    {"76", "8-LP-59",  "Orange 3-G", 8, 59, MACHINE_LAMP_RGB_G},
    {"77", "8-LP-60",  "Orange 3-B", 8, 60, MACHINE_LAMP_RGB_B},
    {"78", "8-LP-88",  "White 3-R", 8, 88, MACHINE_LAMP_RGB_R},
    {"79", "8-LP-89",  "White 3-G", 8, 89, MACHINE_LAMP_RGB_G},
    {"80", "8-LP-90",  "White 3-B", 8, 90, MACHINE_LAMP_RGB_B},
    {"81", "8-LP-92",  "Gauntlgrym-R", 8, 92, MACHINE_LAMP_RGB_R},
    {"82", "8-LP-93",  "Gauntlgrym-G", 8, 93, MACHINE_LAMP_RGB_G},
    {"83", "8-LP-94",  "Gauntlgrym-B", 8, 94, MACHINE_LAMP_RGB_B},
    {"84", "8-LP-77",  "Purple 3-R", 8, 77, MACHINE_LAMP_RGB_R},
    {"85", "8-LP-78",  "Purple 3-G", 8, 78, MACHINE_LAMP_RGB_G},
    {"86", "8-LP-79",  "Purple 3-B", 8, 79, MACHINE_LAMP_RGB_B},
    {"88", "8-LP-80",  "Hidden TEMPLE", 8, 80, MACHINE_LAMP_FEATURE},
    {"89", "8-LP-53",  "Secret Door", 8, 53, MACHINE_LAMP_FEATURE},
    {"91", "8-LP-54",  "Double Scoring", 8, 54, MACHINE_LAMP_FEATURE},
    {"92", "8-LP-69",  "Chest 1-R", 8, 69, MACHINE_LAMP_RGB_R},
    {"93", "8-LP-70",  "Chest 1-G", 8, 70, MACHINE_LAMP_RGB_G},
    {"94", "8-LP-71",  "Chest 1-B", 8, 71, MACHINE_LAMP_RGB_B},
    {"95", "8-LP-72",  "Mimic 2-R", 8, 72, MACHINE_LAMP_RGB_R},
    {"96", "8-LP-73",  "Mimic 2-G", 8, 73, MACHINE_LAMP_RGB_G},
    {"97", "8-LP-74",  "Mimic 2-B", 8, 74, MACHINE_LAMP_RGB_B},
    {"98", "8-LP-75",  "Fizmo", 8, 75, MACHINE_LAMP_FEATURE},
    {"99", "8-LP-76",  "Treasure", 8, 76, MACHINE_LAMP_FEATURE},
    {"101", "9-LP-58",  "Left Orbit 1-R", 9, 58, MACHINE_LAMP_RGB_R},
    {"102", "9-LP-59",  "Left Orbit 1-G", 9, 59, MACHINE_LAMP_RGB_G},
    {"103", "9-LP-60",  "Left Orbit 1-B", 9, 60, MACHINE_LAMP_RGB_B},
    {"104", "9-LP-61",  "Left Orbit 2-R", 9, 61, MACHINE_LAMP_RGB_R},
    {"105", "9-LP-62",  "Left Orbit 2-G", 9, 62, MACHINE_LAMP_RGB_G},
    {"106", "9-LP-63",  "Left Orbit 2-B", 9, 63, MACHINE_LAMP_RGB_B},
    {"107", "9-LP-53",  "Cube", 9, 53, MACHINE_LAMP_FEATURE},
    {"111", "9-LP-66",  "Dragon Tgt Left", 9, 66, MACHINE_LAMP_FEATURE},
    {"112", "9-LP-65",  "Dragon Tgt Cent", 9, 65, MACHINE_LAMP_FEATURE},
    {"113", "9-LP-64",  "Dragon Tgt Right", 9, 64, MACHINE_LAMP_FEATURE},
    {"114", "9-LP-74",  "(D)RAGON", 9, 74, MACHINE_LAMP_FEATURE},
    {"115", "9-LP-73",  "D(R)AGON", 9, 73, MACHINE_LAMP_FEATURE},
    {"116", "9-LP-72",  "DR(A)GON", 9, 72, MACHINE_LAMP_FEATURE},
    {"117", "9-LP-57",  "DRA(G)ON", 9, 57, MACHINE_LAMP_FEATURE},
    {"118", "9-LP-56",  "DRAG(O)N", 9, 56, MACHINE_LAMP_FEATURE},
    {"119", "9-LP-48",  "DRAGO(N) ", 9, 48, MACHINE_LAMP_FEATURE},
    {"128", "9-LP-67",  "Dragon Eyes", 9, 67, MACHINE_LAMP_FEATURE},
    {"129", "9-LP-68",  "Dragon Head", 9, 68, MACHINE_LAMP_FEATURE},
    {"130", "8-LP-82",  "Dungeon Arrow R", 8, 82, MACHINE_LAMP_RGB_R},
    {"131", "8-LP-83",  "Dungeon Arrow G", 8, 83, MACHINE_LAMP_RGB_G},
    {"132", "8-LP-84",  "Dungeon Arrow B", 8, 84, MACHINE_LAMP_RGB_B},
    {"135", "9-LP-9",  "Left Loop 1-R", 9, 9, MACHINE_LAMP_RGB_R},
    {"136", "9-LP-10",  "Left Loop 1-G", 9, 10, MACHINE_LAMP_RGB_G},
    {"137", "9-LP-11",  "Left Loop 1-B", 9, 11, MACHINE_LAMP_RGB_B},
    {"138", "9-LP-12",  "Left Loop 2-R", 9, 12, MACHINE_LAMP_RGB_R},
    {"139", "9-LP-13",  "Left Loop 2-G", 9, 13, MACHINE_LAMP_RGB_G},
    {"140", "9-LP-14",  "Left Loop 2-B", 9, 14, MACHINE_LAMP_RGB_B},
    {"141", "9-LP-15",  "Super Jackpot", 9, 15, MACHINE_LAMP_FEATURE},
    {"142", "9-LP-16",  "Dungeon", 9, 16, MACHINE_LAMP_FEATURE},
    {"143", "9-LP-44",  "Dungeon Left Tgt", 9, 44, MACHINE_LAMP_FEATURE},
    {"144", "9-LP-41",  "Center Ramp 1-R", 9, 41, MACHINE_LAMP_RGB_R},
    {"145", "9-LP-42",  "Center Ramp 1-G", 9, 42, MACHINE_LAMP_RGB_G},
    {"146", "9-LP-43",  "Center Ramp 1-B", 9, 43, MACHINE_LAMP_RGB_B},
    {"147", "9-LP-45",  "Center Ramp 2-R", 9, 45, MACHINE_LAMP_RGB_R},
    {"148", "9-LP-46",  "Center Ramp 2-G", 9, 46, MACHINE_LAMP_RGB_G},
    {"149", "9-LP-47",  "Center Ramp 2-B", 9, 47, MACHINE_LAMP_RGB_B},
    {"150", "9-LP-40",  "Critical Hit", 9, 40, MACHINE_LAMP_FEATURE},
    {"152", "9-LP-37",  "Spinner 1-R", 9, 37, MACHINE_LAMP_RGB_R},
    {"153", "9-LP-38",  "Spinner 1-G", 9, 38, MACHINE_LAMP_RGB_G},
    {"154", "9-LP-39",  "Spinner 1-B", 9, 39, MACHINE_LAMP_RGB_B},
    {"155", "9-LP-18",  "Spinner 2-R", 9, 18, MACHINE_LAMP_RGB_R},
    {"156", "9-LP-19",  "Spinner 2-G", 9, 19, MACHINE_LAMP_RGB_G},
    {"157", "9-LP-20",  "Spinner 2-B", 9, 20, MACHINE_LAMP_RGB_B},
    {"158", "9-LP-8",  "Light Dungeon", 9, 8, MACHINE_LAMP_FEATURE},
    {"159", "9-LP-34",  "Right Loop 1-R", 9, 34, MACHINE_LAMP_RGB_R},
    {"160", "9-LP-35",  "Right Loop 1-G", 9, 35, MACHINE_LAMP_RGB_G},
    {"161", "9-LP-36",  "Right Loop 1-B", 9, 36, MACHINE_LAMP_RGB_B},
    {"162", "9-LP-31",  "Right Loop 2-R", 9, 31, MACHINE_LAMP_RGB_R},
    {"163", "9-LP-32",  "Right Loop 2-G", 9, 32, MACHINE_LAMP_RGB_G},
    {"164", "9-LP-33",  "Right Loop 2-B", 9, 33, MACHINE_LAMP_RGB_B},
    {"166", "9-LP-69",  "Right Ramp 1-R", 9, 69, MACHINE_LAMP_RGB_R},
    {"167", "9-LP-70",  "Right Ramp 1-G", 9, 70, MACHINE_LAMP_RGB_G},
    {"168", "9-LP-71",  "Right Ramp 1-B", 9, 71, MACHINE_LAMP_RGB_B},
    {"169", "9-LP-75",  "Right Ramp 2-R", 9, 75, MACHINE_LAMP_RGB_R},
    {"170", "9-LP-76",  "Right Ramp 2-G", 9, 76, MACHINE_LAMP_RGB_G},
    {"171", "9-LP-77",  "Right Ramp 2-B", 9, 77, MACHINE_LAMP_RGB_B},
    {"172", "9-LP-78",  "Extra Ball", 9, 78, MACHINE_LAMP_FEATURE},
    {"173", "9-LP-79",  "Action", 9, 79, MACHINE_LAMP_FEATURE},
    {"174", "9-LP-17",  "Dungeon Right Tgt", 9, 17, MACHINE_LAMP_FEATURE},
    {"175", "9-LP-21",  "Cube (X2)-R", 9, 21, MACHINE_LAMP_RGB_R},
    {"176", "9-LP-22",  "Cube (X2)-G", 9, 22, MACHINE_LAMP_RGB_G},
    {"177", "9-LP-23",  "Cube (X2)-B", 9, 23, MACHINE_LAMP_RGB_B},
    {"178", "9-LP-30",  "Magnet", 9, 30, MACHINE_LAMP_FEATURE},
    {"179", "9-LP-27",  "Right Orbit 1-R", 9, 27, MACHINE_LAMP_RGB_R},
    {"180", "9-LP-28",  "Right Orbit 1-G", 9, 28, MACHINE_LAMP_RGB_G},
    {"181", "9-LP-29",  "Right Orbit 1-B", 9, 29, MACHINE_LAMP_RGB_B},
    {"182", "9-LP-24",  "Right Orbit 2-R", 9, 24, MACHINE_LAMP_RGB_R},
    {"183", "9-LP-25",  "Right Orbit 2-G", 9, 25, MACHINE_LAMP_RGB_G},
    {"184", "9-LP-26",  "Right Orbit 2-B", 9, 26, MACHINE_LAMP_RGB_B},
    {"185", "8-LP-81",  "Dragon", 8, 81, MACHINE_LAMP_FEATURE},
    {"188", "9-LP-49",  "BB Dragon", 9, 49, MACHINE_LAMP_FEATURE},
    {"189", "9-LP-50",  "BB Dungeon", 9, 50, MACHINE_LAMP_FEATURE},
    {"190", "9-LP-51",  "BB Cube", 9, 51, MACHINE_LAMP_FEATURE},
    {"191", "9-LP-52",  "BB Dice Game", 9, 52, MACHINE_LAMP_FEATURE},
    {"200", "1-LP-1",  "Coin Door GI", 1, 1, MACHINE_LAMP_GI},
    {"201", "8-LP-0",  "Right GI-Wht", 8, 0, MACHINE_LAMP_GI},
    {"203", "8-LP-2",  "Right GI-Blu", 8, 2, MACHINE_LAMP_GI},
    {"205", "9-LP-0",  "Left GI-Wht", 9, 0, MACHINE_LAMP_GI},
    {"206", "9-LP-1",  "Back Panel GI", 9, 1, MACHINE_LAMP_GI},
    {"207", "9-LP-2",  "Left GI-Blu", 9, 2, MACHINE_LAMP_GI},
    {"210", "9-LP-3",  "Upper Left Flash", 9, 3, MACHINE_LAMP_FLASHER},
    {"211", "9-LP-4",  "Upper Right Flash", 9, 4, MACHINE_LAMP_FLASHER},
    {"212", "8-LP-86",  "Lower Left Flash", 8, 86, MACHINE_LAMP_FLASHER},
    {"213", "8-LP-87",  "Lower Right Flash", 8, 87, MACHINE_LAMP_FLASHER},
    {"214", "9-LP-5",  "Dungeon Flash", 9, 5, MACHINE_LAMP_FLASHER},
    {"215", "8-LP-55",  "Treasure Chest Flash", 8, 55, MACHINE_LAMP_FLASHER},
    {"216", "9-LP-54",  "Cave Flash", 9, 54, MACHINE_LAMP_FLASHER},
    {"220", "7-LP-1",  "Speaker 1-R", 7, 1, MACHINE_LAMP_RGB_R},
    {"221", "7-LP-0",  "Speaker 1-G", 7, 0, MACHINE_LAMP_RGB_G},
    {"222", "7-LP-2",  "Speaker 1-B", 7, 2, MACHINE_LAMP_RGB_B},
    {"223", "7-LP-4",  "Speaker 2-R", 7, 4, MACHINE_LAMP_RGB_R},
    {"224", "7-LP-3",  "Speaker 2-G", 7, 3, MACHINE_LAMP_RGB_G},
    {"225", "7-LP-5",  "Speaker 2-B", 7, 5, MACHINE_LAMP_RGB_B},
    {"226", "7-LP-7",  "Speaker 3-R", 7, 7, MACHINE_LAMP_RGB_R},
    {"227", "7-LP-6",  "Speaker 3-G", 7, 6, MACHINE_LAMP_RGB_G},
    {"228", "7-LP-8",  "Speaker 3-B", 7, 8, MACHINE_LAMP_RGB_B},
    {"229", "7-LP-10",  "Speaker 4-R", 7, 10, MACHINE_LAMP_RGB_R},
    {"230", "7-LP-9",  "Speaker 4-G", 7, 9, MACHINE_LAMP_RGB_G},
    {"231", "7-LP-11",  "Speaker 4-B", 7, 11, MACHINE_LAMP_RGB_B},
    {"232", "7-LP-13",  "Speaker 5-R", 7, 13, MACHINE_LAMP_RGB_R},
    {"233", "7-LP-12",  "Speaker 5-G", 7, 12, MACHINE_LAMP_RGB_G},
    {"234", "7-LP-14",  "Speaker 5-B", 7, 14, MACHINE_LAMP_RGB_B},
    {"235", "7-LP-16",  "Speaker 6-R", 7, 16, MACHINE_LAMP_RGB_R},
    {"236", "7-LP-15",  "Speaker 6-G", 7, 15, MACHINE_LAMP_RGB_G},
    {"237", "7-LP-17",  "Speaker 6-B", 7, 17, MACHINE_LAMP_RGB_B},
    {"238", "7-LP-19",  "Speaker 7-R", 7, 19, MACHINE_LAMP_RGB_R},
    {"239", "7-LP-18",  "Speaker 7-G", 7, 18, MACHINE_LAMP_RGB_G},
    {"240", "7-LP-20",  "Speaker 7-B", 7, 20, MACHINE_LAMP_RGB_B},
    {"241", "7-LP-22",  "Speaker 8-R", 7, 22, MACHINE_LAMP_RGB_R},
    {"242", "7-LP-21",  "Speaker 8-G", 7, 21, MACHINE_LAMP_RGB_G},
    {"243", "7-LP-23",  "Speaker 8-B", 7, 23, MACHINE_LAMP_RGB_B},
    {"244", "7-LP-25",  "Speaker 9-R", 7, 25, MACHINE_LAMP_RGB_R},
    {"245", "7-LP-24",  "Speaker 9-G", 7, 24, MACHINE_LAMP_RGB_G},
    {"246", "7-LP-26",  "Speaker 9-B", 7, 26, MACHINE_LAMP_RGB_B},
    {"247", "7-LP-28",  "Speaker 10-R", 7, 28, MACHINE_LAMP_RGB_R},
    {"248", "7-LP-27",  "Speaker 10-G", 7, 27, MACHINE_LAMP_RGB_G},
    {"249", "7-LP-29",  "Speaker 10-B", 7, 29, MACHINE_LAMP_RGB_B},
    {"250", "7-LP-31",  "Speaker 11-R", 7, 31, MACHINE_LAMP_RGB_R},
    {"251", "7-LP-30",  "Speaker 11-G", 7, 30, MACHINE_LAMP_RGB_G},
    {"252", "7-LP-32",  "Speaker 11-B", 7, 32, MACHINE_LAMP_RGB_B},
    {"253", "7-LP-34",  "Speaker 12-R", 7, 34, MACHINE_LAMP_RGB_R},
    {"254", "7-LP-33",  "Speaker 12-G", 7, 33, MACHINE_LAMP_RGB_G},
    {"255", "7-LP-35",  "Speaker 12-B", 7, 35, MACHINE_LAMP_RGB_B},
    {"256", "7-LP-37",  "Speaker 13-R", 7, 37, MACHINE_LAMP_RGB_R},
    {"257", "7-LP-36",  "Speaker 13-G", 7, 36, MACHINE_LAMP_RGB_G},
    {"258", "7-LP-38",  "Speaker 13-B", 7, 38, MACHINE_LAMP_RGB_B},
    {"259", "7-LP-40",  "Speaker 14-R", 7, 40, MACHINE_LAMP_RGB_R},
    {"260", "7-LP-39",  "Speaker 14-G", 7, 39, MACHINE_LAMP_RGB_G},
    {"261", "7-LP-41",  "Speaker 14-B", 7, 41, MACHINE_LAMP_RGB_B},
    {"262", "7-LP-43",  "Speaker 15-R", 7, 43, MACHINE_LAMP_RGB_R},
    {"263", "7-LP-42",  "Speaker 15-G", 7, 42, MACHINE_LAMP_RGB_G},
    {"264", "7-LP-44",  "Speaker 15-B", 7, 44, MACHINE_LAMP_RGB_B},
    {"265", "7-LP-46",  "Speaker 16-R", 7, 46, MACHINE_LAMP_RGB_R},
    {"266", "7-LP-45",  "Speaker 16-G", 7, 45, MACHINE_LAMP_RGB_G},
    {"267", "7-LP-47",  "Speaker 16-B", 7, 47, MACHINE_LAMP_RGB_B},
    {"268", "7-LP-49",  "Speaker 17-R", 7, 49, MACHINE_LAMP_RGB_R},
    {"269", "7-LP-48",  "Speaker 17-G", 7, 48, MACHINE_LAMP_RGB_G},
    {"270", "7-LP-50",  "Speaker 17-B", 7, 50, MACHINE_LAMP_RGB_B},
    {"271", "7-LP-52",  "Speaker 18-R", 7, 52, MACHINE_LAMP_RGB_R},
    {"272", "7-LP-51",  "Speaker 18-G", 7, 51, MACHINE_LAMP_RGB_G},
    {"273", "7-LP-53",  "Speaker 18-B", 7, 53, MACHINE_LAMP_RGB_B},
    {"274", "7-LP-55",  "Speaker 19-R", 7, 55, MACHINE_LAMP_RGB_R},
    {"275", "7-LP-54",  "Speaker 19-G", 7, 54, MACHINE_LAMP_RGB_G},
    {"276", "7-LP-56",  "Speaker 19-B", 7, 56, MACHINE_LAMP_RGB_B},
    {"277", "7-LP-58",  "Speaker 20-R", 7, 58, MACHINE_LAMP_RGB_R},
    {"278", "7-LP-57",  "Speaker 20-G", 7, 57, MACHINE_LAMP_RGB_G},
    {"279", "7-LP-59",  "Speaker 20-B", 7, 59, MACHINE_LAMP_RGB_B},
    {"280", "7-LP-61",  "Speaker 21-R", 7, 61, MACHINE_LAMP_RGB_R},
    {"281", "7-LP-60",  "Speaker 21-G", 7, 60, MACHINE_LAMP_RGB_G},
    {"282", "7-LP-62",  "Speaker 21-B", 7, 62, MACHINE_LAMP_RGB_B},
    {"283", "7-LP-64",  "Speaker 22-R", 7, 64, MACHINE_LAMP_RGB_R},
    {"284", "7-LP-63",  "Speaker 22-G", 7, 63, MACHINE_LAMP_RGB_G},
    {"285", "7-LP-65",  "Speaker 22-B", 7, 65, MACHINE_LAMP_RGB_B},
    {"286", "7-LP-67",  "Speaker 23-R", 7, 67, MACHINE_LAMP_RGB_R},
    {"287", "7-LP-66",  "Speaker 23-G", 7, 66, MACHINE_LAMP_RGB_G},
    {"288", "7-LP-68",  "Speaker 23-B", 7, 68, MACHINE_LAMP_RGB_B},
    {"217", "8-LP-85",  "Lower Left Spot Flash", 8, 85, MACHINE_LAMP_FLASHER},
    {"218", "9-LP-55",  "Lower Right Spot Flash", 9, 55, MACHINE_LAMP_FLASHER},

    {"324", "12-LP-24", "(T)REASURE ", 12, 24, MACHINE_LAMP_FEATURE},
    {"325", "12-LP-25", "T(R)EASURE ", 12, 25, MACHINE_LAMP_FEATURE},
    {"326", "12-LP-26", "TR(E)ASURE ", 12, 26, MACHINE_LAMP_FEATURE},
    {"327", "12-LP-27", "TRE(A)SURE ", 12, 27, MACHINE_LAMP_FEATURE},
    {"328", "12-LP-28", "TREA(S)URE ", 12, 28, MACHINE_LAMP_FEATURE},
    {"329", "12-LP-29", "TREAS(U)RE ", 12, 29, MACHINE_LAMP_FEATURE},
    {"330", "12-LP-30", "TREASU(R)E ", 12, 30, MACHINE_LAMP_FEATURE},
    {"331", "12-LP-31", "TREASUR(E)", 12, 31, MACHINE_LAMP_FEATURE},
    {"332", "12-LP-32", "(C)HEST", 12, 32, MACHINE_LAMP_FEATURE},
    {"333", "12-LP-33", "C(H)EST", 12, 33, MACHINE_LAMP_FEATURE},
    {"334", "12-LP-34", "CH(E)ST", 12, 34, MACHINE_LAMP_FEATURE},
    {"335", "12-LP-35", "CHE(S)T", 12, 35, MACHINE_LAMP_FEATURE},
    {"336", "12-LP-36", "CHES(T)", 12, 36, MACHINE_LAMP_FEATURE},
    {"337", "12-LP-37", "GOLD-LEFT FRONT", 12, 37, MACHINE_LAMP_FEATURE},
    {"338", "12-LP-38", "GOLD-LEFT BACK (X2)", 12, 38, MACHINE_LAMP_FEATURE},
    {"339", "12-LP-39", "GOLD-RIGHT FRONT", 12, 39, MACHINE_LAMP_FEATURE},
    {"340", "12-LP-40", "GOLD-RIGHT BACK (X2)", 12, 40, MACHINE_LAMP_FEATURE},
    {"341", "12-LP-41", "WARRIOR (X2)", 12, 41, MACHINE_LAMP_FEATURE},
    {"342", "12-LP-42", "EYES-TOP", 12, 42, MACHINE_LAMP_FEATURE},
    {"343", "12-LP-43", "EYES-BOTTOM", 12, 43, MACHINE_LAMP_FEATURE},
    {"344", "12-LP-44", "TORCH-LEFT", 12, 44, MACHINE_LAMP_FEATURE},
    {"345", "12-LP-45", "TORCH-LEFT CENTER", 12, 45, MACHINE_LAMP_FEATURE},
    {"346", "12-LP-46", "TORCH-RIGHT CENTER", 12, 46, MACHINE_LAMP_FEATURE},
    {"347", "12-LP-47", "TORCH-RIGHT", 12, 47, MACHINE_LAMP_FEATURE},
    {"310", "12-LP-10", "CHEST LEFT-R", 12, 10, MACHINE_LAMP_RGB_R},
    {"311", "12-LP-11", "CHEST LEFT-G", 12, 11, MACHINE_LAMP_RGB_G},
    {"312", "12-LP-12", "CHEST LEFT-B", 12, 12, MACHINE_LAMP_RGB_B},
    {"313", "12-LP-13", "CHEST RIGHT-R", 12, 13, MACHINE_LAMP_RGB_R},
    {"314", "12-LP-14", "CHEST RIGHT-G", 12, 14, MACHINE_LAMP_RGB_G},
    {"315", "12-LP-15", "CHEST RIGHT-B", 12, 15, MACHINE_LAMP_RGB_B},
    {"307", "12-LP-7", "LID LEFT-R", 12, 7, MACHINE_LAMP_RGB_R},
    {"308", "12-LP-8", "LID LEFT-G", 12, 8, MACHINE_LAMP_RGB_G},
    {"309", "12-LP-9", "LID LEFT-B", 12, 9, MACHINE_LAMP_RGB_B},
    {"304", "12-LP-4", "LID CENTER-R", 12, 4, MACHINE_LAMP_RGB_R},
    {"305", "12-LP-5", "LID CENTER-G", 12, 5, MACHINE_LAMP_RGB_G},
    {"306", "12-LP-6", "LID CENTER-B", 12, 6, MACHINE_LAMP_RGB_B},
    {"301", "12-LP-1", "LID RIGHT-R", 12, 1, MACHINE_LAMP_RGB_R},
    {"302", "12-LP-2", "LID RIGHT-G", 12, 2, MACHINE_LAMP_RGB_G},
    {"303", "12-LP-3", "LID RIGHT-B", 12, 3, MACHINE_LAMP_RGB_B},
    {"316", "12-LP-16", "MOTOR A ENABLE", 12, 16, MACHINE_LAMP_DIGITAL},
    {"317", "12-LP-17", "MOTOR A CONTROL 1A", 12, 17, MACHINE_LAMP_DIGITAL},
    {"318", "12-LP-18", "MOTOR A CONTROL 2A", 12, 18, MACHINE_LAMP_DIGITAL},
};

static const machine_stepper_position_t dungeons_and_dragons_le_1_11_0_stepper_positions[] = {
    {10, 0, 10, 1, 1, 10, 0, 10, 11, 0, 210, 200, 250},
    {10, 1, 10, 2, 0, UINT8_MAX, UINT8_MAX, 10, 15, 0, 69, 200, 250},
};

/* Exact-image static startup proof: STARTUP_READINESS.md. Native pending. */
static const machine_startup_profile_t dungeons_and_dragons_le_1_11_0_startup = {
    .game_sha256 = "2696f6800b4f192bf3edb5d5978a0bcd5bce474ea02f2952deeace5d90926a64",
    .initialization_entry_va = 0x399110ULL,
    .initialization_entry_instruction = 0xe92d4070u,
    .node_initialization_entry_va = 0x4aa690ULL,
    .node_initialization_entry_instruction = 0xe92d43f0u,
    .root_entry_va = 0x361b98ULL,
    .root_entry_instruction = 0xe92d4ff0u,
    .root_return_va = 0x361dd0ULL,
    .root_return_instruction = 0xe8bd8ff0u,
    .root_continuation_va = 0x508460ULL,
    .root_continuation_instruction = 0xe8bd8010u,
    .node_flags_va = 0x84b770ULL,
    .node_state_va = 0x84b850ULL,
    .boot_complete_va = 0x844440ULL,
    .factory_bitmap_pointer_va = 0x84d0d4ULL,
    .root_return_sp_adjust = -36,
    .root_return_saved_lr_off = 32,
    .bitmap_size = 5,
    .verified = 1,
};

const machine_profile_t dungeons_and_dragons_le_1_11_0_profile = {
    .profile_id = "DUNGEONS_AND_DRAGONS_LE/1.11.0",
    .startup = &dungeons_and_dragons_le_1_11_0_startup,
    .game_id = "DUNGEONS_AND_DRAGONS_LE",
    .game_version = "1.11.0",
    .platform = "spike2",
    .guest_abi = "armhf",
    .display_title = "DUNGEONS_AND_DRAGONS_LE 1.11.0",
    .game_dir_name = "dungeons_and_dragons_le",
    .stern_model_code = "X9",
    .stern_game_number = "500-55X9-01",
    .machine_configuration_code = "X9",
    .netbridge_version = "0.5.0",
    .node_firmware_version = "1.41.0",
    .switches = dungeons_and_dragons_le_1_11_0_switches,
    .switch_count = sizeof(dungeons_and_dragons_le_1_11_0_switches) /
                    sizeof(dungeons_and_dragons_le_1_11_0_switches[0]),
    .rest_closed_switch_ids = dungeons_and_dragons_le_1_11_0_rest_closed_switch_ids,
    .rest_open_switch_ids = dungeons_and_dragons_le_1_11_0_rest_open_switch_ids,
    /* The optional topper uses coil4 timed motor-block 0x58, not ordinary
     * driver-driven cam feedback. Its T1/T2/T3 contacts remain host-owned;
     * the guest stops on those inputs. Dragon axes use stepper_positions. */
    .motor_position_feedback = NULL,

    /* Exact 1.41 original driver/notification instructions match the native
     * replacement layout across 3,228 states and ordered effects. */
    .coil_program_driver_masks = { [9] = 0x00e5 }, /* exact 1.41 composed-driver qualification */
    .motor_position_feedback_count = 0,
    .stepper_positions = dungeons_and_dragons_le_1_11_0_stepper_positions,
    .stepper_position_count = sizeof(dungeons_and_dragons_le_1_11_0_stepper_positions) /
                              sizeof(dungeons_and_dragons_le_1_11_0_stepper_positions[0]),
    .drivers = dungeons_and_dragons_le_1_11_0_drivers,
    .driver_count = sizeof(dungeons_and_dragons_le_1_11_0_drivers) /
                    sizeof(dungeons_and_dragons_le_1_11_0_drivers[0]),
    .lamps = dungeons_and_dragons_le_1_11_0_lamps,
    .lamp_count = sizeof(dungeons_and_dragons_le_1_11_0_lamps) /
                  sizeof(dungeons_and_dragons_le_1_11_0_lamps[0]),
    .topper_lamp_slot = 12,
    .switch_anchors = &dungeons_and_dragons_le_1_11_0_switch_anchors,
    .switch_anchors_verified = 1,
    .frame_timer = &dungeons_and_dragons_le_1_11_0_frame_timer,
    .radium_text = &dungeons_and_dragons_le_1_11_0_radium_text,
    .nodebus = &dungeons_and_dragons_le_1_11_0_nodebus,
    .patches = &dungeons_and_dragons_le_1_11_0_patch_profile,
    .eeprom_marker_repairs = dungeons_and_dragons_le_1_11_0_eeprom_marker_repairs,
    .eeprom_marker_repair_count = sizeof(dungeons_and_dragons_le_1_11_0_eeprom_marker_repairs) /
                                  sizeof(dungeons_and_dragons_le_1_11_0_eeprom_marker_repairs[0]),
    .start_diag = &dungeons_and_dragons_le_1_11_0_start_diag,
    .event_queue = &dungeons_and_dragons_le_1_11_0_event_queue,
    .profile_probes = &dungeons_and_dragons_le_1_11_0_probe_profile,
    .guest_trace = &dungeons_and_dragons_le_1_11_0_guest_trace,
    /* Topper Configure names home/away, but motion is 0x58 timed drive.
     * Guest code 0x477f0 observes host contacts and sends Stop itself;
     * do not enable automatic switch-targeted Home/Away/Go behavior. */
    .motor_block_switch_targets = 0,
};
