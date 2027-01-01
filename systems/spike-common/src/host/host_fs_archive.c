#include "host/host_fs_archive.h"
#include "host/host_archive.h"

#include <errno.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

/* The same hop limit as directory roots and Linux. */
#define ARCHIVE_LINK_HOP_MAX 40u
#define ARCHIVE_DIRECTORY_SIZE 4096u
#define ARCHIVE_BLOCK_SIZE 4096u
#define ARCHIVE_NAME_MAX 255u

#define DIRECTORY_TYPE_DIRECTORY 4u
#define DIRECTORY_TYPE_REGULAR 8u
#define DIRECTORY_TYPE_LINK 10u

struct host_fs_archive_directory {
	const kiki_host_fs_root_t *root;
	uint32_t directory;
	uint32_t next_child;
};

static const kiki_host_archive_entry_t *entry_at(
	const kiki_host_fs_root_t *root, uint32_t index)
{
	return kiki_host_archive_entry(root->archive, index);
}

static int hidden_child(
	const kiki_host_fs_root_t *root, uint32_t directory, uint32_t child)
{
	if (directory != root->archive_top)
		return 0;
	for (uint32_t hidden_index = 0; hidden_index < root->archive_hidden_count;
	     hidden_index++)
		if (root->archive_hidden[hidden_index] == child)
			return 1;
	return 0;
}

/* The same rule as directory roots: "." or a relative path without empty,
 * "." or ".." components. */
static int valid_root_relative(const char *relative)
{
	if (!relative || !relative[0]) {
		errno = EINVAL;
		return 0;
	}
	if (!strcmp(relative, "."))
		return 1;
	if (relative[0] == '/' || relative[0] == '\\') {
		errno = EINVAL;
		return 0;
	}
	const char *part = relative;
	for (const char *cursor = relative;; cursor++) {
		if (*cursor != '/' && *cursor != '\\' && *cursor)
			continue;
		size_t length = (size_t)(cursor - part);
		if (!length || (length == 1 && part[0] == '.') ||
		    (length == 2 && part[0] == '.' && part[1] == '.')) {
			errno = EINVAL;
			return 0;
		}
		if (!*cursor)
			return 1;
		part = cursor + 1;
	}
}

static int child_named(
	const kiki_host_fs_root_t *root, uint32_t directory, const char *name,
	size_t name_length, uint32_t *child)
{
	const char *directory_path = entry_at(root, directory)->path;
	char path[KIKI_HOST_FS_PATH_MAX];
	int written = snprintf(
		path, sizeof(path), "%s%s%.*s", directory_path,
		directory_path[0] ? "/" : "", (int)name_length, name);
	if (written < 0 || (size_t)written >= sizeof(path)) {
		errno = ENAMETOOLONG;
		return -1;
	}
	const kiki_host_archive_entry_t *entry =
		kiki_host_archive_lookup(root->archive, path);
	if (!entry)
		return -1;
	uint32_t index = kiki_host_archive_entry_index(root->archive, entry);
	if (hidden_child(root, directory, index)) {
		errno = ENOENT;
		return -1;
	}
	*child = index;
	return 0;
}

/* Walk `relative` from the root's top directory. Links resolve inside the
 * root: an absolute target restarts at the top, and ".." may not climb above
 * it (EACCES, as for directory roots). */
static int resolve_entry(
	const kiki_host_fs_root_t *root, const char *relative, int follow_final,
	uint32_t *result)
{
	if (!valid_root_relative(relative))
		return -1;
	if (!strcmp(relative, ".")) {
		*result = root->archive_top;
		return 0;
	}
	/* Direct O(log N) fast path: because build_index() rejects any archive
	 * member nested beneath a file or symlink, finding the full normalized
	 * path directly guarantees every ancestor component is a directory. */
	if (!strchr(relative, '\\')) {
		const char *top_path = entry_at(root, root->archive_top)->path;
		char direct_buf[KIKI_HOST_FS_PATH_MAX];
		const char *lookup_path = relative;
		int direct_ok = 1;
		if (top_path[0]) {
			size_t top_len = strlen(top_path);
			size_t rel_len = strlen(relative);
			if (top_len + 1u + rel_len >= sizeof(direct_buf)) {
				direct_ok = 0;
			} else {
				memcpy(direct_buf, top_path, top_len);
				direct_buf[top_len] = '/';
				memcpy(direct_buf + top_len + 1u, relative, rel_len + 1u);
				lookup_path = direct_buf;
			}
		}
		if (direct_ok) {
			const kiki_host_archive_entry_t *found =
				kiki_host_archive_lookup(root->archive, lookup_path);
			/* In a compact set the boot partition is a sibling of root/.
			 * Expose just the kernel and its directory to the boot mount. */
			if (!found && relative[0] == 'b' &&
			    (!strcmp(relative, "boot/zImage") || !strcmp(relative, "boot")) &&
			    !strcmp(top_path, KIKI_ROM_SET_ROOT_DIRECTORY))
				found = kiki_host_archive_lookup(root->archive, relative);
			if (found) {
				if (root->archive_hidden_count > 0) {
					size_t first_len = strcspn(relative, "/");
					for (uint32_t h = 0; h < root->archive_hidden_count; h++) {
						const char *hname = entry_at(
							root, root->archive_hidden[h])->name;
						if (strlen(hname) == first_len &&
						    memcmp(hname, relative, first_len) == 0) {
							errno = ENOENT;
							return -1;
						}
					}
				}
				if (found->kind != KIKI_HOST_ARCHIVE_SYMLINK || !follow_final) {
					*result = kiki_host_archive_entry_index(root->archive, found);
					return 0;
				}
			} else if (!strchr(relative, '/')) {
				/* Single-component miss has no intermediate directories that
				 * could be symlinks or non-directories. */
				errno = ENOENT;
				return -1;
			}
		}
	}
	char pending[2u * KIKI_HOST_FS_PATH_MAX];
	if (strlen(relative) >= sizeof(pending)) {
		errno = ENAMETOOLONG;
		return -1;
	}
	strcpy(pending, relative);
	uint32_t directory = root->archive_top;
	unsigned link_hops = 0;
	size_t cursor = 0;
	for (;;) {
		while (pending[cursor] == '/')
			cursor++;
		if (!pending[cursor]) {
			*result = directory;
			return 0;
		}
		const char *component = pending + cursor;
		size_t component_length = strcspn(component, "/");
		const char *rest = component + component_length;
		const char *after_rest = rest;
		while (*after_rest == '/')
			after_rest++;
		int final_component = !*after_rest;
		if (component_length == 1u && component[0] == '.') {
			cursor += component_length;
			continue;
		}
		if (component_length == 2u && component[0] == '.' && component[1] == '.') {
			if (directory == root->archive_top) {
				errno = EACCES;
				return -1;
			}
			directory = entry_at(root, directory)->parent;
			cursor += component_length;
			continue;
		}
		uint32_t child = KIKI_HOST_ARCHIVE_NONE;
		if (child_named(root, directory, component, component_length, &child) != 0)
			return -1;
		const kiki_host_archive_entry_t *child_entry = entry_at(root, child);
		if (child_entry->kind == KIKI_HOST_ARCHIVE_SYMLINK &&
		    (!final_component || follow_final)) {
			if (++link_hops > ARCHIVE_LINK_HOP_MAX) {
				errno = ELOOP;
				return -1;
			}
			char target[KIKI_HOST_FS_PATH_MAX];
			size_t target_length = 0;
			if (kiki_host_archive_read(root->archive, child_entry, 0, target,
			                           sizeof(target) - 1u, &target_length) != 0)
				return -1;
			target[target_length] = '\0';
			if (strlen(target) != target_length || !target_length) {
				errno = EINVAL;
				return -1;
			}
			char rebuilt[2u * KIKI_HOST_FS_PATH_MAX];
			int written = snprintf(rebuilt, sizeof(rebuilt), "%s%s", target, rest);
			if (written < 0 || (size_t)written >= sizeof(rebuilt)) {
				errno = ENAMETOOLONG;
				return -1;
			}
			memcpy(pending, rebuilt, (size_t)written + 1u);
			cursor = 0;
			if (target[0] == '/')
				directory = root->archive_top;
			continue;
		}
		if (final_component) {
			*result = child;
			return 0;
		}
		if (child_entry->kind != KIKI_HOST_ARCHIVE_DIRECTORY) {
			errno = ENOTDIR;
			return -1;
		}
		directory = child;
		cursor = (size_t)(rest - pending);
	}
}

static uint64_t entry_identity(const kiki_host_fs_root_t *root, uint32_t index)
{
	uint64_t hash = UINT64_C(1469598103934665603);
	uint64_t words[2] = {kiki_host_archive_identity(root->archive), (uint64_t)index + 1u};
	const uint8_t *bytes = (const uint8_t *)words;
	for (size_t byte_index = 0; byte_index < sizeof(words); byte_index++) {
		hash ^= bytes[byte_index];
		hash *= UINT64_C(1099511628211);
	}
	return hash ? hash : 1u;
}

static void entry_metadata(
	const kiki_host_fs_root_t *root, uint32_t index,
	kiki_host_fs_metadata_t *metadata)
{
	const kiki_host_archive_entry_t *entry = entry_at(root, index);
	memset(metadata, 0, sizeof(*metadata));
	int directory = entry->kind == KIKI_HOST_ARCHIVE_DIRECTORY;
	metadata->size = directory ? ARCHIVE_DIRECTORY_SIZE : entry->size;
	metadata->identity = entry_identity(root, index);
	metadata->link_count = directory ? 2u : 1u;
	metadata->block_size = ARCHIVE_BLOCK_SIZE;
	metadata->blocks = (metadata->size + 511u) / 512u;
	metadata->mode = entry->mode;
	metadata->is_directory = directory;
	metadata->access_seconds = entry->modification_seconds;
	metadata->modification_seconds = entry->modification_seconds;
	metadata->change_seconds = entry->modification_seconds;
	metadata->has_timestamps = 1;
}

static void archive_space(const kiki_host_fs_root_t *root, kiki_host_fs_space_t *space)
{
	memset(space, 0, sizeof(*space));
	space->block_size = ARCHIVE_BLOCK_SIZE;
	space->fragment_size = ARCHIVE_BLOCK_SIZE;
	uint64_t bytes = 0;
	size_t count = kiki_host_archive_entry_count(root->archive);
	for (uint32_t index = 0; index < count; index++)
		bytes += entry_at(root, index)->size;
	space->blocks = (bytes + ARCHIVE_BLOCK_SIZE - 1u) / ARCHIVE_BLOCK_SIZE;
	space->files = count;
	space->name_max = ARCHIVE_NAME_MAX;
	space->read_only = 1;
}

int host_fs_archive_root_init(
	kiki_host_fs_root_t *root, const char *archive_path,
	const char *member_root, const char *const *hidden_names)
{
	if (!root || !archive_path || !archive_path[0] || !member_root) {
		errno = EINVAL;
		return -1;
	}
	memset(root, 0, sizeof(*root));
	kiki_host_archive_t *archive = NULL;
	if (kiki_host_archive_open(archive_path, &archive) != 0)
		return -1;
	const kiki_host_archive_entry_t *top =
		kiki_host_archive_lookup(archive, member_root[0] ? member_root : ".");
	if (!top || top->kind != KIKI_HOST_ARCHIVE_DIRECTORY) {
		kiki_host_archive_close(archive);
		errno = top ? ENOTDIR : ENOENT;
		return -1;
	}
	root->archive = archive;
	root->archive_top = kiki_host_archive_entry_index(archive, top);
	for (size_t hidden_index = 0; hidden_names && hidden_names[hidden_index];
	     hidden_index++) {
		uint32_t child = KIKI_HOST_ARCHIVE_NONE;
		const char *name = hidden_names[hidden_index];
		if (strchr(name, '/') ||
		    child_named(root, root->archive_top, name, strlen(name), &child) != 0)
			continue; /* an absent hidden name hides nothing */
		if (root->archive_hidden_count == KIKI_HOST_FS_ARCHIVE_HIDDEN_MAX) {
			kiki_host_archive_close(archive);
			memset(root, 0, sizeof(*root));
			errno = EINVAL;
			return -1;
		}
		root->archive_hidden[root->archive_hidden_count++] = child;
	}
	if (strlen(archive_path) < sizeof(root->path))
		strcpy(root->path, archive_path);
	root->initialized = 1;
	return 0;
}

void host_fs_archive_root_destroy(kiki_host_fs_root_t *root)
{
	kiki_host_archive_close(root->archive);
	memset(root, 0, sizeof(*root));
}

static int contains_entry(
	const kiki_host_fs_root_t *outer, uint32_t outer_top, uint32_t index)
{
	/* `index` is shown by `outer` when it lies below outer's top without
	 * passing a child the outer root hides. */
	uint32_t below = KIKI_HOST_ARCHIVE_NONE;
	for (uint32_t cursor = index; cursor != KIKI_HOST_ARCHIVE_NONE;
	     cursor = entry_at(outer, cursor)->parent) {
		if (cursor == outer_top)
			return below == KIKI_HOST_ARCHIVE_NONE ||
				!hidden_child(outer, outer_top, below);
		below = cursor;
	}
	return 0;
}

int host_fs_archive_roots_overlap(
	const kiki_host_fs_root_t *first, const kiki_host_fs_root_t *second)
{
	if (kiki_host_archive_identity(first->archive) !=
	    kiki_host_archive_identity(second->archive))
		return 0;
	return contains_entry(first, first->archive_top, second->archive_top) ||
	       contains_entry(second, second->archive_top, first->archive_top);
}

int host_fs_archive_metadata(
	const kiki_host_fs_root_t *root, const char *relative, int follow_links,
	kiki_host_fs_metadata_t *metadata)
{
	if (!metadata) {
		errno = EINVAL;
		return -1;
	}
	uint32_t index;
	if (resolve_entry(root, relative, follow_links, &index) != 0)
		return -1;
	entry_metadata(root, index, metadata);
	return 0;
}

int host_fs_archive_lstat(
	const kiki_host_fs_root_t *root, const char *relative,
	kiki_host_fs_metadata_t *metadata)
{
	return host_fs_archive_metadata(root, relative, 0, metadata);
}

int host_fs_archive_readlink(
	const kiki_host_fs_root_t *root, const char *relative,
	char *target, size_t capacity, size_t *length)
{
	if (!target || !capacity || !length) {
		errno = EINVAL;
		return -1;
	}
	uint32_t index;
	if (resolve_entry(root, relative, 0, &index) != 0)
		return -1;
	const kiki_host_archive_entry_t *entry = entry_at(root, index);
	if (entry->kind != KIKI_HOST_ARCHIVE_SYMLINK) {
		errno = EINVAL;
		return -1;
	}
	if (entry->size >= capacity) {
		errno = ENAMETOOLONG;
		return -1;
	}
	size_t count = 0;
	if (kiki_host_archive_read(root->archive, entry, 0, target,
	                           (size_t)entry->size, &count) != 0)
		return -1;
	target[count] = '\0';
	*length = count;
	return 0;
}

FILE *host_fs_archive_open(
	const kiki_host_fs_root_t *root, const char *relative, int follow_links,
	const char *mode, kiki_host_fs_extent_t *extent)
{
	if (!mode || !extent) {
		errno = EINVAL;
		return NULL;
	}
	if (strpbrk(mode, "wax+")) {
		errno = EROFS;
		return NULL;
	}
	uint32_t index;
	if (resolve_entry(root, relative, follow_links, &index) != 0)
		return NULL;
	const kiki_host_archive_entry_t *entry = entry_at(root, index);
	if (entry->kind == KIKI_HOST_ARCHIVE_DIRECTORY) {
		errno = EISDIR;
		return NULL;
	}
	if (entry->kind == KIKI_HOST_ARCHIVE_SYMLINK) {
		errno = ELOOP; /* the final link was not followed */
		return NULL;
	}
	kiki_host_archive_extent_t member;
	FILE *stream = kiki_host_archive_open_member(root->archive, entry, &member);
	if (!stream)
		return NULL;
	extent->offset = member.offset;
	extent->length = member.length;
	extent->bounded = 1;
	return stream;
}

int host_fs_archive_space(
	const kiki_host_fs_root_t *root, const char *relative, int follow_links,
	kiki_host_fs_space_t *space)
{
	if (!space) {
		errno = EINVAL;
		return -1;
	}
	uint32_t index;
	if (resolve_entry(root, relative, follow_links, &index) != 0)
		return -1;
	archive_space(root, space);
	return 0;
}

int host_fs_archive_directory_open(
	const kiki_host_fs_root_t *root, const char *relative, int follow_links,
	struct host_fs_archive_directory **result)
{
	if (!result) {
		errno = EINVAL;
		return -1;
	}
	*result = NULL;
	uint32_t index;
	if (resolve_entry(root, relative, follow_links, &index) != 0)
		return -1;
	const kiki_host_archive_entry_t *entry = entry_at(root, index);
	if (entry->kind != KIKI_HOST_ARCHIVE_DIRECTORY) {
		errno = entry->kind == KIKI_HOST_ARCHIVE_SYMLINK ? ELOOP : ENOTDIR;
		return -1;
	}
	struct host_fs_archive_directory *directory =
		(struct host_fs_archive_directory *)calloc(1, sizeof(*directory));
	if (!directory) {
		errno = ENOMEM;
		return -1;
	}
	directory->root = root;
	directory->directory = index;
	directory->next_child = entry->first_child;
	*result = directory;
	return 0;
}

int host_fs_archive_directory_next(
	struct host_fs_archive_directory *directory, char *name, size_t capacity,
	uint8_t *type, uint64_t *identity)
{
	if (!directory || !name || !capacity || !type) {
		errno = EINVAL;
		return -1;
	}
	const kiki_host_fs_root_t *root = directory->root;
	while (directory->next_child != KIKI_HOST_ARCHIVE_NONE) {
		uint32_t child = directory->next_child;
		const kiki_host_archive_entry_t *entry = entry_at(root, child);
		directory->next_child = entry->next_sibling;
		if (hidden_child(root, directory->directory, child))
			continue;
		size_t length = strlen(entry->name);
		if (length >= capacity) {
			errno = ENAMETOOLONG;
			return -1;
		}
		memcpy(name, entry->name, length + 1u);
		*type = entry->kind == KIKI_HOST_ARCHIVE_DIRECTORY ? DIRECTORY_TYPE_DIRECTORY
			: entry->kind == KIKI_HOST_ARCHIVE_SYMLINK ? DIRECTORY_TYPE_LINK
			: DIRECTORY_TYPE_REGULAR;
		if (identity)
			*identity = entry_identity(root, child);
		return 1;
	}
	return 0;
}

int host_fs_archive_directory_metadata(
	struct host_fs_archive_directory *directory,
	kiki_host_fs_metadata_t *metadata)
{
	if (!directory || !metadata) {
		errno = EINVAL;
		return -1;
	}
	entry_metadata(directory->root, directory->directory, metadata);
	return 0;
}

int host_fs_archive_directory_space(
	struct host_fs_archive_directory *directory, kiki_host_fs_space_t *space)
{
	if (!directory || !space) {
		errno = EINVAL;
		return -1;
	}
	archive_space(directory->root, space);
	return 0;
}

void host_fs_archive_directory_close(struct host_fs_archive_directory *directory)
{
	free(directory);
}
