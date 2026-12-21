#include <kiki/kiki_runtime.h>

#include <stdio.h>
#include <string.h>

static int failures;

static void check(int condition, const char *description)
{
	printf("  [%s] %s\n", condition ? "PASS" : "FAIL", description);
	if (!condition)
		failures++;
}

static int bytes_are(
	const unsigned char *bytes, size_t begin, size_t end, unsigned char value)
{
	for (size_t index = begin; index < end; index++)
		if (bytes[index] != value)
			return 0;
	return 1;
}

int main(void)
{
	size_t count = kiki_machine_profile_count();
	check(count > 0, "compiled machine catalog is not empty");

	kiki_machine_profile_info_t selected;
	memset(&selected, 0, sizeof(selected));
	int catalog_valid = 1;
	for (size_t index = 0; index < count; index++) {
		kiki_machine_profile_info_t info;
		memset(&info, 0, sizeof(info));
		info.struct_size = sizeof(info);
		catalog_valid = catalog_valid &&
			kiki_machine_profile_get_info(index, &info) == KIKI_STATUS_OK &&
			info.info_version == KIKI_MACHINE_PROFILE_INFO_VERSION &&
			info.profile_id_utf8 && info.game_id_utf8 && info.game_version_utf8;
		if (info.profile_id_utf8 &&
		    strcmp(info.profile_id_utf8, "GODZILLA_LE/1.14.0") == 0)
			selected = info;
#if KIKI_TEST_LAUNCH && KIKI_TEST_SPIKE2_ONLY
		catalog_valid = catalog_valid && info.platform == KIKI_RUNTIME_PLATFORM_SPIKE2_ARMHF;
#endif
	}
	check(catalog_valid, "catalog returns versioned profile identities");

	printf("  Godzilla inventory: platform=%u switches=%u drivers=%u lamps=%u nodes=%u\n",
	       selected.platform, selected.switch_count, selected.driver_count,
	       selected.lamp_count, selected.node_count);
	check(
		selected.profile_id_utf8 &&
		selected.platform == KIKI_RUNTIME_PLATFORM_SPIKE2_ARMHF &&
		selected.switch_count == 81 &&
		selected.driver_count == 19 &&
		selected.lamp_count == 244 &&
		selected.node_count > 0,
		"Godzilla 1.14 exposes its compiled inventory counts");

	kiki_machine_switch_info_t sw;
	memset(&sw, 0xa5, sizeof(sw));
	sw.struct_size = KIKI_MACHINE_SWITCH_INFO_V1_SIZE;
	check(
		selected.profile_id_utf8 &&
		kiki_machine_profile_get_switch(selected.profile_id_utf8, 0, &sw) ==
			KIKI_STATUS_OK &&
		sw.info_version == KIKI_MACHINE_SWITCH_INFO_VERSION &&
		sw.manual_id_utf8 && sw.address_utf8 && sw.name_utf8 &&
		bytes_are((const unsigned char *)&sw,
			KIKI_MACHINE_SWITCH_INFO_V1_SIZE, sizeof(sw), 0xa5),
		"catalog accepts V1 switch rows without writing past caller size");

	kiki_machine_driver_info_t driver;
	memset(&driver, 0xa5, sizeof(driver));
	driver.struct_size = KIKI_MACHINE_DRIVER_INFO_V1_SIZE;
	check(
		selected.profile_id_utf8 &&
		kiki_machine_profile_get_driver(selected.profile_id_utf8, 0, &driver) ==
			KIKI_STATUS_OK &&
		driver.info_version == KIKI_MACHINE_DRIVER_INFO_VERSION &&
		driver.manual_id_utf8 && driver.address_utf8 && driver.name_utf8 &&
		bytes_are((const unsigned char *)&driver,
			KIKI_MACHINE_DRIVER_INFO_V1_SIZE, sizeof(driver), 0xa5),
		"catalog accepts V1 driver rows without writing past caller size");

	kiki_machine_lamp_info_t lamp;
	memset(&lamp, 0xa5, sizeof(lamp));
	lamp.struct_size = KIKI_MACHINE_LAMP_INFO_V1_SIZE;
	check(
		selected.profile_id_utf8 &&
		kiki_machine_profile_get_lamp(selected.profile_id_utf8, 0, &lamp) ==
			KIKI_STATUS_OK &&
		lamp.info_version == KIKI_MACHINE_LAMP_INFO_VERSION &&
		lamp.manual_id_utf8 && lamp.address_utf8 && lamp.name_utf8 &&
		bytes_are((const unsigned char *)&lamp,
			KIKI_MACHINE_LAMP_INFO_V1_SIZE, sizeof(lamp), 0xa5),
		"catalog accepts V1 lamp rows without writing past caller size");

	kiki_machine_node_info_t node;
	memset(&node, 0xa5, sizeof(node));
	node.struct_size = KIKI_MACHINE_NODE_INFO_V1_SIZE;
	check(
		selected.profile_id_utf8 &&
		kiki_machine_profile_get_node(selected.profile_id_utf8, 0, &node) ==
			KIKI_STATUS_OK &&
		node.info_version == KIKI_MACHINE_NODE_INFO_VERSION &&
		bytes_are((const unsigned char *)&node,
			KIKI_MACHINE_NODE_INFO_V1_SIZE, sizeof(node), 0xa5),
		"catalog accepts V1 node rows without writing past caller size");

	struct {
		kiki_machine_profile_info_t info;
		unsigned char unknown_tail[8];
	} extended;
	memset(&extended, 0xa5, sizeof(extended));
	extended.info.struct_size = (uint32_t)sizeof(extended);
	check(
		kiki_machine_profile_get_info(0, &extended.info) == KIKI_STATUS_OK &&
		bytes_are(extended.unknown_tail, 0, sizeof(extended.unknown_tail), 0xa5),
		"catalog preserves an oversized caller's unknown tail");

	kiki_machine_profile_info_t undersized;
	memset(&undersized, 0, sizeof(undersized));
	undersized.struct_size = KIKI_MACHINE_PROFILE_INFO_V1_SIZE - 1u;
	check(
		kiki_machine_profile_get_info(0, &undersized) ==
			KIKI_STATUS_INVALID_ARGUMENT &&
		kiki_machine_profile_get_info(count, &selected) ==
			KIKI_STATUS_INVALID_ARGUMENT,
		"catalog rejects invalid caller shapes and indices");

	/* Cabinet roles: every populated profile classifies the switches a host
	 * needs to drive a game from the cabinet, and a switch read by index
	 * reports the same role it is found by. */
	static const uint32_t required_roles[] = {
		KIKI_SWITCH_ROLE_START, KIKI_SWITCH_ROLE_TILT,
		KIKI_SWITCH_ROLE_COIN_1,
		KIKI_SWITCH_ROLE_SERVICE_SELECT, KIKI_SWITCH_ROLE_SERVICE_PLUS,
		KIKI_SWITCH_ROLE_SERVICE_MINUS, KIKI_SWITCH_ROLE_SERVICE_BACK,
		KIKI_SWITCH_ROLE_FLIPPER_LOWER_LEFT,
		KIKI_SWITCH_ROLE_FLIPPER_LOWER_RIGHT,
	};
	int roles_valid = 1;
	size_t populated = 0;
	for (size_t index = 0; index < count; index++) {
		kiki_machine_profile_info_t info;
		memset(&info, 0, sizeof(info));
		info.struct_size = sizeof(info);
		/* Other adapters in the composition check their own catalogs. */
		if (kiki_machine_profile_get_info(index, &info) != KIKI_STATUS_OK ||
		    info.platform != KIKI_RUNTIME_PLATFORM_SPIKE2_ARMHF ||
		    info.switch_count == 0)
			continue;
		populated++;
		for (size_t role = 0;
		     role < sizeof(required_roles) / sizeof(required_roles[0]); role++) {
			kiki_machine_switch_info_t found;
			memset(&found, 0, sizeof(found));
			found.struct_size = sizeof(found);
			int32_t result = kiki_machine_profile_find_switch_role(
				info.profile_id_utf8, required_roles[role], &found);
			/* These Home Edition switch maps only have a coin door
			 * interlock. Never expose that as a credit input. */
			if (required_roles[role] == KIKI_SWITCH_ROLE_COIN_1 &&
			    (!strcmp(info.profile_id_utf8, "JURASSIC_PARK_THE_PIN/1.05.0") ||
			     !strcmp(info.profile_id_utf8, "STAR_WARS_ELG/1.10.0"))) {
				check(result == KIKI_STATUS_INVALID_ARGUMENT,
					"Home Edition has no coin input");
				continue;
			}
			if (result != KIKI_STATUS_OK ||
			    found.info_version != KIKI_MACHINE_SWITCH_INFO_VERSION ||
			    found.role != required_roles[role] ||
			    !found.manual_id_utf8 || !found.manual_id_utf8[0]) {
				printf("  %s lacks cabinet role %u\n",
				       info.profile_id_utf8, required_roles[role]);
				roles_valid = 0;
			}
		}
		for (size_t sw = 0; sw < info.switch_count; sw++) {
			kiki_machine_switch_info_t item;
			memset(&item, 0, sizeof(item));
			item.struct_size = sizeof(item);
			if (kiki_machine_profile_get_switch(
				    info.profile_id_utf8, sw, &item) != KIKI_STATUS_OK)
				roles_valid = 0;
			else if (item.role != KIKI_SWITCH_ROLE_NONE) {
				kiki_machine_switch_info_t back;
				memset(&back, 0, sizeof(back));
				back.struct_size = sizeof(back);
				if (kiki_machine_profile_find_switch_role(
					    info.profile_id_utf8, item.role, &back) != KIKI_STATUS_OK ||
				    strcmp(back.manual_id_utf8, item.manual_id_utf8) != 0)
					roles_valid = 0;
			}
		}
	}
	printf("  %zu populated profiles checked for cabinet roles\n", populated);
	check(populated > 0 && roles_valid,
		"every populated profile classifies its cabinet switches");

	kiki_machine_switch_info_t v1;
	memset(&v1, 0xa5, sizeof(v1));
	v1.struct_size = KIKI_MACHINE_SWITCH_INFO_V1_SIZE;
	check(
		kiki_machine_profile_find_switch_role(
			"GODZILLA_LE/1.14.0", KIKI_SWITCH_ROLE_START, &v1) == KIKI_STATUS_OK &&
		v1.role == 0xa5a5a5a5u &&
		kiki_machine_profile_find_switch_role(
			"GODZILLA_LE/1.14.0", KIKI_SWITCH_ROLE_NONE, &v1) ==
			KIKI_STATUS_INVALID_ARGUMENT,
		"role lookup leaves a v1 caller's tail alone and rejects ROLE_NONE");

	printf("\n%s\n", failures == 0
		? "RUNTIME MACHINE CATALOG PASS"
		: "RUNTIME MACHINE CATALOG FAIL");
	return failures == 0 ? 0 : 1;
}
