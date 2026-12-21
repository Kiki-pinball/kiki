#include "kiki_host_catalog.h"
#include "kiki/kiki_runtime.h"
#include "api/kiki_runtime_profile.h"
#include <stdio.h>
#include <string.h>

#define CHECK(expr) do { if (!(expr)) { fprintf(stderr, "%d: %s\n", __LINE__, #expr); return 1; } } while (0)

static const char *const expected_ids[] = {
#include "kiki_profile_manifest_ids.inc"
};

int main(void)
{
	struct { kiki_host_profile value; unsigned char tail[8]; } record = {0};
	kiki_host_profile *out = &record.value;
	out->abi = KIKI_HOST_ABI;
	out->size = sizeof(*out) - 1;
	CHECK(kiki_host_profile_at(0, NULL) == KIKI_HOST_INVALID);
	CHECK(kiki_host_profile_at(0, out) == KIKI_HOST_INCOMPATIBLE);
	out->size = sizeof(record);
	out->abi++;
	CHECK(kiki_host_profile_at(0, out) == KIKI_HOST_INCOMPATIBLE);
	out->abi = KIKI_HOST_ABI;
	memset(record.tail, 0xa5, sizeof(record.tail));

	size_t count = kiki_machine_profile_count();
	CHECK(count && count < UINT32_MAX && count == shim_machine_profile_count());
	CHECK(count == sizeof(expected_ids) / sizeof(expected_ids[0]));
	for (size_t i = 0; i < count; ++i) {
		const machine_profile_t *p = kiki_runtime_profile_resolve(expected_ids[i], NULL);
		CHECK(p && p->profile_id && !strcmp(expected_ids[i], p->profile_id));
		CHECK(p->platform && !strcmp(p->platform, "spike2"));
		CHECK(p->guest_abi && !strcmp(p->guest_abi, "armhf"));
		const char *slash = strchr(expected_ids[i], '/');
		CHECK(slash && p->game_id && p->game_version);
		size_t id_length = (size_t)(slash - expected_ids[i]);
		CHECK(strlen(p->game_id) == id_length && !strncmp(expected_ids[i], p->game_id, id_length));
		CHECK(!strcmp(slash + 1, p->game_version));
	}
	for (uint32_t index = 0; index < count; ++index) {
		kiki_machine_profile_info_t old = {0};
		old.struct_size = sizeof(old);
		CHECK(kiki_machine_profile_get_info(index, &old) == KIKI_STATUS_OK);
		CHECK(kiki_host_profile_at(index, out) == KIKI_HOST_OK);
		CHECK(out->index == index && out->size == sizeof(record));
		CHECK(out->formats == (KIKI_HOST_EXTRACTED | KIKI_HOST_ROM_SET));
		CHECK(!strcmp(out->system_id, "spike2"));
		CHECK(!strcmp(out->profile_id, old.profile_id_utf8));
		CHECK(!strcmp(out->game_id, old.game_id_utf8));
		CHECK(!strcmp(out->game_version, old.game_version_utf8));
		CHECK(kiki_host_find_profile(NULL, old.profile_id_utf8, out) == KIKI_HOST_OK);
		CHECK(out->index == index);
		CHECK(kiki_host_find_profile("missing", old.profile_id_utf8, out) == KIKI_HOST_NOT_FOUND);
		CHECK(kiki_host_find_profile("", old.profile_id_utf8, out) == KIKI_HOST_INVALID);
	}
	CHECK(kiki_host_profile_at((uint32_t)count, out) == KIKI_HOST_END);
	CHECK(kiki_host_find_profile(NULL, NULL, out) == KIKI_HOST_INVALID);
	CHECK(kiki_host_find_profile(NULL, "godzilla_le", out) == KIKI_HOST_NOT_FOUND);
	CHECK(out->index == count - 1);
	for (size_t i = 0; i < sizeof(record.tail); ++i) CHECK(record.tail[i] == 0xa5);
	printf("Validated %zu linked profiles through the host ABI\n", count);
	return 0;
}
