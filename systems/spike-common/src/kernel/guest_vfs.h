/*
 * Shared guest virtual-filesystem view.
 *
 * Resolves the mutable state overlay, read-only game and system roots.
 * Keeps remembered modes, synthetic inodes and directory cursors. Each
 * guest kernel owns its file tables, stat encoding and pointer widths.
 */

#ifndef KIKI_KERNEL_GUEST_VFS_H
#define KIKI_KERNEL_GUEST_VFS_H

#include <stddef.h>
#include <stdint.h>
#include <stdio.h>

#include "host/host_fs.h"

#define GUEST_VFS_PATH_MAX 4096
#define GUEST_VFS_MODE_MAX 256
#define GUEST_VFS_DIRECTORY_NAME_MAX 256
#define GUEST_VFS_DIRECTORY_LAYER_MAX 3
#define GUEST_VFS_ALIAS_MAX 8
#define GUEST_VFS_ALIAS_PATH_MAX 512
#define GUEST_VFS_ALIAS_TEXT_MAX 256

struct guest_vfs;

typedef struct {
	uint64_t size;
	uint64_t identity;
	uint64_t link_count;
	uint64_t blocks;
	uint32_t block_size;
	uint32_t mode;
	int is_directory;
	int64_t access_seconds;
	uint32_t access_nanoseconds;
	int64_t modification_seconds;
	uint32_t modification_nanoseconds;
	int64_t change_seconds;
	uint32_t change_nanoseconds;
	int64_t birth_seconds;
	uint32_t birth_nanoseconds;
	int has_timestamps;
	int has_birth_time;
} guest_vfs_metadata_t;

enum host_fs_origin {
	HOST_FS_NONE = 0,
	HOST_FS_STATE,
	HOST_FS_GAME,
	HOST_FS_SYSROOT,
};

typedef struct {
	int active;
	uint32_t mode;
	char guest_path[GUEST_VFS_PATH_MAX];
} guest_vfs_mutable_mode_t;

typedef struct {
	uint64_t inode;
	uint8_t type;
	char name[GUEST_VFS_DIRECTORY_NAME_MAX];
} guest_vfs_directory_entry_t;

typedef struct {
	guest_vfs_directory_entry_t *entries;
	size_t count;
	size_t capacity;
	size_t position;
	kiki_host_fs_directory_t
		*host_directories[GUEST_VFS_DIRECTORY_LAYER_MAX];
	enum host_fs_origin
		host_directory_origins[GUEST_VFS_DIRECTORY_LAYER_MAX];
	size_t host_directory_count;
	size_t host_directory_index;
	int exhausted;
	const struct guest_vfs *vfs;
	char guest_path[GUEST_VFS_PATH_MAX];
} guest_vfs_directory_t;

/* Windows staging can represent a directory symlink by a small text
 * file containing its target. Descendants must resolve through that link. */
typedef struct {
	char guest[GUEST_VFS_ALIAS_PATH_MAX];   /* absolute guest path of the stub */
	char target[GUEST_VFS_ALIAS_PATH_MAX];  /* absolute guest path it points at */
	char text[GUEST_VFS_ALIAS_TEXT_MAX];    /* raw link text (for readlink) */
} guest_vfs_alias_t;

typedef struct guest_vfs {
	char sysroot[GUEST_VFS_PATH_MAX];
	char game_root[GUEST_VFS_PATH_MAX];
	char state_root[GUEST_VFS_PATH_MAX];
	char game_guest_root[GUEST_VFS_PATH_MAX];
	char readonly_mount_target[GUEST_VFS_PATH_MAX];
	char readonly_mount_source[GUEST_VFS_PATH_MAX];
	kiki_host_fs_root_t sysroot_fs;
	kiki_host_fs_root_t game_fs;
	kiki_host_fs_root_t state_fs;
	char cwd[GUEST_VFS_PATH_MAX];
	guest_vfs_mutable_mode_t mutable_modes[GUEST_VFS_MODE_MAX];
	guest_vfs_alias_t aliases[GUEST_VFS_ALIAS_MAX];
	size_t alias_count;
	int utc_localtime_fallback;
	int transaction_blocked;
} guest_vfs_t;

int guest_vfs_normalize_path(const guest_vfs_t *vfs, const char *input,
	char *output, size_t capacity);
int guest_vfs_set_readonly_mount(
	guest_vfs_t *vfs, const char *target, const char *source);
/* Preserve the guest's UTC fallback without leaking the host timezone when
 * the supplied machine root does not carry /etc/localtime. Configure once
 * after the VFS roots and aliases are ready. */
void guest_vfs_configure_utc_localtime_fallback(guest_vfs_t *vfs);
int guest_vfs_is_utc_localtime_fallback(
	const guest_vfs_t *vfs, const char *guest);
int guest_vfs_copy_utc_localtime(uint8_t **output, size_t *length);
/* Exact-match lookup: returns the alias for `guest` or NULL. */
const guest_vfs_alias_t *guest_vfs_alias_exact(
	const guest_vfs_t *vfs, const char *guest);
int guest_vfs_join_host_path(const char *root, const char *guest,
	char *output, size_t capacity);
int guest_vfs_path_has_prefix_component(const char *path, const char *prefix);
int guest_vfs_is_nv_regular_path(const char *guest);
int guest_vfs_mutable_state_relative(
	const char *guest, char *relative, size_t capacity);
int guest_vfs_mutable_state_path(
	const guest_vfs_t *vfs, const char *guest, char *host, size_t capacity);
int guest_vfs_rooted_metadata(
	const kiki_host_fs_root_t *root, const char *relative, int follow_links,
	guest_vfs_metadata_t *metadata);
uint32_t guest_vfs_mutable_mode(
	const guest_vfs_t *vfs, const char *guest, uint32_t fallback);
int guest_vfs_load_mutable_mode(
	const guest_vfs_t *vfs, const char *guest, uint32_t fallback,
	uint32_t *mode);
void guest_vfs_cache_mutable_mode(
	guest_vfs_t *vfs, const char *guest, uint32_t mode);
int guest_vfs_can_remember_mutable_mode(
	const guest_vfs_t *vfs, const char *guest);
int guest_vfs_remember_mutable_mode(
	guest_vfs_t *vfs, const char *guest, uint32_t mode);
int guest_vfs_remember_mutable_mode_identity(
	guest_vfs_t *vfs, uint64_t identity, uint32_t mode);
int guest_vfs_forget_mutable_mode(guest_vfs_t *vfs, const char *guest);
int guest_vfs_move_mutable_modes(
	guest_vfs_t *vfs, const char *source, const char *destination,
	uint32_t source_mode, int source_is_directory);
int guest_vfs_prepare_new_mutable_path(
	guest_vfs_t *vfs, const char *guest, int is_directory);
int guest_vfs_is_whiteouted(const guest_vfs_t *vfs, const char *guest);
int guest_vfs_set_whiteout(guest_vfs_t *vfs, const char *guest);
int guest_vfs_clear_whiteout(guest_vfs_t *vfs, const char *guest);
int guest_vfs_reserve_whiteout(
	guest_vfs_t *vfs, const char *guest, int *created);
int guest_vfs_cancel_reserved_whiteout(
	guest_vfs_t *vfs, const char *guest, int created);
int guest_vfs_ensure_mutable_parents(guest_vfs_t *vfs, const char *guest);
int guest_vfs_copy_up(
	guest_vfs_t *vfs, const char *guest, int follow_final);
int guest_vfs_recover_transaction(guest_vfs_t *vfs);
int guest_vfs_recover_persistent_state(guest_vfs_t *vfs);
int guest_vfs_rename_state(
	guest_vfs_t *vfs, const char *source, const char *destination,
	const char *source_relative, const char *destination_relative,
	uint32_t source_mode, int source_is_directory, int replace);
int guest_vfs_unlink_state(
	guest_vfs_t *vfs, const char *guest, const char *relative,
	int is_directory);
int guest_vfs_create_symlink(
	guest_vfs_t *vfs, const char *target, const char *guest);
int guest_vfs_follow_path(
	const guest_vfs_t *vfs, const char *guest, int follow_final,
	char *resolved, size_t capacity);
int guest_vfs_remove_link_metadata(guest_vfs_t *vfs, const char *guest);
int guest_vfs_copy_link_metadata(
	guest_vfs_t *vfs, const char *source, const char *destination);
int guest_vfs_move_link_metadata(
	guest_vfs_t *vfs, const char *source, const char *destination);
int guest_vfs_resolve_existing(
	const guest_vfs_t *vfs, const char *guest, char *host, size_t capacity,
	guest_vfs_metadata_t *metadata, enum host_fs_origin *origin);
/* Resolve mutable state first. Return 0 for a state entry, -1 on failure,
 * or 1 with a stable path for a separate read-only image lookup. */
int guest_vfs_resolve_overlay(
	const guest_vfs_t *vfs, const char *guest, char *host, size_t capacity,
	guest_vfs_metadata_t *metadata, enum host_fs_origin *origin,
	char resolved[GUEST_VFS_PATH_MAX]);
/* Like resolve_overlay, but snapshot only the in-memory mode fallback.
 * Finish a regular state open (including its mode record) without touching
 * mutable VFS tables, or resolve the image if the result was 1. */
int guest_vfs_prepare_read(
	const guest_vfs_t *vfs, const char *guest, char *host, size_t capacity,
	guest_vfs_metadata_t *metadata, enum host_fs_origin *origin,
	char resolved[GUEST_VFS_PATH_MAX]);
FILE *guest_vfs_open_state_read(
	const guest_vfs_t *vfs, const char *resolved,
	guest_vfs_metadata_t *metadata, kiki_host_fs_extent_t *extent);
/* Returns the root-relative path within resolved (or "."), NULL on failure. */
const char *guest_vfs_resolve_image(
	const guest_vfs_t *vfs, const char *resolved, char *host, size_t capacity,
	guest_vfs_metadata_t *metadata, enum host_fs_origin *origin);
/* As above, but an extracted regular file may already be open on return.
 * Its mode is known. Full stat data comes from the stream on demand. */
const char *guest_vfs_resolve_image_read(
	const guest_vfs_t *vfs, const char *resolved, char *host, size_t capacity,
	guest_vfs_metadata_t *metadata, enum host_fs_origin *origin,
	kiki_host_fs_image_read_t *read);
int guest_vfs_resolve_nofollow(
	const guest_vfs_t *vfs, const char *guest, char *host, size_t capacity,
	guest_vfs_metadata_t *metadata, enum host_fs_origin *origin);
int guest_vfs_resolve_lower_nofollow(
	const guest_vfs_t *vfs, const char *guest, char *host, size_t capacity,
	guest_vfs_metadata_t *metadata, enum host_fs_origin *origin);
int guest_vfs_resolve_readonly(
	const guest_vfs_t *vfs, const char *guest, char *host, size_t capacity,
	guest_vfs_metadata_t *metadata, enum host_fs_origin *origin);
int guest_vfs_readlink(
	const guest_vfs_t *vfs, const char *guest,
	char *target, size_t capacity, size_t *length);
int guest_vfs_resolved_root(
	const guest_vfs_t *vfs, const char *guest, enum host_fs_origin origin,
	const kiki_host_fs_root_t **root, char *relative, size_t capacity,
	int *follow_links);
/* Refused (ENOTSUP) for an archive-backed origin, whose stream needs its
 * extent: use guest_vfs_open_existing_extent there. */
FILE *guest_vfs_open_existing(
	const guest_vfs_t *vfs, const char *guest, enum host_fs_origin origin,
	const char *mode);
/* Also reports the stream's extent: the whole host file, or a ROM-set
 * archive member's bounded bytes. */
FILE *guest_vfs_open_existing_extent(
	const guest_vfs_t *vfs, const char *guest, enum host_fs_origin origin,
	const char *mode, kiki_host_fs_extent_t *extent);
FILE *guest_vfs_open_existing_follow_extent(
	const guest_vfs_t *vfs, const char *guest, enum host_fs_origin origin,
	const char *mode, kiki_host_fs_extent_t *extent);
FILE *guest_vfs_open_existing_follow(
	const guest_vfs_t *vfs, const char *guest, enum host_fs_origin origin,
	const char *mode);
uint64_t guest_vfs_inode_for_path(const char *path);
void guest_vfs_directory_destroy(guest_vfs_directory_t *directory);
int32_t guest_vfs_directory_materialize_next(
	guest_vfs_directory_t *directory);
int32_t guest_vfs_directory_metadata(
	guest_vfs_directory_t *directory, guest_vfs_metadata_t *metadata);
int32_t guest_vfs_directory_set_times(
	guest_vfs_directory_t *directory,
	const kiki_host_fs_time_update_t times[2]);
int32_t guest_vfs_directory_chmod(
	guest_vfs_directory_t *directory, uint32_t mode);
int32_t guest_vfs_directory_space(
	guest_vfs_directory_t *directory, kiki_host_fs_space_t *space);
int32_t guest_vfs_empty_directory(
	const char *guest, guest_vfs_directory_t **result);
int32_t guest_vfs_directory_open(
	const guest_vfs_t *vfs, const char *guest, enum host_fs_origin origin,
	guest_vfs_directory_t **result);
int32_t guest_vfs_directory_open_follow(
	const guest_vfs_t *vfs, const char *guest, enum host_fs_origin origin,
	guest_vfs_directory_t **result);
int32_t guest_vfs_host_error(void);

#endif
