#ifndef KIKI_HOST_ARCHIVE_H
#define KIKI_HOST_ARCHIVE_H

/*
 * Read-only index of a stored ZIP archive, such as a Spike 2 ROM set.
 *
 * A ROM set keeps a machine's files uncompressed in one ZIP (ZIP64 when it
 * exceeds 4 GiB), so a member's bytes can be read and memory-mapped where
 * they lie instead of being extracted first. The index is built once from the
 * central directory and is immutable afterwards, so concurrent lookups need
 * no lock.
 *
 * Trust boundary: the archive is user-supplied. Opening it validates every
 * central-directory record and member path; opening a member validates its
 * local header and that its bytes lie before the central directory. Member
 * contents are not checksummed here (installers verify them); bounds are, so
 * a malformed archive cannot direct a read outside the archive.
 *
 * Accepted: method 0 (stored) members, ZIP64 sizes and offsets, explicit or
 * implied directories, and Unix mode bits including symbolic links (the link
 * target is the member data). Rejected: compression, encryption, multi-disk
 * archives, absolute or dot paths, backslashes, duplicate paths and a path
 * nested below a file or link. Paths are byte-exact and case-sensitive, as on
 * the Linux machine the archive describes.
 */

#include <stddef.h>
#include <stdint.h>
#include <stdio.h>

typedef struct kiki_host_archive kiki_host_archive_t;

/* The Spike ROM-set layout: the game directory's files at the archive's top
 * level, the Stern root partition below root/ (all of it in a self-contained
 * set, only the files the program loads in a PinMAME set) and the boot
 * partition below boot/. */
#define KIKI_ROM_SET_ROOT_DIRECTORY "root"
#define KIKI_ROM_SET_BOOT_DIRECTORY "boot"

enum kiki_host_archive_kind {
	KIKI_HOST_ARCHIVE_DIRECTORY = 1,
	KIKI_HOST_ARCHIVE_FILE,
	KIKI_HOST_ARCHIVE_SYMLINK,
};

#define KIKI_HOST_ARCHIVE_NONE UINT32_MAX

typedef struct {
	/* '/'-separated member path without a trailing slash; "" is the root. */
	const char *path;
	/* The final path component; "" for the root. */
	const char *name;
	uint64_t size;
	/* Offset of the member's local header; meaningless for directories. */
	uint64_t local_header_offset;
	int64_t modification_seconds;
	/* st_mode: the type bits of `kind` and the archive's permission bits. */
	uint32_t mode;
	uint32_t kind;
	uint32_t parent;
	uint32_t first_child;
	uint32_t next_sibling;
} kiki_host_archive_entry_t;

/* A member's bytes inside the archive file. */
typedef struct {
	uint64_t offset;
	uint64_t length;
} kiki_host_archive_extent_t;

/* Open and index a stored ZIP. Returns 0, or -1 with errno set: ENOENT when
 * the file is missing, EINVAL for a malformed or unsupported archive, ENOMEM,
 * or the host error. The archive stays open, and on Windows write-protected,
 * until kiki_host_archive_close. */
int kiki_host_archive_open(const char *path_utf8, kiki_host_archive_t **result);
void kiki_host_archive_close(kiki_host_archive_t *archive);

/* The UTF-8 host path the archive was opened from. */
const char *kiki_host_archive_host_path(const kiki_host_archive_t *archive);
/* A stable identity for the archive file, for synthesizing inode numbers. */
uint64_t kiki_host_archive_identity(const kiki_host_archive_t *archive);

size_t kiki_host_archive_entry_count(const kiki_host_archive_t *archive);
const kiki_host_archive_entry_t *kiki_host_archive_entry(
	const kiki_host_archive_t *archive, uint32_t index);
uint32_t kiki_host_archive_entry_index(
	const kiki_host_archive_t *archive, const kiki_host_archive_entry_t *entry);
/* Exact path lookup. "" and "." select the root. Returns NULL with errno
 * ENOENT when absent. Links are not followed. */
const kiki_host_archive_entry_t *kiki_host_archive_lookup(
	const kiki_host_archive_t *archive, const char *path);

/* Resolve a file or link member's bytes: reads and checks its local header.
 * Returns 0, or -1 with errno EINVAL (malformed member) or the host error. */
int kiki_host_archive_member_extent(
	const kiki_host_archive_t *archive, const kiki_host_archive_entry_t *entry,
	kiki_host_archive_extent_t *extent);
/* Open a new read-only stream on the archive file, positioned at the first
 * byte of a file member, and report the member's extent. Each stream has its
 * own position. The stream is the caller's; readers must stay inside the
 * extent. Fails with ESTALE (EIO where the host has no ESTALE) when the
 * archive file was replaced since open. */
FILE *kiki_host_archive_open_member(
	const kiki_host_archive_t *archive, const kiki_host_archive_entry_t *entry,
	kiki_host_archive_extent_t *extent);
/* Copy up to `capacity` bytes of a file or link member starting at
 * `position`. Returns 0 and the count, or -1 with errno set. */
int kiki_host_archive_read(
	const kiki_host_archive_t *archive, const kiki_host_archive_entry_t *entry,
	uint64_t position, void *buffer, size_t capacity, size_t *count);

/* Number of archive index builds completed in this process (diagnostic/test). */
uint64_t kiki_host_archive_build_count(void);

#endif
