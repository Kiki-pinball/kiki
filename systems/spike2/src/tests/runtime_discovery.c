#include "api/kiki_runtime_discovery.h"
#include "host/utf8_path.h"
#include <string.h>

#ifdef KIKI_TEST_WIDE_FIXTURE
#include KIKI_TEST_WIDE_FIXTURE
#else
/* A foreign x86-64 executable must never select a guest machine. */
#define WIDE_ELF_MACHINE 62
#define WIDE_ELF_INTERPRETER "/lib64/ld-linux-x86-64.so.2"
#define KIKI_TEST_WIDE 0
#endif

static int failures;
static unsigned char bytes[32768];
static void put32(unsigned at, unsigned value)
{
	for (unsigned i = 0; i < 4; i++) bytes[at+i] = (unsigned char)(value >> (8*i));
}
static void fixture(int is64)
{
	memset(bytes, 0, sizeof(bytes));
	memcpy(bytes, "\177ELF", 4);
	bytes[4] = is64 ? 2 : 1; bytes[5] = bytes[6] = 1;
	bytes[16] = 3; bytes[18] = is64 ? WIDE_ELF_MACHINE : 40; bytes[20] = 1;
	put32(is64 ? 32 : 28, 64);
	put32(is64 ? 52 : 40, is64 ? 64 : 52);
	bytes[is64 ? 54 : 42] = is64 ? 56 : 32;
	bytes[is64 ? 56 : 44] = 2;
	if (!is64) put32(36, 0x05000400);
	put32(64, 1); put32(64 + (is64 ? 4 : 24), 5);
	unsigned ph = 64 + (is64 ? 56 : 32);
	put32(ph, 3); put32(ph + (is64 ? 8 : 4), 200);
	const char *interp = is64 ? WIDE_ELF_INTERPRETER : "/lib/ld-linux-armhf.so.3";
	put32(ph + (is64 ? 32 : 16), (unsigned)strlen(interp) + 1);
	memcpy(bytes + 200, interp, strlen(interp) + 1);
}
static void check(int condition, const char *name)
{
	printf("[%s] %s\n", condition ? "PASS" : "FAIL", name);
	if (!condition) failures++;
}
static int discover(const char *path, size_t length, kiki_runtime_discovery_t *out)
{
	FILE *file = tmpfile();
	if (!file) return -99;
	fwrite(bytes, 1, length, file);
	fseek(file, 7, SEEK_SET);
	int result = kiki_runtime_discover(file, path, out);
	check(ftell(file) == 7, "discovery preserves stream position");
	fclose(file);
	return result;
}
static unsigned strings;
static unsigned text(const char *s)
{
	unsigned at=strings;
	size_t size=strlen(s)+1;
	memcpy(bytes+at,s,size);strings+=(unsigned)size;
	return at;
}
static void hardware_fixture(int wide)
{
	fixture(wide);
	unsigned p=wide?8:4, ph=wide?176:128;
	memset(bytes+ph,0,wide?56:32);
	bytes[wide?56:44]=3;
	/* Executable callback segment and a separate bounded data segment. */
	put32(64+(wide?32:16),256);
	put32(ph,1);put32(ph+(wide?4:24),6);
	put32(ph+(wide?8:4),512);put32(ph+(wide?16:8),512);
	put32(ph+(wide?32:16),sizeof(bytes)-512);
	/* Move the interpreter clear of the third program header. */
	unsigned interp_ph=wide?120:96;
	put32(interp_ph+(wide?8:4),400);
	const char *interp=wide?WIDE_ELF_INTERPRETER:"/lib/ld-linux-armhf.so.3";
	memcpy(bytes+400,interp,strlen(interp)+1);
	strings=20000;
	unsigned invalid=text("INVALID"),empty=text(""),label=text("Board");
	unsigned part=text("520-0000-XX"),pin=text("pinnode");
	unsigned slot[]={0,0,1,8,9,12,4};
	for(unsigned i=0;i<7;i++) {
		unsigned at=1024+i*4*p,cell=18000+i*p;
		put32(at,i==5?4:0);put32(at+p,i?240:0);
		put32(at+2*p,cell);put32(cell,i?label:invalid);
		put32(at+3*p,i?((slot[i]<<16)|(i==1?16:i==6?17:2)):0);
	}
	put32(2048+5*p,empty);
	for(unsigned i=2;i<18;i++) {
		unsigned at=2048+i*5*p;
		put32(at,part);put32(at+2*p,i==16?0:i==17?text("node4"):pin);
		put32(at+3*p,18000);
	}
	unsigned name=text("Trough 1"),cell=18500;
	put32(cell,name);
	for(unsigned i=0;i<64;i++) {
		unsigned at=4096+i*(wide?80:48);
		put32(at,name);put32(at+p,cell);
		put32(at+4*p,3|(i<<16));put32(at+4*p+4,1|(1<<16));
	}
}
static void hardware_tests(void)
{
	kiki_runtime_discovery_t d;
	for(int wide=0;wide<=KIKI_TEST_WIDE;wide++) {
		hardware_fixture(wide);
		check(discover("/missing/games/synthetic/game",sizeof(bytes),&d)==0 &&
		      d.declared_boards==6 && d.nodebus.populated_slot_count==2 &&
		      d.machine.switch_count==64 && d.switches[0].channel==8 &&
		      d.switches[63].bit_idx==63 && d.switches[0].manual_id[0]==0,
		      "structural tables discover CPU/QR and switches without inventing firmware or manual IDs");
		check(d.switches[0].sw_id_runtime==(wide?0:1),"runtime switch ordinals restricted to ARM32");
		unsigned p=wide?8:4;
		/* Original UTF-8 names are legal; the cabinet ABI requires both the
		 * semantic label and CPU connector position, not a table ordinal. */
		put32(18500,text("Trough \xc3\xa9 1"));
		check(discover("/missing/games/synthetic/game",sizeof(bytes),&d)==0 &&
		      d.machine.switch_count==64,"UTF-8 switch names retain the master table");
		put32(18508,text("Service Select"));
		put32(4096+p,18508);put32(4096+4*p,1|(8<<16));
		check(discover("/missing/games/synthetic/game",sizeof(bytes),&d)==0 &&
		      !strcmp(d.switches[0].manual_id,"C9") &&
		      d.switches[0].role==MACHINE_SWITCH_ROLE_SERVICE_SELECT,
		      "service role requires original label and CPU wire");
		put32(4096+4*p,1|(12<<16));
		check(discover("/missing/games/synthetic/game",sizeof(bytes),&d)==0 &&
		      !d.switches[0].manual_id[0],"service label on another wire does not invent an ID");
		hardware_fixture(wide);
		for (unsigned i=0;i<8;i++) {
			char name[16];snprintf(name,sizeof(name),"DIP %u",i+1);
			unsigned at=4096+i*(wide?80:48),cell=18600+i*p;
			put32(cell,text(name));put32(at+p,cell);
			put32(at+4*p,1|(i<<16));
		}
		check(discover("/missing/games/synthetic/game",sizeof(bytes),&d)==0 &&
		      d.software_country_dip_bank && d.machine.rest_closed_switch_ids &&
		      !strcmp(d.machine.rest_closed_switch_ids[0],"C1") &&
		      !strcmp(d.machine.rest_closed_switch_ids[7],"C8") &&
		      !d.machine.rest_closed_switch_ids[8] && !strcmp(d.switches[7].manual_id,"C8") &&
		      !d.machine.eeprom_marker_repairs,
		      "complete CPU DIP bank selects software country without EEPROM repairs");
		put32(18600+7*p,text("Unknown DIP"));
		check(discover("/missing/games/synthetic/game",sizeof(bytes),&d)==0 &&
		      !d.software_country_dip_bank && !d.machine.rest_closed_switch_ids,
		      "partial semantic DIP bank does not choose defaults");
		put32(18600+7*p,text("DIP 8"));
		put32(4096+7*(wide?80:48)+4*p,2|(7<<16));
		check(discover("/missing/games/synthetic/game",sizeof(bytes),&d)==0 &&
		      !d.software_country_dip_bank && !d.machine.rest_closed_switch_ids,
		      "DIP labels on non-CPU wires do not choose defaults");
		put32(4096+7*(wide?80:48)+4*p,1);
		check(discover("/missing/games/synthetic/game",sizeof(bytes),&d)==0 &&
		      !d.machine.switch_count && !d.software_country_dip_bank &&
		      !d.machine.rest_closed_switch_ids,
		      "duplicate DIP wire rejects both inventory and defaults");
		hardware_fixture(wide);
		memcpy(bytes+12000,bytes+1024,7*4*p);
		check(discover("/missing/games/synthetic/game",sizeof(bytes),&d)==0 &&
		      !d.nodebus.populated_slot_count && !d.machine.switch_count,
		      "duplicate board tables abstain instead of choosing the first");
		hardware_fixture(wide);
		put32(4096+(wide?80:48)+4*p,3);
		check(discover("/missing/games/synthetic/game",sizeof(bytes),&d)==0 &&
		      !d.machine.switch_count,"duplicate physical switch wires abstain");
		hardware_fixture(wide);
		put32(1024+3*4*p+3*p,1|(1<<16));
		check(discover("/missing/games/synthetic/game",sizeof(bytes),&d)==0 &&
		      !d.nodebus.populated_slot_count,"duplicate board slots reject the descriptor run");
	}
}
int main(int argc, char **argv)
{
	kiki_runtime_discovery_t d;
	if (argc == 2) {
		FILE *file = kiki_path_fopen(argv[1], "rb");
		if (!file) return 2;
		int result = kiki_runtime_discover(file, argv[1], &d);
		fclose(file);
		printf("result=%d boards=%zu switches=%zu declared=%u omitted=%u tables=%llx/%llx/%llx\n",
			result,d.nodebus.populated_slot_count,d.machine.switch_count,d.declared_boards,d.omitted_boards,
			(unsigned long long)d.board_table_rva,(unsigned long long)d.family_table_rva,
			(unsigned long long)d.master_table_rva);
		for (size_t i=0;i<d.nodebus.populated_slot_count;i++)
			printf("slot=%u chip=%08x role=%u version=%u.%u.%u/%u\n",d.slots[i].slot,d.slots[i].chip_id,
				d.slots[i].role,d.versions[i].firmware_v1,d.versions[i].firmware_v2,
				d.versions[i].firmware_v3,d.versions[i].firmware_v0);
		return result ? 1 : 0;
	}
	/* This target links no registry or game profile objects. */
	fixture(0);
	check(discover("C:\\unknown\\games\\never_profiled\\game", sizeof(bytes), &d) == 0 &&
	      !strcmp(d.machine.platform, "spike2") &&
	      !strcmp(d.machine.game_dir_name, "never_profiled") &&
	      d.machine.nodebus == &d.nodebus && !d.machine.patches &&
	      !d.machine.switch_anchors && !d.nodebus.populated_slot_count,
	      "unknown ARM hard-float game has no invented machine capabilities");
	memcpy(bytes + 200, "/lib/ld-linux.so.3", 19);
	put32(96 + 16, 19);
	check(discover("/x/games/new_title/game", sizeof(bytes), &d) == 0,
	      "hard-float image accepts the Stern legacy interpreter name");
	fixture(1);
#if KIKI_TEST_WIDE
	check(discover("/x/games/new_title/game", sizeof(bytes), &d) == 0 &&
	      !strcmp(d.machine.platform, WIDE_PLATFORM), "interpreter selects the second linked platform");
#else
	check(discover("/x/games/new_title/game", sizeof(bytes), &d) != 0 &&
	      !d.machine.platform && !d.machine.guest_abi && !d.machine.profile_id,
	      "unlinked ELF rejected before hardware discovery");
	bytes[4] = 1;
	check(discover("/x/games/new_title/game", sizeof(bytes), &d) != 0,
	      "forged ELF class cannot select a linked machine");
	fixture(0);
#endif
	check(discover("/x/games/../game", sizeof(bytes), &d) != 0 && !d.machine.platform,
	      "traversal directory rejected and output cleared");
	check(discover("/x/notgames/new_title/game", sizeof(bytes), &d) != 0,
	      "layout must name the exact games component");
	check(discover("/x/games/new_title/game", 80, &d) != 0, "truncated image rejected");
	bytes[200] = 'x';
	check(discover("/x/games/new_title/game", sizeof(bytes), &d) != 0, "foreign interpreter rejected");
	fixture(0); put32(36, 0x05000200);
	check(discover("/x/games/new_title/game", sizeof(bytes), &d) != 0, "soft-float Spike 1 rejected");
	fixture(1); bytes[5] = 2;
	check(discover("/x/games/new_title/game", sizeof(bytes), &d) != 0, "big endian rejected");
	fixture(1); put32(32, 0xfffffff0);
	check(discover("/x/games/new_title/game", sizeof(bytes), &d) != 0, "invalid program headers rejected");
	fixture(1); put32(120, 1);
	check(discover("/x/games/new_title/game", sizeof(bytes), &d) != 0, "static executable rejected");
	hardware_tests();
	return failures ? 1 : 0;
}
