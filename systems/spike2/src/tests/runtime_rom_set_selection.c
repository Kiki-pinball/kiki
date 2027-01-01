/*
 * ROM-set selection at kiki_spike_create (api/kiki_runtime.c).
 *
 * A ZIP is selected by its signature. Its filename or the game's own
 * metadata can select a profile without an explicit id. No ROM is required.
 */

#include <kiki/kiki_runtime.h>
#include <kiki/kiki_game_formats.h>
#include "api/kiki_runtime_platform.h"

#include "zip_test_writer.h"

#include <stdint.h>
#include <stdio.h>
#include <string.h>

#if defined(_WIN32)
#include <direct.h>
#include <windows.h>
#define test_mkdir(path) _mkdir(path)
#define test_rmdir(path) _rmdir(path)
#define get_pid() ((unsigned long)GetCurrentProcessId())
#else
#include <sys/stat.h>
#include <unistd.h>
#define test_mkdir(path) mkdir(path, 0775)
#define test_rmdir(path) rmdir(path)
#define get_pid() ((unsigned long)getpid())
#endif

static int failures;

static void check(int condition, const char *description)
{
	printf("  [%s] %s\n", condition ? "PASS" : "FAIL", description);
	if (!condition)
		failures++;
}

static int32_t create(
	const char *game_path, const char *sysroot_path, const char *profile_id,
	uint32_t flags, kiki_runtime_t **runtime)
{
	kiki_runtime_config_t config;
	memset(&config, 0, sizeof(config));
	config.struct_size = sizeof(config);
	config.abi_magic = KIKI_RUNTIME_ABI_MAGIC;
	config.abi_version = KIKI_RUNTIME_ABI_VERSION;
	config.game_path_utf8 = game_path;
	config.sysroot_path_utf8 = sysroot_path;
	config.profile_id_utf8 = profile_id;
	config.flags = flags;
	*runtime = (kiki_runtime_t *)(uintptr_t)1u;
	return kiki_spike_create(&config, runtime);
}

static void check_accepted(
	const char *game_path, const char *sysroot_path, const char *profile_id,
	uint32_t expected_platform, const char *expected_profile, const char *description)
{
	kiki_runtime_t *runtime = NULL;
	int32_t status = create(game_path, sysroot_path, profile_id, 0, &runtime);
	kiki_runtime_descriptor_t descriptor;
	memset(&descriptor, 0, sizeof(descriptor));
	descriptor.struct_size = sizeof(descriptor);
	check(status == KIKI_STATUS_OK && runtime &&
	      kiki_runtime_get_descriptor(runtime, &descriptor) == KIKI_STATUS_OK &&
	      descriptor.platform == expected_platform && descriptor.profile_id_utf8 &&
	      (!expected_profile || !strcmp(expected_profile, descriptor.profile_id_utf8)) &&
	      descriptor.profile_selection ==
	          (profile_id && !strcmp(profile_id, descriptor.profile_id_utf8)
	              ? KIKI_RUNTIME_PROFILE_SELECTION_EXPLICIT : KIKI_RUNTIME_PROFILE_SELECTION_INFERRED),
	      description);
	if (status == KIKI_STATUS_OK && runtime)
		kiki_runtime_destroy(runtime);
}

static void check_refused(
	const char *game_path, const char *sysroot_path, const char *profile_id,
	uint32_t flags, const char *description)
{
	kiki_runtime_t *runtime = NULL;
	check(create(game_path, sysroot_path, profile_id, flags, &runtime) ==
	          (flags & KIKI_RUNTIME_FLAG_PROFILE_FREE ? KIKI_STATUS_INVALID_ARGUMENT : KIKI_STATUS_UNSUPPORTED_GUEST) &&
	      runtime == NULL,
	      description);
}

int main(void)
{
	char folder[128], games[192], archive[256];
	snprintf(folder, sizeof(folder), "runtime-rom-set-%lu", get_pid());
	snprintf(games, sizeof(games), "%s/games", folder);
	snprintf(archive, sizeof(archive), "%s/godzilla.zip", games);
	test_mkdir(folder);
	test_mkdir(games);
	const member_spec_t set[] = {
		{"game", MEMBER_FILE, "\177ELF", 0755u, 0, 0, NULL, 0, 0},
		{"root/lib/ld-linux.so.3", MEMBER_FILE, "loader", 0755u, 0, 0, NULL, 0, 0},
	};
	check(write_archive(archive, set, sizeof(set) / sizeof(set[0]), 0, NULL, 0),
	      "write a ROM set below a folder named games");

	printf("accepted:\n");
	check_accepted(archive, archive, "GODZILLA_LE/1.14.0",
	               KIKI_RUNTIME_PLATFORM_SPIKE2_ARMHF, "GODZILLA_LE/1.14.0",
	               "a self-contained set with an explicit Spike 2 profile");
	check_accepted(archive, folder, "GODZILLA_LE/1.14.0",
	               KIKI_RUNTIME_PLATFORM_SPIKE2_ARMHF, "GODZILLA_LE/1.14.0",
	               "a set with a separate Stern root directory");
	check_accepted("C:/fixtures/games/godzilla_le/game", NULL, "GODZILLA_LE/1.14.0",
	               KIKI_RUNTIME_PLATFORM_SPIKE2_ARMHF, "GODZILLA_LE/1.14.0",
	               "an extracted executable path still selects its directory root");

	const uint32_t formats = KIKI_GAME_FORMAT_EXTRACTED | KIKI_GAME_FORMAT_ROM_SET;
	check(kiki_runtime_game_formats(KIKI_RUNTIME_PLATFORM_SPIKE2_ARMHF) == formats &&
	      kiki_runtime_game_formats(KIKI_RUNTIME_PLATFORM_UNKNOWN) == 0,
	      "an unknown platform advertises no formats");
	static const kiki_linked_platform_t linked[] = {
#include "kiki_platforms.inc"
	};
	const size_t platforms = sizeof(linked) / sizeof(linked[0]);
	unsigned seen[sizeof(linked) / sizeof(linked[0])] = {0};
	for (size_t i = 0; i < kiki_machine_profile_count(); ++i) {
		kiki_machine_profile_info_t info = {0};
		info.struct_size = sizeof(info);
		if (kiki_machine_profile_get_info(i, &info) != KIKI_STATUS_OK || !info.profile_id_utf8) {
			check(0, "compiled profile is readable");
			continue;
		}
		size_t p = 0;
		while (p < platforms && linked[p].id != info.platform) ++p;
		if (p == platforms) {
			check(0, "unexpected platform in compiled catalog");
			continue;
		}
		if (seen[p]++) continue;
		check(kiki_runtime_game_formats(info.platform) == linked[p].formats,
		      "platform advertises its declared game formats");
		check_accepted(archive, archive, info.profile_id_utf8, info.platform, info.profile_id_utf8,
		               "linked platform can mount both roots from a set");
		check_accepted(archive, folder, info.profile_id_utf8, info.platform, info.profile_id_utf8,
		               "linked platform can use a separate root directory");
	}
	for (size_t p = 0; p < platforms; ++p)
		check(seen[p] != 0, "catalog covers each declared platform");

	char named[256], associations[256];
	snprintf(named, sizeof(named), "%s/anything_114h_color_v2.zip", games);
	snprintf(associations, sizeof(associations), "%s/kiki-profiles.ini", games);
	/* An arbitrary prefix carries no title. Only the ELF directory needs
	 * to identify the game, even when the short name looks familiar. */
	char game[512] = "\177ELF\1\1";
	game[18] = 40;
	game[32] = 64;
	game[46] = 40;
	game[48] = 3;
	game[50] = 1;
	game[104 + 16] = (char)200;
	game[104 + 20] = 16;
	memcpy(game + 201, ".rodata", 8);
	game[144] = 1;
	game[144 + 16] = (char)240;
	game[144 + 20] = 64;
	memcpy(game + 241, "godzilla_le", 12);
	member_spec_t compact[] = {set[0], set[1]};
	compact[0].data = game;
	compact[0].data_length = sizeof(game);
	check(write_archive(named, compact, 2, 0, NULL, 0), "write a renamed set with an embedded directory");
	check_accepted(named, NULL, NULL, KIKI_RUNTIME_PLATFORM_SPIKE2_ARMHF, "GODZILLA_LE/1.14.0",
	               "compact set uses its own root and a profile from its contents");
	check_accepted(named, NULL, "UNREGISTERED/9.99.0", KIKI_RUNTIME_PLATFORM_SPIKE2_ARMHF, "GODZILLA_LE/1.14.0",
	               "stale registration falls back to the remembered ROM");
	FILE *ini = fopen(associations, "ab");
	check(ini != NULL, "open the remembered profile for editing");
	if (ini) {
		fputs("override=GODZILLA_LE/1.13.0\n", ini);
		fclose(ini);
	}
	check_accepted(named, NULL, NULL, KIKI_RUNTIME_PLATFORM_SPIKE2_ARMHF, "GODZILLA_LE/1.13.0",
	               "automatic selection honors a manual override");
	check_accepted(named, NULL, "GODZILLA_LE/1.14.0", KIKI_RUNTIME_PLATFORM_SPIKE2_ARMHF,
	               "GODZILLA_LE/1.14.0", "an explicit host profile takes priority over the INI");
	check(remove(named) == 0, "released the compact archive");
	check(remove(associations) == 0, "the detected profile is stored beside the ROM");
	check_accepted(archive, NULL, "GODZILLA_LE/1.99.0", KIKI_RUNTIME_PLATFORM_SPIKE2_ARMHF, NULL,
	               "an unlisted version can use a likely cabinet");
	printf("refused:\n");
	check_refused(archive, archive, "NOT_A_GAME/1.0.0", 0,
	              "a set with an unknown profile");
	check_refused(archive, archive, NULL, KIKI_RUNTIME_FLAG_PROFILE_FREE,
	              "the retired profile-free flag is still invalid");

	remove(archive);
	check(test_rmdir(games) == 0, "a caller hint alone was not saved as a detection");
	test_rmdir(folder);
	if (failures) {
		printf("runtime_rom_set_selection: %d failure(s)\n", failures);
		return 1;
	}
	printf("runtime_rom_set_selection: all checks passed\n");
	return 0;
}
