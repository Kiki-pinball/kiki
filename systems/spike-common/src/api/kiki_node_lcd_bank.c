#include "api/kiki_node_lcd_bank.h"
#include "host/host_fs.h"

#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#if defined(_WIN32)
#include <windows.h>
#include <io.h>
#endif

#define BANK_MISS_TRACKED 65536u
#define PPM_HEADER_MAX 512u

typedef struct {
	uint32_t frame;
	void *pixels;
	int packed;
} bank_entry_t;

struct kiki_node_lcd_bank {
	kiki_node_lcd_bank_miss_fn on_miss;
	void *miss_user;
	bank_entry_t entries[KIKI_NODE_LCD_BANK_MAX_FRAMES];
	size_t count, frame_bytes;
	uint32_t width, height;
	uint8_t reported[BANK_MISS_TRACKED / 8u];
	uint8_t reported_large;
#if defined(_WIN32)
	HANDLE cache_file;
	uint8_t *view;
#endif
};

int kiki_node_lcd_bank_is_mapped(const kiki_node_lcd_bank_t *bank)
{
#if defined(_WIN32)
	return bank && bank->view;
#else
	(void)bank;
	return 0;
#endif
}

void kiki_node_lcd_bank_destroy(kiki_node_lcd_bank_t *bank)
{
	if (!bank) return;
#if defined(_WIN32)
	if (bank->view) {
		UnmapViewOfFile(bank->view);
		CloseHandle(bank->cache_file);
		free(bank);
		return;
	}
#endif
	for (size_t i = 0; i < bank->count; ++i)
		free(bank->entries[i].pixels);
	free(bank);
}

static void report_miss(kiki_node_lcd_bank_t *bank, uint32_t frame,
	const char *reason)
{
	if (!bank->on_miss)
		return;
	if (frame < BANK_MISS_TRACKED) {
		uint8_t bit = (uint8_t)(1u << (frame & 7u));
		if (bank->reported[frame >> 3] & bit)
			return;
		bank->reported[frame >> 3] |= bit;
	} else {
		if (bank->reported_large)
			return;
		bank->reported_large = 1;
	}
	bank->on_miss(bank->miss_user, frame, reason);
}

/* Header token reader: skips whitespace and '#' comments. Returns -1 on error. */
static long ppm_token(const uint8_t *p, size_t size, size_t *pos)
{
	for (;;) {
		while (*pos < size && (p[*pos] == ' ' || p[*pos] == '\t' ||
		       p[*pos] == '\r' || p[*pos] == '\n'))
			++*pos;
		if (*pos < size && p[*pos] == '#') {
			while (*pos < size && p[*pos] != '\n')
				++*pos;
			continue;
		}
		break;
	}
	if (*pos >= size || p[*pos] < '0' || p[*pos] > '9')
		return -1;
	long value = 0;
	while (*pos < size && p[*pos] >= '0' && p[*pos] <= '9') {
		value = value * 10 + (p[*pos] - '0');
		if (value > 1000000)
			return -1;
		++*pos;
	}
	return value;
}

/* On success the RGB bytes borrow the bank loader's scratch space until
 * the next read. One extra byte distinguishes oversized files. */
static const char *load_ppm(FILE *file, uint8_t *buf, const uint8_t **out,
	uint32_t width, uint32_t height)
{
	size_t need = (size_t)width * height * 3u;
	size_t size = fread(buf, 1, need + PPM_HEADER_MAX + 1u, file);
	int failed = ferror(file);
	fclose(file);
	if (failed) return "unreadable";
	const char *error = NULL;
	size_t pos = 2;
	if (size < 2 || buf[0] != 'P' || buf[1] != '6') {
		error = "not a P6 ppm";
	} else {
		long w = ppm_token(buf, size, &pos);
		long h = ppm_token(buf, size, &pos);
		long maxval = ppm_token(buf, size, &pos);
		if (w < 0 || h < 0 || maxval < 0)
			error = "bad header";
		else if ((uint32_t)w != width || (uint32_t)h != height)
			error = "wrong dimensions";
		else if (maxval != 255)
			error = "maxval is not 255";
		else if (pos >= size)
			error = "truncated";
		else if (buf[pos] != ' ' && buf[pos] != '\t' &&
		         buf[pos] != '\r' && buf[pos] != '\n' &&
		         buf[pos] != '\v' && buf[pos] != '\f')
			error = "bad separator";
		else {
			++pos; /* the single whitespace byte after maxval */
			if (pos > PPM_HEADER_MAX)
				error = "header too long";
			else if (size - pos != need)
				error = size - pos < need ? "truncated" : "trailing data";
			else
				*out = buf + pos;
		}
	}
	return error;
}

/* Flash images expand from RGB565. Keep exact RGB24 for custom artwork
 * whenever even one channel would change. */
static uint8_t expand5(unsigned v) { return (uint8_t)((v << 3) | (v >> 2)); }
static uint8_t expand6(unsigned v) { return (uint8_t)((v << 2) | (v >> 4)); }

static uint16_t *pack_exact(const uint8_t *src, size_t count)
{
	uint16_t *packed = malloc(count * sizeof(*packed));
	if (!packed) return NULL;
	for (size_t i = 0; i < count; ++i, src += 3) {
		unsigned r = src[0] >> 3, g = src[1] >> 2, b = src[2] >> 3;
		if (expand5(r) != src[0] || expand6(g) != src[1] || expand5(b) != src[2]) {
			free(packed);
			return NULL;
		}
		packed[i] = (uint16_t)((r << 11) | (g << 5) | b);
	}
	return packed;
}

/* Only canonical decimal names are accepted, so two files cannot name one frame. */
static int frame_name(const char *name, uint32_t *frame)
{
	if (*name < '0' || *name > '9' ||
	    (name[0] == '0' && name[1] != '.')) return 0;
	uint64_t value = 0;
	while (*name >= '0' && *name <= '9') {
		value = value * 10u + (unsigned)(*name++ - '0');
		if (value > UINT32_MAX) return 0;
	}
	if (strcmp(name, ".ppm") != 0) return 0;
	*frame = (uint32_t)value;
	return 1;
}

static int compare_frames(const void *a, const void *b)
{
	uint32_t x = ((const bank_entry_t *)a)->frame;
	uint32_t y = ((const bank_entry_t *)b)->frame;
	return (x > y) - (x < y);
}

#if defined(_WIN32)
/* KIKILCD1: dense 320x240 little-endian RGB565 frames, followed by a
 * contiguous table of (file ID, last write, change time) uint64 triples,
 * eight magic bytes and the cache's last write FILETIME. Gadget verifies
 * the entire file before publication. Opening it only touches the index. */
#define LCD_PIXELS (320u * 240u * 2u)
#define LCD_RECORD (24u + LCD_PIXELS)
static int cache_matches(kiki_host_fs_root_t *root, HANDLE input,
	const uint8_t *view, size_t bytes, size_t count)
{
	FILETIME modified;
	if (memcmp(view + bytes - 16, "KIKILCD1", 8) ||
	    !GetFileTime(input, NULL, NULL, &modified) ||
	    memcmp(view + bytes - 8, &modified, 8)) return 0;
	const uint8_t *index = view + count * LCD_PIXELS;
	kiki_host_fs_directory_t *dir = NULL;
	if (kiki_host_fs_directory_open(root, ".", 0, &dir) != 0) return 0;
	char name[KIKI_HOST_FS_PATH_MAX];
	uint8_t type, seen[KIKI_NODE_LCD_BANK_MAX_FRAMES] = {0};
	size_t found = 0;
	int next;
	while ((next = kiki_host_fs_directory_next(dir, name, sizeof(name), &type, NULL)) > 0) {
		uint32_t frame;
		if (!frame_name(name, &frame)) continue;
		kiki_host_fs_entry_info_t info;
		if (frame >= count || seen[frame] || type != 8u ||
		    kiki_host_fs_directory_entry_info(dir, &info) || info.bytes != 230415u)
			break;
		uint64_t stamp[] = {info.file_id, info.last_write, info.change};
		if (memcmp(index + frame * sizeof(stamp), stamp, sizeof(stamp))) break;
		seen[frame] = 1;
		++found;
	}
	kiki_host_fs_directory_close(dir);
	return next == 0 && found == count;
}

static int map_cache(kiki_host_fs_root_t *root, kiki_node_lcd_bank_t *bank)
{
	FILE *file = kiki_host_fs_open(root, "kiki-lcd-v1.rgb565", 0, "rb");
	if (!file) return 0;
	/* Deny in-place changes for this session. Atomic replacement is safe. */
	HANDLE input = ReOpenFile((HANDLE)_get_osfhandle(_fileno(file)), GENERIC_READ,
		FILE_SHARE_READ | FILE_SHARE_DELETE, 0);
	fclose(file);
	if (input == INVALID_HANDLE_VALUE) return 0;
	LARGE_INTEGER size;
	if (!GetFileSizeEx(input, &size) || size.QuadPart <= 16 ||
	    (uint64_t)size.QuadPart > KIKI_NODE_LCD_BANK_PANEL_BYTES + 16u + 24u * KIKI_NODE_LCD_BANK_MAX_FRAMES)
		goto failed;
	size_t bytes = (size_t)size.QuadPart;
	size_t count = (bytes - 16u) / LCD_RECORD;
	if ((bytes - 16u) % LCD_RECORD || count > KIKI_NODE_LCD_BANK_MAX_FRAMES ||
	    count * LCD_PIXELS > KIKI_NODE_LCD_BANK_PANEL_BYTES) goto failed;
	HANDLE mapping = CreateFileMappingW(input, NULL, PAGE_READONLY, 0, 0, NULL);
	if (!mapping) goto failed;
	uint8_t *view = MapViewOfFile(mapping, FILE_MAP_READ, 0, 0, bytes);
	CloseHandle(mapping);
	if (!view) goto failed;
	if (!cache_matches(root, input, view, bytes, count)) {
		UnmapViewOfFile(view);
		goto failed;
	}
	bank->view = view;
	bank->cache_file = input;
	bank->count = count;
	for (uint32_t i = 0; i < count; ++i)
		bank->entries[i] = (bank_entry_t){i, view + i * LCD_PIXELS, 1};
	return 1;
failed:
	CloseHandle(input);
	return 0;
}
#endif

kiki_node_lcd_bank_t *kiki_node_lcd_bank_create(const char *directory,
	uint32_t width, uint32_t height,
	kiki_node_lcd_bank_miss_fn on_miss, void *miss_user)
{
	uint64_t bytes = (uint64_t)width * height * 3u;
	if (!directory || !directory[0] || !width || !height ||
	    width > 4096u || height > 4096u ||
	    bytes > KIKI_NODE_LCD_BANK_MAX_BYTES) return NULL;
	kiki_host_fs_root_t root;
	if (kiki_host_fs_root_init(&root, directory, 0) != 0) return NULL;
	kiki_host_fs_directory_t *dir = NULL;
	kiki_node_lcd_bank_t *bank = NULL;
	uint8_t *scratch = NULL;
	bank = calloc(1, sizeof(*bank));
	if (!bank) goto done;
	bank->width = width; bank->height = height;
	bank->frame_bytes = (size_t)bytes;
	bank->on_miss = on_miss; bank->miss_user = miss_user;
#if defined(_WIN32)
	if (width == 320 && height == 240 && map_cache(&root, bank)) goto done;
#endif
	if (kiki_host_fs_directory_open(&root, ".", 0, &dir) != 0) goto failed;
	scratch = malloc(bank->frame_bytes + PPM_HEADER_MAX + 1u);
	if (!scratch) goto failed;
	char name[KIKI_HOST_FS_PATH_MAX];
	uint8_t type;
	uint64_t remaining = width == 320 && height == 240
		? KIKI_NODE_LCD_BANK_PANEL_BYTES : KIKI_NODE_LCD_BANK_MAX_BYTES;
	int next;
	while ((next = kiki_host_fs_directory_next(dir, name, sizeof(name),
	        &type, NULL)) > 0) {
		uint32_t frame;
		if (!frame_name(name, &frame)) continue;
#if defined(_WIN32)
		/* Windows enumeration already reports DT_REG. The no-follow open
		 * below still requires a non-directory and rejects reparse points. */
		const int regular = type == 8u;
#else
		kiki_host_fs_metadata_t meta;
		const int regular = kiki_host_fs_lstat(&root, name, &meta) == 0 &&
			(meta.mode & 0170000u) == 0100000u;
#endif
		if (!regular) {
			report_miss(bank, frame, "not a regular file"); continue;
		}
		if (bank->count == KIKI_NODE_LCD_BANK_MAX_FRAMES) goto failed;
		FILE *file = kiki_host_fs_open(&root, name, 0, "rb");
		const uint8_t *rgb = NULL;
		const char *error = file ? load_ppm(file, scratch, &rgb, width, height) : "unreadable";
		if (error) {
			report_miss(bank, frame, error); continue;
		}
		uint16_t *packed = width == 320 && height == 240
			? pack_exact(rgb, bank->frame_bytes / 3u) : NULL;
		uint64_t stored = packed ? bytes / 3u * 2u : bytes;
		if (stored > remaining) {
			free(packed); goto failed;
		}
		remaining -= stored;
		void *pixels = packed;
		if (!pixels) {
			pixels = malloc(bank->frame_bytes);
			if (!pixels) goto failed;
			memcpy(pixels, rgb, bank->frame_bytes);
		}
		bank->entries[bank->count++] = (bank_entry_t){
			frame, pixels, packed != NULL};
	}
	if (next < 0 || !bank->count) goto failed;
	qsort(bank->entries, bank->count, sizeof(bank->entries[0]), compare_frames);
	goto done;
failed:
	kiki_node_lcd_bank_destroy(bank); bank = NULL;
done:
	free(scratch);
	if (dir) kiki_host_fs_directory_close(dir);
	kiki_host_fs_root_destroy(&root);
	return bank;
}

size_t kiki_node_lcd_bank_frame_count(const kiki_node_lcd_bank_t *bank)
{
	return bank ? bank->count : 0;
}

int kiki_node_lcd_bank_read_frame(void *user, uint32_t frame, uint8_t *rgb24,
	uint32_t width, uint32_t height, size_t capacity)
{
	kiki_node_lcd_bank_t *bank = user;
	if (!bank || !rgb24 || width != bank->width || height != bank->height ||
	    capacity < bank->frame_bytes) return 0;
	bank_entry_t key = {frame, NULL, 0};
	const bank_entry_t *entry = bsearch(&key, bank->entries, bank->count,
		sizeof(bank->entries[0]), compare_frames);
	if (!entry) { report_miss(bank, frame, "missing"); return 0; }
	if (entry->packed) {
		const uint16_t *src = entry->pixels;
		for (size_t i = 0; i < bank->frame_bytes / 3u; ++i, rgb24 += 3) {
			unsigned v = src[i];
			rgb24[0] = expand5(v >> 11);
			rgb24[1] = expand6((v >> 5) & 63u);
			rgb24[2] = expand5(v & 31u);
		}
	} else {
		memcpy(rgb24, entry->pixels, bank->frame_bytes);
	}
	return 1;
}
