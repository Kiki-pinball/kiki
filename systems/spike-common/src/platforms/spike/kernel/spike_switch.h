#pragma once
#include "games/game_profile.h"
#include <string.h>

static inline int spike_switch_ascii_lower(int value)
{
	return value >= 'A' && value <= 'Z' ? value + ('a' - 'A') : value;
}

static inline int spike_switch_contains_ignore_case(const char *text, const char *needle)
{
	if (!text || !needle || !needle[0])
		return 0;
	for (const char *start = text; *start; ++start) {
		const char *left = start;
		const char *right = needle;
		while (*left && *right && spike_switch_ascii_lower((unsigned char)*left) ==
		       spike_switch_ascii_lower((unsigned char)*right)) {
			++left;
			++right;
		}
		if (!*right)
			return 1;
	}
	return 0;
}

static inline int spike_switch_text_has_digit(const char *text)
{
	if (!text)
		return 0;
	for (; *text; ++text)
		if (*text >= '0' && *text <= '9')
			return 1;
	return 0;
}

static inline int spike_switch_id_in_list(const char *manual_id, const char *const *ids)
{
	if (!manual_id || !ids)
		return 0;
	for (; *ids; ++ids)
		if (strcmp(manual_id, *ids) == 0)
			return 1;
	return 0;
}

static inline int spike_switch_closed_at_rest(
	const machine_profile_t *profile, const machine_switch_t *item)
{
	if (!profile || !item ||
	    spike_switch_id_in_list(item->manual_id, profile->rest_open_switch_ids))
		return 0;
	if (spike_switch_contains_ignore_case(item->name, "EOS"))
		return 1;
	if (spike_switch_contains_ignore_case(item->name, "Power Interlock"))
		return 1;
	if (spike_switch_contains_ignore_case(item->name, "Captive") &&
	    !spike_switch_contains_ignore_case(item->name, "Target"))
		return 1;
	if (spike_switch_contains_ignore_case(item->name, "Trough") &&
	    !spike_switch_contains_ignore_case(item->name, "Jam") && spike_switch_text_has_digit(item->name))
		return 1;
	return spike_switch_id_in_list(item->manual_id, profile->rest_closed_switch_ids);
}
