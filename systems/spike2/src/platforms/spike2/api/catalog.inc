{
	KIKI_RUNTIME_PLATFORM_SPIKE2_ARMHF, "spike2", "armhf",
	KIKI_GAME_FORMAT_EXTRACTED | KIKI_GAME_FORMAT_ROM_SET,
	1, 40, 0xff000600u, 0x05000400u, /* ELF32, EM_ARM, EABI5 hard float */
	"/lib/ld-linux-armhf.so.3", "/lib/ld-linux.so.3",
	.connected_players = 1
},
