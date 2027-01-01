/* Exercise CPU selection behind the host API using synthetic ELF fixtures. */
#include "guarded_arm32_fixture.h"
#include "runtime_test_backend.h"
#include "host/utf8_path.h"

#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#define PATH_CAPACITY 2048
#define CHECK(c) do { if (!(c)) { \
	fprintf(stderr, "FAIL line %d: %s\n", __LINE__, #c); return 1; \
} } while (0)

#ifndef KIKI_ENABLE_DYNARMIC
#define KIKI_ENABLE_DYNARMIC 0
#endif
static void put16(unsigned char *p, uint16_t value)
{
	p[0] = (unsigned char)value;
	p[1] = (unsigned char)(value >> 8);
}

static void put32(unsigned char *p, uint32_t value)
{
	for (unsigned i = 0; i < 4; ++i) p[i] = (unsigned char)(value >> (8u * i));
}

static int path_join(char *out, const char *base, const char *suffix)
{
	int count = snprintf(out, PATH_CAPACITY, "%s/%s", base, suffix);
	return count < 0 || count >= PATH_CAPACITY ? -1 : 0;
}

static int set_option(const char *name, const char *value)
{
#ifdef _WIN32
	return _putenv_s(name, value ? value : "");
#else
	return value ? setenv(name, value, 1) : unsetenv(name);
#endif
}

static void arm32_image(unsigned char bytes[4096], unsigned model)
{
	uint32_t base = 0x10000u;
	memcpy(bytes, "\177ELF", 4);
	bytes[4] = 1;
	bytes[5] = bytes[6] = 1;
	put16(bytes + 16, 2);
	put16(bytes + 18, 40);
	put32(bytes + 20, 1);
	put32(bytes + 24, base + 0x300);
	put32(bytes + 28, 64);
	put32(bytes + 36, model ? 0x05000400u : 0x05000200u);
	put16(bytes + 40, 52);
	put16(bytes + 42, 32);
	put16(bytes + 44, model ? 2 : 1);
	unsigned char *segment = bytes + 64;
	put32(segment, 1); /* PT_LOAD: original executable/read-only bytes. */
	put32(segment + 8, base);
	put32(segment + 12, base);
	put32(segment + 16, 4096);
	put32(segment + 20, 4096);
	put32(segment + 24, 5);
	put32(segment + 28, 4096);
	if (model) {
		const char *interp = "/lib/ld-linux-armhf.so.3";
		unsigned char *ph = segment + (32);
		put32(ph, 3); /* PT_INTERP: discovery only; this fixture does not start. */
		put32(ph + 4, 256);
		put32(ph + 16, (uint32_t)strlen(interp) + 1);
		memcpy(bytes + 256, interp, strlen(interp) + 1);
	}
	/* Exit(0), valid for the corresponding ISA; load never executes it. */
	put32(bytes + 0x300, 0xe3a00000u);
	put32(bytes + 0x304, 0xe3a07001u);
	put32(bytes + 0x308, 0xef000000u);
}

static kiki_runtime_t *create_runtime(
	const char *game, const char *root, const char *state, unsigned model);
static int identity(kiki_runtime_t *runtime, const char *selected, const char *active);
static const char *default_backend(const kiki_runtime_t *runtime);

typedef struct {
	uint32_t platform;
	const char *backend;
	int enabled;
	const char *rejected_profile;
	size_t width;
	long size_offset;
	void (*image)(unsigned char *bytes, unsigned model);
	int (*extra_checks)(const char *base, const char *game, const char *root, unsigned model);
} model_case_t;

#ifdef KIKI_TEST_CPU_EXTENSION
#include KIKI_TEST_CPU_EXTENSION
#endif

static const model_case_t cases[] = {
	{0, NULL, 0, "KISS_LE/1.41.0", 4, 64 + 16, arm32_image, NULL},
	{KIKI_RUNTIME_PLATFORM_SPIKE2_ARMHF, "dynarmic", KIKI_ENABLE_DYNARMIC,
	 NULL, 4, sizeof(Elf32_Ehdr) + offsetof(Elf32_Phdr, p_filesz), NULL, NULL},
#ifdef EXTRA_MODEL
	EXTRA_MODEL,
#endif
};

#define MODEL_COUNT (sizeof(cases) / sizeof(cases[0]))

static const char *default_backend(const kiki_runtime_t *runtime)
{
	kiki_runtime_descriptor_t descriptor = {0};
	descriptor.struct_size = sizeof(descriptor);
	if (kiki_runtime_get_descriptor(runtime, &descriptor) == KIKI_STATUS_OK) {
		for (size_t i = 0; i < MODEL_COUNT; ++i)
			if (cases[i].enabled && cases[i].platform == descriptor.platform)
				return cases[i].backend;
	}
	return "";
}

static int write_image(const char *path, unsigned model)
{
	if (!cases[model].image) {
		char digest[KIKI_SHA256_HEX_CAPACITY];
		return write_fixture(path, digest);
	}
	unsigned char bytes[4096] = {0};
	cases[model].image(bytes, model);
	FILE *file = kiki_path_fopen(path, "wb");
	if (!file) return -1;
	int ok = fwrite(bytes, 1, sizeof(bytes), file) == sizeof(bytes);
	if (fclose(file) != 0) ok = 0;
	return ok ? 0 : -1;
}

static int invalidate_load_segment(const char *path, unsigned model)
{
	/* Keep discovery's ELF/platform/interpreter checks valid, but make the
	 * first PT_LOAD filesz exceed memsz. This reaches the loader after the
	 * selected CPU is created. */
	unsigned char size[8] = {0};
	put32(size, cases[model].image ? 4097 : 0x500001u);
	size_t width = cases[model].width;
	long offset = cases[model].size_offset;
	FILE *file = kiki_path_fopen(path, "r+b");
	if (!file) return -1;
	int ok = fseek(file, offset, SEEK_SET) == 0 &&
		fwrite(size, 1, width, file) == width;
	if (fclose(file) != 0) ok = 0;
	return ok ? 0 : -1;
}

static kiki_runtime_config_t runtime_config(
	const char *game, const char *root, const char *state, unsigned model)
{
	kiki_runtime_config_t config = {0};
	config.struct_size = sizeof(config);
	config.abi_magic = KIKI_RUNTIME_ABI_MAGIC;
	config.abi_version = KIKI_RUNTIME_ABI_VERSION;
	config.game_path_utf8 = game;
	config.sysroot_path_utf8 = root;
	config.state_path_utf8 = state;
	/* Test the retired flag separately from profile selection. */
	config.profile_id_utf8 = cases[model].rejected_profile ?
		cases[model].rejected_profile : "GODZILLA_LE/1.14.0";
	return config;
}

static kiki_runtime_t *create_runtime(
	const char *game, const char *root, const char *state, unsigned model)
{
	kiki_runtime_config_t config = runtime_config(game, root, state, model);
	kiki_runtime_t *runtime = NULL;
	int32_t status = kiki_spike_create(&config, &runtime);
	if (status != KIKI_STATUS_OK)
		fprintf(stderr, "create model %u failed: %d\n", model, status);
	if (runtime) {
		kiki_runtime_descriptor_t descriptor = {0};
		descriptor.struct_size = sizeof(descriptor);
		uint32_t expected_platform = cases[model].platform;
		if (kiki_runtime_get_descriptor(runtime, &descriptor) != KIKI_STATUS_OK ||
		    descriptor.platform != expected_platform) {
			fprintf(stderr, "create model %u selected wrong platform %u, expected %u\n",
				model, descriptor.platform, expected_platform);
			kiki_runtime_destroy(runtime);
			return NULL;
		}
	}
	return runtime;
}

static int identity(kiki_runtime_t *runtime, const char *selected, const char *active)
{
	kiki_runtime_cpu_backend_info_t info = {0};
	info.struct_size = sizeof(info);
	return kiki_runtime_get_cpu_backend(runtime, &info) == KIKI_STATUS_OK &&
		info.struct_size == sizeof(info) &&
		info.info_version == KIKI_RUNTIME_CPU_BACKEND_INFO_VERSION &&
		info.experimental == (uint32_t)(selected[0] != 0) &&
		info.native_diagnostics_available == 0 &&
		strcmp(info.selected_name_utf8, selected) == 0 &&
		strcmp(info.active_name_utf8, active) == 0;
}

static int environment_checks(
	const char *game, const char *root, const char *state, unsigned model)
{
	kiki_runtime_t *runtime = NULL;
#ifdef _WIN32
	CHECK(set_option("KIKI_CPU_BACKEND", "invalid-on-windows") == 0);
	runtime = create_runtime(game, root, state, model);
	CHECK(runtime && identity(runtime, default_backend(runtime), ""));
	kiki_runtime_destroy(runtime);
#else
	kiki_runtime_config_t config = runtime_config(game, root, state, model);
	const char *invalid[] = {"auto", "Dynarmic", "dynarmic ", "missing", "\xff"};
	for (size_t i = 0; i < sizeof(invalid) / sizeof(invalid[0]); ++i) {
		CHECK(set_option("KIKI_CPU_BACKEND", invalid[i]) == 0);
		runtime = (kiki_runtime_t *)(uintptr_t)1;
		CHECK(kiki_spike_create(&config, &runtime) ==
			(i == 4 ? KIKI_STATUS_INVALID_UTF8 : KIKI_STATUS_INVALID_ARGUMENT));
		CHECK(runtime == NULL);
		kiki_path_metadata_t metadata;
		CHECK(kiki_path_stat(state, &metadata) != 0);
	}
	CHECK(set_option("KIKI_CPU_BACKEND", "unicorn") == 0);
	CHECK(kiki_spike_create(&config, &runtime) == KIKI_STATUS_NOT_IMPLEMENTED);
	CHECK(runtime == NULL);
	CHECK(set_option("KIKI_CPU_BACKEND", "") == 0);
	runtime = create_runtime(game, root, state, model);
	CHECK(runtime && identity(runtime, default_backend(runtime), ""));
	kiki_runtime_destroy(runtime);
#endif
	CHECK(set_option("KIKI_CPU_BACKEND", NULL) == 0);
	return 0;
}

static int selection_checks(kiki_runtime_t *runtime, kiki_runtime_t *other)
{
	CHECK(sizeof(kiki_runtime_cpu_backend_info_t) == 80);
	CHECK(KIKI_RUNTIME_CPU_BACKEND_INFO_V1_SIZE == 80);
	CHECK(identity(runtime, default_backend(runtime), "") && identity(other, default_backend(other), ""));
	CHECK(kiki_runtime_set_cpu_backend(NULL, "dynarmic") == KIKI_STATUS_INVALID_ARGUMENT);
	CHECK(kiki_runtime_set_cpu_backend(runtime, NULL) == KIKI_STATUS_INVALID_ARGUMENT);
	CHECK(kiki_runtime_set_cpu_backend(runtime, "") == KIKI_STATUS_INVALID_ARGUMENT);
	CHECK(kiki_runtime_set_cpu_backend(runtime, "\xff") == KIKI_STATUS_INVALID_UTF8);
	CHECK(kiki_runtime_set_cpu_backend(runtime, "unicorn") == KIKI_STATUS_NOT_IMPLEMENTED);
	CHECK(strstr(kiki_runtime_last_error(runtime), "removed"));
	CHECK(identity(runtime, default_backend(runtime), ""));
	CHECK(kiki_runtime_state(runtime) == KIKI_RUNTIME_CREATED);
	const char *invalid[] = {"Dynarmic", "unicorn ", "auto", "missing"};
	for (size_t i = 0; i < sizeof(invalid) / sizeof(invalid[0]); ++i) {
		CHECK(kiki_runtime_set_cpu_backend(runtime, invalid[i]) == KIKI_STATUS_INVALID_ARGUMENT);
		CHECK(identity(runtime, default_backend(runtime), ""));
		CHECK(kiki_runtime_state(runtime) == KIKI_RUNTIME_CREATED);
	}
	kiki_runtime_descriptor_t descriptor = {0};
	descriptor.struct_size = sizeof(descriptor);
	CHECK(kiki_runtime_get_descriptor(runtime, &descriptor) == KIKI_STATUS_OK);
	for (size_t i = 0; i < MODEL_COUNT; ++i) {
		const model_case_t *test = &cases[i];
		if (!test->backend) continue;
		int available = test->enabled && descriptor.platform == test->platform;
		CHECK(kiki_runtime_set_cpu_backend(runtime, test->backend) ==
			(available ? KIKI_STATUS_OK : KIKI_STATUS_NOT_IMPLEMENTED));
		CHECK(identity(runtime, default_backend(runtime), ""));
		char invalid[64];
		snprintf(invalid, sizeof(invalid), "%s ", test->backend);
		CHECK(kiki_runtime_set_cpu_backend(runtime, invalid) == KIKI_STATUS_INVALID_ARGUMENT);
	}
	CHECK(identity(runtime, default_backend(runtime), ""));
	CHECK(identity(other, default_backend(other), ""));
	CHECK(kiki_runtime_set_cpu_backend(runtime, "unicorn") == KIKI_STATUS_NOT_IMPLEMENTED);
	CHECK(identity(runtime, default_backend(runtime), ""));
	CHECK(kiki_runtime_state(runtime) == KIKI_RUNTIME_CREATED);
	CHECK(kiki_runtime_get_cpu_backend(NULL, NULL) == KIKI_STATUS_INVALID_ARGUMENT);
	CHECK(kiki_runtime_get_cpu_backend(runtime, NULL) == KIKI_STATUS_INVALID_ARGUMENT);
	struct {
		uint32_t before;
		kiki_runtime_cpu_backend_info_t info;
		unsigned char tail[13];
	} guarded;
	memset(&guarded, 0xa5, sizeof(guarded));
	guarded.info.struct_size = KIKI_RUNTIME_CPU_BACKEND_INFO_V1_SIZE - 1;
	unsigned char original[sizeof(guarded)];
	memcpy(original, &guarded, sizeof(guarded));
	CHECK(kiki_runtime_get_cpu_backend(runtime, &guarded.info) == KIKI_STATUS_INVALID_ARGUMENT);
	CHECK(memcmp(original, &guarded, sizeof(guarded)) == 0);
	guarded.info.struct_size = sizeof(guarded.info) + sizeof(guarded.tail);
	CHECK(kiki_runtime_get_cpu_backend(runtime, &guarded.info) == KIKI_STATUS_OK);
	CHECK(guarded.before == UINT32_C(0xa5a5a5a5));
	CHECK(guarded.info.struct_size == sizeof(guarded.info) + sizeof(guarded.tail));
	for (size_t i = 0; i < sizeof(guarded.tail); ++i) CHECK(guarded.tail[i] == 0xa5);
	CHECK(strcmp(guarded.info.selected_name_utf8, default_backend(runtime)) == 0);
	return 0;
}

static int unselected_load_checks(
	const char *game, const char *root, const char *state, unsigned model)
{
	kiki_runtime_t *runtime = create_runtime(game, root, state, model);
	CHECK(runtime);
	if (default_backend(runtime)[0]) {
		kiki_runtime_destroy(runtime);
		return 0; /* A frontend is present for this model. */
	}
	CHECK(identity(runtime, "", ""));
	kiki_path_metadata_t metadata;
	CHECK(kiki_path_stat(state, &metadata) != 0);
	for (unsigned attempt = 0; attempt < 2; ++attempt) {
		CHECK(kiki_runtime_load(runtime) == KIKI_STATUS_NOT_IMPLEMENTED);
		CHECK(kiki_runtime_state(runtime) == KIKI_RUNTIME_CREATED);
		CHECK(identity(runtime, "", ""));
		CHECK(kiki_path_stat(state, &metadata) != 0);
		/* First load freezes selection even though no backend or writable
		 * state was acquired. State refusal precedes unavailable native. */
		CHECK(kiki_runtime_set_cpu_backend(runtime, "unicorn") == KIKI_STATUS_INVALID_STATE);
	}
	kiki_runtime_stop(runtime);
	CHECK(kiki_runtime_set_cpu_backend(runtime, "unicorn") == KIKI_STATUS_INVALID_STATE);
	CHECK(kiki_runtime_load(runtime) == KIKI_STATUS_NOT_IMPLEMENTED);
	CHECK(identity(runtime, "", ""));
	CHECK(kiki_path_stat(state, &metadata) != 0);
	kiki_runtime_destroy(runtime);
	return 0;
}

int main(int argc, char **argv)
{
	CHECK(argc == 2);
	setvbuf(stdout, NULL, _IONBF, 0);
	CHECK(set_option("KIKI_CPU_BACKEND", NULL) == 0);
	CHECK(set_option("KIKI_TCG_BUFFER_MB", NULL) == 0);
	CHECK(set_option("KIKI_GUEST_PROFILE", NULL) == 0);
	CHECK(set_option("KIKI_ARM32_MONITOR_PROFILE", NULL) == 0);
	/* Runtime options do not provide an implicit CPU-selection escape hatch. */
	CHECK(set_option("KIKI_RUNTIME_OPTIONS", "cpu-backend=unknown") == 0);
	CHECK(kiki_path_mkdir(argv[1], 0700) == 0);
	for (unsigned model = 0; model < MODEL_COUNT; ++model) {
		char root[PATH_CAPACITY], games[PATH_CAPACITY], directory[PATH_CAPACITY];
		char game[PATH_CAPACITY], selection_state[PATH_CAPACITY], state_default[PATH_CAPACITY];
		char suffix[64];
		snprintf(suffix, sizeof(suffix), "root-%u", model);
		CHECK(path_join(root, argv[1], suffix) == 0 && kiki_path_mkdir(root, 0700) == 0);
		CHECK(path_join(games, root, "games") == 0 && kiki_path_mkdir(games, 0700) == 0);
		CHECK(path_join(directory, games, "synthetic") == 0 && kiki_path_mkdir(directory, 0700) == 0);
		CHECK(path_join(game, directory, "game") == 0 && write_image(game, model) == 0);
		snprintf(suffix, sizeof(suffix), "state-selection-%u", model);
		CHECK(path_join(selection_state, argv[1], suffix) == 0);
		snprintf(suffix, sizeof(suffix), "state-default-%u", model);
		CHECK(path_join(state_default, argv[1], suffix) == 0);
		if (cases[model].rejected_profile) {
			kiki_runtime_config_t unsupported = runtime_config(
				game, root, selection_state, model);
			unsupported.profile_id_utf8 = cases[model].rejected_profile;
			unsupported.flags = 0;
			kiki_runtime_t *rejected = (kiki_runtime_t *)(uintptr_t)1;
			CHECK(kiki_spike_create(&unsupported, &rejected) ==
				KIKI_STATUS_UNSUPPORTED_GUEST);
			CHECK(rejected == NULL);
			unsupported.profile_id_utf8 = NULL;
			unsupported.flags = KIKI_RUNTIME_FLAG_PROFILE_FREE;
			CHECK(kiki_spike_create(&unsupported, &rejected) ==
				KIKI_STATUS_INVALID_ARGUMENT);
			CHECK(rejected == NULL);
			kiki_path_metadata_t metadata;
			CHECK(kiki_path_stat(selection_state, &metadata) != 0);
			printf("PASS: unlinked model %u rejected before state creation in both modes\n", model);
			continue;
		}
		kiki_runtime_t *runtime = create_runtime(game, root, selection_state, model);
		kiki_runtime_t *other = create_runtime(game, root, state_default, model);
		CHECK(runtime && other);
		CHECK(selection_checks(runtime, other) == 0);
		const char *expected = default_backend(other);
		if (!expected[0]) {
			kiki_runtime_destroy(runtime);
			kiki_runtime_destroy(other);
			CHECK(unselected_load_checks(game, root, selection_state, model) == 0);
			continue;
		}
		int32_t status = kiki_runtime_load(runtime);
		if (status != KIKI_STATUS_OK)
			fprintf(stderr, "load model %u failed: %d: %s\n", model, status,
				kiki_runtime_last_error(runtime));
		CHECK(status == KIKI_STATUS_OK);
		CHECK(identity(runtime, expected, expected));
		CHECK(kiki_runtime_state(runtime) == KIKI_RUNTIME_LOADED);
		CHECK(kiki_runtime_set_cpu_backend(runtime, "unicorn") == KIKI_STATUS_INVALID_STATE);
		CHECK(kiki_runtime_load(other) == KIKI_STATUS_OK);
		CHECK(identity(other, expected, expected));
		kiki_runtime_stop(runtime);
		CHECK(kiki_runtime_set_cpu_backend(runtime, "unicorn") == KIKI_STATUS_INVALID_STATE);
		CHECK(identity(runtime, expected, expected));
		kiki_runtime_destroy(runtime);
		kiki_runtime_destroy(other);
		if (cases[model].extra_checks)
			CHECK(cases[model].extra_checks(argv[1], game, root, model) == 0);
		/* All four newly completed profiles expose their unchanged cabinet
		 * inventories alongside their full executable bindings. */
		if (cases[model].platform == KIKI_RUNTIME_PLATFORM_SPIKE2_ARMHF) {
			static const char *const completed_profiles[] = {
				"FOO_FIGHTERS_LE/1.06.0", "FOO_FIGHTERS_PRO/1.06.0",
				"KING_KONG_LE/1.03.0", "KING_KONG_PRO/1.03.0",
			};
			static const unsigned counts[][4] = {
				{89, 22, 721, 7}, {80, 17, 409, 6},
				{88, 25, 496, 8}, {86, 18, 496, 7},
			};
			for (size_t i = 0; i < sizeof(completed_profiles) / sizeof(completed_profiles[0]); i++) {
				unsigned matches = 0;
				for (size_t j = 0; j < kiki_machine_profile_count(); j++) {
					kiki_machine_profile_info_t info = {0};
					info.struct_size = sizeof(info);
					CHECK(kiki_machine_profile_get_info(j, &info) == KIKI_STATUS_OK);
					if (strcmp(info.profile_id_utf8, completed_profiles[i])) continue;
					matches++;
					CHECK(info.switch_count == counts[i][0]);
					CHECK(info.driver_count == counts[i][1]);
					CHECK(info.lamp_count == counts[i][2]);
					CHECK(info.node_count == counts[i][3]);
				}
				CHECK(matches == 1);
			}
			/* Godzilla 1.13.0 retains its cabinet inventory, but its launch
			 * bindings are still incomplete and must fail before ELF loading. */
			const char *catalog_only = "GODZILLA_LE/1.13.0";
			char state[PATH_CAPACITY];
			CHECK(path_join(state, argv[1], "state-catalog-only") == 0);
			kiki_runtime_config_t cfg = runtime_config(game, root, state, model);
			cfg.profile_id_utf8 = catalog_only;
			kiki_runtime_t *rt = NULL;
			CHECK(kiki_spike_create(&cfg, &rt) == KIKI_STATUS_OK && rt);
			CHECK(invalidate_load_segment(game, model) == 0);
			CHECK(kiki_runtime_load(rt) == KIKI_STATUS_UNSUPPORTED_GUEST);
			CHECK(kiki_runtime_state(rt) == KIKI_RUNTIME_FAILED);
			CHECK(strstr(kiki_runtime_last_error(rt), catalog_only));
			CHECK(strstr(kiki_runtime_last_error(rt), "catalog-only"));
			CHECK(strstr(kiki_runtime_last_error(rt), "runtime bindings are incomplete"));
			kiki_runtime_destroy(rt);
			CHECK(write_image(game, model) == 0);
			kiki_path_metadata_t metadata;
			CHECK(kiki_path_stat(state, &metadata) != 0);
		}
		/* Neither a valid image nor a known profile permits profile-free mode. */
		kiki_runtime_config_t absent = runtime_config(game, root, selection_state, model);
		absent.flags = KIKI_RUNTIME_FLAG_PROFILE_FREE;
		kiki_runtime_t *denied = NULL;
		CHECK(kiki_spike_create(&absent, &denied) == KIKI_STATUS_INVALID_ARGUMENT && !denied);
		absent.profile_id_utf8 = NULL;
		absent.flags = 0;
		/* A synthetic directory gives the resolver no title hint. */
		CHECK(kiki_spike_create(&absent, &denied) == KIKI_STATUS_UNSUPPORTED_GUEST && !denied);
		snprintf(suffix, sizeof(suffix), "state-env-%u", model);
		CHECK(path_join(selection_state, argv[1], suffix) == 0);
		CHECK(environment_checks(game, root, selection_state, model) == 0);
		/* An explicit profile must allow KIKI_RUNTIME_FLAG_DISPLAY_RGBA32_BOTTOM_LEFT
		 * all the way through kiki_runtime_load(). */
		snprintf(suffix, sizeof(suffix), "state-rgba32-%u", model);
		CHECK(path_join(selection_state, argv[1], suffix) == 0);
		{
			kiki_runtime_config_t rgba_cfg = runtime_config(game, root, selection_state, model);
			rgba_cfg.flags |= KIKI_RUNTIME_FLAG_DISPLAY_RGBA32_BOTTOM_LEFT;
			kiki_runtime_t *rgba_rt = NULL;
			kiki_display_info_t dinfo = {0};
			dinfo.struct_size = sizeof(dinfo);
			CHECK(kiki_spike_create(&rgba_cfg, &rgba_rt) == KIKI_STATUS_OK && rgba_rt);
			CHECK(kiki_runtime_load(rgba_rt) == KIKI_STATUS_OK);
			CHECK(kiki_runtime_get_display_info(rgba_rt, 0u, &dinfo) == KIKI_STATUS_OK);
			CHECK(dinfo.pixel_format == KIKI_DISPLAY_RGBA32 &&
			      dinfo.origin == KIKI_DISPLAY_ORIGIN_BOTTOM_LEFT &&
			      dinfo.row_bytes == dinfo.width * 4u);
			kiki_runtime_destroy(rgba_rt);
		}
		/* Create pins the valid synthetic image first. Corrupt its segment
		 * through the same file afterwards: deleting a pathname would leave
		 * the pinned stream valid, while an initially missing path fails create. */
		snprintf(suffix, sizeof(suffix), "state-rollback-%u", model);
		CHECK(path_join(selection_state, argv[1], suffix) == 0);
		runtime = create_runtime(game, root, selection_state, model);
		CHECK(runtime);
		CHECK(invalidate_load_segment(game, model) == 0);
		CHECK(kiki_runtime_load(runtime) == KIKI_STATUS_UNSUPPORTED_GUEST);
		CHECK(strcmp(kiki_runtime_last_error(runtime), "PT_LOAD file size exceeds memory size") == 0);
		CHECK(identity(runtime, expected, ""));
		CHECK(kiki_runtime_state(runtime) == KIKI_RUNTIME_FAILED);
		CHECK(kiki_runtime_set_cpu_backend(runtime, "unicorn") == KIKI_STATUS_INVALID_STATE);
		kiki_runtime_destroy(runtime);
		printf("PASS: public CPU selection and load, model %u\n", model);
	}
	puts("PASS: explicit CPU backend ABI, sizing, lifecycle and native-option rejection");
	return 0;
}
