#ifndef KIKI_HOST_FS_ARCHIVE_H
#define KIKI_HOST_FS_ARCHIVE_H

/*
 * Archive-backed kiki_host_fs roots. Private to host_fs.c, which dispatches
 * every public entry point here when root->archive is set. A root shows one
 * directory of a stored ROM-set archive (host_archive.h) as a read-only tree:
 * lookups, metadata, links and listings come from the index; mutation fails
 * with EROFS; and a file opens only through kiki_host_fs_open_extent, which
 * reports the member's bounded extent inside the archive file.
 */

#include "host/host_fs.h"

struct host_fs_archive_directory;

int host_fs_archive_root_init(
	kiki_host_fs_root_t *root, const char *archive_path,
	const char *member_root, const char *const *hidden_names);
void host_fs_archive_root_destroy(kiki_host_fs_root_t *root);
/* Returns 1 when the roots show overlapping archive trees, 0 when separate. */
int host_fs_archive_roots_overlap(
	const kiki_host_fs_root_t *first, const kiki_host_fs_root_t *second);

int host_fs_archive_metadata(
	const kiki_host_fs_root_t *root, const char *relative, int follow_links,
	kiki_host_fs_metadata_t *metadata);
int host_fs_archive_lstat(
	const kiki_host_fs_root_t *root, const char *relative,
	kiki_host_fs_metadata_t *metadata);
int host_fs_archive_readlink(
	const kiki_host_fs_root_t *root, const char *relative,
	char *target, size_t capacity, size_t *length);
FILE *host_fs_archive_open(
	const kiki_host_fs_root_t *root, const char *relative, int follow_links,
	const char *mode, kiki_host_fs_extent_t *extent);
int host_fs_archive_space(
	const kiki_host_fs_root_t *root, const char *relative, int follow_links,
	kiki_host_fs_space_t *space);

int host_fs_archive_directory_open(
	const kiki_host_fs_root_t *root, const char *relative, int follow_links,
	struct host_fs_archive_directory **result);
int host_fs_archive_directory_next(
	struct host_fs_archive_directory *directory, char *name, size_t capacity,
	uint8_t *type, uint64_t *identity);
int host_fs_archive_directory_metadata(
	struct host_fs_archive_directory *directory,
	kiki_host_fs_metadata_t *metadata);
int host_fs_archive_directory_space(
	struct host_fs_archive_directory *directory, kiki_host_fs_space_t *space);
void host_fs_archive_directory_close(struct host_fs_archive_directory *directory);

#endif
