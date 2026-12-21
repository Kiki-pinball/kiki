#include "api/kiki_runtime_profile.h"
#include "api/kiki_runtime_platform.h"

#include <stddef.h>
#include <string.h>

static int is_separator(char value)
{
	return value == '/' || value == '\\';
}

static int ascii_equal_ignore_case(char left, char right)
{
	if (left >= 'A' && left <= 'Z')
		left = (char)(left + ('a' - 'A'));
	if (right >= 'A' && right <= 'Z')
		right = (char)(right + ('a' - 'A'));
	return left == right;
}

static int segment_equals(
	const char *start, size_t length, const char *expected)
{
	if (!start || !expected || strlen(expected) != length)
		return 0;
	for (size_t index = 0; index < length; ++index)
		if (!ascii_equal_ignore_case(start[index], expected[index]))
			return 0;
	return 1;
}

static const machine_profile_t *profile_from_import_root(const char *path)
{
	const char *segment = path;
	const char *games = NULL;
	while (*segment) {
		while (is_separator(*segment))
			segment++;
		const char *end = segment;
		while (*end && !is_separator(*end))
			end++;
		if (segment_equals(segment, (size_t)(end - segment), "games"))
			games = segment;
		segment = end;
	}
	if (!games || games == path)
		return NULL;
	const char *root_end = games;
	while (root_end > path && is_separator(root_end[-1]))
		root_end--;
	const char *root_start = root_end;
	while (root_start > path && !is_separator(root_start[-1]))
		root_start--;
	size_t root_length = (size_t)(root_end - root_start);
	static const char suffix[] = "_root";
	if (root_length <= sizeof(suffix) - 1u ||
	    !segment_equals(
		root_end - (sizeof(suffix) - 1u), sizeof(suffix) - 1u, suffix))
		return NULL;
	root_length -= sizeof(suffix) - 1u;
	char key[256];
	if (root_length == 0 || root_length >= sizeof(key))
		return NULL;
	memcpy(key, root_start, root_length);
	key[root_length] = '\0';
	const machine_profile_t *profile = shim_machine_profile_by_key(key);
	return profile;
}

kiki_runtime_platform_t kiki_runtime_profile_platform(
	const machine_profile_t *profile)
{
	const kiki_linked_platform_t *linked = profile
		? kiki_platform_by_name(profile->platform, profile->guest_abi) : NULL;
	return linked ? linked->id : KIKI_RUNTIME_PLATFORM_UNKNOWN;
}

const machine_profile_t *kiki_runtime_profile_lookup(const char *game_path)
{
	if (!game_path || !game_path[0])
		return NULL;
	const machine_profile_t *profile = profile_from_import_root(game_path);
	if (!profile)
		profile = shim_machine_profile_by_game_dir(game_path);
	return kiki_runtime_profile_platform(profile) !=
		KIKI_RUNTIME_PLATFORM_UNKNOWN ? profile : NULL;
}

const machine_profile_t *kiki_runtime_profile_for_game_path(
	const char *game_path)
{
	const machine_profile_t *profile = kiki_runtime_profile_lookup(game_path);
	return kiki_runtime_profile_platform(profile) ==
		KIKI_RUNTIME_PLATFORM_SPIKE2_ARMHF ? profile : NULL;
}

const machine_profile_t *kiki_runtime_profile_resolve(
	const char *profile_id, const char *game_path)
{
	if (profile_id && profile_id[0]) {
		/* Explicit ids are literal registered identities and intentionally have
		 * no alias or path fallback. Unknown and non-canonical ids must fail
		 * loudly rather than bind another version. */
		const machine_profile_t *profile =
			shim_machine_profile_by_id(profile_id);
		if (!profile || !profile->profile_id ||
		    strcmp(profile_id, profile->profile_id) != 0)
			return NULL;
		return kiki_runtime_profile_platform(profile) !=
			KIKI_RUNTIME_PLATFORM_UNKNOWN ? profile : NULL;
	}
	return kiki_runtime_profile_lookup(game_path);
}
