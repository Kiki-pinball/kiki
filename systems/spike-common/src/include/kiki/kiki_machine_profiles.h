#ifndef KIKI_MACHINE_PROFILES_H
#define KIKI_MACHINE_PROFILES_H

/* Transitional host-support shim — deliberately wide, and recorded
 * split-day debt rather than a designed public surface.
 *
 * The desktop app links the static profile registry
 * (kiki::runtime_profiles) and reads machine_profile_t directly. The full
 * struct catalog it thereby sees includes runtime-internal provenance
 * (RVAs, patch anchors, node-bus configuration) that must never become
 * host contract. The fields hosts actually consume are identity and
 * inventory only: platform, profile_id, game_id, game_version,
 * display_title, game_dir_name, guest_abi, topper_lamp_slot,
 * secondary_display, and the switch/driver/lamp inventory rows
 * (manual_id, address, name, kind, slot, channel, bit_idx, sw_id_runtime,
 * lp_idx, dr_idx). If profile churn starts hurting a split consumer, the
 * recorded follow-up is a narrow facade over exactly that field set — or
 * a machine-catalog addition to the runtime C ABI justified by a second
 * consumer — not a widening of this shim.
 *
 * Not part of the runtime C ABI (<kiki/kiki_runtime.h>) and not installed
 * by the kiki_runtime_development component. The relative include keeps
 * the internal games/ directory off host include paths. */
#include "../../games/game_profile.h"

#endif /* KIKI_MACHINE_PROFILES_H */
