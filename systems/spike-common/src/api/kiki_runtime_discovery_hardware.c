#include "api/kiki_runtime_discovery.h"
#include "host/utf8_path.h"
#include <stdlib.h>
#include <string.h>

/* These are original table layouts shared by the two pointer-width ABIs.
 * Every candidate must validate completely; ambiguity yields no hardware. */
typedef struct { uint64_t va, offset, size; unsigned flags; } segment_t;
typedef struct {
	unsigned char *bytes;
	size_t size;
	unsigned p, count;
	segment_t segments[256];
} image_t;
static uint64_t integer(const unsigned char *p, unsigned n)
{
	uint64_t v = 0;
	for (unsigned i = 0; i < n; i++) v |= (uint64_t)p[i] << (i * 8);
	return v;
}
static const unsigned char *memory(const image_t *e, uint64_t va, size_t n)
{
	for (unsigned i = 0; i < e->count; i++) {
		const segment_t *s = &e->segments[i];
		if (va >= s->va && va - s->va <= s->size && n <= s->size - (va - s->va))
			return e->bytes + s->offset + (va - s->va);
	}
	return NULL;
}
static uint64_t value(const image_t *e, uint64_t va, unsigned n)
{
	const unsigned char *p = memory(e, va, n);
	return p ? integer(p, n) : UINT64_MAX;
}
static const char *string(const image_t *e, uint64_t va)
{
	if (!va || va == UINT64_MAX) return NULL;
	for (unsigned n = 0; n < 128; n++) {
		if (va > UINT64_MAX-n) return NULL;
		const unsigned char *p = memory(e, va + n, 1);
		if (!p || (*p && (*p < 32 || *p == 127))) return NULL;
		if (!*p) {
			const char *text=(const char *)memory(e,va,n+1);
			return text && kiki_utf8_validate_text(text) == 0 ? text : NULL;
		}
	}
	return NULL;
}
static int equal(const char *a, const char *b) { return a && !strcmp(a, b); }
static int executable(const image_t *e, uint64_t va)
{
	for (unsigned i = 0; i < e->count; i++)
		if ((e->segments[i].flags & 1) && va >= e->segments[i].va &&
		    va - e->segments[i].va < e->segments[i].size) return 1;
	return 0;
}
static unsigned boards(const image_t *e, uint64_t base)
{
	unsigned p = e->p, n;
	uint64_t seen = 0;
	for (n = 0; n < 64; n++) {
		uint64_t at = base + n * 4 * p, flags = value(e, at, p);
		uint64_t callback = value(e, at + p, p), packed = value(e, at + 3*p, p);
		const char *name = string(e, value(e, value(e, at + 2*p, p), p));
		if (!name || !*name || flags & ~UINT64_C(0xfffff) || packed >> 24 ||
		    (packed & 65535) > 255 || (packed >> 16) >= 64) break;
		if (!n) {
			if (flags || callback || packed || strcmp(name, "INVALID")) return 0;
		} else {
			uint64_t bit = UINT64_C(1) << (packed >> 16);
			if (seen & bit) return 0;
			if (!executable(e, callback)) break;
			seen |= bit;
		}
	}
	return n >= 6 && n < 64 && (seen & 259) == 259 ? n : 0;
}
static int family_registry(const image_t *e, uint64_t at)
{
	unsigned p = e->p;
	/* Index zero is empty, index one has an empty part, then the original
	 * part-number/family rows. No fixed enum-to-family mapping is assumed. */
	if (value(e, at, p) || value(e, at+p, p) || value(e, at+2*p, p) ||
	    !equal(string(e, value(e, at+5*p, p)), "")) return 0;
	for (unsigned i = 2; i < 16; i++) {
		uint64_t row = at + i * 5*p;
		const char *part = string(e, value(e, row, p));
		const char *family = string(e, value(e, row+2*p, p));
		if (!part || strncmp(part, "520-", 4) || !family || !*family ||
		    !memory(e, value(e, row+3*p, p), p)) return 0;
	}
	return 1;
}
static unsigned master(const image_t *e, uint64_t at)
{
	unsigned n, p=e->p, stride=p == 4 ? 48 : 80;
	for (n=0; n<8000; n++,at+=stride) {
		const char *upper=string(e,value(e,at,p));
		const char *name=string(e,value(e,value(e,at+p,p),p));
		if (!upper || !*upper || !name || !*name || value(e,at+4*p+4,2)>3 ||
		    value(e,at+4*p,2)>32) break;
	}
	return n>=64 && n<8000 ? n : 0;
}
static int firmware(const char *game, const char *family, unsigned *major,
	unsigned *minor, unsigned *patch)
{
	char dir[4096], prefix[128], name[512];
	size_t n=strlen(game);
	if (n>=sizeof(dir)) return 0;
	memcpy(dir,game,n+1);
	char *end=strrchr(dir,'/'), *back=strrchr(dir,'\\');
	if (!end || (back && back>end)) end=back;
	if (!end) return 0;
	*end=0;
	snprintf(prefix,sizeof(prefix),"%s-LPC1313-",family);
	kiki_path_directory_t *directory=NULL;
	if (kiki_path_directory_open(dir,&directory)) return 0;
	unsigned found=0; uint8_t type; int result;
	while ((result=kiki_path_directory_next(directory,name,sizeof(name),&type))>0) {
		if (strncmp(name,prefix,strlen(prefix))) continue;
		char path[4608]; kiki_path_metadata_t metadata;
		int size=snprintf(path,sizeof(path),"%s/%s",dir,name);
		if (size<0 || (size_t)size>=sizeof(path) ||
		    kiki_path_stat(path,&metadata) || metadata.is_directory ||
		    metadata.is_reparse_point || !metadata.size) continue;
		unsigned a,b,c; int consumed=0;
		if (sscanf(name+strlen(prefix),"%u_%u_%u.hex%n",&a,&b,&c,&consumed)==3 &&
		    consumed && !name[strlen(prefix)+(size_t)consumed] && a<256 && b<256 && c<256) {
			*major=a; *minor=b; *patch=c; found++;
		}
	}
	kiki_path_directory_close(directory);
	return result==0 && found==1;
}
void kiki_runtime_discover_hardware(FILE *file, const char *game,
	kiki_runtime_discovery_t *out)
{
	long saved=ftell(file);
	image_t e={0};
	if (saved<0 || fseek(file,0,SEEK_END)) return;
	long length=ftell(file);
	if (length<64 || length>256*1024*1024) goto done;
	e.size=(size_t)length; e.bytes=malloc(e.size);
	if (!e.bytes || fseek(file,0,SEEK_SET) || fread(e.bytes,1,e.size,file)!=e.size) goto done;
	e.p=e.bytes[4]==1 ? 4 : 8;
	unsigned stride=(unsigned)integer(e.bytes+(e.p==4?42:54),2);
	unsigned count=(unsigned)integer(e.bytes+(e.p==4?44:56),2);
	uint64_t ph=integer(e.bytes+(e.p==4?28:32),e.p);
	if (count>256 || stride!=(e.p==4?32:56) || ph>e.size || count*stride>e.size-ph) goto done;
	for (unsigned i=0;i<count;i++) {
		const unsigned char *h=e.bytes+ph+i*stride;
		if (integer(h,4)!=1) continue;
		segment_t s={integer(h+(e.p==4?8:16),e.p),integer(h+(e.p==4?4:8),e.p),
			integer(h+(e.p==4?16:32),e.p),(unsigned)integer(h+(e.p==4?24:4),4)};
		if (s.offset>e.size || s.size>e.size-s.offset || s.va>UINT64_MAX-s.size) goto done;
		e.segments[e.count++]=s;
	}
	uint64_t bt=0,ft=0,mt=0; unsigned bn=0,mn=0,bc=0,fc=0,mc=0;
	for (unsigned i=0;i<e.count;i++) {
		segment_t *s=&e.segments[i];
		if (s->flags&1) continue;
		for (uint64_t off=0;off<s->size;off+=e.p) {
			uint64_t at=s->va+off;
			unsigned n=boards(&e,at);
			if (n) {bt=at;bn=n;bc++;}
			if (family_registry(&e,at)) {ft=at;fc++;}
		}
		for (uint64_t off=0;off<s->size;off+=e.p) {
			uint64_t at=s->va+off;
			unsigned n=master(&e,at);
			if (n) {mt=at;mn=n;mc++;off+=(uint64_t)n*(e.p==4?48:80)-e.p;}
		}
	}
	if (bc!=1 || fc!=1) goto done;
	out->board_table_rva=bt; out->family_table_rva=ft; out->declared_boards=bn-1;
	int channels[64]; for (unsigned i=0;i<64;i++) channels[i]=-1;
	for (unsigned i=1;i<bn;i++) {
		uint64_t at=bt+i*4*e.p, flags=value(&e,at,e.p), packed=value(&e,at+3*e.p,e.p);
		unsigned slot=(unsigned)(packed>>16), kind=(unsigned)(packed&65535);
		const char *family=string(&e,value(&e,ft+kind*5*e.p+2*e.p,e.p));
		channels[i]=(int)slot;
		/* Experimental standard configuration: the descriptor's optional bit
		 * excludes accessories. Unknown flags/families remain absent. */
		if ((flags & ~UINT64_C(8)) || slot>=32) {out->omitted_boards++;continue;}
		machine_nodebus_slot_role_t role=NODEBUS_SLOT_ROLE_UNKNOWN;
		uint32_t chip=0; unsigned a=0,b=0,c=0,v0=0;
		if (slot==0 && !family) role=NODEBUS_SLOT_ROLE_CPU_BRIDGE;
		else if (equal(family,"pinnode") && firmware(game,family,&a,&b,&c)) {
			/* LPC1313 is the emulated compatible silicon choice, not a claim
			 * about a physical machine. Plain pin-node application V0 is 1. */
			role=NODEBUS_SLOT_ROLE_PINNODE;chip=0x2c40102b;v0=1;
		} else if (equal(family,"node4")) role=NODEBUS_SLOT_ROLE_QR_READER;
		if (!role) {out->omitted_boards++;continue;}
		size_t n=out->nodebus.populated_slot_count++;
		out->slots[n]=(machine_nodebus_slot_t){(uint8_t)slot,chip,role};
		out->versions[n]=(machine_nodebus_slot_version_t){(uint8_t)slot,(uint8_t)a,(uint8_t)b,(uint8_t)c,(uint8_t)v0};
	}
	out->nodebus.populated_slots=out->slots;
	out->nodebus.slot_versions=out->versions;
	out->nodebus.slot_version_count=out->nodebus.populated_slot_count;
	if (mc!=1) goto done;
	out->master_table_rva=mt;
	unsigned runtime_id=0, dip_mask=0; uint64_t seen[64]={0};
	static const char *const dip_names[]={"DIP 1","DIP 2","DIP 3","DIP 4",
		"DIP 5","DIP 6","DIP 7","DIP 8"};
	static const char *const dip_ids[]={"C1","C2","C3","C4","C5","C6","C7","C8",NULL};
	for (unsigned i=0;i<mn;i++) {
		uint64_t at=mt+i*(e.p==4?48:80);
		if (value(&e,at+4*e.p+4,2)!=1) continue;
		runtime_id++;
		unsigned group=(unsigned)value(&e,at+4*e.p,2),bit=(unsigned)value(&e,at+4*e.p+2,2);
		if (group>=bn || channels[group]<0 || bit>=64 || value(&e,at+4*e.p+6,2)!=1) continue;
		unsigned channel=(unsigned)channels[group];
		if ((seen[channel] & (UINT64_C(1)<<bit)) || out->machine.switch_count==512) {
			out->machine.switch_count=0;out->master_table_rva=0;goto done;
		}
		seen[channel]|=UINT64_C(1)<<bit;
		size_t n=out->machine.switch_count++;
		const char *name=string(&e,value(&e,value(&e,at+e.p,e.p),e.p));
		snprintf(out->switch_names[n],128,"%s",name);
		out->switches[n]=(machine_switch_t){"","",out->switch_names[n],(uint8_t)channel,(uint8_t)bit,
			(uint16_t)(e.p==4?runtime_id:0),0};
		/* Cabinet service connector numbering is platform policy. Require both
		 * the original semantic label and physical CPU wire before exposing it;
		 * playfield manual numbers cannot be inferred from table ordinals. */
		static const char *const service_names[]={
			"Service Select","Service Plus","Service Minus","Service Back"};
		static const char *const service_ids[]={"C9","C10","C11","C12"};
		static const uint32_t service_roles[]={MACHINE_SWITCH_ROLE_SERVICE_SELECT,
			MACHINE_SWITCH_ROLE_SERVICE_PLUS,MACHINE_SWITCH_ROLE_SERVICE_MINUS,
			MACHINE_SWITCH_ROLE_SERVICE_BACK};
		if (channel==0 && bit<8 && equal(name,dip_names[bit])) {
			out->switches[n].manual_id=dip_ids[bit];
			dip_mask|=1u<<bit;
		}
		if (channel==0 && bit>=8 && bit<=11 && equal(name,service_names[bit-8])) {
			out->switches[n].manual_id=service_ids[bit-8];
			out->switches[n].role=(uint8_t)service_roles[bit-8];
		}
	}
	out->machine.switches=out->switches;
	/* A complete CPU country-DIP bank has a software-selection sentinel:
	 * logical 0xff (raw active-low SPI byte 0x00). An all-open bank instead
	 * selects hardware country zero and can invalidate completed setup.
	 * This is an emulated boot policy, not a recovered operator setting.
	 * Require the complete semantic/wire join; partial banks remain unknown.
	 * No EEPROM bytes, country index, or target-profile data are consulted. */
	if (dip_mask==255) {
		out->machine.rest_closed_switch_ids=dip_ids;
		out->software_country_dip_bank=1;
	}
done:
	free(e.bytes);
	if (saved>=0) fseek(file,saved,SEEK_SET);
}
