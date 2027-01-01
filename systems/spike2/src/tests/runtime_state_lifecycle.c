#include "runtime_test_backend.h"
#include "platforms/spike/kernel/spike2_i2c.h"
#include "loader/elf.h"
#include "host/sha256.h"
#include "host/utf8_path.h"

#include <errno.h>
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#define TEST_PATH_CAPACITY 2048

#include "guarded_arm32_fixture.h"

static int failures;

static void check(int condition, const char *description)
{
	printf("  [%s] %s\n", condition ? "PASS" : "FAIL", description);
	if (!condition) failures++;
}

static int join_path(
	char *destination, size_t capacity, const char *left, const char *right)
{
	size_t left_length = strlen(left);
	int separator = left_length != 0 && left[left_length - 1u] != '/' &&
	                left[left_length - 1u] != '\\';
	int written = snprintf(
		destination, capacity, "%s%s%s", left, separator ? "/" : "", right);
	return written < 0 || (size_t)written >= capacity ? -1 : 0;
}

static int make_directory(const char *path)
{
	return kiki_path_mkdir(path, 0775) == 0 ? 0 : -1;
}

static int write_eeprom(const char *path)
{
	uint8_t bytes[SPIKE2_I2C_EEPROM_SIZE];
	memset(bytes, 0xff, sizeof(bytes));
	bytes[0x140] = 0;
	bytes[0x141] = 1;
	bytes[0x142] = 0xfe;
	bytes[0x143] = 0xff;
	FILE *file = kiki_path_fopen(path, "wb");
	int ok = file && fwrite(bytes, 1, sizeof(bytes), file) == sizeof(bytes);
	if (file && fclose(file) != 0) ok = 0;
	return ok ? 0 : -1;
}

static int read_repaired_marker(const char *path)
{
	uint8_t marker[4] = {0};
	FILE *file = kiki_path_fopen(path, "rb");
	int ok = file && fseek(file, 0x140, SEEK_SET) == 0 &&
	         fread(marker, 1, sizeof(marker), file) == sizeof(marker);
	if (file && fclose(file) != 0) ok = 0;
	return ok && marker[0] == 0 && marker[1] == 2 &&
	       marker[2] == 0xfd && marker[3] == 0xff;
}

int main(int argc, char **argv)
{
	setvbuf(stdout, NULL, _IONBF, 0);
	if (argc != 2) {
		fprintf(stderr, "usage: %s <disposable-fixture-root>\n", argv[0]);
		return 2;
	}
	char game_path[TEST_PATH_CAPACITY];
	char sysroot_path[TEST_PATH_CAPACITY];
	char outer_games_path[TEST_PATH_CAPACITY];
	char library_path[TEST_PATH_CAPACITY];
	char games_path[TEST_PATH_CAPACITY];
	char state_path[TEST_PATH_CAPACITY];
	char rejected_state_path[TEST_PATH_CAPACITY];
	char nested_state_path[TEST_PATH_CAPACITY];
	char eeprom_path[TEST_PATH_CAPACITY];
	char digest[KIKI_SHA256_HEX_CAPACITY];
	char path[TEST_PATH_CAPACITY];
	check(make_directory(argv[1]) == 0, "create disposable lifecycle root");
	check(join_path(outer_games_path, sizeof(outer_games_path), argv[1], "games") == 0 &&
	          make_directory(outer_games_path) == 0 &&
	          join_path(library_path, sizeof(library_path), outer_games_path,
	                    "library") == 0 &&
	          make_directory(library_path) == 0 &&
	          join_path(sysroot_path, sizeof(sysroot_path), library_path,
	                    "root") == 0 &&
	          make_directory(sysroot_path) == 0 &&
	          join_path(games_path, sizeof(games_path), sysroot_path, "games") == 0 &&
	          make_directory(games_path) == 0 &&
	          join_path(game_path, sizeof(game_path), games_path, "game") == 0 &&
	          write_fixture(game_path, digest) == 0,
	      "create a flat-layout profiled synthetic guarded ARM32 executable");
	check(join_path(state_path, sizeof(state_path), argv[1], "state") == 0 &&
	          make_directory(state_path) == 0,
	      "create the persisted state root");
	static const char *directories[] = {
		"data", "data/nv", "data/nv/godzilla_le",
		"data/nv/godzilla_le/EEPROM",
	};
	for (size_t index = 0;
	     index < sizeof(directories) / sizeof(directories[0]); index++) {
		check(join_path(path, sizeof(path), state_path, directories[index]) == 0 &&
		          make_directory(path) == 0,
		      "create a persisted state directory");
	}
	check(join_path(
	          eeprom_path, sizeof(eeprom_path), state_path,
	          "data/nv/godzilla_le/EEPROM/eeprom_50.bin") == 0 &&
	          write_eeprom(eeprom_path) == 0,
	      "seed a persisted EEPROM image");

	kiki_runtime_config_t config;
	memset(&config, 0, sizeof(config));
	config.struct_size = sizeof(config);
	config.abi_magic = KIKI_RUNTIME_ABI_MAGIC;
	config.abi_version = KIKI_RUNTIME_ABI_VERSION;
	config.game_path_utf8 = game_path;
	config.sysroot_path_utf8 = sysroot_path;
	config.state_path_utf8 = state_path;
	config.profile_id_utf8 = "GODZILLA_LE/1.14.0";
	config.game_sha256_utf8 = digest;
	check(join_path(
	          rejected_state_path, sizeof(rejected_state_path), argv[1],
	          "rejected-state") == 0,
	      "derive rejected state path");
	config.state_path_utf8 = rejected_state_path;
	config.game_sha256_utf8 =
		"0000000000000000000000000000000000000000000000000000000000000000";
	kiki_runtime_t *rejected = NULL;
	check(test_runtime_create(&config, &rejected) == KIKI_STATUS_OK && rejected,
	      "create pins a digest-guarded executable through its Stern root");
	check(rejected &&
	          kiki_runtime_load(rejected) == KIKI_STATUS_UNSUPPORTED_GUEST,
	      "load rejects an executable digest mismatch");
	kiki_path_metadata_t rejected_state_metadata;
	check(kiki_path_stat(rejected_state_path, &rejected_state_metadata) != 0,
	      "digest rejection leaves persistent state untouched");
	if (rejected) kiki_runtime_destroy(rejected);

	check(join_path(
	          nested_state_path, sizeof(nested_state_path), sysroot_path,
	          "state") == 0,
	      "derive nested state path");
	config.state_path_utf8 = nested_state_path;
	config.game_sha256_utf8 = digest;
	kiki_runtime_t *nested = NULL;
	check(test_runtime_create(&config, &nested) == KIKI_STATUS_OK && nested,
	      "create accepts inputs before resolved state-root validation");
	check(nested &&
	          kiki_runtime_load(nested) == KIKI_STATUS_INVALID_ARGUMENT,
	      "load rejects writable state nested inside the Stern root");
	check(kiki_path_stat(nested_state_path, &rejected_state_metadata) != 0,
	      "nested-state rejection removes the empty directory it created");
	if (nested) kiki_runtime_destroy(nested);

	config.state_path_utf8 = state_path;
	config.game_sha256_utf8 = digest;
	kiki_runtime_t *runtime = NULL;
	check(test_runtime_create(&config, &runtime) == KIKI_STATUS_OK && runtime,
	      "create through the public runtime lifecycle");
	kiki_runtime_t *competing = NULL;
	check(test_runtime_create(&config, &competing) == KIKI_STATUS_OK && competing,
	      "create a second runtime using the same save directory");
	check(join_path(path, sizeof(path), argv[1], "replacement-game") == 0 &&
	          write_fixture(path, digest) == 0,
	      "create a replacement executable after runtime creation");
	FILE *replacement = kiki_path_fopen(path, "ab");
	check(replacement && fwrite("replacement", 1, 11, replacement) == 11 &&
	          fclose(replacement) == 0,
	      "finish the replacement executable");
	errno = 0;
	int replacement_result = kiki_path_rename_replace(path, game_path);
#if defined(_WIN32)
	check(replacement_result == 0 || errno == EACCES || errno == EPERM,
	      "replace the pinned path or observe Windows denying replacement");
#else
	check(replacement_result == 0,
	      "replace the inspected path after the runtime pins its file");
#endif
	check(runtime && kiki_runtime_load(runtime) == KIKI_STATUS_OK,
	      "load maps the pinned original despite path replacement");
	check(competing &&
	          kiki_runtime_load(competing) == KIKI_STATUS_OK,
	      "another runtime can load the same writable state");
	check(join_path(path, sizeof(path), state_path, ".kiki-runtime.lock") == 0 &&
	          kiki_path_stat(path, &rejected_state_metadata) != 0,
	      "loading a game creates no save lock file");
	if (competing) kiki_runtime_destroy(competing);
	check(runtime && read_repaired_marker(eeprom_path),
	      "restore and persist EEPROM before the loaded transition");
	kiki_runtime_descriptor_t before_start;
	memset(&before_start, 0, sizeof(before_start));
	before_start.struct_size = sizeof(before_start);
	check(
		runtime &&
		kiki_runtime_get_descriptor(runtime, &before_start) == KIKI_STATUS_OK &&
		before_start.session_generation == 0,
		"descriptor generation is zero before the first accepted start");
	check(runtime && kiki_runtime_start(runtime) != KIKI_STATUS_OK,
	      "synthetic static image reaches a post-generation startup rejection");
	kiki_runtime_descriptor_t after_start;
	memset(&after_start, 0, sizeof(after_start));
	after_start.struct_size = sizeof(after_start);
	check(
		runtime &&
		kiki_runtime_get_descriptor(runtime, &after_start) == KIKI_STATUS_OK &&
		after_start.runtime_instance_id == before_start.runtime_instance_id &&
		after_start.session_generation == 1,
		"descriptor generation advances for an accepted start that later fails");
	if (runtime) kiki_runtime_destroy(runtime);

#if defined(_WIN32)
	kiki_path_metadata_t shader_cache_metadata;
	check(join_path(path, sizeof(path), state_path, "gl-shader-cache") == 0 &&
	          kiki_path_stat(path, &shader_cache_metadata) != 0 && errno == ENOENT,
	      "Windows startup leaves the table shader cache off disk");
#endif

	printf("\n%s\n", failures == 0 ? "RUNTIME STATE LIFECYCLE PASS" :
	                                   "RUNTIME STATE LIFECYCLE FAIL");
	return failures == 0 ? 0 : 1;
}
