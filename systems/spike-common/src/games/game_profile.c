#include "games/game_profile.h"
#include "kiki_profile_registry.inc"

#include <ctype.h>
#include <stdio.h>
#include <string.h>

static void canonicalize(const char *src, char *dst, size_t dst_size) {
    size_t used = 0;
    if (!dst || dst_size == 0) return;
    if (!src) {
        dst[0] = '\0';
        return;
    }
    for (; *src && used + 1 < dst_size; src++) {
        unsigned char ch = (unsigned char)*src;
        if (isalnum(ch)) {
            dst[used++] = (char)toupper(ch);
        }
    }
    dst[used] = '\0';
}

static int canonical_equal(const char *a, const char *b) {
    char ca[128];
    char cb[128];
    canonicalize(a, ca, sizeof(ca));
    canonicalize(b, cb, sizeof(cb));
    return ca[0] && strcmp(ca, cb) == 0;
}

static int contains_token(const char *text, const char *token) {
    char ctext[512];
    char ctoken[128];
    canonicalize(text, ctext, sizeof(ctext));
    canonicalize(token, ctoken, sizeof(ctoken));
    return ctext[0] && ctoken[0] && strstr(ctext, ctoken) != NULL;
}

static int profile_matches_key(const machine_profile_t *profile, const char *key) {
    if (!profile || !key || !key[0]) return 0;
    if (canonical_equal(key, profile->profile_id)) return 1;
    if (canonical_equal(key, profile->game_id)) return 1;
    if (canonical_equal(key, profile->display_title)) return 1;
    if (canonical_equal(key, profile->game_dir_name)) return 1;

    char combined[160];
    snprintf(combined, sizeof(combined), "%s%s",
             profile->game_id ? profile->game_id : "",
             profile->game_version ? profile->game_version : "");
    return canonical_equal(key, combined);
}

size_t shim_machine_profile_count(void) {
    return sizeof(k_profiles) / sizeof(k_profiles[0]);
}

const machine_profile_t *shim_machine_profile_at(size_t index) {
    return index < shim_machine_profile_count() ? k_profiles[index] : NULL;
}

const machine_profile_t *shim_machine_profile_by_id(const char *profile_id) {
    for (size_t i = 0; i < shim_machine_profile_count(); i++) {
        const machine_profile_t *profile = shim_machine_profile_at(i);
        if (canonical_equal(profile_id, profile->profile_id)) return profile;
    }
    return NULL;
}

const machine_profile_t *shim_machine_profile_by_key(const char *key) {
    const machine_profile_t *exact = shim_machine_profile_by_id(key);
    if (exact) return exact;
    /* Folding case and separators can produce the same alias for distinct
     * games. Reject those collisions. Multiple versions of one literal game
     * ID retain the first-match behavior. */
    const machine_profile_t *match = NULL;
    for (size_t i = 0; i < shim_machine_profile_count(); i++) {
        const machine_profile_t *profile = shim_machine_profile_at(i);
        if (!profile_matches_key(profile, key)) continue;
        if (!match) {
            match = profile;
            continue;
        }
        if (!match->game_id || !profile->game_id ||
            strcmp(match->game_id, profile->game_id) != 0) {
            return NULL;
        }
    }
    return match;
}

const machine_profile_t *shim_machine_profile_by_game_dir(const char *game_dir) {
    if (!game_dir || !game_dir[0]) return NULL;
    /* A game_dir_name can appear on more than one version in the registry (e.g.
     * GODZILLA_LE 1.13.0 is a switch-less stub that precedes the fully-populated
     * 1.14.0). The VPX bridge resolves by game_dir_name alone ("game godzilla_le"),
     * so prefer a profile that actually carries switch data; fall back to a stub
     * only if nothing better matches. Callers wanting an exact version resolve
     * an explicit profile id first (shim_machine_profile_by_key). */
    const machine_profile_t *stub_match = NULL;
    for (size_t i = 0; i < shim_machine_profile_count(); i++) {
        const machine_profile_t *profile = shim_machine_profile_at(i);
        if (contains_token(game_dir, profile->game_dir_name) ||
            contains_token(game_dir, profile->profile_id)) {
            if (profile->switch_count > 0) return profile;
            if (!stub_match) stub_match = profile;
        }
    }
    return stub_match;
}

int shim_machine_profile_has_nodebus_runtime(const machine_profile_t *profile) {
    return profile && profile->nodebus && profile->nodebus->runtime_offsets_verified;
}

int shim_machine_profile_has_verified_patches(const machine_profile_t *profile) {
    return profile && profile->patches && profile->patches->runtime_patches_verified;
}

int shim_machine_profile_has_event_queue(const machine_profile_t *profile) {
    return profile && profile->event_queue && profile->event_queue->verified;
}

int shim_machine_profile_has_profile_probes(const machine_profile_t *profile) {
    return profile && profile->profile_probes && profile->profile_probes->verified;
}

machine_nodebus_slot_role_t machine_nodebus_slot_role(const machine_profile_t *profile,
                                                     uint8_t slot) {
    if (!profile || !profile->nodebus) return NODEBUS_SLOT_ROLE_UNKNOWN;
    const machine_nodebus_profile_t *nb = profile->nodebus;
    if (!nb->populated_slots) return NODEBUS_SLOT_ROLE_UNKNOWN;
    for (size_t i = 0; i < nb->populated_slot_count; i++) {
        if (nb->populated_slots[i].slot == slot) {
            return nb->populated_slots[i].role;
        }
    }
    return NODEBUS_SLOT_ROLE_UNKNOWN;
}

const machine_switch_t *machine_switch_lookup_by_channel_bit(const machine_profile_t *profile,
                                                            uint8_t channel, uint8_t bit_idx) {
    if (!profile || !profile->switches) return NULL;
    for (size_t i = 0; i < profile->switch_count; i++) {
        if (profile->switches[i].channel == channel &&
            profile->switches[i].bit_idx == bit_idx) {
            return &profile->switches[i];
        }
    }
    return NULL;
}

const machine_switch_t *machine_switch_lookup_by_runtime_id(const machine_profile_t *profile,
                                                           uint16_t sw_id) {
    if (!profile || !profile->switches) return NULL;
    for (size_t i = 0; i < profile->switch_count; i++) {
        if (profile->switches[i].sw_id_runtime == sw_id) {
            return &profile->switches[i];
        }
    }
    return NULL;
}

const machine_switch_t *machine_switch_lookup_by_manual_id(const machine_profile_t *profile,
                                                          const char *manual_id) {
    if (!profile || !profile->switches || !manual_id) return NULL;
    if (strncmp(manual_id, "manual:", 7) == 0) {
        manual_id += 7;
        if (!*manual_id) return NULL;
    }
    for (size_t i = 0; i < profile->switch_count; i++) {
        const char *mid = profile->switches[i].manual_id;
        if (mid && strcmp(mid, manual_id) == 0) {
            return &profile->switches[i];
        }
    }
    return NULL;
}

const machine_driver_t *machine_driver_lookup(const machine_profile_t *profile,
                                              uint8_t slot, uint8_t dr_idx) {
    if (!profile || !profile->drivers) return NULL;
    for (size_t i = 0; i < profile->driver_count; i++) {
        if (profile->drivers[i].slot == slot &&
            profile->drivers[i].dr_idx == dr_idx) {
            return &profile->drivers[i];
        }
    }
    return NULL;
}

const machine_lamp_t *machine_lamp_lookup(const machine_profile_t *profile,
                                          uint8_t slot, uint16_t lp_idx) {
    if (!profile || !profile->lamps) return NULL;
    for (size_t i = 0; i < profile->lamp_count; i++) {
        if (profile->lamps[i].slot == slot &&
            profile->lamps[i].lp_idx == lp_idx) {
            return &profile->lamps[i];
        }
    }
    return NULL;
}

const char *machine_driver_kind_name(machine_driver_kind_t kind) {
    switch (kind) {
    case MACHINE_DRIVER_COIL:    return "COIL";
    case MACHINE_DRIVER_MOTOR:   return "MOTOR";
    case MACHINE_DRIVER_SERVO:   return "SERVO";
    case MACHINE_DRIVER_MAGNET:  return "MAGNET";
    case MACHINE_DRIVER_DIGITAL: return "DIGITAL";
    }
    return "UNKNOWN";
}

machine_lamp_kind_t machine_lamp_kind(const machine_profile_t *profile,
                                       uint8_t slot, uint16_t lp_idx) {
    const machine_lamp_t *lamp = machine_lamp_lookup(profile, slot, lp_idx);
    return lamp ? lamp->kind : MACHINE_LAMP_FEATURE;
}
