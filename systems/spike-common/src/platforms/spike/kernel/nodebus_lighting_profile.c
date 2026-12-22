#include "platforms/spike/kernel/nodebus_lighting_profile.h"
#include "platforms/spike/kernel/nodebus_driver_row.h"
#include "platforms/spike/kernel/nodebus_lamp_command.h"

#include "platforms/spike/kernel/nodebus_pin_application.h"
#include "platforms/spike/kernel/nodebus_provider.h"

#include <string.h>

static const nodebus_provider_t *catalog(const nodebus_provider_t *boards)
{
	return boards ? boards : &kiki_default_nodebus_provider;
}

/* Exact application identities exercised by the original-instruction probes.
 * Their tables and FE handlers, not a version string, establish these fields.
 * The profile owns the choice of which application occupies each bus slot. */
#define PIN1112_INPUT(hash, minor) PIN1112_APP(hash, 0x042d502bu, minor, 1)
#define PIN1313_HOME(hash) PIN1313_APP(hash, 33, NODEBUS_DRIVER_CONFIG_BASE, 1)
static const nodebus_lighting_application_t applications[] = {
	/* 1.42 uses the earlier lamp grammar and the ten-record driver. */
	/* Avengers Infinity Quest LE and Pro 1.12.0 */
	PIN1112_INPUT("3ac06a8426735a13a29d7c4a750525f74cf8a6d709590329483ea3e8efd51b57", 42),
	PIN1313("2649f4e141fc35a7c836742e04a427a56cdec46910efbe7d2afe8285b8216e88", 42, NODEBUS_DRIVER_CONFIG_PIN142),
	/* Foo Fighters LE and Pro 1.05.0 */
	PIN1112_INPUT("14bb4fd3444b59ec01dcbeb2064844b97f8c6b6b81967448d5ff1ce2c97edeb6", 42),
	PIN1313("d3f76b3dd3213c8bf21eacb8b96ea314a1689badbd2b8d114ea5656677715a31", 42, NODEBUS_DRIVER_CONFIG_PIN142),
	/* King Kong LE 1.01.0 */
	PIN1112_INPUT("7cd9fa99be402c45eccaa2d906324f35dce7382f247bbe9564337a30e355a972", 42),
	PIN1313("453c66b5868df686b0b6cefeaf4de49762eef606d99746a93713a1b88ede45b6", 42, NODEBUS_DRIVER_CONFIG_PIN142),
	/* Foo Fighters LE and Pro 1.06.0: strict 1.43 lamp grammar and the
	 * ten-record driver, with the measured 66/130-byte receiver limits. */
	{"1583b93083279141b82bd12b01dfe3e66498f4d497e78ada0bf20e5a7740f376",
	 0x042d502bu, 64, 1280, NODEBUS_LIGHTING_PIN1112, 1, 44, 0, 1,
	 0, 66, NODEBUS_LAMP_GRAMMAR_PIN1112_143, 1},
	{"486c530f42aa55d982bdbbc3c3ef5952ddeb47851de18dec7f0e40749e9feff4",
	 0x2c40102bu, 96, 1280, NODEBUS_LIGHTING_PIN1313, 1, 44, 0, 1,
	 NODEBUS_DRIVER_CONFIG_PIN143, 130, NODEBUS_LAMP_GRAMMAR_PIN1313_143, 0},
	/* King Kong LE and Pro 1.03.0 use the same layouts and limits. */
	{"641788ae90e363a5f39c816b5fc6b188af9f0d139a2a9aefe4f28f3dd608493a",
	 0x042d502bu, 64, 1280, NODEBUS_LIGHTING_PIN1112, 1, 44, 0, 1,
	 0, 66, NODEBUS_LAMP_GRAMMAR_PIN1112_143, 1},
	{"2325798345a08795f6da87b1f14df0b21e516f4bb3f154c9d05785a076ff4422",
	 0x2c40102bu, 96, 1280, NODEBUS_LIGHTING_PIN1313, 1, 44, 0, 1,
	 NODEBUS_DRIVER_CONFIG_PIN143, 130, NODEBUS_LAMP_GRAMMAR_PIN1313_143, 0},
	/* Foo Fighters 1.06.0 topper coil4node: the exact type-4 FE path
	 * reports 1280 Hz. Its receiver accepts 66 bytes. */
	{"59f4fe222324c68491fb7bdf4e1b9e19f34197b3cdf09aced0dd5b98ee535004",
	 0x042d502bu, 64, 1280, NODEBUS_LIGHTING_PIN1112, 1, 44, 0, 4,
	 0, 66, NODEBUS_LAMP_GRAMMAR_PIN1112_143, 0},
	/* Metallica Remastered 1.05.0 */
	PIN1112_INPUT("c174b9880a52ba406f5adfaa02245e2aa9f9f8ba4aae0c047998d02b8c06d0a2", 42),
	/* Foo Fighters topper coil4node. FE at 0x1eb8 emits type 4,
	 * 1280 Hz. Parser 0x1fbc and setter 0x2d88 drive lamps only. */
	{"c4c3dcd2dfbf7ca1daea93d4ee89c9f082d9fdac49b60ee5d8e082b1a09d1adf",
	 0x042d502bu, 64, 1280, NODEBUS_LIGHTING_PIN1112, 1, 42, 0, 4,
	 0, 65, NODEBUS_LAMP_GRAMMAR_PIN1112, 0},
	/* D&D Pro Mimic coil4node: FE 0x2878, LP parser 0x29cc and setter
	 * 0x4660. The timed motor stays with the SPIKE 2 motor handler. */
	{"d38faebb1d1e695d7cb2fce2131f16d5f0013453b053dacfe15cb8cba2682198",
	 0x2c40102bu, 96, 1280, NODEBUS_LIGHTING_PIN1313, 1, 41, 0, 4,
	 0, 129, NODEBUS_LAMP_GRAMMAR_PIN1313, 0},
	/* X-Men Pro topper coil4_lednode: FE 0x2910, LP parser 0x2a64,
	 * setter 0x45fc. Lamp outputs include motor lines 16 through 18. */
	{"bc16623d391f4016541bb17c31d9a3ff313661bba5fc8c3194142d0446dcf60a",
	 0x2c40102bu, 96, 1280, NODEBUS_LIGHTING_PIN1313, 1, 33, 0, 16,
	 0, 129, NODEBUS_LAMP_GRAMMAR_PIN1313, 0},
	/* D&D LE 1.11.0: exact 1.41 arithmetic, driver, frame and UART probes.
	 * Its LPC1313 command paths are silent; the 1.39 ACK is not inherited. */
	PIN1112("da4dae9192680559ad3cef3b2a18cfcce9e919f38a56b69539a9ebbdccd23f68", 0x042d502bu, 41),
	PIN1112("06fdc28e5f8d8a59756d30dabc02f7ce572042befbeaed60cf440a702823f7a0", 0x0425502bu, 41),
	PIN1313("56f3848aaa3c4f8d21492770d5c1e577643223c4997b31b3b9688535bccd07f5", 41, NODEBUS_DRIVER_CONFIG_REPLACE_NOTIFICATIONS),
	/* Jaws LE 1.02.0: original LPC1112/101 1.33.0 application; JP's code
	 * after the personalized header, lighting and input probes rerun. */
	PIN1112_INPUT("078ca28692b9c2d10dee36b034f7ceaeec5b5ea956ecbbdeab36d563137cf22f", 33),
	/* James Bond 007 LE 1.06.0: original LPC1112/101 1.33.0 application;
	 * Deadpool's code after the personalized header, lighting and input
	 * probes rerun. */
	PIN1112_INPUT("3e9fd3b528532b6361dcdc64be1919fc718ec34e14a86ce7326c891deb4448f4", 33),
	/* The Munsters LE 1.28.0 */
	PIN1112_INPUT("e68df2dfac4565aa8f51c6686251e96bbd7257bec048a7fcbe19c5ca6d91cec6", 33),
	/* Aerosmith Pro 1.16.0 */
	PIN1112_INPUT("f6676a1150489fd8d2493ce0356cb5bf671d229d0a8d8ff58894c7704f5ff37b", 33),
	/* Guardians of the Galaxy Pro 1.15.0 */
	PIN1112_INPUT("bb4445afb9c06ba973f5c866d8b52cd9b8b342ff0ba359aec1379e0d6c29ba14", 33),
	/* Iron Maiden Pro 1.18.0 */
	PIN1112_INPUT("88f202fb342f885036a1ff204161db52cccf5f77ec7d820427d9eb780a072117", 33),
	/* John Wick Pro 1.02.0 */
	PIN1112_INPUT("14bd7cb84f11a2abe0a15beef0966124a39bda640c39e34a16adb6df2582fe3c", 33),
	/* Led Zeppelin Pro 1.22.0 */
	PIN1112_INPUT("3e49d8e223bd6f35300e6d5acebd2f7c7b9f6782286c09fb338a209e4c2e7757", 33),
	/* Rush Pro 1.19.0 */
	PIN1112_INPUT("d47a079685a7127c4d7ae2be3e3edca81dfc09a533247fe27e1e4d4b1e956edb", 33),
	/* Star Wars Pro 1.31.0 */
	PIN1112_INPUT("06d5239b66abafe60a7c6da5fcfffaa5368a58d024b830791afe76279b224688", 33),
	/* Stranger Things Pro 1.13.0 */
	PIN1112_INPUT("9f2a857e86255342f442cdbfed4bedf41a3822d9acc857684eb2d449186bdd91", 33),
	/* The Mandalorian Pro 1.45.0 */
	PIN1112_INPUT("8eaa8639b2a978ca289976140ec8cb8ff44e19c620501310c6e191c504680c8e", 33),
	/* The Uncanny X-Men Pro 0.98.0 */
	PIN1112_INPUT("0a8a9b72644e523175fad23cd798e32f23a6f8d5fad1ca1c28519daf11af5dc5", 33),
	/* Venom Pro 1.07.0 */
	PIN1112_INPUT("10a31643967221488710b9bccff01e95c243ceddafc00e3b6da878bd7f11d5e4", 33),
	/* Iron Maiden Pro 1.18.0 playfield */
	PIN1313("126ffef7f5daba0b3f0c41ada04b56e70011953647b14b85609917f2c7d3b4b1", 33, NODEBUS_DRIVER_CONFIG_BASE),
	/* JAWS Pro 1.02.0 playfield */
	PIN1313("48c9113e0d002107ea80e6408a9ca4da50af3267bab2620707dc9077f406758d", 33, NODEBUS_DRIVER_CONFIG_BASE),
	/* John Wick Pro 1.02.0 playfield */
	PIN1313("bb9564bb040c25ff0faf149289f294a6e636f4e47ab51771a486107a49b02a51", 33, NODEBUS_DRIVER_CONFIG_BASE),
	/* Jurassic Park Home Edition 1.05.0 playfield */
	PIN1313_HOME("27e5de6308258f3b9e36804c009764d3a2780d567fae3bf2f01a432a5ed9e07e"),
	/* Jurassic Park Pro 1.16.0 playfield */
	PIN1313("908d20cddb355ce6845dacbd9c2c371ff2c02e72a14e3892c3c1377d093297d7", 33, NODEBUS_DRIVER_CONFIG_BASE),
	/* Led Zeppelin Pro 1.22.0 playfield */
	PIN1313("99fe5755dbbd2e26d825b89adc77f1978eb63e201c77d91003d6ae7e7ae809f3", 33, NODEBUS_DRIVER_CONFIG_BASE),
	/* Rush Pro 1.19.0 playfield */
	PIN1313("7819c626fdf5a6d5cf5ce31fdc30aba0a789fdb43843d31158f549f7f59c54d2", 33, NODEBUS_DRIVER_CONFIG_BASE),
	/* Star Wars Home Edition 1.10.0 playfield */
	PIN1313_HOME("9433bab6f4fb7273b262a96bae5b0256d7b4059690660452e21d2695a4cf5a66"),
	/* The Mandalorian Pro 1.45.0 playfield */
	PIN1313("53713b095eb8fea2c281bc0fb3f2043b0c8f0ed311c3d434dc306ec78192e5f5", 33, NODEBUS_DRIVER_CONFIG_BASE),
	/* The Uncanny X-Men Pro 0.98.0 playfield */
	PIN1313("70b8c19dd4494101965df02abf374876c6d40b66a4773a154086e2a4c527b7d2", 33, NODEBUS_DRIVER_CONFIG_BASE),
	/* Venom Pro 1.07.0 playfield */
	PIN1313("ef7876bdffbb923f20b10da2f8f4cd3fefa3d897b824adf66acedcde150a7110", 33, NODEBUS_DRIVER_CONFIG_BASE),
	/* Jurassic Park LE 1.16.0: original LPC1112/101 1.33.0 application. */
	PIN1112_INPUT("b6f61a8b76a94d64f20ce727fc1d4a765ec7771b9552a5a33e302b0301f1f409", 33),
	PIN1112("afe8f4e3be8e1d9f2afc90d450850b29d9a4280ac1eea7caa81dc619bdbea29a", 0x042d502bu, 33),
	PIN1112("9ce1608f503c7e57dfb615ce4f7d14add7789d87b853fb475d05441ff82fcf62", 0x0425502bu, 33),
	PIN1313("f1e8c0933a5dc6619c2555250bb7c0c7d14faaf49968472fea7f16da1029b233", 33, NODEBUS_DRIVER_CONFIG_BASE),
	PIN1112("8d8f0a59a910f7f1ceea4645debc0c645e436c1749e378cc9eb8aede5dfee7f9", 0x042d502bu, 35),
	PIN1112("44417d65d98fa9819a805f21fbc885c084267162e5cb6d0d694d1f94860e75c9", 0x0425502bu, 35),
	PIN1313("0478c36c66010094b44ad0c011b2d558eb486901fa53cec48f9070e47296ee66", 35, NODEBUS_DRIVER_CONFIG_BASE),
	PIN1112("9e6d1e5c1d8abcf008a8301fdb80069f342025d5323dd7149ee1dd735e3791a5", 0x042d502bu, 37),
	PIN1112("b00445c4a55534732848da92ce808cefb3fbfe559728d07e31fd557436b39399", 0x0425502bu, 37),
	PIN1313("5d04f8a1cb23ce090267484d41ad5ba94ee617e8271387dc38a749da26d445ad", 37, NODEBUS_DRIVER_CONFIG_EXTENDED),
};
#undef PIN1112
#undef PIN1112_APP
#undef PIN1112_INPUT
#undef PIN1313
#undef PIN1313_APP
#undef PIN1313_HOME

static const nodebus_lighting_application_t ws_pin_applications[] = {
	WS_PIN("fa9aac53e56b22a542d8c285cd5cfa2e4516eac8eeefcc6cfd7efd3b2973f644", 33, NODEBUS_DRIVER_CONFIG_BASE),
	WS_PIN("9b614fb27971547faa8a896fc25430cbaf3c2a7312bb96c49625b99595244a74", 35, NODEBUS_DRIVER_CONFIG_BASE),
	WS_PIN("39922fe6075ca1a93e2db996d9324cb8ada5514f2830b4df76d10a0fb90f58ac", 37, NODEBUS_DRIVER_CONFIG_EXTENDED),
};
#undef WS_PIN

static const machine_nodebus_slot_t *selected_identity(
	const machine_nodebus_profile_t *nodebus, uint8_t slot, const char **hash)
{
	if (!nodebus || !nodebus->lighting_applications ||
	    (nodebus->populated_slot_count && !nodebus->populated_slots) ||
	    (nodebus->optional_slot_count && !nodebus->optional_slots))
		return NULL;
	const char *selected = NULL;
	for (size_t i = 0; i < nodebus->lighting_application_count; ++i) {
		const machine_nodebus_lighting_application_t *entry = &nodebus->lighting_applications[i];
		if (entry->slot != slot) continue;
		if (selected || !entry->application_sha256) return NULL;
		selected = entry->application_sha256;
	}
	if (!selected) return NULL;
	const machine_nodebus_slot_t *identity = NULL;
	for (size_t i = 0; i < nodebus->populated_slot_count + nodebus->optional_slot_count; ++i) {
		const machine_nodebus_slot_t *entry = i < nodebus->populated_slot_count
			? &nodebus->populated_slots[i]
			: &nodebus->optional_slots[i - nodebus->populated_slot_count].slot;
		if (entry->slot != slot) continue;
		if (identity) return NULL;
		identity = entry;
	}
	*hash = selected;
	return identity;
}

const nodebus_lighting_application_t *nodebus_lighting_application_for_slot(
	const nodebus_provider_t *boards,
	const machine_nodebus_profile_t *nodebus, uint8_t slot)
{
	const char *selected = NULL;
	const machine_nodebus_slot_t *identity = selected_identity(nodebus, slot, &selected);
	if (!identity || identity->role != NODEBUS_SLOT_ROLE_PINNODE)
		return NULL;
	for (size_t i = 0; i < sizeof(applications) / sizeof(applications[0]); ++i)
		if (applications[i].chip_id == identity->chip_id &&
		    !strcmp(applications[i].sha256, selected))
			return &applications[i];
	for (size_t i = 0; i < catalog(boards)->pin_count; ++i) {
		const nodebus_lighting_application_t *app = &catalog(boards)->pin[i];
		if (app->chip_id == identity->chip_id && !strcmp(app->sha256, selected))
			return app;
	}
	return NULL;
}

int nodebus_pin_input_for_slot(const nodebus_provider_t *boards,
	const machine_nodebus_profile_t *nodebus, uint8_t slot)
{
	const nodebus_lighting_application_t *app = nodebus_lighting_application_for_slot(boards, nodebus, slot);
	/* Home uses the 1313 for cabinet inputs on the main board only. */
	return app && app->input_filter && (app->model != NODEBUS_LIGHTING_PIN1313 || slot == 8);
}

const nodebus_lighting_application_t *nodebus_ws_pin_application_for_slot(
	const nodebus_provider_t *boards,
	const machine_nodebus_profile_t *nodebus, uint8_t slot)
{
	const char *selected = NULL;
	const machine_nodebus_slot_t *identity = selected_identity(nodebus, slot, &selected);
	if (!identity || identity->role != NODEBUS_SLOT_ROLE_PINNODE) return NULL;
	for (size_t i = 0; i < sizeof(ws_pin_applications) / sizeof(ws_pin_applications[0]); ++i)
		if (ws_pin_applications[i].chip_id == identity->chip_id &&
		    !strcmp(ws_pin_applications[i].sha256, selected)) return &ws_pin_applications[i];
	for (size_t i = 0; i < catalog(boards)->ws_pin_count; ++i) {
		const nodebus_lighting_application_t *app = &catalog(boards)->ws_pin[i];
		if (app->chip_id == identity->chip_id && !strcmp(app->sha256, selected))
			return app;
	}
	return NULL;
}

/* WS-only applications with the compact parser introduced in 1.43.
 * These require the exact embedded control byte and have no bank bound. */
static const char *const ws143_hashes[] = {
	/* Godzilla LE and Pro 1.17.0 share this WS-only 1.44.0 image.
	 * Original lifecycle, compact parser, and live lighting probes agree. */
	"847baa61bc97ce97d78075b6b0bc1c5c649dc63c23b5b379a9e559cb7340a268",
	/* Foo Fighters 1.06.0 and King Kong 1.03.0: exact 1.44.0
	 * compact-parser, lifecycle and fade probes pass on both images. */
	"5e54538d222a4df25f4f0dd23e2981613c8ab88c069bff60992fe383a1ca03a0",
	"db29042f36d35632e1ff3196834755ea10161e3b3816b72f53fec948fd0f0f4d",
};

/* Only these exact 1.44.0 receivers accept 130-byte payloads. */
static const char *const ws130_hashes[] = {
	"5e54538d222a4df25f4f0dd23e2981613c8ab88c069bff60992fe383a1ca03a0",
	"db29042f36d35632e1ff3196834755ea10161e3b3816b72f53fec948fd0f0f4d",
};

static int ws143_lighting_for_slot(const nodebus_provider_t *boards,
	const machine_nodebus_profile_t *nodebus, uint8_t slot)
{
	const char *selected = NULL;
	const machine_nodebus_slot_t *identity = selected_identity(nodebus, slot, &selected);
	if (!identity || identity->role != NODEBUS_SLOT_ROLE_WS2812NODE ||
	    identity->chip_id != 0x2c40102bu) return 0;
	for (size_t i = 0; i < sizeof(ws143_hashes) / sizeof(ws143_hashes[0]); ++i)
		if (!strcmp(selected, ws143_hashes[i])) return 1;
	for (size_t i = 0; i < catalog(boards)->compact_ws_count; ++i)
		if (!strcmp(selected, catalog(boards)->compact_ws[i])) return 1;
	return 0;
}

nodebus_lamp_grammar_t nodebus_ws_lamp_grammar_for_slot(
	const nodebus_provider_t *boards,
	const machine_nodebus_profile_t *nodebus, uint8_t slot)
{
	if (ws143_lighting_for_slot(boards, nodebus, slot)) return NODEBUS_LAMP_GRAMMAR_WS1313_143;
	return nodebus_ws_protocol_for_slot(boards, nodebus, slot)
		? NODEBUS_LAMP_GRAMMAR_WS1313 : NODEBUS_LAMP_GRAMMAR_COMPAT;
}

uint8_t nodebus_ws_receive_payload_capacity_for_slot(
	const nodebus_provider_t *boards,
	const machine_nodebus_profile_t *nodebus, uint8_t slot)
{
	const char *selected = NULL;
	const machine_nodebus_slot_t *identity = selected_identity(nodebus, slot, &selected);
	if (identity && identity->role == NODEBUS_SLOT_ROLE_WS2812NODE &&
	    identity->chip_id == 0x2c40102bu) {
		for (size_t i = 0; i < sizeof(ws130_hashes) / sizeof(ws130_hashes[0]); ++i)
			if (!strcmp(selected, ws130_hashes[i])) return 130;
		for (size_t i = 0; i < catalog(boards)->ws130_count; ++i)
			if (!strcmp(selected, catalog(boards)->ws130[i])) return 130;
	}
	return NODEBUS_WS_RECEIVE_PAYLOAD_CAPACITY;
}

int nodebus_ws_lighting_for_slot(const nodebus_provider_t *boards,
	const machine_nodebus_profile_t *nodebus, uint8_t slot)
{
	const char *selected = NULL;
	const machine_nodebus_slot_t *identity = selected_identity(nodebus, slot, &selected);
	if (!identity || identity->role != NODEBUS_SLOT_ROLE_WS2812NODE ||
	    identity->chip_id != 0x2c40102bu) return 0;
	if (ws143_lighting_for_slot(boards, nodebus, slot)) return 1;
	/* WS-only applications; combined WS/pin images have a different owner.
	 * Lamp grammar/arithmetic and UART acceptance are separately qualified;
	 * this selector never enables pin-driver behavior. */
	static const char *const hashes[] = {
		"bbe0dd0ceb20abc2c2d93481b6d1e29a19f8af28c8a089968ee232e5cff4e97b", /* Foo Fighters LE and Pro, WS-only 1.42 */
		"1df2562f0dfa7f1a408710bf15a33924fcbb032c6525810c482e1b2b0cf5ddf6", /* King Kong LE, WS-only 1.42 */
		"775e26f86dac41545ec0faffd8c0c0ddf25f25b5200fb76ba5418cd972f0d0b1", /* Metallica Remastered, WS-only 1.42 */
		"c0ac8aa1b9171d98e61bf7c5610c558e1a1b5802a0f774f409ab80a703513a4a", /* DUNGEONS & DRAGONS: The Tyrant's Eye Pro 1.11.0 */
		"54065f1ee1f056071cd7b24d1a22d925cba4baf3b4b2a84523adae769a5613ec", /* James Bond Pro 1.06.0 */
		"1b4bcf3841a993b8f07c58705150d5841400212ee55702601dfd741ca6487632", /* John Wick Pro 1.02.0 */
		"0cd47a5d910112bd50f724dd95d94ea15b22db7f287f558193687cbeafabd5b1", /* Led Zeppelin Pro 1.22.0 */
		"7482d787020028ae427f63734c788423ad19e184af5633a8ccf8cda855b7b01b", /* Rush Pro 1.19.0 */
		"106a6be7d9b487ccb1d66be9a8cabee4a5d9de81b6c270ebb397d15ffcb83713", /* Star Wars Pro 1.31.0 */
		"64a505492af19dd69902fca40701694d71d87e1c488493774184ddb945bacab2", /* Stranger Things Pro 1.13.0 topper */
		"3164d11d6ceaf8d686eb13b9d5ec73d0892baf19b61195131da19a728ce2b5e1", /* The Uncanny X-Men Pro 0.98.0 */
		"0b97f0715eb41a5eaad98696e01f9309a83bb9a46bdfe2515309457ec8dc89cf", /* Venom Pro 1.07.0 */
		"39adbbc14626180db0b6677019071c1e75fb0f3bc8ae553147ffbb77e69360de",
		"b757f22aef66f6409b2c2c30e67a66b7a46a51b4af4e31681ab8d0a84183c70d",
		"d13bee9b2dfdadfad5b97f270152aad0a0df2893ed68eac2183d98ba016aed74",
		"f87acfe55bbed923b786fc01ed943b35874fbf0ee9a7f433d650d7f3d42805f2",
		"e84321105388566b5d5b28555246d92d802e1c7ac3dcdb8368baf75e47c66eac",
	};
	for (size_t i = 0; i < sizeof(hashes) / sizeof(hashes[0]); ++i)
		if (!strcmp(selected, hashes[i])) return 1;
	for (size_t i = 0; i < catalog(boards)->ws_count; ++i)
		if (!strcmp(selected, catalog(boards)->ws[i])) return 1;
	return 0;
}

int nodebus_ws_protocol_for_slot(const nodebus_provider_t *boards,
	const machine_nodebus_profile_t *nodebus, uint8_t slot)
{
	return nodebus_ws_lighting_for_slot(boards, nodebus, slot) ||
		nodebus_ws_pin_application_for_slot(boards, nodebus, slot) != NULL;
}
