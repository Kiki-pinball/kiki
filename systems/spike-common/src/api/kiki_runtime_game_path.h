#ifndef KIKI_RUNTIME_GAME_PATH_H
#define KIKI_RUNTIME_GAME_PATH_H

#include <stddef.h>

int kiki_runtime_derive_game_paths(
	const char *host_game_path,
	char *game_root,
	size_t game_root_capacity,
	char *guest_game_path,
	size_t guest_game_capacity);

#endif
