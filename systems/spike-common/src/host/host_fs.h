#ifndef KIKI_HOST_FS_H
#define KIKI_HOST_FS_H

#include <stddef.h>
#include <stdint.h>
#include <stdio.h>

#if defined(_WIN32)
#include <wchar.h>
#endif

#define KIKI_HOST_FS_PATH_MAX 4096
#define KIKI_HOST_FS_ARCHIVE_HIDDEN_MAX 4

struct kiki_host_archive;

typedef struct kiki_host_fs_root {
	char path[KIKI_HOST_FS_PATH_MAX];
#if defined(_WIN32)
	void *handle;
	wchar_t *path_wide;
	wchar_t *final_path;
#else
	int fd;
#endif
	int initialized;
	/* Probe-cache identity (host_fs.c): a process-unique id, a namespace
	 * mutation stamp bumped by every mutating operation on this root, and
	 * whether positive probe results may be cached. Positives are only safe
	 * for trees the owner declares contract-immutable for the process
	 * lifetime (the read-only game/sysroot roots); mutable-tree content is
	 * written through FILE* handles the path layer cannot observe. */
	uint64_t probe_root_id;
	uint64_t mutation_stamp;
	int cache_positives;
	/* Set for a read-only root over a stored ROM-set archive
	 * (kiki_host_fs_root_init_archive); the platform fields above are then
	 * unused. `archive_top` is the archive directory shown as ".", and the
	 * hidden entries are children of it the root does not show. */
	struct kiki_host_archive *archive;
	uint32_t archive_top;
	uint32_t archive_hidden_count;
	uint32_t archive_hidden[KIKI_HOST_FS_ARCHIVE_HIDDEN_MAX];
} kiki_host_fs_root_t;

/* The bytes an opened stream serves. An unbounded stream is a whole host
 * file. A bounded stream is one member of an archive-backed root: its file
 * position `offset` is the member's first byte, and readers must neither
 * seek before it nor read past `offset + length`. */
typedef struct {
	uint64_t offset;
	uint64_t length;
	int bounded;
} kiki_host_fs_extent_t;

typedef struct kiki_host_fs_metadata {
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
} kiki_host_fs_metadata_t;

enum kiki_host_fs_time_kind {
	KIKI_HOST_FS_TIME_EXPLICIT = 0,
	KIKI_HOST_FS_TIME_NOW,
	KIKI_HOST_FS_TIME_OMIT,
};

typedef struct kiki_host_fs_time_update {
	int64_t seconds;
	uint32_t nanoseconds;
	enum kiki_host_fs_time_kind kind;
} kiki_host_fs_time_update_t;

typedef struct kiki_host_fs_space {
	uint64_t block_size;
	uint64_t fragment_size;
	uint64_t blocks;
	uint64_t blocks_free;
	uint64_t blocks_available;
	uint64_t files;
	uint64_t files_free;
	uint32_t name_max;
	uint32_t read_only;
} kiki_host_fs_space_t;

typedef struct kiki_host_fs_directory kiki_host_fs_directory_t;

typedef struct kiki_host_fs_lock {
	FILE *stream;
	int locked;
} kiki_host_fs_lock_t;

/* Root paths are host-controlled. Relative paths are untrusted and must be
 * normalized, slash-separated, and contain no empty, dot, or dot-dot parts. */
int kiki_host_fs_root_init(
	kiki_host_fs_root_t *root, const char *path, int create);
/* Open a read-only root over one directory of a stored ROM-set archive (see
 * host/host_archive.h). `member_root` names the archive directory shown as
 * "." ("" for the archive's top level); `hidden_names` is NULL or a
 * NULL-terminated list of that directory's children the root does not show.
 * Every mutation fails with EROFS. kiki_host_fs_open fails with ENOTSUP on
 * such a root: files open only through kiki_host_fs_open_extent, so each
 * reader learns the member's bounds inside the archive file. */
int kiki_host_fs_root_init_archive(
	kiki_host_fs_root_t *root, const char *archive_path,
	const char *member_root, const char *const *hidden_names);
int kiki_host_fs_root_is_archive(const kiki_host_fs_root_t *root);
void kiki_host_fs_root_destroy(kiki_host_fs_root_t *root);
/* Declare a root's tree contract-immutable for this process lifetime so the
 * probe cache may retain positive metadata/readlink results for it. Only for
 * trees never mutated during a run (the read-only game and sysroot roots). */
void kiki_host_fs_root_enable_positive_cache(kiki_host_fs_root_t *root);
/* Probe-cache effectiveness counters (diagnostics only). */
void kiki_host_fs_probe_cache_counters(uint64_t *hits, uint64_t *misses);
/* Both roots must be initialized. Returns 1 when either canonical root is the
 * same as or nested below the other, 0 when separate, and -1 on invalid input. */
int kiki_host_fs_roots_overlap(
	const kiki_host_fs_root_t *first, const kiki_host_fs_root_t *second);

/* Acquire one process-wide, non-blocking advisory writer lock below root.
 * The operating system releases the lock if the process exits unexpectedly. */
int kiki_host_fs_lock(
	const kiki_host_fs_root_t *root, const char *relative,
	kiki_host_fs_lock_t *lock);
void kiki_host_fs_unlock(kiki_host_fs_lock_t *lock);

/* Mutable operations never follow links or Windows reparse points. Read-only
 * operations may follow links, but only while their final object stays beneath
 * the root. Absolute Unix links are interpreted relative to that root. */
int kiki_host_fs_metadata(
	const kiki_host_fs_root_t *root, const char *relative, int follow_links,
	kiki_host_fs_metadata_t *metadata);
/* Inspect or read the final path component without following it. Intermediate
 * links may be followed only while their resolved directory stays beneath the
 * pinned root. readlink writes a host-side NUL after the returned bytes. */
int kiki_host_fs_lstat(
	const kiki_host_fs_root_t *root, const char *relative,
	kiki_host_fs_metadata_t *metadata);
int kiki_host_fs_readlink(
	const kiki_host_fs_root_t *root, const char *relative,
	char *target, size_t capacity, size_t *length);
FILE *kiki_host_fs_open(
	const kiki_host_fs_root_t *root, const char *relative, int follow_links,
	const char *mode);
/* kiki_host_fs_open for any root, also reporting the stream's extent: an
 * unbounded whole file for a directory root, or the member's bounded bytes
 * for an archive-backed root (read-only modes only). */
FILE *kiki_host_fs_open_extent(
	const kiki_host_fs_root_t *root, const char *relative, int follow_links,
	const char *mode, kiki_host_fs_extent_t *extent);
/* A caller opening an immutable image may take the stream during lookup.
 * When now_ms is set, timings accumulate across game and sysroot candidates. */
typedef struct {
	FILE *file;
	int opened;
	uint64_t (*now_ms)(void);
	uint64_t started_ms;
	uint64_t create_ms, root_ms, path_ms, fallback_ms, descriptor_ms, stream_ms;
} kiki_host_fs_image_read_t;

#ifdef _WIN32
/* 1: opened, 0: use normal metadata lookup, -1: missing. */
int kiki_host_fs_try_image_read(const kiki_host_fs_root_t *root,
	const char *relative, kiki_host_fs_image_read_t *read);
#endif
int kiki_host_fs_stream_identity(FILE *stream, uint64_t *identity);
int kiki_host_fs_stream_metadata(
	FILE *stream, kiki_host_fs_metadata_t *metadata);
/* Flush buffered stream data and force it to stable storage
 * (fsync/FlushFileBuffers), so a following rename cannot publish bytes the
 * device has not yet accepted. */
int kiki_host_fs_stream_sync(FILE *stream);
int kiki_host_fs_set_times(
	const kiki_host_fs_root_t *root, const char *relative, int follow_links,
	const kiki_host_fs_time_update_t times[2]);
int kiki_host_fs_stream_set_times(
	FILE *stream, const kiki_host_fs_time_update_t times[2]);
int kiki_host_fs_stream_chmod(FILE *stream, uint32_t mode);
int kiki_host_fs_stream_space(FILE *stream, kiki_host_fs_space_t *space);
int kiki_host_fs_mkdir(
	const kiki_host_fs_root_t *root, const char *relative, uint32_t mode);
int kiki_host_fs_unlink(
	const kiki_host_fs_root_t *root, const char *relative);
int kiki_host_fs_rmdir(
	const kiki_host_fs_root_t *root, const char *relative);
int kiki_host_fs_rename(
	const kiki_host_fs_root_t *root, const char *source,
	const char *destination, int replace);
/* Hard-link source to destination inside the pinned root; fails with EEXIST
 * when destination already exists (link(2) semantics, no replace). */
int kiki_host_fs_link(
	const kiki_host_fs_root_t *root, const char *source,
	const char *destination);
int kiki_host_fs_chmod(
	const kiki_host_fs_root_t *root, const char *relative, uint32_t mode,
	int is_directory);
int kiki_host_fs_space(
	const kiki_host_fs_root_t *root, const char *relative, int follow_links,
	kiki_host_fs_space_t *space);
int kiki_host_fs_directory_open(
	const kiki_host_fs_root_t *root, const char *relative, int follow_links,
	kiki_host_fs_directory_t **directory);
/* Returns 1 for an entry, 0 at end of enumeration, and -1 on error. */
int kiki_host_fs_directory_next(
	kiki_host_fs_directory_t *directory, char *name, size_t capacity,
	uint8_t *type, uint64_t *identity);
#if defined(_WIN32)
/* Snapshot from the last successful native directory_next. No per-file opens. */
typedef struct {
	uint64_t file_id, last_write, change, bytes;
} kiki_host_fs_entry_info_t;
int kiki_host_fs_directory_entry_info(
	const kiki_host_fs_directory_t *directory, kiki_host_fs_entry_info_t *info);
#endif
int kiki_host_fs_directory_metadata(
	kiki_host_fs_directory_t *directory, kiki_host_fs_metadata_t *metadata);
int kiki_host_fs_directory_set_times(
	kiki_host_fs_directory_t *directory,
	const kiki_host_fs_time_update_t times[2]);
int kiki_host_fs_directory_chmod(
	kiki_host_fs_directory_t *directory, uint32_t mode);
int kiki_host_fs_directory_space(
	kiki_host_fs_directory_t *directory, kiki_host_fs_space_t *space);
void kiki_host_fs_directory_close(kiki_host_fs_directory_t *directory);

#endif
