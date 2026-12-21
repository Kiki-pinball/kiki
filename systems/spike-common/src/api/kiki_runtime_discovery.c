#include "api/kiki_runtime_discovery.h"
#include "api/kiki_runtime_platform.h"

#include <limits.h>
#include <stdint.h>
#include <string.h>

static uint32_t le32(const unsigned char *p)
{
	return (uint32_t)p[0] | (uint32_t)p[1] << 8 |
		(uint32_t)p[2] << 16 | (uint32_t)p[3] << 24;
}

static uint64_t le64(const unsigned char *p)
{
	return le32(p) | (uint64_t)le32(p + 4) << 32;
}

static unsigned le16(const unsigned char *p)
{
	return (unsigned)p[0] | (unsigned)p[1] << 8;
}

static int read_at(FILE *file, uint64_t offset, void *out, size_t size)
{
	return offset <= LONG_MAX && fseek(file, (long)offset, SEEK_SET) == 0 &&
		fread(out, 1, size, file) == size;
}

static int separator(char c) { return c == '/' || c == '\\'; }

static int directory(const char *path, char *out, size_t capacity)
{
	const char *end = path + strlen(path), *name = end;
	while (name > path && !separator(name[-1])) name--;
	if (strcmp(name, "game") || name == path) return 0;
	end = name - 1;
	name = end;
	while (name > path && !separator(name[-1])) name--;
	size_t length = (size_t)(end - name);
	if (!length || length >= capacity || name == path) return 0;
	const char *games_end = name - 1, *games = games_end;
	while (games > path && !separator(games[-1])) games--;
	if (games_end - games != 5 || memcmp(games, "games", 5)) return 0;
	for (size_t i = 0; i < length; i++) {
		unsigned char c = (unsigned char)name[i];
		if (!((c >= 'a' && c <= 'z') || (c >= 'A' && c <= 'Z') ||
		      (c >= '0' && c <= '9') || c == '_' || c == '-')) return 0;
	}
	memcpy(out, name, length);
	out[length] = 0;
	return 1;
}

int kiki_runtime_discover(FILE *file, const char *game_path,
	kiki_runtime_discovery_t *out)
{
	if (!file || !game_path || !out) return -1;
	memset(out, 0, sizeof(*out));
	long saved = ftell(file);
	unsigned char eh[64], ph[56];
	int ok = 0, is64 = 0;
	if (saved < 0 || !directory(game_path, out->directory, sizeof(out->directory)) ||
	    !read_at(file, 0, eh, sizeof(eh)) || memcmp(eh, "\177ELF", 4) ||
	    eh[5] != 1 || eh[6] != 1 || le32(eh + 20) != 1) goto done;
	const kiki_linked_platform_t *linked = kiki_platform_by_elf(eh[4], le16(eh + 18));
	if (!linked || (le16(eh + 16) != 2 && le16(eh + 16) != 3)) goto done;
	is64 = linked->elf_class == 2;
	if ((le32(eh + (is64 ? 48 : 36)) & linked->flags_mask) != linked->flags) goto done;
	unsigned phsize = le16(eh + (is64 ? 54 : 42));
	unsigned count = le16(eh + (is64 ? 56 : 44));
	uint64_t offset = is64 ? le64(eh + 32) : le32(eh + 28);
	if (le16(eh + (is64 ? 52 : 40)) != (is64 ? 64u : 52u) ||
	    phsize != (is64 ? 56u : 32u) || !count || count > 256 ||
	    offset > LONG_MAX - (uint64_t)phsize * count) goto done;
	unsigned interpreters = 0, executable_segments = 0;
	for (unsigned i = 0; i < count; i++) {
		if (!read_at(file, offset + (uint64_t)i * phsize, ph, phsize)) goto done;
		if (le32(ph) == 1 && (le32(ph + (is64 ? 4 : 24)) & 1)) executable_segments++;
		if (le32(ph) != 3) continue;
		char interp[64];
		uint64_t size = is64 ? le64(ph + 32) : le32(ph + 16);
		uint64_t at = is64 ? le64(ph + 8) : le32(ph + 4);
		if (++interpreters != 1 || !size || size > sizeof(interp) ||
		    !read_at(file, at, interp, (size_t)size) || interp[size - 1] != 0)
			goto done;
		const char *expected = linked->interpreter;
		const char *legacy = linked->legacy_interpreter;
		if ((size != strlen(expected) + 1 || memcmp(interp, expected, (size_t)size)) &&
		    (!legacy || size != strlen(legacy) + 1 || memcmp(interp, legacy, (size_t)size)))
			goto done;
	}
	if (interpreters != 1 || !executable_segments) goto done;
	/* This is an experimental platform bootstrap, not a declaration that the
	 * machine wiring, patches, firmware, or diagnostic layouts are known. */
	snprintf(out->identity, sizeof(out->identity), "discovered:%s", out->directory);
	out->machine.profile_id = out->identity;
	out->machine.game_id = out->directory;
	out->machine.game_dir_name = out->directory;
	out->machine.display_title = out->directory;
	out->machine.game_version = "unknown";
	out->machine.platform = linked->name;
	out->machine.guest_abi = linked->guest_abi;
	out->machine.nodebus = &out->nodebus;
	kiki_runtime_discover_hardware(file, game_path, out);
	ok = 1;
done:
	if (saved >= 0 && fseek(file, saved, SEEK_SET) != 0) ok = 0;
	if (!ok) memset(out, 0, sizeof(*out));
	return ok ? 0 : -1;
}
