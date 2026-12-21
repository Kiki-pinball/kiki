#include "api/kiki_runtime_game_path.h"

#include <string.h>

static int is_path_separator(char value)
{
	return value == '/' || value == '\\';
}

static int is_drive_root(
	const char *path, const char *games, size_t root_length)
{
	if (!path || !games || root_length != 2u || games != path + 3)
		return 0;
	char drive = path[0];
	return ((drive >= 'A' && drive <= 'Z') ||
	        (drive >= 'a' && drive <= 'z')) &&
		path[1] == ':' && is_path_separator(path[2]);
}

int kiki_runtime_derive_game_paths(
	const char *host_game_path,
	char *game_root,
	size_t game_root_capacity,
	char *guest_game_path,
	size_t guest_game_capacity)
{
	if (!host_game_path || !host_game_path[0] || !game_root ||
	    game_root_capacity < 2u || !guest_game_path ||
	    guest_game_capacity < 2u)
		return -1;

	const char *games = NULL;
	const char *cursor = host_game_path;
	while (*cursor) {
		while (is_path_separator(*cursor))
			cursor++;
		const char *component = cursor;
		while (*cursor && !is_path_separator(*cursor))
			cursor++;
		size_t component_length = (size_t)(cursor - component);
		if (component_length == 5u &&
		    memcmp(component, "games", 5u) == 0 &&
		    is_path_separator(*cursor))
			games = component;
	}
	if (!games)
		return -1;

	if (games == host_game_path) {
		game_root[0] = '.';
		game_root[1] = '\0';
	} else {
		const char *root_end = games;
		while (root_end > host_game_path &&
		       is_path_separator(root_end[-1]))
			root_end--;
		size_t root_length = (size_t)(root_end - host_game_path);
		if (root_length == 0u && is_path_separator(host_game_path[0]))
			root_length = 1u;
		else if (is_drive_root(host_game_path, games, root_length))
			root_length = 3u;
		if (root_length == 0u || root_length >= game_root_capacity)
			return -1;
		memcpy(game_root, host_game_path, root_length);
		game_root[root_length] = '\0';
	}

	size_t game_length = strlen(games);
	if (game_length + 2u > guest_game_capacity)
		return -1;
	guest_game_path[0] = '/';
	for (size_t index = 0; index <= game_length; ++index) {
		char value = games[index];
		guest_game_path[index + 1u] =
			is_path_separator(value) ? '/' : value;
	}
	return 0;
}
