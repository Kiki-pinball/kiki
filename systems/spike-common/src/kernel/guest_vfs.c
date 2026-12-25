/* Shared guest virtual-filesystem view. See guest_vfs.h. This is code
 * motion from the ARM32 kernel; the resolution order, remembered-mode
 * semantics, and inode synthesis are deliberately byte-identical. */

#include "kernel/guest_vfs.h"

#include <errno.h>
#include <stdlib.h>
#include <string.h>

#include "kernel/guest_errno.h"

static void guest_vfs_alias_rewrite(
	const guest_vfs_t *vfs, char *path, size_t capacity);
static int guest_vfs_readonly_mount_path(
	const guest_vfs_t *vfs, const char *guest, char *mounted,
	size_t capacity);
static void readonly_metadata(guest_vfs_metadata_t *metadata);

#define GUEST_VFS_PRIVATE_ROOT ".kiki-vfs"
#define GUEST_VFS_WHITEOUT_ROOT GUEST_VFS_PRIVATE_ROOT "/whiteouts"
#define GUEST_VFS_LINK_ROOT GUEST_VFS_PRIVATE_ROOT "/links"
#define GUEST_VFS_MODE_ROOT GUEST_VFS_PRIVATE_ROOT "/modes"
#define GUEST_VFS_COPYUP_ROOT GUEST_VFS_PRIVATE_ROOT "/copyups"
#define GUEST_VFS_TRANSACTION_ROOT GUEST_VFS_PRIVATE_ROOT "/transactions"
#define GUEST_VFS_TRANSACTION_DIR GUEST_VFS_TRANSACTION_ROOT "/current"
#define GUEST_VFS_TRANSACTION_INTENT GUEST_VFS_TRANSACTION_DIR "/intent"
#define GUEST_VFS_TRANSACTION_TEMP GUEST_VFS_TRANSACTION_DIR "/intent.tmp"
#define GUEST_VFS_TX_SOURCE_LINK_PATH GUEST_VFS_TRANSACTION_DIR "/source-link"
#define GUEST_VFS_TX_SOURCE_MODE_PATH GUEST_VFS_TRANSACTION_DIR "/source-mode"
#define GUEST_VFS_TX_SOURCE_LINK_TREE_PATH GUEST_VFS_TRANSACTION_DIR "/source-links"
#define GUEST_VFS_TX_SOURCE_MODE_TREE_PATH GUEST_VFS_TRANSACTION_DIR "/source-modes"
#define GUEST_VFS_TX_SOURCE_WHITEOUT_TREE_PATH GUEST_VFS_TRANSACTION_DIR "/source-whiteouts"
#define GUEST_VFS_TX_DESTINATION_LINK_PATH GUEST_VFS_TRANSACTION_DIR "/destination-link"
#define GUEST_VFS_TX_DESTINATION_MODE_PATH GUEST_VFS_TRANSACTION_DIR "/destination-mode"
#define GUEST_VFS_TX_DESTINATION_LINK_TREE_PATH GUEST_VFS_TRANSACTION_DIR "/destination-links"
#define GUEST_VFS_TX_DESTINATION_MODE_TREE_PATH GUEST_VFS_TRANSACTION_DIR "/destination-modes"
#define GUEST_VFS_TX_DESTINATION_WHITEOUT_TREE_PATH GUEST_VFS_TRANSACTION_DIR "/destination-whiteouts"
#define GUEST_VFS_WHITEOUT_PREFIX ".wh."
#define GUEST_VFS_LINK_PREFIX ".ln."
#define GUEST_VFS_MODE_PREFIX ".md."
#define GUEST_VFS_COPYUP_PREFIX ".cu."

#define GUEST_VFS_TRANSACTION_MAGIC UINT32_C(0x4b565458)
#define GUEST_VFS_TRANSACTION_VERSION 1u

enum guest_vfs_transaction_operation {
	GUEST_VFS_TRANSACTION_RENAME = 1,
	GUEST_VFS_TRANSACTION_UNLINK = 2,
};

enum guest_vfs_transaction_phase {
	GUEST_VFS_TRANSACTION_INTENT_WRITTEN = 1,
	GUEST_VFS_TRANSACTION_DESTINATION_BACKUP = 2,
	GUEST_VFS_TRANSACTION_SOURCE_MOVE = 3,
	GUEST_VFS_TRANSACTION_WHITEOUTS = 4,
};

enum guest_vfs_transaction_flags {
	GUEST_VFS_TX_DIRECTORY = 1u << 0,
	GUEST_VFS_TX_SOURCE_LINK = 1u << 1,
	GUEST_VFS_TX_SOURCE_MODE = 1u << 2,
	GUEST_VFS_TX_SOURCE_LINK_TREE = 1u << 3,
	GUEST_VFS_TX_SOURCE_MODE_TREE = 1u << 4,
	GUEST_VFS_TX_SOURCE_WHITEOUT_TREE = 1u << 5,
	GUEST_VFS_TX_DESTINATION_LINK = 1u << 6,
	GUEST_VFS_TX_DESTINATION_MODE = 1u << 7,
	GUEST_VFS_TX_DESTINATION_LINK_TREE = 1u << 8,
	GUEST_VFS_TX_DESTINATION_MODE_TREE = 1u << 9,
	GUEST_VFS_TX_DESTINATION_WHITEOUT_TREE = 1u << 10,
	GUEST_VFS_TX_SOURCE_WHITEOUT = 1u << 11,
	GUEST_VFS_TX_DESTINATION_WHITEOUT = 1u << 12,
	GUEST_VFS_TX_SOURCE_LOWER = 1u << 13,
	GUEST_VFS_TX_DESTINATION_LOWER = 1u << 14,
};

#define GUEST_VFS_TX_KNOWN_FLAGS ((UINT32_C(1) << 15) - 1u)
#define GUEST_VFS_TX_UNLINK_FLAGS \
	(GUEST_VFS_TX_DIRECTORY | GUEST_VFS_TX_SOURCE_LINK | \
	 GUEST_VFS_TX_SOURCE_MODE | GUEST_VFS_TX_SOURCE_LINK_TREE | \
	 GUEST_VFS_TX_SOURCE_MODE_TREE | GUEST_VFS_TX_SOURCE_WHITEOUT_TREE | \
	 GUEST_VFS_TX_SOURCE_WHITEOUT | GUEST_VFS_TX_SOURCE_LOWER)
#define GUEST_VFS_TX_TREE_FLAGS \
	(GUEST_VFS_TX_SOURCE_LINK_TREE | GUEST_VFS_TX_SOURCE_MODE_TREE | \
	 GUEST_VFS_TX_SOURCE_WHITEOUT_TREE | \
	 GUEST_VFS_TX_DESTINATION_LINK_TREE | \
	 GUEST_VFS_TX_DESTINATION_MODE_TREE | \
	 GUEST_VFS_TX_DESTINATION_WHITEOUT_TREE)

/* Minimal TZif v2 file for UTC. A fixed guest timezone is intentional: when
 * the machine image omits /etc/localtime, glibc already falls back to UTC.
 * Supplying that same timezone in memory avoids a hot failed-open loop while
 * keeping host timezone state outside the guest boundary. */
static const uint8_t guest_vfs_utc_localtime[] = {
	'T', 'Z', 'i', 'f', '2',
	0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0,
	0, 0, 0, 0, /* ttisgmtcnt */
	0, 0, 0, 0, /* ttisstdcnt */
	0, 0, 0, 0, /* leapcnt */
	0, 0, 0, 0, /* timecnt */
	0, 0, 0, 1, /* typecnt */
	0, 0, 0, 4, /* charcnt */
	0, 0, 0, 0, 0, 0, 'U', 'T', 'C', 0,
	'T', 'Z', 'i', 'f', '2',
	0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0,
	0, 0, 0, 0, /* ttisgmtcnt */
	0, 0, 0, 0, /* ttisstdcnt */
	0, 0, 0, 0, /* leapcnt */
	0, 0, 0, 0, /* timecnt */
	0, 0, 0, 1, /* typecnt */
	0, 0, 0, 4, /* charcnt */
	0, 0, 0, 0, 0, 0, 'U', 'T', 'C', 0,
	'\n', 'U', 'T', 'C', '0', '\n',
};

void guest_vfs_configure_utc_localtime_fallback(guest_vfs_t *vfs)
{
	if (!vfs)
		return;
	char host[GUEST_VFS_PATH_MAX];
	guest_vfs_metadata_t metadata;
	int saved_errno = errno;
	vfs->utc_localtime_fallback =
		guest_vfs_resolve_readonly(
			vfs, "/etc/localtime", host, sizeof(host), &metadata, NULL) != 0;
	errno = saved_errno;
}

int guest_vfs_is_utc_localtime_fallback(
	const guest_vfs_t *vfs, const char *guest)
{
	return vfs && vfs->utc_localtime_fallback && guest &&
	       strcmp(guest, "/etc/localtime") == 0;
}

int guest_vfs_copy_utc_localtime(uint8_t **output, size_t *length)
{
	if (!output || !length)
		return 0;
	uint8_t *copy = (uint8_t *)malloc(sizeof(guest_vfs_utc_localtime));
	if (!copy)
		return 0;
	memcpy(copy, guest_vfs_utc_localtime, sizeof(guest_vfs_utc_localtime));
	*output = copy;
	*length = sizeof(guest_vfs_utc_localtime);
	return 1;
}

typedef struct {
	uint32_t magic;
	uint32_t version;
	uint32_t operation;
	uint32_t phase;
	uint32_t flags;
	uint32_t reserved;
	uint64_t source_identity;
	uint32_t source_mode;
	uint32_t replace;
	char source[GUEST_VFS_PATH_MAX];
	char destination[GUEST_VFS_PATH_MAX];
} guest_vfs_transaction_t;

static int guest_vfs_require_mutation(const guest_vfs_t *vfs)
{
	if (vfs && !vfs->transaction_blocked)
		return 0;
	errno = EIO;
	return -1;
}

static int copy_text(char *destination, size_t capacity, const char *source)
{
	if (!source)
		source = "";
	size_t length = strlen(source);
	if (length >= capacity)
		return -1;
	memcpy(destination, source, length + 1);
	return 0;
}

static int private_record_for_relative(
	const char *tree, const char *prefix, const char *relative,
	char *record, size_t capacity)
{
	if (!tree || !prefix || !relative || !relative[0] || !record || !capacity) {
		errno = EINVAL;
		return -1;
	}
	const char *name = strrchr(relative, '/');
	size_t parent_length = name ? (size_t)(name - relative) : 0u;
	name = name ? name + 1 : relative;
	int written = parent_length
		? snprintf(record, capacity, "%s/%.*s/%s%s", tree,
		           (int)parent_length, relative, prefix, name)
		: snprintf(record, capacity, "%s/%s%s", tree, prefix, name);
	if (written < 0 || written >= (int)capacity) {
		errno = ENAMETOOLONG;
		return -1;
	}
	return 0;
}

static int private_record_for_guest(
	const char *tree, const char *prefix, const char *guest,
	char *record, size_t capacity)
{
	char relative[GUEST_VFS_PATH_MAX];
	if (guest_vfs_mutable_state_relative(
	        guest, relative, sizeof(relative)) != 0) {
		errno = EROFS;
		return -1;
	}
	return private_record_for_relative(
		tree, prefix, relative, record, capacity);
}

static int ensure_host_parent_directories(
	const kiki_host_fs_root_t *root, const char *relative)
{
	if (!root || !root->initialized || !relative || !relative[0]) {
		errno = EINVAL;
		return -1;
	}
	char path[GUEST_VFS_PATH_MAX];
	if (copy_text(path, sizeof(path), relative) != 0) {
		errno = ENAMETOOLONG;
		return -1;
	}
	char *last = strrchr(path, '/');
	if (!last)
		return 0;
	*last = '\0';
	for (char *cursor = path;; cursor++) {
		if (*cursor && *cursor != '/')
			continue;
		char saved = *cursor;
		*cursor = '\0';
		if (path[0] && kiki_host_fs_mkdir(root, path, 0775u) != 0) {
			if (errno != EEXIST) {
				*cursor = saved;
				return -1;
			}
			kiki_host_fs_metadata_t metadata;
			if (kiki_host_fs_metadata(root, path, 0, &metadata) != 0 ||
			    !metadata.is_directory) {
				*cursor = saved;
				errno = ENOTDIR;
				return -1;
			}
		}
		if (!saved)
			break;
		*cursor = '/';
	}
	return 0;
}

static int private_record_exists(
	const guest_vfs_t *vfs, const char *record)
{
	if (!vfs || !vfs->state_fs.initialized || !record)
		return 0;
	kiki_host_fs_metadata_t metadata;
	if (kiki_host_fs_metadata(
	        &vfs->state_fs, record, 0, &metadata) == 0)
		return metadata.is_directory ? 0 : 1;
	return errno == ENOENT ? 0 : -1;
}

static int copy_up_marker_path(
	const char *guest, char *marker, size_t capacity)
{
	return private_record_for_guest(
		GUEST_VFS_COPYUP_ROOT, GUEST_VFS_COPYUP_PREFIX,
		guest, marker, capacity);
}

static int copy_up_marker_exists(
	const guest_vfs_t *vfs, const char *guest)
{
	char marker[GUEST_VFS_PATH_MAX];
	if (copy_up_marker_path(guest, marker, sizeof(marker)) != 0)
		return -1;
	return private_record_exists(vfs, marker);
}

static int create_copy_up_marker(guest_vfs_t *vfs, const char *guest)
{
	char marker[GUEST_VFS_PATH_MAX];
	if (copy_up_marker_path(guest, marker, sizeof(marker)) != 0 ||
	    ensure_host_parent_directories(&vfs->state_fs, marker) != 0)
		return -1;
	FILE *file = kiki_host_fs_open(&vfs->state_fs, marker, 0, "w+bx");
	if (!file)
		return errno == EEXIST ? 0 : -1;
	size_t length = strlen(guest);
	int failed = fwrite(guest, 1, length, file) != length;
	if (fclose(file) != 0)
		failed = 1;
	if (!failed)
		return 0;
	(void)kiki_host_fs_unlink(&vfs->state_fs, marker);
	errno = EIO;
	return -1;
}

static int remove_copy_up_marker(guest_vfs_t *vfs, const char *guest)
{
	char marker[GUEST_VFS_PATH_MAX];
	if (copy_up_marker_path(guest, marker, sizeof(marker)) != 0)
		return -1;
	int exists = private_record_exists(vfs, marker);
	if (exists <= 0)
		return exists;
	return kiki_host_fs_unlink(&vfs->state_fs, marker);
}

static int whiteout_for_relative(
	const guest_vfs_t *vfs, const char *relative)
{
	char marker[GUEST_VFS_PATH_MAX];
	if (private_record_for_relative(
	        GUEST_VFS_WHITEOUT_ROOT, GUEST_VFS_WHITEOUT_PREFIX,
	        relative, marker, sizeof(marker)) != 0)
		return -1;
	return private_record_exists(vfs, marker);
}

static int path_is_whiteouted(
	const guest_vfs_t *vfs, const char *guest)
{
	char relative[GUEST_VFS_PATH_MAX];
	if (!vfs || !vfs->state_fs.initialized ||
	    guest_vfs_mutable_state_relative(
	        guest, relative, sizeof(relative)) != 0)
		return 0;
	char prefix[GUEST_VFS_PATH_MAX];
	size_t length = 0;
	const char *cursor = relative;
	while (*cursor) {
		const char *end = strchr(cursor, '/');
		size_t component_length = end
			? (size_t)(end - cursor) : strlen(cursor);
		if (length && length + 1u >= sizeof(prefix)) {
			errno = ENAMETOOLONG;
			return -1;
		}
		if (length)
			prefix[length++] = '/';
		if (component_length >= sizeof(prefix) - length) {
			errno = ENAMETOOLONG;
			return -1;
		}
		memcpy(prefix + length, cursor, component_length);
		length += component_length;
		prefix[length] = '\0';
		int whiteouted = whiteout_for_relative(vfs, prefix);
		if (whiteouted != 0)
			return whiteouted;
		if (!end)
			break;
		cursor = end + 1;
	}
	return 0;
}

static int proven_link_target(
	const guest_vfs_t *vfs, const char *guest,
	char *target, size_t capacity, size_t *length)
{
	if (!vfs || !guest || !target || !capacity) {
		errno = EINVAL;
		return -1;
	}
	/* Link records live in the state overlay, so a kernel configured
	 * without a state root cannot hold any proven link — that is "not a
	 * link", not an error: failing here poisons every path resolution
	 * (arm32_linux_checkpoint pins the no-state-root configuration). */
	if (!vfs->state_fs.initialized)
		return 0;
	char relative[GUEST_VFS_PATH_MAX];
	char record[GUEST_VFS_PATH_MAX];
	if (guest_vfs_mutable_state_relative(
	        guest, relative, sizeof(relative)) != 0 ||
	    private_record_for_relative(
	        GUEST_VFS_LINK_ROOT, GUEST_VFS_LINK_PREFIX,
	        relative, record, sizeof(record)) != 0)
		return 0;
	kiki_host_fs_metadata_t backing;
	if (kiki_host_fs_lstat(&vfs->state_fs, relative, &backing) != 0)
		return errno == ENOENT ? 0 : -1;
	if (backing.is_directory || (backing.mode & 0170000u) != 0100000u)
		return 0;
	kiki_host_fs_metadata_t metadata;
	if (kiki_host_fs_metadata(
	        &vfs->state_fs, record, 0, &metadata) != 0)
		return errno == ENOENT ? 0 : -1;
	if (metadata.is_directory || metadata.size == 0 || metadata.size >= capacity) {
		errno = metadata.size >= capacity ? ENAMETOOLONG : EINVAL;
		return -1;
	}
	FILE *file = kiki_host_fs_open(&vfs->state_fs, record, 0, "rb");
	if (!file)
		return -1;
	size_t count = fread(target, 1, (size_t)metadata.size, file);
	int read_error = ferror(file);
	int close_error = fclose(file);
	if (read_error || count != metadata.size || close_error != 0) {
		errno = EIO;
		return -1;
	}
	target[count] = '\0';
	if (length)
		*length = count;
	return 1;
}

int guest_vfs_normalize_path(const guest_vfs_t *vfs, const char *input,
	char *output, size_t capacity)
{
	char joined[GUEST_VFS_PATH_MAX];
	if (!input || !input[0])
		return -1;
	if (input[0] == '/') {
		if (copy_text(joined, sizeof(joined), input) != 0)
			return -1;
	} else {
		int written = snprintf(joined, sizeof(joined), "%s%s%s", vfs->cwd,
		                       strcmp(vfs->cwd, "/") == 0 ? "" : "/", input);
		if (written < 0 || written >= (int)sizeof(joined))
			return -1;
	}

	size_t out = 0;
	if (capacity < 2)
		return -1;
	output[out++] = '/';
	const char *cursor = joined;
	while (*cursor) {
		while (*cursor == '/') cursor++;
		if (!*cursor) break;
		const char *end = cursor;
		while (*end && *end != '/') end++;
		size_t length = (size_t)(end - cursor);
		if (length == 1 && cursor[0] == '.') {
			cursor = end;
			continue;
		}
		if (length == 2 && cursor[0] == '.' && cursor[1] == '.') {
			if (out > 1) {
				out--;
				while (out > 1 && output[out - 1] != '/') out--;
				/* Also drop the separator that preceded the removed
				 * component, so ".." never leaves a trailing slash
				 * ("/a/b/.." -> "/a") -- a trailing-slash path fails the
				 * host directory stat and broke the scene-cache tree walk
				 * during attract preload. Root "/" is preserved. */
				if (out > 1 && output[out - 1] == '/') out--;
			}
			cursor = end;
			continue;
		}
		if (out > 1 && output[out - 1] != '/') {
			if (out + 1 >= capacity) return -1;
			output[out++] = '/';
		}
		if (out + length >= capacity)
			return -1;
		memcpy(output + out, cursor, length);
		out += length;
		cursor = end;
	}
	output[out] = '\0';
	guest_vfs_alias_rewrite(vfs, output, capacity);
	return 0;
}

int guest_vfs_set_readonly_mount(
	guest_vfs_t *vfs, const char *target, const char *source)
{
	if (!vfs || !target || !source || target[0] != '/' || source[0] != '/' ||
	    strcmp(target, "/") == 0 || strcmp(target, source) == 0 ||
	    vfs->readonly_mount_target[0] || vfs->readonly_mount_source[0]) {
		errno = EINVAL;
		return -1;
	}
	char normalized_target[GUEST_VFS_PATH_MAX];
	char normalized_source[GUEST_VFS_PATH_MAX];
	char mutable_relative[GUEST_VFS_PATH_MAX];
	if (guest_vfs_normalize_path(
	        vfs, target, normalized_target, sizeof(normalized_target)) != 0 ||
	    guest_vfs_normalize_path(
	        vfs, source, normalized_source, sizeof(normalized_source)) != 0 ||
	    strcmp(normalized_target, target) != 0 ||
	    strcmp(normalized_source, source) != 0 ||
	    guest_vfs_mutable_state_relative(
	        target, mutable_relative, sizeof(mutable_relative)) == 0 ||
	    guest_vfs_mutable_state_relative(
	        source, mutable_relative, sizeof(mutable_relative)) == 0 ||
	    copy_text(
	        vfs->readonly_mount_target,
	        sizeof(vfs->readonly_mount_target), target) != 0 ||
	    copy_text(
	        vfs->readonly_mount_source,
	        sizeof(vfs->readonly_mount_source), source) != 0) {
		vfs->readonly_mount_target[0] = '\0';
		vfs->readonly_mount_source[0] = '\0';
		errno = EINVAL;
		return -1;
	}
	return 0;
}

int guest_vfs_join_host_path(const char *root, const char *guest,
	char *output, size_t capacity)
{
	size_t root_length = strlen(root);
	int separator = root_length && root[root_length - 1] != '/' &&
	                root[root_length - 1] != '\\';
	const char *relative = guest[0] == '/' ? guest + 1 : guest;
	int written = snprintf(output, capacity, "%s%s%s", root,
	                       separator ? "/" : "", relative);
	return written >= 0 && written < (int)capacity ? 0 : -1;
}

int guest_vfs_path_has_prefix_component(const char *path, const char *prefix)
{
	size_t length = strlen(prefix);
	return strncmp(path, prefix, length) == 0 &&
	       (path[length] == '\0' || path[length] == '/');
}

static int guest_vfs_readonly_mount_path(
	const guest_vfs_t *vfs, const char *guest, char *mounted,
	size_t capacity)
{
	if (!vfs->readonly_mount_target[0] ||
	    !guest_vfs_path_has_prefix_component(
	        guest, vfs->readonly_mount_target))
		return copy_text(mounted, capacity, guest);
	size_t target_length = strlen(vfs->readonly_mount_target);
	int written = snprintf(
		mounted, capacity, "%s%s",
		vfs->readonly_mount_source, guest + target_length);
	if (written < 0 || written >= (int)capacity) {
		errno = ENAMETOOLONG;
		return -1;
	}
	return 0;
}

const guest_vfs_alias_t *guest_vfs_alias_exact(
	const guest_vfs_t *vfs, const char *guest)
{
	for (size_t index = 0; index < vfs->alias_count; index++)
		if (strcmp(vfs->aliases[index].guest, guest) == 0)
			return &vfs->aliases[index];
	return NULL;
}

/* Rewrite strict-prefix uses of a link stub (".../link/<child>") to the link
 * target, component-boundary safe. The exact stub path itself is left alone so
 * lstat/readlink can still present it as a symlink. Chained stubs are bounded
 * by the alias count. */
static void guest_vfs_alias_rewrite(
	const guest_vfs_t *vfs, char *path, size_t capacity)
{
	for (size_t pass = 0; pass < GUEST_VFS_ALIAS_MAX && vfs->alias_count; pass++) {
		int rewrote = 0;
		for (size_t index = 0; index < vfs->alias_count; index++) {
			const guest_vfs_alias_t *alias = &vfs->aliases[index];
			size_t source_length = strlen(alias->guest);
			if (strncmp(path, alias->guest, source_length) != 0 ||
			    path[source_length] != '/')
				continue;
			char joined[GUEST_VFS_PATH_MAX];
			int written = snprintf(joined, sizeof(joined), "%s%s",
			                       alias->target, path + source_length);
			if (written < 0 || written >= (int)sizeof(joined) ||
			    (size_t)written >= capacity)
				continue;
			memcpy(path, joined, (size_t)written + 1);
			rewrote = 1;
			break;
		}
		if (!rewrote)
			break;
	}
}

int guest_vfs_is_nv_regular_path(const char *guest)
{
	static const char prefix[] = "/data/nv/";
	if (!guest || strncmp(guest, prefix, sizeof(prefix) - 1u) != 0)
		return 0;
	const char *game = guest + sizeof(prefix) - 1u;
	const char *separator = strchr(game, '/');
	return game[0] && separator && separator != game && separator[1];
}

int guest_vfs_mutable_state_relative(
	const char *guest, char *relative, size_t capacity)
{
	const char *mapped = NULL;
	char remapped[GUEST_VFS_PATH_MAX];
	if (guest_vfs_path_has_prefix_component(guest, "/dump")) {
		int written = snprintf(
			remapped, sizeof(remapped), "/connectivity/dump%s",
			guest + strlen("/dump"));
		if (written < 0 || written >= (int)sizeof(remapped))
			return -1;
		mapped = remapped;
	} else if (guest_vfs_path_has_prefix_component(guest, "/connectivity") ||
	           guest_vfs_path_has_prefix_component(guest, "/data") ||
	           guest_vfs_path_has_prefix_component(guest, "/dev/shm") ||
	           guest_vfs_path_has_prefix_component(guest, "/games") ||
	           guest_vfs_path_has_prefix_component(guest, "/media") ||
	           guest_vfs_path_has_prefix_component(guest, "/tmp") ||
	           guest_vfs_path_has_prefix_component(guest, "/var/run") ||
	           guest_vfs_path_has_prefix_component(guest, "/var/tmp")) {
		mapped = guest;
	} else {
		return -1;
	}
	return copy_text(relative, capacity, mapped[0] == '/' ? mapped + 1 : mapped);
}

int guest_vfs_mutable_state_path(
	const guest_vfs_t *vfs, const char *guest, char *host, size_t capacity)
{
	if (!vfs->state_fs.initialized)
		return -1;
	char relative[GUEST_VFS_PATH_MAX];
	if (guest_vfs_mutable_state_relative(guest, relative, sizeof(relative)) != 0)
		return -1;
	return guest_vfs_join_host_path(vfs->state_root, relative, host, capacity);
}

int guest_vfs_is_whiteouted(const guest_vfs_t *vfs, const char *guest)
{
	return path_is_whiteouted(vfs, guest);
}

int guest_vfs_set_whiteout(guest_vfs_t *vfs, const char *guest)
{
	if (!vfs || !vfs->state_fs.initialized || !guest) {
		errno = EINVAL;
		return -1;
	}
	if (guest_vfs_require_mutation(vfs) != 0)
		return -1;
	char marker[GUEST_VFS_PATH_MAX];
	if (private_record_for_guest(
	        GUEST_VFS_WHITEOUT_ROOT, GUEST_VFS_WHITEOUT_PREFIX,
	        guest, marker, sizeof(marker)) != 0 ||
	    ensure_host_parent_directories(&vfs->state_fs, marker) != 0)
		return -1;
	FILE *file = kiki_host_fs_open(&vfs->state_fs, marker, 0, "w+bx");
	if (!file)
		return errno == EEXIST ? 0 : -1;
	size_t length = strlen(guest);
	int result = fwrite(guest, 1, length, file) == length && fclose(file) == 0
		? 0 : -1;
	if (result != 0) {
		(void)kiki_host_fs_unlink(&vfs->state_fs, marker);
		errno = EIO;
	}
	return result;
}

int guest_vfs_clear_whiteout(guest_vfs_t *vfs, const char *guest)
{
	if (!vfs || !vfs->state_fs.initialized || !guest) {
		errno = EINVAL;
		return -1;
	}
	if (guest_vfs_require_mutation(vfs) != 0)
		return -1;
	char marker[GUEST_VFS_PATH_MAX];
	if (private_record_for_guest(
	        GUEST_VFS_WHITEOUT_ROOT, GUEST_VFS_WHITEOUT_PREFIX,
	        guest, marker, sizeof(marker)) != 0)
		return -1;
	int exists = private_record_exists(vfs, marker);
	if (exists <= 0)
		return exists;
	return kiki_host_fs_unlink(&vfs->state_fs, marker);
}

int guest_vfs_reserve_whiteout(
	guest_vfs_t *vfs, const char *guest, int *created)
{
	if (!created) {
		errno = EINVAL;
		return -1;
	}
	*created = 0;
	int hidden = guest_vfs_is_whiteouted(vfs, guest);
	if (hidden < 0)
		return -1;
	if (hidden > 0)
		return 0;
	if (guest_vfs_set_whiteout(vfs, guest) != 0)
		return -1;
	*created = 1;
	return 0;
}

int guest_vfs_cancel_reserved_whiteout(
	guest_vfs_t *vfs, const char *guest, int created)
{
	return created ? guest_vfs_clear_whiteout(vfs, guest) : 0;
}

int guest_vfs_ensure_mutable_parents(guest_vfs_t *vfs, const char *guest)
{
	if (!vfs || !vfs->state_fs.initialized || !guest) {
		errno = EINVAL;
		return -1;
	}
	if (guest_vfs_require_mutation(vfs) != 0)
		return -1;
	char relative[GUEST_VFS_PATH_MAX];
	if (guest_vfs_mutable_state_relative(
	        guest, relative, sizeof(relative)) != 0) {
		errno = EROFS;
		return -1;
	}
	char path[GUEST_VFS_PATH_MAX];
	if (copy_text(path, sizeof(path), relative) != 0) {
		errno = ENAMETOOLONG;
		return -1;
	}
	char *last = strrchr(path, '/');
	if (!last)
		return 0;
	*last = '\0';
	for (char *cursor = path;; cursor++) {
		if (*cursor && *cursor != '/')
			continue;
		char saved = *cursor;
		*cursor = '\0';
		if (path[0]) {
			kiki_host_fs_metadata_t metadata;
			if (kiki_host_fs_metadata(
			        &vfs->state_fs, path, 0, &metadata) == 0) {
				if (!metadata.is_directory) {
					*cursor = saved;
					errno = ENOTDIR;
					return -1;
				}
			} else if (errno != ENOENT ||
			           kiki_host_fs_mkdir(
				           &vfs->state_fs, path, 0775u) != 0) {
				*cursor = saved;
				return -1;
			}
			char parent_guest[GUEST_VFS_PATH_MAX];
			int written = snprintf(
				parent_guest, sizeof(parent_guest), "/%s", path);
			if (written < 0 || written >= (int)sizeof(parent_guest)) {
				*cursor = saved;
				errno = ENAMETOOLONG;
				return -1;
			}
			(void)guest_vfs_clear_whiteout(vfs, parent_guest);
		}
		if (!saved)
			break;
		*cursor = '/';
	}
	return 0;
}

int guest_vfs_remove_link_metadata(guest_vfs_t *vfs, const char *guest)
{
	if (!vfs || !guest) {
		errno = EINVAL;
		return -1;
	}
	if (guest_vfs_require_mutation(vfs) != 0)
		return -1;
	char record[GUEST_VFS_PATH_MAX];
	if (private_record_for_guest(
	        GUEST_VFS_LINK_ROOT, GUEST_VFS_LINK_PREFIX,
	        guest, record, sizeof(record)) != 0)
		return -1;
	int exists = private_record_exists(vfs, record);
	if (exists <= 0)
		return exists;
	return kiki_host_fs_unlink(&vfs->state_fs, record);
}

static int write_link_metadata(
	guest_vfs_t *vfs, const char *guest, const char *target,
	size_t target_length)
{
	char record[GUEST_VFS_PATH_MAX];
	char temporary[GUEST_VFS_PATH_MAX];
	if (!vfs || !guest || !target || !target_length ||
	    target_length >= GUEST_VFS_PATH_MAX ||
	    private_record_for_guest(
	        GUEST_VFS_LINK_ROOT, GUEST_VFS_LINK_PREFIX,
	        guest, record, sizeof(record)) != 0 ||
	    guest_vfs_require_mutation(vfs) != 0)
		return -1;
	int written = snprintf(
		temporary, sizeof(temporary), "%s.tmp", record);
	if (written < 0 || written >= (int)sizeof(temporary)) {
		errno = ENAMETOOLONG;
		return -1;
	}
	if (ensure_host_parent_directories(&vfs->state_fs, record) != 0 ||
	    (kiki_host_fs_unlink(&vfs->state_fs, temporary) != 0 &&
	     errno != ENOENT))
		return -1;
	FILE *metadata = kiki_host_fs_open(
		&vfs->state_fs, temporary, 0, "w+bx");
	if (!metadata)
		return -1;
	int failed = fwrite(
		target, 1, target_length, metadata) != target_length;
	if (fclose(metadata) != 0)
		failed = 1;
	if (!failed && kiki_host_fs_rename(
	        &vfs->state_fs, temporary, record, 1) == 0)
		return 0;
	int saved = failed ? EIO : errno;
	(void)kiki_host_fs_unlink(&vfs->state_fs, temporary);
	errno = saved;
	return -1;
}

int guest_vfs_copy_link_metadata(
	guest_vfs_t *vfs, const char *source, const char *destination)
{
	if (!vfs || !source || !destination) {
		errno = EINVAL;
		return -1;
	}
	if (guest_vfs_require_mutation(vfs) != 0)
		return -1;
	char target[GUEST_VFS_PATH_MAX];
	size_t target_length = 0;
	int source_is_link = proven_link_target(
		vfs, source, target, sizeof(target), &target_length);
	if (source_is_link < 0)
		return -1;
	if (!source_is_link)
		return guest_vfs_remove_link_metadata(vfs, destination);
	return write_link_metadata(
		vfs, destination, target, target_length);
}

int guest_vfs_move_link_metadata(
	guest_vfs_t *vfs, const char *source, const char *destination)
{
	if (!vfs || !source || !destination) {
		errno = EINVAL;
		return -1;
	}
	if (guest_vfs_require_mutation(vfs) != 0)
		return -1;
	char source_record[GUEST_VFS_PATH_MAX];
	char destination_record[GUEST_VFS_PATH_MAX];
	if (private_record_for_guest(
	        GUEST_VFS_LINK_ROOT, GUEST_VFS_LINK_PREFIX,
	        source, source_record, sizeof(source_record)) != 0 ||
	    private_record_for_guest(
	        GUEST_VFS_LINK_ROOT, GUEST_VFS_LINK_PREFIX,
	        destination, destination_record,
	        sizeof(destination_record)) != 0)
		return -1;
	int source_exists = private_record_exists(vfs, source_record);
	if (source_exists < 0)
		return -1;
	int destination_exists = private_record_exists(vfs, destination_record);
	if (destination_exists < 0)
		return -1;
	if (destination_exists &&
	    kiki_host_fs_unlink(&vfs->state_fs, destination_record) != 0)
		return -1;
	if (!source_exists)
		return 0;
	if (ensure_host_parent_directories(
	        &vfs->state_fs, destination_record) != 0)
		return -1;
	return kiki_host_fs_rename(
		&vfs->state_fs, source_record, destination_record, 0);
}

int guest_vfs_create_symlink(
	guest_vfs_t *vfs, const char *target, const char *guest)
{
	if (!vfs || !target || !target[0] || !guest) {
		errno = EINVAL;
		return -1;
	}
	if (vfs->transaction_blocked) {
		errno = EIO;
		return -1;
	}
	char relative[GUEST_VFS_PATH_MAX];
	char record[GUEST_VFS_PATH_MAX];
	if (guest_vfs_mutable_state_relative(
	        guest, relative, sizeof(relative)) != 0 ||
	    private_record_for_relative(
	        GUEST_VFS_LINK_ROOT, GUEST_VFS_LINK_PREFIX,
	        relative, record, sizeof(record)) != 0) {
		errno = EROFS;
		return -1;
	}
	if (guest_vfs_ensure_mutable_parents(vfs, guest) != 0)
		return -1;
	kiki_host_fs_metadata_t existing;
	if (kiki_host_fs_lstat(&vfs->state_fs, relative, &existing) == 0) {
		errno = EEXIST;
		return -1;
	}
	if (errno != ENOENT)
		return -1;
	size_t length = strlen(target);
	if (write_link_metadata(vfs, guest, target, length) != 0)
		return -1;
	if (guest_vfs_remember_mutable_mode(vfs, guest, 0120777u) != 0) {
		int saved = errno;
		(void)kiki_host_fs_unlink(&vfs->state_fs, record);
		errno = saved;
		return -1;
	}
	FILE *backing = kiki_host_fs_open(
		&vfs->state_fs, relative, 0, "w+bx");
	if (!backing || fclose(backing) != 0) {
		int saved = errno;
		(void)guest_vfs_forget_mutable_mode(vfs, guest);
		(void)kiki_host_fs_unlink(&vfs->state_fs, record);
		(void)kiki_host_fs_unlink(&vfs->state_fs, relative);
		errno = saved ? saved : EIO;
		return -1;
	}
	(void)guest_vfs_clear_whiteout(vfs, guest);
	return 0;
}

static int follow_proven_links(
	const guest_vfs_t *vfs, const char *guest, int follow_final,
	char *resolved, size_t capacity)
{
	if (!vfs || !guest || !resolved || !capacity || guest[0] != '/') {
		errno = EINVAL;
		return -1;
	}
	if (copy_text(resolved, capacity, guest) != 0) {
		errno = ENAMETOOLONG;
		return -1;
	}
	for (unsigned pass = 0; pass < 40u; pass++) {
		int rewrote = 0;
		const char *component = resolved + 1;
		while (*component) {
			const char *separator = strchr(component, '/');
			size_t prefix_length = separator
				? (size_t)(separator - resolved) : strlen(resolved);
			int final = separator == NULL;
			if (!final || follow_final) {
				char prefix[GUEST_VFS_PATH_MAX];
				if (prefix_length >= sizeof(prefix)) {
					errno = ENAMETOOLONG;
					return -1;
				}
				memcpy(prefix, resolved, prefix_length);
				prefix[prefix_length] = '\0';
				char target[GUEST_VFS_PATH_MAX];
				int link = proven_link_target(
					vfs, prefix, target, sizeof(target), NULL);
				if (link < 0)
					return -1;
				if (link > 0) {
					char joined[GUEST_VFS_PATH_MAX];
					if (target[0] == '/') {
						int written = snprintf(
							joined, sizeof(joined), "%s%s",
							target, separator ? separator : "");
						if (written < 0 || written >= (int)sizeof(joined)) {
							errno = ENAMETOOLONG;
							return -1;
						}
					} else {
						char parent[GUEST_VFS_PATH_MAX];
						if (copy_text(parent, sizeof(parent), prefix) != 0) {
							errno = ENAMETOOLONG;
							return -1;
						}
						char *slash = strrchr(parent, '/');
						if (!slash || slash == parent)
							parent[1] = '\0';
						else
							*slash = '\0';
						int written = snprintf(
							joined, sizeof(joined), "%s%s%s%s",
							parent, strcmp(parent, "/") == 0 ? "" : "/",
							target, separator ? separator : "");
						if (written < 0 || written >= (int)sizeof(joined)) {
							errno = ENAMETOOLONG;
							return -1;
						}
					}
					char normalized[GUEST_VFS_PATH_MAX];
					if (guest_vfs_normalize_path(
					        vfs, joined, normalized,
					        sizeof(normalized)) != 0 ||
					    copy_text(resolved, capacity, normalized) != 0) {
						errno = ENAMETOOLONG;
						return -1;
					}
					rewrote = 1;
					break;
				}
			}
			if (!separator)
				break;
			component = separator + 1;
		}
		if (!rewrote)
			return 0;
	}
	errno = ELOOP;
	return -1;
}

int guest_vfs_follow_path(
	const guest_vfs_t *vfs, const char *guest, int follow_final,
	char *resolved, size_t capacity)
{
	return follow_proven_links(
		vfs, guest, follow_final, resolved, capacity);
}

static void guest_vfs_copy_metadata(
	guest_vfs_metadata_t *destination,
	const kiki_host_fs_metadata_t *source)
{
	destination->size = source->size;
	destination->identity = source->identity;
	destination->link_count = source->link_count;
	destination->blocks = source->blocks;
	destination->block_size = source->block_size;
	destination->mode = source->mode;
	destination->is_directory = source->is_directory;
	destination->access_seconds = source->access_seconds;
	destination->access_nanoseconds = source->access_nanoseconds;
	destination->modification_seconds = source->modification_seconds;
	destination->modification_nanoseconds = source->modification_nanoseconds;
	destination->change_seconds = source->change_seconds;
	destination->change_nanoseconds = source->change_nanoseconds;
	destination->birth_seconds = source->birth_seconds;
	destination->birth_nanoseconds = source->birth_nanoseconds;
	destination->has_timestamps = source->has_timestamps;
	destination->has_birth_time = source->has_birth_time;
}

int guest_vfs_rooted_metadata(
	const kiki_host_fs_root_t *root, const char *relative, int follow_links,
	guest_vfs_metadata_t *metadata)
{
	kiki_host_fs_metadata_t value;
	if (!root || !root->initialized ||
	    kiki_host_fs_metadata(root, relative, follow_links, &value) != 0)
		return -1;
	guest_vfs_copy_metadata(metadata, &value);
	return 0;
}

static int guest_vfs_rooted_lstat(
	const kiki_host_fs_root_t *root, const char *relative,
	guest_vfs_metadata_t *metadata)
{
	kiki_host_fs_metadata_t value;
	if (!root || !root->initialized ||
	    kiki_host_fs_lstat(root, relative, &value) != 0)
		return -1;
	guest_vfs_copy_metadata(metadata, &value);
	return 0;
}

static int mode_record_path(
	const char *guest, char *record, size_t capacity)
{
	return private_record_for_guest(
		GUEST_VFS_MODE_ROOT, GUEST_VFS_MODE_PREFIX,
		guest, record, capacity);
}

static int read_mode_record(
	const guest_vfs_t *vfs, const char *guest, uint32_t *mode)
{
	char record[GUEST_VFS_PATH_MAX];
	if (!vfs || !guest || !mode ||
	    mode_record_path(guest, record, sizeof(record)) != 0) {
		errno = EINVAL;
		return -1;
	}
	int exists = private_record_exists(vfs, record);
	if (exists <= 0)
		return exists;
	FILE *file = kiki_host_fs_open(&vfs->state_fs, record, 0, "rb");
	if (!file)
		return -1;
	char text[10];
	size_t count = fread(text, 1, sizeof(text), file);
	int failed = ferror(file) != 0;
	if (fclose(file) != 0)
		failed = 1;
	if (failed || count != 9u || text[8] != '\n') {
		errno = EIO;
		return -1;
	}
	text[8] = '\0';
	char *end = NULL;
	errno = 0;
	unsigned long value = strtoul(text, &end, 16);
	if (errno || end != text + 8 || value > UINT32_MAX) {
		errno = EIO;
		return -1;
	}
	*mode = (uint32_t)value;
	return 1;
}

static int write_mode_record(
	guest_vfs_t *vfs, const char *guest, uint32_t mode)
{
	char record[GUEST_VFS_PATH_MAX];
	char temporary[GUEST_VFS_PATH_MAX];
	if (!vfs || !guest || !vfs->state_fs.initialized ||
	    mode_record_path(guest, record, sizeof(record)) != 0)
		return -1;
	if (guest_vfs_require_mutation(vfs) != 0)
		return -1;
	if (ensure_host_parent_directories(&vfs->state_fs, record) != 0)
		return -1;
	int written = snprintf(
		temporary, sizeof(temporary), "%s.tmp", record);
	if (written < 0 || written >= (int)sizeof(temporary)) {
		errno = ENAMETOOLONG;
		return -1;
	}
	if (kiki_host_fs_unlink(&vfs->state_fs, temporary) != 0 &&
	    errno != ENOENT)
		return -1;
	FILE *file = kiki_host_fs_open(
		&vfs->state_fs, temporary, 0, "w+bx");
	if (!file)
		return -1;
	char payload[10];
	written = snprintf(payload, sizeof(payload), "%08x\n", mode);
	int failed = written != 9 ||
		fwrite(payload, 1, 9u, file) != 9u;
	if (fclose(file) != 0)
		failed = 1;
	if (!failed && kiki_host_fs_rename(
	        &vfs->state_fs, temporary, record, 1) == 0)
		return 0;
	int saved = failed ? EIO : errno;
	(void)kiki_host_fs_unlink(&vfs->state_fs, temporary);
	errno = saved;
	return -1;
}

static int remove_mode_record(guest_vfs_t *vfs, const char *guest)
{
	char record[GUEST_VFS_PATH_MAX];
	if (!vfs || !guest ||
	    mode_record_path(guest, record, sizeof(record)) != 0) {
		errno = EINVAL;
		return -1;
	}
	if (guest_vfs_require_mutation(vfs) != 0)
		return -1;
	int exists = private_record_exists(vfs, record);
	if (exists <= 0)
		return exists;
	return kiki_host_fs_unlink(&vfs->state_fs, record);
}

static uint32_t cached_mode(
	const guest_vfs_t *vfs, const char *guest, uint32_t fallback)
{
	for (size_t index = 0; index < GUEST_VFS_MODE_MAX; index++) {
		const guest_vfs_mutable_mode_t *entry = &vfs->mutable_modes[index];
		if (entry->active && strcmp(entry->guest_path, guest) == 0)
			return entry->mode;
	}
	return fallback;
}

int guest_vfs_load_mutable_mode(
	const guest_vfs_t *vfs, const char *guest, uint32_t fallback,
	uint32_t *mode)
{
	if (!mode) {
		errno = EINVAL;
		return -1;
	}
	uint32_t persisted = 0;
	int loaded = read_mode_record(vfs, guest, &persisted);
	if (loaded > 0) {
		*mode = persisted;
		return 0;
	}
	if (loaded < 0)
		return -1;
	*mode = cached_mode(vfs, guest, fallback);
	return 0;
}

uint32_t guest_vfs_mutable_mode(
	const guest_vfs_t *vfs, const char *guest, uint32_t fallback)
{
	uint32_t mode = fallback;
	(void)guest_vfs_load_mutable_mode(vfs, guest, fallback, &mode);
	return mode;
}

int guest_vfs_can_remember_mutable_mode(
	const guest_vfs_t *vfs, const char *guest)
{
	char record[GUEST_VFS_PATH_MAX];
	return vfs && vfs->state_fs.initialized && guest &&
		mode_record_path(guest, record, sizeof(record)) == 0;
}

void guest_vfs_cache_mutable_mode(
	guest_vfs_t *vfs, const char *guest, uint32_t mode)
{
	guest_vfs_mutable_mode_t *free_entry = NULL;
	for (size_t index = 0; index < GUEST_VFS_MODE_MAX; index++) {
		guest_vfs_mutable_mode_t *entry = &vfs->mutable_modes[index];
		if (entry->active && strcmp(entry->guest_path, guest) == 0) {
			entry->mode = mode;
			return;
		}
		if (!entry->active && !free_entry)
			free_entry = entry;
	}
	if (free_entry &&
	    copy_text(free_entry->guest_path, sizeof(free_entry->guest_path), guest) == 0) {
		free_entry->mode = mode;
		free_entry->active = 1;
	}

}

int guest_vfs_remember_mutable_mode(
	guest_vfs_t *vfs, const char *guest, uint32_t mode)
{
	if (write_mode_record(vfs, guest, mode) != 0)
		return -1;
	guest_vfs_cache_mutable_mode(vfs, guest, mode);
	return 0;
}

int guest_vfs_forget_mutable_mode(guest_vfs_t *vfs, const char *guest)
{
	if (remove_mode_record(vfs, guest) != 0)
		return -1;
	for (size_t index = 0; index < GUEST_VFS_MODE_MAX; index++) {
		guest_vfs_mutable_mode_t *entry = &vfs->mutable_modes[index];
		if (entry->active && strcmp(entry->guest_path, guest) == 0)
			memset(entry, 0, sizeof(*entry));
	}
	return 0;
}

static void guest_vfs_forget_mutable_modes_under(
	guest_vfs_t *vfs, const char *guest)
{
	for (size_t index = 0; index < GUEST_VFS_MODE_MAX; index++) {
		guest_vfs_mutable_mode_t *entry = &vfs->mutable_modes[index];
		if (entry->active &&
		    guest_vfs_path_has_prefix_component(entry->guest_path, guest))
			memset(entry, 0, sizeof(*entry));
	}
}

int guest_vfs_resolve_existing(
	const guest_vfs_t *vfs, const char *guest, char *host, size_t capacity,
	guest_vfs_metadata_t *metadata, enum host_fs_origin *origin)
{
	char resolved[GUEST_VFS_PATH_MAX];
	int result = guest_vfs_resolve_overlay(
		vfs, guest, host, capacity, metadata, origin, resolved);
	if (result <= 0)
		return result;
	return guest_vfs_resolve_image(
		vfs, resolved, host, capacity, metadata, origin) ? 0 : -1;
}

int guest_vfs_resolve_overlay(
	const guest_vfs_t *vfs, const char *guest, char *host, size_t capacity,
	guest_vfs_metadata_t *metadata, enum host_fs_origin *origin,
	char resolved[GUEST_VFS_PATH_MAX])
{
	int result = guest_vfs_prepare_read(
		vfs, guest, host, capacity, metadata, origin, resolved);
	if (result == 0 && !metadata->is_directory &&
	    read_mode_record(vfs, resolved, &metadata->mode) < 0)
		return -1;
	return result;
}

int guest_vfs_prepare_read(
	const guest_vfs_t *vfs, const char *guest, char *host, size_t capacity,
	guest_vfs_metadata_t *metadata, enum host_fs_origin *origin,
	char resolved[GUEST_VFS_PATH_MAX])
{
	if (!vfs || vfs->transaction_blocked) {
		errno = EIO;
		if (origin) *origin = HOST_FS_NONE;
		return -1;
	}
	char mounted[GUEST_VFS_PATH_MAX];
	if (guest_vfs_readonly_mount_path(
	        vfs, guest, mounted, sizeof(mounted)) != 0) {
		if (origin) *origin = HOST_FS_NONE;
		return -1;
	}
	guest = mounted;
	const guest_vfs_alias_t *alias = guest_vfs_alias_exact(vfs, guest);
	if (alias)
		guest = alias->target;
	if (follow_proven_links(
	        vfs, guest, 1, resolved, GUEST_VFS_PATH_MAX) != 0) {
		if (origin) *origin = HOST_FS_NONE;
		return -1;
	}
	guest = resolved;
	char relative[GUEST_VFS_PATH_MAX];
	if (vfs->state_fs.initialized &&
	    guest_vfs_mutable_state_relative(guest, relative, sizeof(relative)) == 0 &&
	    guest_vfs_rooted_metadata(&vfs->state_fs, relative, 0, metadata) == 0) {
		(void)guest_vfs_mutable_state_path(vfs, guest, host, capacity);
		if (metadata->is_directory) {
			if (guest_vfs_load_mutable_mode(vfs, guest, metadata->mode, &metadata->mode) != 0)
				return -1;
		} else {
			metadata->mode = cached_mode(vfs, guest, metadata->mode);
		}
		if (origin) *origin = HOST_FS_STATE;
		return 0;
	}
	int whiteouted = path_is_whiteouted(vfs, guest);
	if (whiteouted != 0) {
		if (origin) *origin = HOST_FS_NONE;
		if (whiteouted > 0) errno = ENOENT;
		return -1;
	}
	return 1;
}

FILE *guest_vfs_open_state_read(
	const guest_vfs_t *vfs, const char *resolved,
	guest_vfs_metadata_t *metadata, kiki_host_fs_extent_t *extent)
{
	char relative[GUEST_VFS_PATH_MAX];
	if (metadata->is_directory ||
	    guest_vfs_mutable_state_relative(resolved, relative, sizeof(relative)) != 0 ||
	    read_mode_record(vfs, resolved, &metadata->mode) < 0)
		return NULL;
	FILE *file = kiki_host_fs_open_extent(&vfs->state_fs, relative, 0, "rb", extent);
	/* A rename while the game lock was released must not pair the new
	 * file with the old file's metadata. */
	uint64_t identity;
	if (file && (kiki_host_fs_stream_identity(file, &identity) != 0 ||
	             identity != metadata->identity)) {
		fclose(file);
		errno = EAGAIN;
		return NULL;
	}
	return file;
}

const char *guest_vfs_resolve_image(
	const guest_vfs_t *vfs, const char *guest, char *host, size_t capacity,
	guest_vfs_metadata_t *metadata, enum host_fs_origin *origin)
{
	return guest_vfs_resolve_image_read(vfs, guest, host, capacity, metadata, origin, NULL);
}

static int image_entry(const kiki_host_fs_root_t *root, const char *relative,
	guest_vfs_metadata_t *metadata, kiki_host_fs_image_read_t *read)
{
#ifdef _WIN32
	if (read) {
		int result = kiki_host_fs_try_image_read(root, relative, read);
		if (result < 0) return -1;
		if (result > 0) {
			memset(metadata, 0, sizeof(*metadata));
			return 0;
		}
	}
#else
	(void)read;
#endif
	return guest_vfs_rooted_metadata(root, relative, 1, metadata);
}

const char *guest_vfs_resolve_image_read(
	const guest_vfs_t *vfs, const char *guest, char *host, size_t capacity,
	guest_vfs_metadata_t *metadata, enum host_fs_origin *origin,
	kiki_host_fs_image_read_t *read)
{
	if (vfs->game_fs.initialized &&
	    guest_vfs_path_has_prefix_component(guest, vfs->game_guest_root)) {
		const char *game_relative = guest + strlen(vfs->game_guest_root);
		while (*game_relative == '/') game_relative++;
		if (!*game_relative) game_relative = ".";
		if (guest_vfs_join_host_path(vfs->game_root, game_relative, host, capacity) == 0 &&
		    image_entry(&vfs->game_fs, game_relative, metadata, read) == 0) {
			readonly_metadata(metadata);
			if (origin) *origin = HOST_FS_GAME;
			return game_relative;
		}
	}
	const char *sysroot_relative = guest[0] == '/' ? guest + 1 : guest;
	if (!*sysroot_relative) sysroot_relative = ".";
	if (guest_vfs_join_host_path(vfs->sysroot, sysroot_relative, host, capacity) == 0 &&
	    image_entry(&vfs->sysroot_fs, sysroot_relative, metadata, read) == 0) {
		readonly_metadata(metadata);
		if (origin) *origin = HOST_FS_SYSROOT;
		return sysroot_relative;
	}
	if (origin) *origin = HOST_FS_NONE;
	return NULL;
}

static void readonly_metadata(guest_vfs_metadata_t *metadata)
{
	if ((metadata->mode & 0170000u) == 0120000u)
		metadata->mode = 0120777u;
	else
		metadata->mode = metadata->is_directory ? 0040555u : 0100444u;
}

static int guest_vfs_resolve_nofollow_body(
	const guest_vfs_t *vfs, const char *guest, char *host, size_t capacity,
	guest_vfs_metadata_t *metadata, enum host_fs_origin *origin)
{
	char mounted[GUEST_VFS_PATH_MAX];
	if (guest_vfs_readonly_mount_path(
	        vfs, guest, mounted, sizeof(mounted)) != 0) {
		if (origin) *origin = HOST_FS_NONE;
		return -1;
	}
	guest = mounted;
	char followed[GUEST_VFS_PATH_MAX];
	if (follow_proven_links(
	        vfs, guest, 0, followed, sizeof(followed)) != 0) {
		if (origin) *origin = HOST_FS_NONE;
		return -1;
	}
	guest = followed;
	char relative[GUEST_VFS_PATH_MAX];
	if (vfs->state_fs.initialized &&
	    guest_vfs_mutable_state_relative(
		    guest, relative, sizeof(relative)) == 0 &&
	    guest_vfs_rooted_lstat(
		    &vfs->state_fs, relative, metadata) == 0) {
		char target[GUEST_VFS_PATH_MAX];
		size_t target_length = 0;
		int proven_link = proven_link_target(
			vfs, guest, target, sizeof(target), &target_length);
		if (proven_link < 0)
			return -1;
		if (proven_link > 0) {
			metadata->size = target_length;
			metadata->blocks = (target_length + 511u) / 512u;
			metadata->mode = 0120777u;
			metadata->is_directory = 0;
		} else if ((metadata->mode & 0170000u) != 0120000u) {
			if (guest_vfs_load_mutable_mode(
			        vfs, guest, metadata->mode, &metadata->mode) != 0)
				return -1;
		}
		(void)guest_vfs_mutable_state_path(vfs, guest, host, capacity);
		if (origin) *origin = HOST_FS_STATE;
		return 0;
	}
	int whiteouted = path_is_whiteouted(vfs, guest);
	if (whiteouted != 0) {
		if (origin) *origin = HOST_FS_NONE;
		if (whiteouted > 0) errno = ENOENT;
		return -1;
	}
	if (vfs->game_fs.initialized &&
	    guest_vfs_path_has_prefix_component(
		    guest, vfs->game_guest_root)) {
		const char *game_relative =
			guest + strlen(vfs->game_guest_root);
		while (*game_relative == '/') game_relative++;
		if (!*game_relative) game_relative = ".";
		if (guest_vfs_rooted_lstat(
		        &vfs->game_fs, game_relative, metadata) == 0 &&
		    guest_vfs_join_host_path(
			    vfs->game_root, game_relative,
			    host, capacity) == 0) {
			readonly_metadata(metadata);
			if (origin) *origin = HOST_FS_GAME;
			return 0;
		}
	}
	const char *sysroot_relative =
		guest[0] == '/' ? guest + 1 : guest;
	if (!*sysroot_relative) sysroot_relative = ".";
	if (guest_vfs_rooted_lstat(
	        &vfs->sysroot_fs, sysroot_relative, metadata) == 0 &&
	    guest_vfs_join_host_path(
		    vfs->sysroot, sysroot_relative, host, capacity) == 0) {
		readonly_metadata(metadata);
		if (origin) *origin = HOST_FS_SYSROOT;
		return 0;
	}
	if (origin) *origin = HOST_FS_NONE;
	return -1;
}

int guest_vfs_resolve_nofollow(
	const guest_vfs_t *vfs, const char *guest, char *host, size_t capacity,
	guest_vfs_metadata_t *metadata, enum host_fs_origin *origin)
{
	if (!vfs || vfs->transaction_blocked) {
		errno = EIO;
		if (origin) *origin = HOST_FS_NONE;
		return -1;
	}
	int resolved = guest_vfs_resolve_nofollow_body(
		vfs, guest, host, capacity, metadata, origin);
	/* A materialized-symlink stub presents as the symlink it stands in for. */
	if (resolved == 0 && guest_vfs_alias_exact(vfs, guest))
		metadata->mode = 0120777u;
	return resolved;
}

int guest_vfs_resolve_lower_nofollow(
	const guest_vfs_t *vfs, const char *guest, char *host, size_t capacity,
	guest_vfs_metadata_t *metadata, enum host_fs_origin *origin)
{
	if (!vfs || !guest || !host || !capacity || !metadata) {
		errno = EINVAL;
		return -1;
	}
	char mounted[GUEST_VFS_PATH_MAX];
	if (guest_vfs_readonly_mount_path(
	        vfs, guest, mounted, sizeof(mounted)) != 0) {
		if (origin) *origin = HOST_FS_NONE;
		return -1;
	}
	guest = mounted;
	if (vfs->game_fs.initialized &&
	    guest_vfs_path_has_prefix_component(
	        guest, vfs->game_guest_root)) {
		const char *relative = guest + strlen(vfs->game_guest_root);
		while (*relative == '/') relative++;
		if (!*relative) relative = ".";
		int found = guest_vfs_rooted_lstat(
			&vfs->game_fs, relative, metadata);
		if (found == 0) {
			if (guest_vfs_join_host_path(
			        vfs->game_root, relative, host, capacity) != 0) {
				errno = ENAMETOOLONG;
				return -1;
			}
			readonly_metadata(metadata);
			if (origin) *origin = HOST_FS_GAME;
			return 0;
		}
		if (found != 0 && errno != ENOENT)
			return -1;
	}
	const char *relative = guest[0] == '/' ? guest + 1 : guest;
	if (!*relative) relative = ".";
	int found = guest_vfs_rooted_lstat(
		&vfs->sysroot_fs, relative, metadata);
	if (found == 0) {
		if (guest_vfs_join_host_path(
		        vfs->sysroot, relative, host, capacity) != 0) {
			errno = ENAMETOOLONG;
			return -1;
		}
		readonly_metadata(metadata);
		if (origin) *origin = HOST_FS_SYSROOT;
		return 0;
	}
	if (found != 0 && errno != ENOENT)
		return -1;
	if (origin) *origin = HOST_FS_NONE;
	errno = ENOENT;
	return -1;
}

static int host_path_character_equal(char left, char right)
{
	if (left == '\\') left = '/';
	if (right == '\\') right = '/';
#if defined(_WIN32)
	if (left >= 'A' && left <= 'Z') left = (char)(left - 'A' + 'a');
	if (right >= 'A' && right <= 'Z') right = (char)(right - 'A' + 'a');
#endif
	return left == right;
}

static int host_path_prefix(
	const char *root, const char *path, size_t *prefix_length)
{
	if (!root || !root[0] || !path || !prefix_length)
		return 0;
	size_t length = strlen(root);
	while (length > 1u && (root[length - 1u] == '/' ||
	                      root[length - 1u] == '\\'))
		length--;
	for (size_t index = 0; index < length; index++)
		if (!path[index] ||
		    !host_path_character_equal(root[index], path[index]))
			return 0;
	if (path[length] && path[length] != '/' && path[length] != '\\')
		return 0;
	*prefix_length = length;
	return 1;
}

static int map_host_link_target(
	const guest_vfs_t *vfs, char *target, size_t capacity, size_t *length)
{
	struct link_root {
		const char *host;
		const char *guest;
	} roots[] = {
		{vfs->game_root, vfs->game_guest_root},
		{vfs->sysroot, "/"},
		{vfs->state_root, "/"},
	};
	for (size_t index = 0; index < sizeof(roots) / sizeof(roots[0]); index++) {
		size_t prefix_length = 0;
		if (!roots[index].guest[0] ||
		    !host_path_prefix(roots[index].host, target, &prefix_length))
			continue;
		const char *relative = target + prefix_length;
		while (*relative == '/' || *relative == '\\') relative++;
		char mapped[GUEST_VFS_PATH_MAX];
		int written = !*relative
			? snprintf(mapped, sizeof(mapped), "%s", roots[index].guest)
			: snprintf(
				mapped, sizeof(mapped), "%s%s%s",
				roots[index].guest,
				strcmp(roots[index].guest, "/") == 0 ? "" : "/",
				relative);
		if (written < 0 || written >= (int)sizeof(mapped) ||
		    (size_t)written >= capacity) {
			errno = ENAMETOOLONG;
			return -1;
		}
		for (int offset = 0; offset < written; offset++)
			if (mapped[offset] == '\\') mapped[offset] = '/';
		memcpy(target, mapped, (size_t)written + 1u);
		*length = (size_t)written;
		return 1;
	}
	return 0;
}

int guest_vfs_readlink(
	const guest_vfs_t *vfs, const char *guest,
	char *target, size_t capacity, size_t *length)
{
	const guest_vfs_alias_t *stub_alias = guest_vfs_alias_exact(vfs, guest);
	if (stub_alias) {
		size_t text_length = strlen(stub_alias->text);
		if (text_length > capacity)
			text_length = capacity;
		memcpy(target, stub_alias->text, text_length);
		if (length)
			*length = text_length;
		return 0;
	}
	char followed[GUEST_VFS_PATH_MAX];
	if (follow_proven_links(
	        vfs, guest, 0, followed, sizeof(followed)) != 0)
		return -1;
	guest = followed;
	int proven_link = proven_link_target(
		vfs, guest, target, capacity, length);
	if (proven_link != 0)
		return proven_link > 0 ? 0 : -1;
	char host[GUEST_VFS_PATH_MAX];
	char relative[GUEST_VFS_PATH_MAX];
	guest_vfs_metadata_t metadata;
	enum host_fs_origin origin = HOST_FS_NONE;
	if (guest_vfs_resolve_nofollow(
	        vfs, guest, host, sizeof(host), &metadata, &origin) != 0)
		return -1;
	if ((metadata.mode & 0170000u) != 0120000u) {
		errno = EINVAL;
		return -1;
	}
	const kiki_host_fs_root_t *root = NULL;
	int follow_links = 0;
	if (guest_vfs_resolved_root(
	        vfs, guest, origin, &root, relative, sizeof(relative),
	        &follow_links) != 0)
		return -1;
	(void)follow_links;
	if (kiki_host_fs_readlink(
	        root, relative, target, capacity, length) != 0)
		return -1;
	return map_host_link_target(vfs, target, capacity, length) < 0
		? -1 : 0;
}

int guest_vfs_resolve_readonly(
	const guest_vfs_t *vfs, const char *guest, char *host, size_t capacity,
	guest_vfs_metadata_t *metadata, enum host_fs_origin *origin)
{
	if (!vfs || vfs->transaction_blocked) {
		errno = EIO;
		if (origin) *origin = HOST_FS_NONE;
		return -1;
	}
	const guest_vfs_alias_t *alias = guest_vfs_alias_exact(vfs, guest);
	if (alias)
		guest = alias->target;
	char followed[GUEST_VFS_PATH_MAX];
	if (follow_proven_links(
	        vfs, guest, 1, followed, sizeof(followed)) != 0)
		return -1;
	guest = followed;
	guest_vfs_metadata_t link_metadata;
	enum host_fs_origin selected = HOST_FS_NONE;
	if (guest_vfs_resolve_nofollow(
	        vfs, guest, host, capacity, &link_metadata, &selected) != 0)
		return -1;
	char relative[GUEST_VFS_PATH_MAX];
	const kiki_host_fs_root_t *root = NULL;
	int default_follow = 0;
	if (guest_vfs_resolved_root(
	        vfs, guest, selected, &root, relative, sizeof(relative),
	        &default_follow) != 0)
		return -1;
	(void)default_follow;
	if (guest_vfs_rooted_metadata(
	        root, relative, 1, metadata) != 0)
		return -1;
	if (selected == HOST_FS_STATE) {
		if (guest_vfs_load_mutable_mode(
		        vfs, guest, metadata->mode, &metadata->mode) != 0)
			return -1;
	} else
		readonly_metadata(metadata);
	if (origin) *origin = selected;
	return 0;
}

int guest_vfs_resolved_root(
	const guest_vfs_t *vfs, const char *guest, enum host_fs_origin origin,
	const kiki_host_fs_root_t **root, char *relative, size_t capacity,
	int *follow_links)
{
	if (!vfs || !guest || !root || !relative || !capacity || !follow_links)
		return -1;
	char mounted[GUEST_VFS_PATH_MAX];
	if (guest_vfs_readonly_mount_path(
	        vfs, guest, mounted, sizeof(mounted)) != 0)
		return -1;
	guest = mounted;
	switch (origin) {
	case HOST_FS_STATE:
		if (!vfs->state_fs.initialized)
			return -1;
		*root = &vfs->state_fs;
		*follow_links = 0;
		return guest_vfs_mutable_state_relative(guest, relative, capacity);
	case HOST_FS_GAME: {
		if (!vfs->game_fs.initialized ||
		    !guest_vfs_path_has_prefix_component(
			    guest, vfs->game_guest_root))
			return -1;
		const char *value = guest + strlen(vfs->game_guest_root);
		while (*value == '/') value++;
		*root = &vfs->game_fs;
		*follow_links = 1;
		return copy_text(relative, capacity, *value ? value : ".");
	}
	case HOST_FS_SYSROOT:
		if (!vfs->sysroot_fs.initialized)
			return -1;
		*root = &vfs->sysroot_fs;
		*follow_links = 1;
		return copy_text(
			relative, capacity,
			guest[0] == '/' && guest[1] ? guest + 1 : ".");
	default:
		errno = ENOENT;
		return -1;
	}
}

static int existing_root(
	const guest_vfs_t *vfs, const char *guest, enum host_fs_origin origin,
	const kiki_host_fs_root_t **root, char *relative, size_t capacity,
	int *follow_links)
{
	const guest_vfs_alias_t *alias = guest_vfs_alias_exact(vfs, guest);
	if (alias)
		guest = alias->target;
	char followed[GUEST_VFS_PATH_MAX];
	if (follow_proven_links(
	        vfs, guest, 0, followed, sizeof(followed)) != 0)
		return -1;
	return guest_vfs_resolved_root(
		vfs, followed, origin, root, relative, capacity, follow_links);
}

FILE *guest_vfs_open_existing(
	const guest_vfs_t *vfs, const char *guest, enum host_fs_origin origin,
	const char *mode)
{
	char relative[GUEST_VFS_PATH_MAX];
	const kiki_host_fs_root_t *root;
	int follow_links;
	if (existing_root(vfs, guest, origin, &root, relative, sizeof(relative),
	                  &follow_links) != 0)
		return NULL;
	return kiki_host_fs_open(root, relative, follow_links, mode);
}

FILE *guest_vfs_open_existing_extent(
	const guest_vfs_t *vfs, const char *guest, enum host_fs_origin origin,
	const char *mode, kiki_host_fs_extent_t *extent)
{
	char relative[GUEST_VFS_PATH_MAX];
	const kiki_host_fs_root_t *root;
	int follow_links;
	if (existing_root(vfs, guest, origin, &root, relative, sizeof(relative),
	                  &follow_links) != 0)
		return NULL;
	return kiki_host_fs_open_extent(root, relative, follow_links, mode, extent);
}

FILE *guest_vfs_open_existing_follow(
	const guest_vfs_t *vfs, const char *guest, enum host_fs_origin origin,
	const char *mode)
{
	return guest_vfs_open_existing_follow_extent(vfs, guest, origin, mode, NULL);
}

FILE *guest_vfs_open_existing_follow_extent(
	const guest_vfs_t *vfs, const char *guest, enum host_fs_origin origin,
	const char *mode, kiki_host_fs_extent_t *extent)
{
	const guest_vfs_alias_t *alias = guest_vfs_alias_exact(vfs, guest);
	if (alias)
		guest = alias->target;
	char followed[GUEST_VFS_PATH_MAX];
	if (follow_proven_links(
	        vfs, guest, 1, followed, sizeof(followed)) != 0)
		return NULL;
	guest = followed;
	char relative[GUEST_VFS_PATH_MAX];
	const kiki_host_fs_root_t *root;
	int follow_links;
	if (guest_vfs_resolved_root(
	        vfs, guest, origin, &root, relative, sizeof(relative),
	        &follow_links) != 0)
		return NULL;
	(void)follow_links;
	return extent ? kiki_host_fs_open_extent(root, relative, 1, mode, extent)
	              : kiki_host_fs_open(root, relative, 1, mode);
}

static int remove_host_tree(
	const kiki_host_fs_root_t *root, const char *relative)
{
	kiki_host_fs_metadata_t metadata;
	if (kiki_host_fs_lstat(root, relative, &metadata) != 0)
		return errno == ENOENT ? 0 : -1;
	if (!metadata.is_directory)
		return kiki_host_fs_unlink(root, relative);

	kiki_host_fs_directory_t *directory = NULL;
	if (kiki_host_fs_directory_open(root, relative, 0, &directory) != 0)
		return -1;
	for (;;) {
		char name[GUEST_VFS_DIRECTORY_NAME_MAX];
		uint8_t type = 0;
		uint64_t identity = 0;
		int next = kiki_host_fs_directory_next(
			directory, name, sizeof(name), &type, &identity);
		(void)type;
		(void)identity;
		if (next < 0) {
			int saved = errno;
			kiki_host_fs_directory_close(directory);
			errno = saved;
			return -1;
		}
		if (next == 0)
			break;
		if (strcmp(name, ".") == 0 || strcmp(name, "..") == 0)
			continue;
		char child[GUEST_VFS_PATH_MAX];
		int written = snprintf(
			child, sizeof(child), "%s/%s", relative, name);
		if (written < 0 || written >= (int)sizeof(child)) {
			kiki_host_fs_directory_close(directory);
			errno = ENAMETOOLONG;
			return -1;
		}
		if (remove_host_tree(root, child) != 0) {
			int saved = errno;
			kiki_host_fs_directory_close(directory);
			errno = saved;
			return -1;
		}
	}
	kiki_host_fs_directory_close(directory);
	return kiki_host_fs_rmdir(root, relative);
}

typedef struct {
	char guest[GUEST_VFS_PATH_MAX];
	uint32_t previous_mode;
	int had_record;
} mutable_mode_match_t;

static int collect_mutable_mode_matches(
	const guest_vfs_t *vfs, const char *relative, uint64_t identity,
	mutable_mode_match_t **matches, size_t *count, size_t *capacity)
{
	kiki_host_fs_directory_t *directory = NULL;
	if (kiki_host_fs_directory_open(
	        &vfs->state_fs, relative, 0, &directory) != 0)
		return -1;
	for (;;) {
		char name[GUEST_VFS_DIRECTORY_NAME_MAX];
		uint8_t type = 0;
		uint64_t entry_identity = 0;
		int next = kiki_host_fs_directory_next(
			directory, name, sizeof(name), &type, &entry_identity);
		(void)type;
		(void)entry_identity;
		if (next < 0) {
			int saved = errno;
			kiki_host_fs_directory_close(directory);
			errno = saved;
			return -1;
		}
		if (next == 0)
			break;
		if (strcmp(name, ".") == 0 || strcmp(name, "..") == 0 ||
		    (strcmp(relative, ".") == 0 &&
		     strcmp(name, GUEST_VFS_PRIVATE_ROOT) == 0))
			continue;
		char child[GUEST_VFS_PATH_MAX];
		int written = strcmp(relative, ".") == 0
			? snprintf(child, sizeof(child), "%s", name)
			: snprintf(child, sizeof(child), "%s/%s", relative, name);
		if (written < 0 || written >= (int)sizeof(child)) {
			kiki_host_fs_directory_close(directory);
			errno = ENAMETOOLONG;
			return -1;
		}
		kiki_host_fs_metadata_t metadata;
		if (kiki_host_fs_lstat(
		        &vfs->state_fs, child, &metadata) != 0) {
			int saved = errno;
			kiki_host_fs_directory_close(directory);
			errno = saved;
			return -1;
		}
		if (metadata.identity == identity) {
			if (*count == *capacity) {
				size_t next_capacity = *capacity ? *capacity * 2u : 4u;
				if (next_capacity > SIZE_MAX / sizeof(**matches)) {
					kiki_host_fs_directory_close(directory);
					errno = ENOMEM;
					return -1;
				}
				mutable_mode_match_t *grown =
					(mutable_mode_match_t *)realloc(
						*matches, next_capacity * sizeof(**matches));
				if (!grown) {
					kiki_host_fs_directory_close(directory);
					errno = ENOMEM;
					return -1;
				}
				*matches = grown;
				*capacity = next_capacity;
			}
			mutable_mode_match_t *match = &(*matches)[(*count)++];
			written = snprintf(
				match->guest, sizeof(match->guest), "/%s", child);
			int loaded = written < 0 ||
				written >= (int)sizeof(match->guest)
				? -1 : read_mode_record(
					vfs, match->guest, &match->previous_mode);
			if (written < 0 || written >= (int)sizeof(match->guest) ||
			    loaded < 0) {
				int saved = written < 0 ||
					written >= (int)sizeof(match->guest)
					? ENAMETOOLONG : errno;
				kiki_host_fs_directory_close(directory);
				errno = saved;
				return -1;
			}
			match->had_record = loaded > 0;
		}
		if (metadata.is_directory && collect_mutable_mode_matches(
		        vfs, child, identity, matches, count, capacity) != 0) {
			int saved = errno;
			kiki_host_fs_directory_close(directory);
			errno = saved;
			return -1;
		}
	}
	kiki_host_fs_directory_close(directory);
	return 0;
}

int guest_vfs_remember_mutable_mode_identity(
	guest_vfs_t *vfs, uint64_t identity, uint32_t mode)
{
	if (!vfs || !vfs->state_fs.initialized || !identity) {
		errno = EINVAL;
		return -1;
	}
	mutable_mode_match_t *matches = NULL;
	size_t count = 0;
	size_t capacity = 0;
	if (collect_mutable_mode_matches(
	        vfs, ".", identity, &matches, &count, &capacity) != 0) {
		free(matches);
		return -1;
	}
	size_t updated = 0;
	for (; updated < count; updated++) {
		if (write_mode_record(
		        vfs, matches[updated].guest, mode) != 0)
			break;
	}
	if (updated != count) {
		int saved = errno;
		for (size_t index = 0; index < updated; index++) {
			if (matches[index].had_record)
				(void)write_mode_record(
					vfs, matches[index].guest,
					matches[index].previous_mode);
			else
				(void)remove_mode_record(
					vfs, matches[index].guest);
		}
		free(matches);
		errno = saved;
		return -1;
	}
	for (size_t index = 0; index < count; index++)
		guest_vfs_cache_mutable_mode(vfs, matches[index].guest, mode);
	free(matches);
	return 0;
}

static int remove_private_subtree(
	guest_vfs_t *vfs, const char *tree, const char *relative)
{
	char private_relative[GUEST_VFS_PATH_MAX];
	int written = snprintf(
		private_relative, sizeof(private_relative), "%s/%s", tree, relative);
	if (written < 0 || written >= (int)sizeof(private_relative)) {
		errno = ENAMETOOLONG;
		return -1;
	}
	return remove_host_tree(&vfs->state_fs, private_relative);
}

static int move_private_subtree(
	guest_vfs_t *vfs, const char *tree,
	const char *source_relative, const char *destination_relative)
{
	char source[GUEST_VFS_PATH_MAX];
	char destination[GUEST_VFS_PATH_MAX];
	int source_written = snprintf(
		source, sizeof(source), "%s/%s", tree, source_relative);
	int destination_written = snprintf(
		destination, sizeof(destination), "%s/%s", tree,
		destination_relative);
	if (source_written < 0 || source_written >= (int)sizeof(source) ||
	    destination_written < 0 ||
	    destination_written >= (int)sizeof(destination)) {
		errno = ENAMETOOLONG;
		return -1;
	}
	kiki_host_fs_metadata_t metadata;
	int source_exists = kiki_host_fs_lstat(
		&vfs->state_fs, source, &metadata) == 0;
	if (!source_exists && errno != ENOENT)
		return -1;
	if (remove_host_tree(&vfs->state_fs, destination) != 0)
		return -1;
	if (!source_exists)
		return 0;
	if (!metadata.is_directory) {
		errno = ENOTDIR;
		return -1;
	}
	if (ensure_host_parent_directories(
	        &vfs->state_fs, destination) != 0)
		return -1;
	return kiki_host_fs_rename(
		&vfs->state_fs, source, destination, 0);
}

int guest_vfs_prepare_new_mutable_path(
	guest_vfs_t *vfs, const char *guest, int is_directory)
{
	char relative[GUEST_VFS_PATH_MAX];
	if (!vfs || !guest ||
	    guest_vfs_mutable_state_relative(
	        guest, relative, sizeof(relative)) != 0) {
		errno = EINVAL;
		return -1;
	}
	if (guest_vfs_require_mutation(vfs) != 0)
		return -1;
	if (guest_vfs_remove_link_metadata(vfs, guest) != 0 ||
	    remove_mode_record(vfs, guest) != 0)
		return -1;
	if (is_directory &&
	    (remove_private_subtree(vfs, GUEST_VFS_LINK_ROOT, relative) != 0 ||
	     remove_private_subtree(vfs, GUEST_VFS_MODE_ROOT, relative) != 0))
		return -1;
	if (is_directory)
		guest_vfs_forget_mutable_modes_under(vfs, guest);
	else {
		for (size_t index = 0; index < GUEST_VFS_MODE_MAX; index++) {
			guest_vfs_mutable_mode_t *entry = &vfs->mutable_modes[index];
			if (entry->active &&
			    strcmp(entry->guest_path, guest) == 0)
				memset(entry, 0, sizeof(*entry));
		}
	}
	return 0;
}

int guest_vfs_move_mutable_modes(
	guest_vfs_t *vfs, const char *source, const char *destination,
	uint32_t source_mode, int source_is_directory)
{
	char source_relative[GUEST_VFS_PATH_MAX];
	char destination_relative[GUEST_VFS_PATH_MAX];
	if (!vfs || !source || !destination ||
	    guest_vfs_mutable_state_relative(
	        source, source_relative, sizeof(source_relative)) != 0 ||
	    guest_vfs_mutable_state_relative(
	        destination, destination_relative,
	        sizeof(destination_relative)) != 0) {
		errno = EINVAL;
		return -1;
	}
	if (source_is_directory &&
	    move_private_subtree(
	        vfs, GUEST_VFS_MODE_ROOT,
	        source_relative, destination_relative) != 0)
		return -1;
	if (write_mode_record(vfs, destination, source_mode) != 0)
		return -1;
	if (remove_mode_record(vfs, source) != 0)
		return -1;
	return 0;
}

typedef struct {
	char link_record[GUEST_VFS_PATH_MAX];
	char mode_record[GUEST_VFS_PATH_MAX];
	char link_tree[GUEST_VFS_PATH_MAX];
	char mode_tree[GUEST_VFS_PATH_MAX];
	char whiteout_tree[GUEST_VFS_PATH_MAX];
} transaction_sidecars_t;

static int transaction_sidecars(
	const char *guest, const char *relative, transaction_sidecars_t *sidecars)
{
	if (private_record_for_guest(
	        GUEST_VFS_LINK_ROOT, GUEST_VFS_LINK_PREFIX,
	        guest, sidecars->link_record,
	        sizeof(sidecars->link_record)) != 0 ||
	    private_record_for_guest(
	        GUEST_VFS_MODE_ROOT, GUEST_VFS_MODE_PREFIX,
	        guest, sidecars->mode_record,
	        sizeof(sidecars->mode_record)) != 0)
		return -1;
	int link_written = snprintf(
		sidecars->link_tree, sizeof(sidecars->link_tree),
		"%s/%s", GUEST_VFS_LINK_ROOT, relative);
	int mode_written = snprintf(
		sidecars->mode_tree, sizeof(sidecars->mode_tree),
		"%s/%s", GUEST_VFS_MODE_ROOT, relative);
	int whiteout_written = snprintf(
		sidecars->whiteout_tree, sizeof(sidecars->whiteout_tree),
		"%s/%s", GUEST_VFS_WHITEOUT_ROOT, relative);
	if (link_written < 0 ||
	    link_written >= (int)sizeof(sidecars->link_tree) ||
	    mode_written < 0 ||
	    mode_written >= (int)sizeof(sidecars->mode_tree) ||
	    whiteout_written < 0 ||
	    whiteout_written >= (int)sizeof(sidecars->whiteout_tree)) {
		errno = ENAMETOOLONG;
		return -1;
	}
	return 0;
}

static int host_path_exists(
	const guest_vfs_t *vfs, const char *relative, int *is_directory)
{
	kiki_host_fs_metadata_t metadata;
	if (kiki_host_fs_lstat(&vfs->state_fs, relative, &metadata) == 0) {
		if (is_directory)
			*is_directory = metadata.is_directory;
		return 1;
	}
	return errno == ENOENT ? 0 : -1;
}

static int move_host_path_if_present(
	guest_vfs_t *vfs, const char *source, const char *destination)
{
	int exists = host_path_exists(vfs, source, NULL);
	if (exists <= 0)
		return exists;
	if (ensure_host_parent_directories(
	        &vfs->state_fs, destination) != 0)
		return -1;
	return kiki_host_fs_rename(
		&vfs->state_fs, source, destination, 0);
}

static int move_back_if_source_missing(
	guest_vfs_t *vfs, const char *source, const char *destination)
{
	int source_exists = host_path_exists(vfs, source, NULL);
	if (source_exists < 0)
		return -1;
	if (source_exists > 0)
		return 0;
	return move_host_path_if_present(vfs, destination, source);
}

static int exact_whiteout_exists(
	const guest_vfs_t *vfs, const char *relative)
{
	return whiteout_for_relative(vfs, relative);
}

static int write_transaction(
	guest_vfs_t *vfs, const guest_vfs_transaction_t *transaction)
{
	if (ensure_host_parent_directories(
	        &vfs->state_fs, GUEST_VFS_TRANSACTION_INTENT) != 0)
		return -1;
	if (kiki_host_fs_unlink(
	        &vfs->state_fs, GUEST_VFS_TRANSACTION_TEMP) != 0 &&
	    errno != ENOENT)
		return -1;
	FILE *file = kiki_host_fs_open(
		&vfs->state_fs, GUEST_VFS_TRANSACTION_TEMP, 0, "w+bx");
	if (!file)
		return -1;
	int failed = fwrite(
		transaction, 1, sizeof(*transaction), file) !=
		sizeof(*transaction);
	if (fclose(file) != 0)
		failed = 1;
	if (!failed && kiki_host_fs_rename(
	        &vfs->state_fs, GUEST_VFS_TRANSACTION_TEMP,
	        GUEST_VFS_TRANSACTION_INTENT, 1) == 0)
		return 0;
	int saved = failed ? EIO : errno;
	(void)kiki_host_fs_unlink(
		&vfs->state_fs, GUEST_VFS_TRANSACTION_TEMP);
	errno = saved;
	return -1;
}

static int validate_transaction(
	const guest_vfs_t *vfs, const guest_vfs_transaction_t *transaction)
{
	int rename_operation =
		transaction->operation == GUEST_VFS_TRANSACTION_RENAME;
	int unlink_operation =
		transaction->operation == GUEST_VFS_TRANSACTION_UNLINK;
	int valid_phase = rename_operation
		? transaction->phase >= GUEST_VFS_TRANSACTION_INTENT_WRITTEN &&
			transaction->phase <= GUEST_VFS_TRANSACTION_WHITEOUTS
		: transaction->phase == GUEST_VFS_TRANSACTION_INTENT_WRITTEN ||
			transaction->phase == GUEST_VFS_TRANSACTION_SOURCE_MOVE ||
			transaction->phase == GUEST_VFS_TRANSACTION_WHITEOUTS;
	uint32_t allowed_flags = rename_operation
		? GUEST_VFS_TX_KNOWN_FLAGS : GUEST_VFS_TX_UNLINK_FLAGS;
	char source_normalized[GUEST_VFS_PATH_MAX];
	char destination_normalized[GUEST_VFS_PATH_MAX];
	char relative[GUEST_VFS_PATH_MAX];
	if ((!rename_operation && !unlink_operation) || !valid_phase ||
	    transaction->reserved != 0 || transaction->source_identity == 0 ||
	    transaction->replace > 1 ||
	    (transaction->flags & ~allowed_flags) != 0 ||
	    ((transaction->flags & GUEST_VFS_TX_TREE_FLAGS) != 0 &&
	     (transaction->flags & GUEST_VFS_TX_DIRECTORY) == 0) ||
	    transaction->source[0] != '/' ||
	    guest_vfs_mutable_state_relative(
	        transaction->source, relative, sizeof(relative)) != 0 ||
	    guest_vfs_normalize_path(
	        vfs, transaction->source, source_normalized,
	        sizeof(source_normalized)) != 0 ||
	    strcmp(source_normalized, transaction->source) != 0) {
		errno = EIO;
		return -1;
	}
	if (rename_operation) {
		if (!transaction->source_mode || transaction->destination[0] != '/' ||
		    strcmp(transaction->source, transaction->destination) == 0 ||
		    guest_vfs_mutable_state_relative(
		        transaction->destination, relative, sizeof(relative)) != 0 ||
		    guest_vfs_normalize_path(
		        vfs, transaction->destination, destination_normalized,
		        sizeof(destination_normalized)) != 0 ||
		    strcmp(destination_normalized, transaction->destination) != 0) {
			errno = EIO;
			return -1;
		}
	} else if (transaction->destination[0] || transaction->source_mode ||
	           transaction->replace) {
		errno = EIO;
		return -1;
	}
	return 0;
}

static int read_transaction(
	guest_vfs_t *vfs, guest_vfs_transaction_t *transaction)
{
	int exists = private_record_exists(
		vfs, GUEST_VFS_TRANSACTION_INTENT);
	if (exists <= 0)
		return exists;
	FILE *file = kiki_host_fs_open(
		&vfs->state_fs, GUEST_VFS_TRANSACTION_INTENT, 0, "rb");
	if (!file)
		return -1;
	size_t count = fread(
		transaction, 1, sizeof(*transaction), file);
	int extra = fgetc(file);
	int failed = ferror(file) != 0;
	if (fclose(file) != 0)
		failed = 1;
	if (failed || count != sizeof(*transaction) || extra != EOF ||
	    transaction->magic != GUEST_VFS_TRANSACTION_MAGIC ||
	    transaction->version != GUEST_VFS_TRANSACTION_VERSION ||
	    !memchr(transaction->source, '\0', sizeof(transaction->source)) ||
	    !memchr(
	        transaction->destination, '\0',
	        sizeof(transaction->destination))) {
		errno = EIO;
		return -1;
	}
	if (validate_transaction(vfs, transaction) != 0)
		return -1;
	return 1;
}

static int update_transaction_phase(
	guest_vfs_t *vfs, guest_vfs_transaction_t *transaction,
	uint32_t phase)
{
	transaction->phase = phase;
	return write_transaction(vfs, transaction);
}

static int transaction_flag_path(
	guest_vfs_t *vfs, uint32_t *flags, uint32_t flag,
	const char *path)
{
	int exists = host_path_exists(vfs, path, NULL);
	if (exists < 0)
		return -1;
	if (exists > 0)
		*flags |= flag;
	return 0;
}

static int collect_transaction_flags(
	guest_vfs_t *vfs, guest_vfs_transaction_t *transaction,
	const char *source_relative, const char *destination_relative,
	const transaction_sidecars_t *source_sidecars,
	const transaction_sidecars_t *destination_sidecars)
{
	uint32_t *flags = &transaction->flags;
	if (transaction_flag_path(
	        vfs, flags, GUEST_VFS_TX_SOURCE_LINK,
	        source_sidecars->link_record) != 0 ||
	    transaction_flag_path(
	        vfs, flags, GUEST_VFS_TX_SOURCE_MODE,
	        source_sidecars->mode_record) != 0)
		return -1;
	if (*flags & GUEST_VFS_TX_DIRECTORY) {
		if (transaction_flag_path(
		        vfs, flags, GUEST_VFS_TX_SOURCE_LINK_TREE,
		        source_sidecars->link_tree) != 0 ||
		    transaction_flag_path(
		        vfs, flags, GUEST_VFS_TX_SOURCE_MODE_TREE,
		        source_sidecars->mode_tree) != 0 ||
		    transaction_flag_path(
		        vfs, flags, GUEST_VFS_TX_SOURCE_WHITEOUT_TREE,
		        source_sidecars->whiteout_tree) != 0)
			return -1;
	}
	int source_whiteout = exact_whiteout_exists(vfs, source_relative);
	if (source_whiteout < 0)
		return -1;
	if (source_whiteout > 0)
		*flags |= GUEST_VFS_TX_SOURCE_WHITEOUT;
	char host[GUEST_VFS_PATH_MAX];
	guest_vfs_metadata_t metadata;
	if (guest_vfs_resolve_lower_nofollow(
	        vfs, transaction->source, host, sizeof(host),
	        &metadata, NULL) == 0)
		*flags |= GUEST_VFS_TX_SOURCE_LOWER;
	else if (errno != ENOENT)
		return -1;
	if (transaction->operation != GUEST_VFS_TRANSACTION_RENAME)
		return 0;
	if (transaction_flag_path(
	        vfs, flags, GUEST_VFS_TX_DESTINATION_LINK,
	        destination_sidecars->link_record) != 0 ||
	    transaction_flag_path(
	        vfs, flags, GUEST_VFS_TX_DESTINATION_MODE,
	        destination_sidecars->mode_record) != 0)
		return -1;
	if (*flags & GUEST_VFS_TX_DIRECTORY) {
		if (transaction_flag_path(
		        vfs, flags, GUEST_VFS_TX_DESTINATION_LINK_TREE,
		        destination_sidecars->link_tree) != 0 ||
		    transaction_flag_path(
		        vfs, flags, GUEST_VFS_TX_DESTINATION_MODE_TREE,
		        destination_sidecars->mode_tree) != 0 ||
		    transaction_flag_path(
		        vfs, flags, GUEST_VFS_TX_DESTINATION_WHITEOUT_TREE,
		        destination_sidecars->whiteout_tree) != 0)
			return -1;
	}
	int destination_whiteout = exact_whiteout_exists(
		vfs, destination_relative);
	if (destination_whiteout < 0)
		return -1;
	if (destination_whiteout > 0)
		*flags |= GUEST_VFS_TX_DESTINATION_WHITEOUT;
	if (guest_vfs_resolve_lower_nofollow(
	        vfs, transaction->destination, host, sizeof(host),
	        &metadata, NULL) == 0)
		*flags |= GUEST_VFS_TX_DESTINATION_LOWER;
	else if (errno != ENOENT)
		return -1;
	return 0;
}

static int move_destination_sidecars_to_backup(
	guest_vfs_t *vfs, const guest_vfs_transaction_t *transaction,
	const transaction_sidecars_t *destination)
{
	if ((transaction->flags & GUEST_VFS_TX_DESTINATION_LINK) &&
	    move_host_path_if_present(
	        vfs, destination->link_record,
	        GUEST_VFS_TX_DESTINATION_LINK_PATH) < 0)
		return -1;
	if ((transaction->flags & GUEST_VFS_TX_DESTINATION_MODE) &&
	    move_host_path_if_present(
	        vfs, destination->mode_record,
	        GUEST_VFS_TX_DESTINATION_MODE_PATH) < 0)
		return -1;
	if ((transaction->flags & GUEST_VFS_TX_DESTINATION_LINK_TREE) &&
	    move_host_path_if_present(
	        vfs, destination->link_tree,
	        GUEST_VFS_TX_DESTINATION_LINK_TREE_PATH) < 0)
		return -1;
	if ((transaction->flags & GUEST_VFS_TX_DESTINATION_MODE_TREE) &&
	    move_host_path_if_present(
	        vfs, destination->mode_tree,
	        GUEST_VFS_TX_DESTINATION_MODE_TREE_PATH) < 0)
		return -1;
	if ((transaction->flags & GUEST_VFS_TX_DESTINATION_WHITEOUT_TREE) &&
	    move_host_path_if_present(
	        vfs, destination->whiteout_tree,
	        GUEST_VFS_TX_DESTINATION_WHITEOUT_TREE_PATH) < 0)
		return -1;
	return 0;
}

static int move_source_sidecars_to_destination(
	guest_vfs_t *vfs, const guest_vfs_transaction_t *transaction,
	const transaction_sidecars_t *source,
	const transaction_sidecars_t *destination)
{
	if ((transaction->flags & GUEST_VFS_TX_SOURCE_LINK) &&
	    move_host_path_if_present(
	        vfs, source->link_record, destination->link_record) < 0)
		return -1;
	if ((transaction->flags & GUEST_VFS_TX_SOURCE_MODE) &&
	    move_host_path_if_present(
	        vfs, source->mode_record, destination->mode_record) < 0)
		return -1;
	if (!(transaction->flags & GUEST_VFS_TX_SOURCE_MODE) &&
	    write_mode_record(
	        vfs, transaction->destination, transaction->source_mode) != 0)
		return -1;
	if ((transaction->flags & GUEST_VFS_TX_SOURCE_LINK_TREE) &&
	    move_host_path_if_present(
	        vfs, source->link_tree, destination->link_tree) < 0)
		return -1;
	if ((transaction->flags & GUEST_VFS_TX_SOURCE_MODE_TREE) &&
	    move_host_path_if_present(
	        vfs, source->mode_tree, destination->mode_tree) < 0)
		return -1;
	if ((transaction->flags & GUEST_VFS_TX_SOURCE_WHITEOUT_TREE) &&
	    move_host_path_if_present(
	        vfs, source->whiteout_tree, destination->whiteout_tree) < 0)
		return -1;
	return 0;
}

static int quarantine_source_sidecars(
	guest_vfs_t *vfs, const guest_vfs_transaction_t *transaction,
	const transaction_sidecars_t *source)
{
	if ((transaction->flags & GUEST_VFS_TX_SOURCE_LINK) &&
	    move_host_path_if_present(
	        vfs, source->link_record, GUEST_VFS_TX_SOURCE_LINK_PATH) < 0)
		return -1;
	if ((transaction->flags & GUEST_VFS_TX_SOURCE_MODE) &&
	    move_host_path_if_present(
	        vfs, source->mode_record, GUEST_VFS_TX_SOURCE_MODE_PATH) < 0)
		return -1;
	if ((transaction->flags & GUEST_VFS_TX_SOURCE_LINK_TREE) &&
	    move_host_path_if_present(
	        vfs, source->link_tree, GUEST_VFS_TX_SOURCE_LINK_TREE_PATH) < 0)
		return -1;
	if ((transaction->flags & GUEST_VFS_TX_SOURCE_MODE_TREE) &&
	    move_host_path_if_present(
	        vfs, source->mode_tree, GUEST_VFS_TX_SOURCE_MODE_TREE_PATH) < 0)
		return -1;
	if ((transaction->flags & GUEST_VFS_TX_SOURCE_WHITEOUT_TREE) &&
	    move_host_path_if_present(
	        vfs, source->whiteout_tree,
	        GUEST_VFS_TX_SOURCE_WHITEOUT_TREE_PATH) < 0)
		return -1;
	return 0;
}

static int restore_transaction_whiteouts(
	guest_vfs_t *vfs, const guest_vfs_transaction_t *transaction)
{
	int saved = 0;
	if ((transaction->flags & GUEST_VFS_TX_SOURCE_LOWER) &&
	    !(transaction->flags & GUEST_VFS_TX_SOURCE_WHITEOUT) &&
	    guest_vfs_clear_whiteout(vfs, transaction->source) != 0)
		saved = errno;
	if (transaction->operation == GUEST_VFS_TRANSACTION_RENAME &&
	    (transaction->flags & GUEST_VFS_TX_DESTINATION_LOWER) &&
	    !(transaction->flags & GUEST_VFS_TX_DESTINATION_WHITEOUT) &&
	    guest_vfs_clear_whiteout(vfs, transaction->destination) != 0 &&
	    !saved)
		saved = errno;
	if (saved) {
		errno = saved;
		return -1;
	}
	return 0;
}

static int rollback_rename_transaction(
	guest_vfs_t *vfs, const guest_vfs_transaction_t *transaction)
{
	char source_relative[GUEST_VFS_PATH_MAX];
	char destination_relative[GUEST_VFS_PATH_MAX];
	transaction_sidecars_t source;
	transaction_sidecars_t destination;
	if (guest_vfs_mutable_state_relative(
	        transaction->source, source_relative,
	        sizeof(source_relative)) != 0 ||
	    guest_vfs_mutable_state_relative(
	        transaction->destination, destination_relative,
	        sizeof(destination_relative)) != 0 ||
	    transaction_sidecars(
	        transaction->source, source_relative, &source) != 0 ||
	    transaction_sidecars(
	        transaction->destination, destination_relative,
	        &destination) != 0)
		return -1;
	if (transaction->phase >= GUEST_VFS_TRANSACTION_SOURCE_MOVE) {
		if ((transaction->flags & GUEST_VFS_TX_SOURCE_LINK) &&
		    move_back_if_source_missing(
		        vfs, source.link_record, destination.link_record) < 0)
			return -1;
		if ((transaction->flags & GUEST_VFS_TX_SOURCE_MODE) &&
		    move_back_if_source_missing(
		        vfs, source.mode_record, destination.mode_record) < 0)
			return -1;
		if (!(transaction->flags & GUEST_VFS_TX_SOURCE_MODE) &&
		    remove_host_tree(
		        &vfs->state_fs, destination.mode_record) != 0)
			return -1;
		if ((transaction->flags & GUEST_VFS_TX_SOURCE_LINK_TREE) &&
		    move_back_if_source_missing(
		        vfs, source.link_tree, destination.link_tree) < 0)
			return -1;
		if ((transaction->flags & GUEST_VFS_TX_SOURCE_MODE_TREE) &&
		    move_back_if_source_missing(
		        vfs, source.mode_tree, destination.mode_tree) < 0)
			return -1;
		if ((transaction->flags & GUEST_VFS_TX_SOURCE_WHITEOUT_TREE) &&
		    move_back_if_source_missing(
		        vfs, source.whiteout_tree,
		        destination.whiteout_tree) < 0)
			return -1;
	}
	if (transaction->phase >= GUEST_VFS_TRANSACTION_DESTINATION_BACKUP) {
		if ((transaction->flags & GUEST_VFS_TX_DESTINATION_LINK) &&
		    move_host_path_if_present(
		        vfs, GUEST_VFS_TX_DESTINATION_LINK_PATH,
		        destination.link_record) < 0)
			return -1;
		if ((transaction->flags & GUEST_VFS_TX_DESTINATION_MODE) &&
		    move_host_path_if_present(
		        vfs, GUEST_VFS_TX_DESTINATION_MODE_PATH,
		        destination.mode_record) < 0)
			return -1;
		if ((transaction->flags & GUEST_VFS_TX_DESTINATION_LINK_TREE) &&
		    move_host_path_if_present(
		        vfs, GUEST_VFS_TX_DESTINATION_LINK_TREE_PATH,
		        destination.link_tree) < 0)
			return -1;
		if ((transaction->flags & GUEST_VFS_TX_DESTINATION_MODE_TREE) &&
		    move_host_path_if_present(
		        vfs, GUEST_VFS_TX_DESTINATION_MODE_TREE_PATH,
		        destination.mode_tree) < 0)
			return -1;
		if ((transaction->flags & GUEST_VFS_TX_DESTINATION_WHITEOUT_TREE) &&
		    move_host_path_if_present(
		        vfs, GUEST_VFS_TX_DESTINATION_WHITEOUT_TREE_PATH,
		        destination.whiteout_tree) < 0)
			return -1;
	}
	if (transaction->phase >= GUEST_VFS_TRANSACTION_WHITEOUTS &&
	    restore_transaction_whiteouts(vfs, transaction) != 0)
		return -1;
	return remove_host_tree(
		&vfs->state_fs, GUEST_VFS_TRANSACTION_DIR);
}

static int rollback_unlink_transaction(
	guest_vfs_t *vfs, const guest_vfs_transaction_t *transaction)
{
	char source_relative[GUEST_VFS_PATH_MAX];
	transaction_sidecars_t source;
	if (guest_vfs_mutable_state_relative(
	        transaction->source, source_relative,
	        sizeof(source_relative)) != 0 ||
	    transaction_sidecars(
	        transaction->source, source_relative, &source) != 0)
		return -1;
	if (transaction->phase >= GUEST_VFS_TRANSACTION_SOURCE_MOVE) {
		if ((transaction->flags & GUEST_VFS_TX_SOURCE_LINK) &&
		    move_host_path_if_present(
		        vfs, GUEST_VFS_TX_SOURCE_LINK_PATH, source.link_record) < 0)
			return -1;
		if ((transaction->flags & GUEST_VFS_TX_SOURCE_MODE) &&
		    move_host_path_if_present(
		        vfs, GUEST_VFS_TX_SOURCE_MODE_PATH, source.mode_record) < 0)
			return -1;
		if ((transaction->flags & GUEST_VFS_TX_SOURCE_LINK_TREE) &&
		    move_host_path_if_present(
		        vfs, GUEST_VFS_TX_SOURCE_LINK_TREE_PATH, source.link_tree) < 0)
			return -1;
		if ((transaction->flags & GUEST_VFS_TX_SOURCE_MODE_TREE) &&
		    move_host_path_if_present(
		        vfs, GUEST_VFS_TX_SOURCE_MODE_TREE_PATH, source.mode_tree) < 0)
			return -1;
		if ((transaction->flags & GUEST_VFS_TX_SOURCE_WHITEOUT_TREE) &&
		    move_host_path_if_present(
		        vfs, GUEST_VFS_TX_SOURCE_WHITEOUT_TREE_PATH,
		        source.whiteout_tree) < 0)
			return -1;
	}
	if (transaction->phase >= GUEST_VFS_TRANSACTION_WHITEOUTS &&
	    restore_transaction_whiteouts(vfs, transaction) != 0)
		return -1;
	return remove_host_tree(
		&vfs->state_fs, GUEST_VFS_TRANSACTION_DIR);
}

int guest_vfs_recover_transaction(guest_vfs_t *vfs)
{
	if (!vfs || !vfs->state_fs.initialized) {
		errno = EINVAL;
		return -1;
	}
	vfs->transaction_blocked = 0;
	guest_vfs_transaction_t transaction;
	memset(&transaction, 0, sizeof(transaction));
	int loaded = read_transaction(vfs, &transaction);
	if (loaded < 0) {
		vfs->transaction_blocked = 1;
		return -1;
	}
	if (loaded == 0) {
		int current_exists = host_path_exists(
			vfs, GUEST_VFS_TRANSACTION_DIR, NULL);
		if (current_exists < 0 ||
		    (current_exists > 0 && remove_host_tree(
		        &vfs->state_fs, GUEST_VFS_TRANSACTION_DIR) != 0)) {
			vfs->transaction_blocked = 1;
			return -1;
		}
		vfs->transaction_blocked = 0;
		return 0;
	}
	char source_relative[GUEST_VFS_PATH_MAX];
	if (guest_vfs_mutable_state_relative(
	        transaction.source, source_relative,
	        sizeof(source_relative)) != 0) {
		errno = EIO;
		vfs->transaction_blocked = 1;
		return -1;
	}
	kiki_host_fs_metadata_t source_metadata;
	int source_status = kiki_host_fs_lstat(
		&vfs->state_fs, source_relative, &source_metadata);
	int source_errno = source_status == 0 ? 0 : errno;
	int source_matches = source_status == 0 &&
		source_metadata.identity == transaction.source_identity;
	int recovered = -1;
	if (source_matches) {
		recovered = transaction.operation == GUEST_VFS_TRANSACTION_RENAME
			? rollback_rename_transaction(vfs, &transaction)
			: rollback_unlink_transaction(vfs, &transaction);
	} else if (transaction.operation == GUEST_VFS_TRANSACTION_RENAME &&
	           source_status != 0 && source_errno == ENOENT) {
		char destination_relative[GUEST_VFS_PATH_MAX];
		kiki_host_fs_metadata_t destination_metadata;
		if (guest_vfs_mutable_state_relative(
		        transaction.destination, destination_relative,
		        sizeof(destination_relative)) == 0 &&
		    kiki_host_fs_lstat(
		        &vfs->state_fs, destination_relative,
		        &destination_metadata) == 0 &&
		    destination_metadata.identity == transaction.source_identity)
			recovered = remove_host_tree(
				&vfs->state_fs, GUEST_VFS_TRANSACTION_DIR);
	} else if (source_status != 0 && source_errno == ENOENT) {
		recovered = remove_host_tree(
			&vfs->state_fs, GUEST_VFS_TRANSACTION_DIR);
	}
	if (recovered != 0) {
		if (source_status != 0 && source_errno != ENOENT)
			errno = source_errno;
		else
			errno = EIO;
		vfs->transaction_blocked = 1;
		return -1;
	}
	vfs->transaction_blocked = 0;
	return 0;
}

int guest_vfs_rename_state(
	guest_vfs_t *vfs, const char *source, const char *destination,
	const char *source_relative, const char *destination_relative,
	uint32_t source_mode, int source_is_directory, int replace)
{
	if (!vfs || !source || !destination || !source_relative ||
	    !destination_relative || guest_vfs_recover_transaction(vfs) != 0)
		return -1;
	kiki_host_fs_metadata_t source_metadata;
	if (kiki_host_fs_lstat(
	        &vfs->state_fs, source_relative, &source_metadata) != 0)
		return -1;
	kiki_host_fs_metadata_t destination_metadata;
	if (kiki_host_fs_lstat(
	        &vfs->state_fs, destination_relative,
	        &destination_metadata) == 0) {
		if (source_metadata.identity == destination_metadata.identity)
			return 0;
	} else if (errno != ENOENT) {
		return -1;
	}
	guest_vfs_transaction_t transaction;
	memset(&transaction, 0, sizeof(transaction));
	transaction.magic = GUEST_VFS_TRANSACTION_MAGIC;
	transaction.version = GUEST_VFS_TRANSACTION_VERSION;
	transaction.operation = GUEST_VFS_TRANSACTION_RENAME;
	transaction.phase = GUEST_VFS_TRANSACTION_INTENT_WRITTEN;
	transaction.flags = source_is_directory ? GUEST_VFS_TX_DIRECTORY : 0u;
	transaction.source_identity = source_metadata.identity;
	transaction.source_mode = source_mode;
	transaction.replace = replace != 0;
	if (copy_text(transaction.source, sizeof(transaction.source), source) != 0 ||
	    copy_text(
	        transaction.destination, sizeof(transaction.destination),
	        destination) != 0) {
		errno = ENAMETOOLONG;
		return -1;
	}
	transaction_sidecars_t source_sidecars;
	transaction_sidecars_t destination_sidecars;
	if (transaction_sidecars(
	        source, source_relative, &source_sidecars) != 0 ||
	    transaction_sidecars(
	        destination, destination_relative,
	        &destination_sidecars) != 0 ||
	    collect_transaction_flags(
	        vfs, &transaction, source_relative,
	        destination_relative, &source_sidecars,
	        &destination_sidecars) != 0 ||
	    write_transaction(vfs, &transaction) != 0)
		return -1;
	if (update_transaction_phase(
	        vfs, &transaction,
	        GUEST_VFS_TRANSACTION_DESTINATION_BACKUP) != 0 ||
	    move_destination_sidecars_to_backup(
	        vfs, &transaction, &destination_sidecars) != 0 ||
	    update_transaction_phase(
	        vfs, &transaction, GUEST_VFS_TRANSACTION_SOURCE_MOVE) != 0 ||
	    move_source_sidecars_to_destination(
	        vfs, &transaction, &source_sidecars,
	        &destination_sidecars) != 0 ||
	    update_transaction_phase(
	        vfs, &transaction, GUEST_VFS_TRANSACTION_WHITEOUTS) != 0 ||
	    ((transaction.flags & GUEST_VFS_TX_SOURCE_LOWER) &&
	     guest_vfs_set_whiteout(vfs, source) != 0) ||
	    ((transaction.flags & GUEST_VFS_TX_DESTINATION_LOWER) &&
	     guest_vfs_set_whiteout(vfs, destination) != 0)) {
		int saved = errno;
		if (rollback_rename_transaction(vfs, &transaction) != 0)
			vfs->transaction_blocked = 1;
		errno = saved;
		return -1;
	}
	if (kiki_host_fs_rename(
	        &vfs->state_fs, source_relative, destination_relative,
	        replace) != 0) {
		int saved = errno;
		if (rollback_rename_transaction(vfs, &transaction) != 0)
			vfs->transaction_blocked = 1;
		errno = saved;
		return -1;
	}
	(void)remove_host_tree(
		&vfs->state_fs, GUEST_VFS_TRANSACTION_DIR);
	vfs->transaction_blocked = 0;
	return 1;
}

int guest_vfs_unlink_state(
	guest_vfs_t *vfs, const char *guest, const char *relative,
	int is_directory)
{
	if (!vfs || !guest || !relative ||
	    guest_vfs_recover_transaction(vfs) != 0)
		return -1;
	kiki_host_fs_metadata_t source_metadata;
	if (kiki_host_fs_lstat(
	        &vfs->state_fs, relative, &source_metadata) != 0)
		return -1;
	guest_vfs_transaction_t transaction;
	memset(&transaction, 0, sizeof(transaction));
	transaction.magic = GUEST_VFS_TRANSACTION_MAGIC;
	transaction.version = GUEST_VFS_TRANSACTION_VERSION;
	transaction.operation = GUEST_VFS_TRANSACTION_UNLINK;
	transaction.phase = GUEST_VFS_TRANSACTION_INTENT_WRITTEN;
	transaction.flags = is_directory ? GUEST_VFS_TX_DIRECTORY : 0u;
	transaction.source_identity = source_metadata.identity;
	if (copy_text(transaction.source, sizeof(transaction.source), guest) != 0) {
		errno = ENAMETOOLONG;
		return -1;
	}
	transaction_sidecars_t source_sidecars;
	transaction_sidecars_t unused_destination;
	memset(&unused_destination, 0, sizeof(unused_destination));
	if (transaction_sidecars(guest, relative, &source_sidecars) != 0 ||
	    collect_transaction_flags(
	        vfs, &transaction, relative, NULL,
	        &source_sidecars, &unused_destination) != 0 ||
	    write_transaction(vfs, &transaction) != 0)
		return -1;
	if (update_transaction_phase(
	        vfs, &transaction, GUEST_VFS_TRANSACTION_SOURCE_MOVE) != 0 ||
	    quarantine_source_sidecars(
	        vfs, &transaction, &source_sidecars) != 0 ||
	    update_transaction_phase(
	        vfs, &transaction, GUEST_VFS_TRANSACTION_WHITEOUTS) != 0 ||
	    ((transaction.flags & GUEST_VFS_TX_SOURCE_LOWER) &&
	     guest_vfs_set_whiteout(vfs, guest) != 0)) {
		int saved = errno;
		if (rollback_unlink_transaction(vfs, &transaction) != 0)
			vfs->transaction_blocked = 1;
		errno = saved;
		return -1;
	}
	int removed = is_directory
		? kiki_host_fs_rmdir(&vfs->state_fs, relative)
		: kiki_host_fs_unlink(&vfs->state_fs, relative);
	if (removed != 0) {
		int saved = errno;
		if (rollback_unlink_transaction(vfs, &transaction) != 0)
			vfs->transaction_blocked = 1;
		errno = saved;
		return -1;
	}
	(void)remove_host_tree(
		&vfs->state_fs, GUEST_VFS_TRANSACTION_DIR);
	guest_vfs_forget_mutable_modes_under(vfs, guest);
	vfs->transaction_blocked = 0;
	return 0;
}

static int rollback_copy_up(
	guest_vfs_t *vfs, const char *guest, const char *relative)
{
	int saved = 0;
	if (remove_host_tree(&vfs->state_fs, relative) != 0)
		saved = errno;
	if (remove_private_subtree(vfs, GUEST_VFS_LINK_ROOT, relative) != 0 &&
	    !saved)
		saved = errno;
	if (guest_vfs_remove_link_metadata(vfs, guest) != 0 && !saved)
		saved = errno;
	if (remove_private_subtree(vfs, GUEST_VFS_MODE_ROOT, relative) != 0 &&
	    !saved)
		saved = errno;
	if (remove_mode_record(vfs, guest) != 0 && !saved)
		saved = errno;
	if (remove_private_subtree(vfs, GUEST_VFS_COPYUP_ROOT, relative) != 0 &&
	    !saved)
		saved = errno;
	guest_vfs_forget_mutable_modes_under(vfs, guest);
	if (saved) {
		errno = saved;
		return -1;
	}
	return 0;
}

static int abort_copy_up(
	guest_vfs_t *vfs, const char *guest, const char *relative,
	int operation_error)
{
	if (rollback_copy_up(vfs, guest, relative) == 0)
		(void)remove_copy_up_marker(vfs, guest);
	errno = operation_error;
	return -1;
}

static int recover_copy_up_marker_file(
	guest_vfs_t *vfs, const char *marker)
{
	FILE *file = kiki_host_fs_open(&vfs->state_fs, marker, 0, "rb");
	if (!file)
		return -1;
	char guest[GUEST_VFS_PATH_MAX];
	size_t count = fread(guest, 1, sizeof(guest), file);
	int extra = fgetc(file);
	int failed = ferror(file) != 0;
	if (fclose(file) != 0)
		failed = 1;
	if (failed || !count || count >= sizeof(guest) || extra != EOF) {
		errno = EIO;
		return -1;
	}
	guest[count] = '\0';
	char relative[GUEST_VFS_PATH_MAX];
	char expected[GUEST_VFS_PATH_MAX];
	if (guest[0] != '/' ||
	    guest_vfs_mutable_state_relative(
	        guest, relative, sizeof(relative)) != 0 ||
	    copy_up_marker_path(guest, expected, sizeof(expected)) != 0 ||
	    strcmp(expected, marker) != 0) {
		errno = EIO;
		return -1;
	}
	if (rollback_copy_up(vfs, guest, relative) != 0 ||
	    remove_copy_up_marker(vfs, guest) != 0)
		return -1;
	return 0;
}

static int recover_copy_up_markers_in(
	guest_vfs_t *vfs, const char *relative)
{
	int exists = host_path_exists(vfs, relative, NULL);
	if (exists <= 0)
		return exists;
	kiki_host_fs_directory_t *directory = NULL;
	if (kiki_host_fs_directory_open(
	        &vfs->state_fs, relative, 0, &directory) != 0)
		return -1;
	char (*subdirectories)[GUEST_VFS_PATH_MAX] = NULL;
	size_t count = 0;
	size_t capacity = 0;
	for (;;) {
		char name[GUEST_VFS_DIRECTORY_NAME_MAX];
		uint8_t type = 0;
		uint64_t identity = 0;
		int next = kiki_host_fs_directory_next(
			directory, name, sizeof(name), &type, &identity);
		(void)type;
		(void)identity;
		if (next < 0) {
			int saved = errno;
			free(subdirectories);
			kiki_host_fs_directory_close(directory);
			errno = saved;
			return -1;
		}
		if (next == 0)
			break;
		if (strcmp(name, ".") == 0 || strcmp(name, "..") == 0)
			continue;
		char child[GUEST_VFS_PATH_MAX];
		int written = snprintf(
			child, sizeof(child), "%s/%s", relative, name);
		if (written < 0 || written >= (int)sizeof(child)) {
			free(subdirectories);
			kiki_host_fs_directory_close(directory);
			errno = ENAMETOOLONG;
			return -1;
		}
		int is_directory = 0;
		exists = host_path_exists(vfs, child, &is_directory);
		if (exists < 0) {
			int saved = errno;
			free(subdirectories);
			kiki_host_fs_directory_close(directory);
			errno = saved;
			return -1;
		}
		if (!exists)
			continue;
		if (!is_directory) {
			if (strncmp(
			        name, GUEST_VFS_COPYUP_PREFIX,
			        strlen(GUEST_VFS_COPYUP_PREFIX)) == 0 &&
			    recover_copy_up_marker_file(vfs, child) != 0) {
				int saved = errno;
				free(subdirectories);
				kiki_host_fs_directory_close(directory);
				errno = saved;
				return -1;
			}
			continue;
		}
		if (count == capacity) {
			size_t next_capacity = capacity ? capacity * 2u : 4u;
			if (next_capacity >
			    SIZE_MAX / sizeof(*subdirectories)) {
				free(subdirectories);
				kiki_host_fs_directory_close(directory);
				errno = ENOMEM;
				return -1;
			}
			void *grown = realloc(
				subdirectories,
				next_capacity * sizeof(*subdirectories));
			if (!grown) {
				free(subdirectories);
				kiki_host_fs_directory_close(directory);
				errno = ENOMEM;
				return -1;
			}
			subdirectories = grown;
			capacity = next_capacity;
		}
		if (copy_text(
		        subdirectories[count], GUEST_VFS_PATH_MAX,
		        child) != 0) {
			free(subdirectories);
			kiki_host_fs_directory_close(directory);
			errno = ENAMETOOLONG;
			return -1;
		}
		count++;
	}
	kiki_host_fs_directory_close(directory);
	for (size_t index = 0; index < count; index++) {
		if (recover_copy_up_markers_in(
		        vfs, subdirectories[index]) != 0) {
			int saved = errno;
			free(subdirectories);
			errno = saved;
			return -1;
		}
	}
	free(subdirectories);
	return 0;
}

int guest_vfs_recover_persistent_state(guest_vfs_t *vfs)
{
	if (guest_vfs_recover_transaction(vfs) != 0 ||
	    recover_copy_up_markers_in(vfs, GUEST_VFS_COPYUP_ROOT) != 0) {
		vfs->transaction_blocked = 1;
		return -1;
	}
	vfs->transaction_blocked = 0;
	return 0;
}

int guest_vfs_copy_up(
	guest_vfs_t *vfs, const char *guest, int follow_final)
{
	if (!vfs || !guest || !vfs->state_fs.initialized) {
		errno = EINVAL;
		return -1;
	}
	if (vfs->transaction_blocked) {
		errno = EIO;
		return -1;
	}
	const guest_vfs_alias_t *alias = guest_vfs_alias_exact(vfs, guest);
	if (alias && follow_final)
		guest = alias->target;
	char canonical[GUEST_VFS_PATH_MAX];
	if (follow_proven_links(
	        vfs, guest, follow_final, canonical, sizeof(canonical)) != 0)
		return -1;
	char destination_relative[GUEST_VFS_PATH_MAX];
	if (guest_vfs_mutable_state_relative(
	        canonical, destination_relative,
	        sizeof(destination_relative)) != 0) {
		errno = EROFS;
		return -1;
	}
	int incomplete = copy_up_marker_exists(vfs, canonical);
	if (incomplete < 0)
		return -1;
	if (incomplete > 0) {
		if (rollback_copy_up(
		        vfs, canonical, destination_relative) != 0 ||
		    remove_copy_up_marker(vfs, canonical) != 0)
			return -1;
	}
	char host[GUEST_VFS_PATH_MAX];
	guest_vfs_metadata_t metadata;
	enum host_fs_origin origin = HOST_FS_NONE;
	int resolved = follow_final
		? guest_vfs_resolve_readonly(
			vfs, canonical, host, sizeof(host), &metadata, &origin)
		: guest_vfs_resolve_nofollow(
			vfs, canonical, host, sizeof(host), &metadata, &origin);
	if (resolved != 0)
		return -1;
	if (origin == HOST_FS_STATE)
		return 0;
	if (guest_vfs_ensure_mutable_parents(vfs, canonical) != 0)
		return -1;
	const kiki_host_fs_root_t *source_root = NULL;
	char source_relative[GUEST_VFS_PATH_MAX];
	int source_follow = 0;
	if (guest_vfs_resolved_root(
	        vfs, canonical, origin, &source_root, source_relative,
	        sizeof(source_relative), &source_follow) != 0)
		return -1;
	kiki_host_fs_metadata_t source_metadata;
	int metadata_result = follow_final
		? kiki_host_fs_metadata(
			source_root, source_relative, 1, &source_metadata)
		: kiki_host_fs_lstat(
			source_root, source_relative, &source_metadata);
	if (metadata_result != 0)
		return -1;
	if (create_copy_up_marker(vfs, canonical) != 0)
		return -1;
	if (!follow_final &&
	    (alias || (source_metadata.mode & 0170000u) == 0120000u)) {
		char target[GUEST_VFS_PATH_MAX];
		size_t target_length = 0;
		if (alias) {
			if (copy_text(target, sizeof(target), alias->text) != 0)
				return abort_copy_up(
					vfs, canonical, destination_relative,
					ENAMETOOLONG);
			target_length = strlen(target);
		} else if (kiki_host_fs_readlink(
		               source_root, source_relative, target,
		               sizeof(target), &target_length) != 0) {
			int saved = errno;
			return abort_copy_up(
				vfs, canonical, destination_relative, saved);
		}
		(void)target_length;
		if (guest_vfs_create_symlink(vfs, target, canonical) != 0) {
			int saved = errno;
			return abort_copy_up(
				vfs, canonical, destination_relative, saved);
		}
		if (remove_copy_up_marker(vfs, canonical) != 0) {
			int saved = errno;
			return abort_copy_up(
				vfs, canonical, destination_relative, saved);
		}
		return 0;
	}
	if (source_metadata.is_directory) {
		if (kiki_host_fs_mkdir(
		        &vfs->state_fs, destination_relative,
		        source_metadata.mode) != 0) {
			int saved = errno;
			return abort_copy_up(
				vfs, canonical, destination_relative, saved);
		}
	} else {
		kiki_host_fs_extent_t source_extent;
		FILE *source = kiki_host_fs_open_extent(
			source_root, source_relative, follow_final ? 1 : source_follow,
			"rb", &source_extent);
		if (!source) {
			int saved = errno;
			return abort_copy_up(
				vfs, canonical, destination_relative, saved);
		}
		/* An archive member's stream continues into its neighbours: copy
		 * exactly the member's bytes. */
		uint64_t source_remaining = source_extent.bounded
			? source_extent.length : UINT64_MAX;
		FILE *destination = kiki_host_fs_open(
			&vfs->state_fs, destination_relative, 0, "w+bx");
		if (!destination) {
			int saved = errno;
			fclose(source);
			return abort_copy_up(
				vfs, canonical, destination_relative, saved);
		}
		unsigned char buffer[65536];
		int failed = 0;
		for (;;) {
			size_t request = source_remaining < sizeof(buffer)
				? (size_t)source_remaining : sizeof(buffer);
			if (!request)
				break;
			size_t count = fread(buffer, 1, request, source);
			if (count && fwrite(buffer, 1, count, destination) != count) {
				failed = 1;
				break;
			}
			if (source_extent.bounded)
				source_remaining -= count;
			if (count < request) {
				/* A member that ends early is a truncated archive. */
				failed = ferror(source) != 0 ||
					(source_extent.bounded && source_remaining != 0);
				break;
			}
		}
		if (fclose(source) != 0)
			failed = 1;
		if (fclose(destination) != 0)
			failed = 1;
		if (failed)
			return abort_copy_up(
				vfs, canonical, destination_relative, EIO);
	}
	uint32_t state_mode = source_metadata.mode;
	if (!source_metadata.is_directory)
		state_mode |= 0600u;
	if (kiki_host_fs_chmod(
	        &vfs->state_fs, destination_relative, state_mode,
	        source_metadata.is_directory) != 0) {
		int saved = errno;
		return abort_copy_up(
			vfs, canonical, destination_relative, saved);
	}
	if (guest_vfs_remember_mutable_mode(
	        vfs, canonical, source_metadata.mode) != 0) {
		int saved = errno;
		return abort_copy_up(
			vfs, canonical, destination_relative, saved);
	}
	if (source_metadata.is_directory) {
		guest_vfs_directory_t *directory = NULL;
		int32_t opened = guest_vfs_directory_open_follow(
			vfs, canonical, HOST_FS_STATE, &directory);
		if (opened != 0) {
			return abort_copy_up(
				vfs, canonical, destination_relative, EIO);
		}
		for (;;) {
			int32_t next = guest_vfs_directory_materialize_next(directory);
			if (next < 0) {
				guest_vfs_directory_destroy(directory);
				return abort_copy_up(
					vfs, canonical, destination_relative, EIO);
			}
			if (next == 0)
				break;
			const guest_vfs_directory_entry_t *entry =
				&directory->entries[directory->count - 1u];
			char child[GUEST_VFS_PATH_MAX];
			int written = snprintf(
				child, sizeof(child), "%s%s%s", canonical,
				strcmp(canonical, "/") == 0 ? "" : "/", entry->name);
			if (written < 0 || written >= (int)sizeof(child) ||
			    guest_vfs_copy_up(vfs, child, 0) != 0) {
				int saved = written < 0 || written >= (int)sizeof(child)
					? ENAMETOOLONG : errno;
				guest_vfs_directory_destroy(directory);
				return abort_copy_up(
					vfs, canonical, destination_relative, saved);
			}
		}
		guest_vfs_directory_destroy(directory);
	}
	if (source_metadata.has_timestamps) {
		kiki_host_fs_time_update_t updates[2];
		memset(updates, 0, sizeof(updates));
		updates[0].kind = KIKI_HOST_FS_TIME_EXPLICIT;
		updates[0].seconds = source_metadata.access_seconds;
		updates[0].nanoseconds = source_metadata.access_nanoseconds;
		updates[1].kind = KIKI_HOST_FS_TIME_EXPLICIT;
		updates[1].seconds = source_metadata.modification_seconds;
		updates[1].nanoseconds = source_metadata.modification_nanoseconds;
		if (kiki_host_fs_set_times(
		        &vfs->state_fs, destination_relative, 0, updates) != 0) {
			int saved = errno;
			return abort_copy_up(
				vfs, canonical, destination_relative, saved);
		}
	}
	if (guest_vfs_clear_whiteout(vfs, canonical) != 0) {
		int saved = errno;
		return abort_copy_up(
			vfs, canonical, destination_relative, saved);
	}
	if (remove_copy_up_marker(vfs, canonical) != 0) {
		int saved = errno;
		return abort_copy_up(
			vfs, canonical, destination_relative, saved);
	}
	return 0;
}

uint64_t guest_vfs_inode_for_path(const char *path)
{
	uint64_t hash = UINT64_C(1469598103934665603);
	while (*path) {
		hash ^= (unsigned char)*path++;
		hash *= UINT64_C(1099511628211);
	}
	/* Jessie still exposes callers that request the legacy 32-bit struct stat.
	 * glibc obtains stat64 and rejects conversion with EOVERFLOW when st_ino
	 * cannot fit ino_t, even though the kernel syscall itself succeeded. */
	uint32_t inode = (uint32_t)(hash ^ (hash >> 32));
	return inode ? inode : 1;
}

int32_t guest_vfs_host_error(void)
{
	switch (errno) {
	case EPERM: return -L_EPERM;
	case ENOENT: return -L_ENOENT;
	case EACCES: return -L_EACCES;
	case EBADF: return -L_EBADF;
	case EBUSY: return -L_EBUSY;
	case EEXIST: return -L_EEXIST;
	case EXDEV: return -L_EXDEV;
	case ENOTDIR: return -L_ENOTDIR;
	case EISDIR: return -L_EISDIR;
	case EINVAL: return -L_EINVAL;
	case ENAMETOOLONG: return -L_ENAMETOOLONG;
	case ELOOP: return -L_ELOOP;
	case ENOSPC: return -L_ENOSPC;
	case EFBIG: return -L_EFBIG;
	case EROFS: return -L_EROFS;
	case ENOTEMPTY: return -39;
	default: return -L_EIO;
	}
}

void guest_vfs_directory_destroy(guest_vfs_directory_t *directory)
{
	if (!directory)
		return;
	for (size_t index = 0;
	     index < directory->host_directory_count; index++)
		if (directory->host_directories[index])
			kiki_host_fs_directory_close(
				directory->host_directories[index]);
	free(directory->entries);
	free(directory);
}

static int32_t append_directory_entry(
	guest_vfs_directory_t *directory, const char *guest_directory,
	const char *name, uint8_t type, uint64_t identity)
{
	if (!directory || !guest_directory || !name)
		return -L_EINVAL;
	size_t name_length = strlen(name);
	if (!name_length || name_length >= GUEST_VFS_DIRECTORY_NAME_MAX)
		return -L_ENAMETOOLONG;
	if (directory->count == directory->capacity) {
		size_t capacity = directory->capacity ? directory->capacity * 2u : 16u;
		if (capacity < directory->capacity ||
		    capacity > SIZE_MAX / sizeof(*directory->entries))
			return -L_ENOMEM;
		guest_vfs_directory_entry_t *entries = (guest_vfs_directory_entry_t *)realloc(
			directory->entries, capacity * sizeof(*entries));
		if (!entries)
			return -L_ENOMEM;
		directory->entries = entries;
		directory->capacity = capacity;
	}
	guest_vfs_directory_entry_t *entry = &directory->entries[directory->count];
	memset(entry, 0, sizeof(*entry));
	memcpy(entry->name, name, name_length + 1u);
	entry->type = type;
	char child[GUEST_VFS_PATH_MAX];
	int written = snprintf(
		child, sizeof(child), "%s%s%s", guest_directory,
		strcmp(guest_directory, "/") == 0 ? "" : "/", name);
	if (written < 0 || written >= (int)sizeof(child))
		return -L_ENAMETOOLONG;
	entry->inode = identity ? identity : guest_vfs_inode_for_path(child);
	directory->count++;
	return 0;
}

int32_t guest_vfs_empty_directory(
	const char *guest, guest_vfs_directory_t **result)
{
	if (!guest || !result)
		return -L_EINVAL;
	*result = NULL;
	guest_vfs_directory_t *directory =
		(guest_vfs_directory_t *)calloc(1, sizeof(*directory));
	if (!directory)
		return -L_ENOMEM;
	if (copy_text(
	        directory->guest_path, sizeof(directory->guest_path),
	        guest) != 0) {
		guest_vfs_directory_destroy(directory);
		return -L_ENAMETOOLONG;
	}
	int32_t status = append_directory_entry(directory, guest, ".", 4u, 0);
	if (status == 0)
		status = append_directory_entry(directory, guest, "..", 4u, 0);
	if (status != 0) {
		guest_vfs_directory_destroy(directory);
		return status;
	}
	*result = directory;
	return 0;
}

static int32_t open_directory(
	const guest_vfs_t *vfs, const char *guest, enum host_fs_origin origin,
	int force_follow, guest_vfs_directory_t **result)
{
	if (!vfs || !guest || !result)
		return -L_EINVAL;
	if (vfs->transaction_blocked)
		return -L_EIO;
	*result = NULL;
	guest_vfs_directory_t *directory =
		(guest_vfs_directory_t *)calloc(1, sizeof(*directory));
	if (!directory)
		return -L_ENOMEM;
	const guest_vfs_alias_t *alias = guest_vfs_alias_exact(vfs, guest);
	const char *resolved_guest = alias ? alias->target : guest;
	char followed[GUEST_VFS_PATH_MAX];
	if (follow_proven_links(
	        vfs, resolved_guest, 1, followed, sizeof(followed)) != 0) {
		guest_vfs_directory_destroy(directory);
		return guest_vfs_host_error();
	}
	resolved_guest = followed;
	if (copy_text(
	        directory->guest_path, sizeof(directory->guest_path),
	        resolved_guest) != 0) {
		guest_vfs_directory_destroy(directory);
		return -L_ENAMETOOLONG;
	}
	directory->vfs = vfs;
	int32_t status = append_directory_entry(
		directory, resolved_guest, ".", 4u, 0);
	if (status == 0)
		status = append_directory_entry(
			directory, resolved_guest, "..", 4u, 0);
	if (status != 0) {
		guest_vfs_directory_destroy(directory);
		return status;
	}

	static const enum host_fs_origin layer_order[] = {
		HOST_FS_STATE, HOST_FS_GAME, HOST_FS_SYSROOT
	};
	for (size_t layer = 0;
	     layer < sizeof(layer_order) / sizeof(layer_order[0]); layer++) {
		enum host_fs_origin candidate = layer_order[layer];
		const kiki_host_fs_root_t *root = NULL;
		char relative[GUEST_VFS_PATH_MAX];
		int follow_links = 0;
		if (guest_vfs_resolved_root(
		        vfs, resolved_guest, candidate, &root,
		        relative, sizeof(relative), &follow_links) != 0 ||
		    !root || !root->initialized)
			continue;
		if (force_follow)
			follow_links = 1;
		kiki_host_fs_metadata_t layer_metadata;
		if (kiki_host_fs_metadata(
		        root, relative, follow_links, &layer_metadata) != 0) {
			if (errno != ENOENT) {
				guest_vfs_directory_destroy(directory);
				return guest_vfs_host_error();
			}
			continue;
		}
		if (!layer_metadata.is_directory) {
			if (candidate == origin) {
				guest_vfs_directory_destroy(directory);
				return -L_ENOTDIR;
			}
			continue;
		}
		kiki_host_fs_directory_t *host_directory = NULL;
		if (kiki_host_fs_directory_open(
		        root, relative, follow_links, &host_directory) != 0) {
			guest_vfs_directory_destroy(directory);
			return guest_vfs_host_error();
		}
		size_t index = directory->host_directory_count++;
		directory->host_directories[index] = host_directory;
		directory->host_directory_origins[index] = candidate;
	}
	if (!directory->host_directory_count) {
		guest_vfs_directory_destroy(directory);
		return -L_ENOENT;
	}
	kiki_host_fs_metadata_t directory_metadata;
	if (kiki_host_fs_directory_metadata(
	        directory->host_directories[0], &directory_metadata) == 0)
		directory->entries[0].inode = directory_metadata.identity;
	char parent[GUEST_VFS_PATH_MAX];
	if (copy_text(parent, sizeof(parent), resolved_guest) == 0) {
		char *slash = strrchr(parent, '/');
		if (!slash || slash == parent)
			(void)copy_text(parent, sizeof(parent), "/");
		else
			*slash = '\0';
		guest_vfs_metadata_t parent_metadata;
		char parent_host[GUEST_VFS_PATH_MAX];
		if (guest_vfs_resolve_readonly(
		        vfs, parent, parent_host, sizeof(parent_host),
		        &parent_metadata, NULL) == 0)
			directory->entries[1].inode = parent_metadata.identity;
	}
	*result = directory;
	return 0;
}

int32_t guest_vfs_directory_materialize_next(
	guest_vfs_directory_t *directory)
{
	if (!directory)
		return -L_EINVAL;
	if (directory->exhausted)
		return 0;
	while (directory->host_directory_index <
	       directory->host_directory_count) {
		kiki_host_fs_directory_t *host_directory =
			directory->host_directories[
				directory->host_directory_index];
		char name[GUEST_VFS_DIRECTORY_NAME_MAX];
		uint8_t type = 0;
		uint64_t identity = 0;
		int next = kiki_host_fs_directory_next(
			host_directory, name, sizeof(name), &type, &identity);
		if (next < 0) {
			int32_t status = guest_vfs_host_error();
			directory->exhausted = 1;
			return status;
		}
		if (next == 0) {
			directory->host_directory_index++;
			continue;
		}
		char child[GUEST_VFS_PATH_MAX];
		int written = snprintf(
			child, sizeof(child), "%s%s%s", directory->guest_path,
			strcmp(directory->guest_path, "/") == 0 ? "" : "/", name);
		if (written < 0 || written >= (int)sizeof(child)) {
			directory->exhausted = 1;
			return -L_ENAMETOOLONG;
		}
		if (directory->host_directory_origins[
		        directory->host_directory_index] != HOST_FS_STATE) {
			int whiteouted = path_is_whiteouted(directory->vfs, child);
			if (whiteouted < 0) {
				directory->exhausted = 1;
				return guest_vfs_host_error();
			}
			if (whiteouted > 0)
				continue;
		} else {
			char target[GUEST_VFS_PATH_MAX];
			int proven_link = proven_link_target(
				directory->vfs, child, target, sizeof(target), NULL);
			if (proven_link < 0) {
				directory->exhausted = 1;
				return guest_vfs_host_error();
			}
			if (proven_link > 0)
				type = 10u;
		}
		int duplicate = 0;
		for (size_t index = 0; index < directory->count; index++)
			if (strcmp(directory->entries[index].name, name) == 0) {
				duplicate = 1;
				break;
			}
		if (duplicate)
			continue;
		int32_t status = append_directory_entry(
			directory, directory->guest_path, name, type, identity);
		if (status != 0) {
			directory->exhausted = 1;
			return status;
		}
		return 1;
	}
	directory->exhausted = 1;
	return 0;
}

int32_t guest_vfs_directory_metadata(
	guest_vfs_directory_t *directory, guest_vfs_metadata_t *metadata)
{
	if (!directory || !metadata || !directory->host_directory_count ||
	    !directory->host_directories[0])
		return -L_EBADF;
	kiki_host_fs_metadata_t host_metadata;
	if (kiki_host_fs_directory_metadata(
	        directory->host_directories[0], &host_metadata) != 0)
		return guest_vfs_host_error();
	guest_vfs_copy_metadata(metadata, &host_metadata);
	return 0;
}

int32_t guest_vfs_directory_set_times(
	guest_vfs_directory_t *directory,
	const kiki_host_fs_time_update_t times[2])
{
	if (!directory || !times || !directory->host_directory_count ||
	    !directory->host_directories[0])
		return -L_EBADF;
	return kiki_host_fs_directory_set_times(
		directory->host_directories[0], times) == 0
		? 0 : guest_vfs_host_error();
}

int32_t guest_vfs_directory_chmod(
	guest_vfs_directory_t *directory, uint32_t mode)
{
	if (!directory || !directory->host_directory_count ||
	    !directory->host_directories[0])
		return -L_EBADF;
	return kiki_host_fs_directory_chmod(
		directory->host_directories[0], mode) == 0
		? 0 : guest_vfs_host_error();
}

int32_t guest_vfs_directory_space(
	guest_vfs_directory_t *directory, kiki_host_fs_space_t *space)
{
	if (!directory || !space || !directory->host_directory_count ||
	    !directory->host_directories[0])
		return -L_EBADF;
	return kiki_host_fs_directory_space(
		directory->host_directories[0], space) == 0
		? 0 : guest_vfs_host_error();
}

int32_t guest_vfs_directory_open(
	const guest_vfs_t *vfs, const char *guest, enum host_fs_origin origin,
	guest_vfs_directory_t **result)
{
	return open_directory(vfs, guest, origin, 0, result);
}

int32_t guest_vfs_directory_open_follow(
	const guest_vfs_t *vfs, const char *guest, enum host_fs_origin origin,
	guest_vfs_directory_t **result)
{
	return open_directory(vfs, guest, origin, 1, result);
}
