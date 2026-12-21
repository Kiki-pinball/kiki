#include "host/host_archive.h"
#include "host/host_spin.h"
#include "host/utf8_path.h"

#include <errno.h>
#include <stdatomic.h>
#include <stdlib.h>
#include <string.h>

#if defined(_WIN32)
#include <fcntl.h>
#include <io.h>
#include <wchar.h>
#include <windows.h>
#else
#include <fcntl.h>
#include <sched.h>
#include <sys/stat.h>
#include <sys/types.h>
#include <unistd.h>
#endif

#define ZIP_LOCAL_HEADER_SIGNATURE UINT32_C(0x04034b50)
#define ZIP_CENTRAL_HEADER_SIGNATURE UINT32_C(0x02014b50)
#define ZIP_END_SIGNATURE UINT32_C(0x06054b50)
#define ZIP64_END_SIGNATURE UINT32_C(0x06064b50)
#define ZIP64_LOCATOR_SIGNATURE UINT32_C(0x07064b50)
#define ZIP_LOCAL_HEADER_SIZE 30u
#define ZIP_CENTRAL_HEADER_SIZE 46u
#define ZIP_END_SIZE 22u
#define ZIP64_LOCATOR_SIZE 20u
#define ZIP64_END_FIXED_SIZE 56u
#define ZIP_COMMENT_MAX 0xffffu
#define ZIP_EXTRA_ZIP64 0x0001u
#define ZIP_EXTRA_EXTENDED_TIMESTAMP 0x5455u
#define ZIP_FLAG_ENCRYPTED 0x0001u
#define ZIP_FLAG_STRONG_ENCRYPTION 0x0040u
#define ZIP_FLAG_MASKED_HEADERS 0x2000u
#define ZIP_METHOD_STORED 0u
#define ZIP_HOST_UNIX 3u
#define ZIP_DOS_DIRECTORY 0x10u

/* Bounds that stop a hostile central directory from exhausting memory. A
 * real Spike 2 ROM set has up to ~10,000 members, a central directory of
 * ~1.5 MB and ~100,000 path components. */
#define ARCHIVE_CENTRAL_DIRECTORY_MAX (UINT64_C(256) * 1024u * 1024u)
#define ARCHIVE_ENTRY_MAX 1000000u
#define ARCHIVE_COMPONENT_MAX 4000000u
#define ARCHIVE_PATH_MAX 4095u
#define ARCHIVE_LINK_TARGET_MAX 4095u
#define ARCHIVE_LINK_CACHE_BYTES_MAX (UINT64_C(4) * 1024u * 1024u)

/* The Windows CRT has no ESTALE. There the pin's share mode already stops the
 * archive from being replaced, so the identity check is a POSIX safeguard. */
#if defined(ESTALE)
#define ARCHIVE_REPLACED_ERROR ESTALE
#else
#define ARCHIVE_REPLACED_ERROR EIO
#endif

#define MODE_TYPE_MASK 0170000u
#define MODE_DIRECTORY 0040000u
#define MODE_REGULAR 0100000u
#define MODE_SYMLINK 0120000u
#define MODE_PERMISSION_MASK 07777u

#if defined(_WIN32)
typedef HANDLE archive_handle_t;
#define ARCHIVE_INVALID_HANDLE INVALID_HANDLE_VALUE
#else
typedef int archive_handle_t;
#define ARCHIVE_INVALID_HANDLE (-1)
#endif

enum archive_pool_state {
	ARCHIVE_STATE_BUILDING = 0,
	ARCHIVE_STATE_READY = 1
};

typedef struct {
	uint64_t identity;
	uint64_t id_words[3];
	uint64_t mtime_sec;
	uint64_t mtime_nsec;
	uint64_t ctime_sec;
	uint64_t ctime_nsec;
	uint64_t size;
} archive_file_facts_t;

static int archive_facts_equal(
	const archive_file_facts_t *a, const archive_file_facts_t *b)
{
	return a->id_words[0] == b->id_words[0] &&
	       a->id_words[1] == b->id_words[1] &&
	       a->id_words[2] == b->id_words[2] &&
	       a->mtime_sec == b->mtime_sec &&
	       a->mtime_nsec == b->mtime_nsec &&
	       a->ctime_sec == b->ctime_sec &&
	       a->ctime_nsec == b->ctime_nsec &&
	       a->size == b->size;
}

struct kiki_host_archive {
	struct kiki_host_archive *pool_next;
	uint32_t refcount;
	int pool_state;
	char *host_path;
#if defined(_WIN32)
	wchar_t *host_path_wide;
#endif
	/* Held for the archive's lifetime: positional reads use it, and on
	 * Windows its share mode denies writers. */
	archive_handle_t pin;
	archive_file_facts_t facts;
	uint64_t identity;
	uint64_t file_size;
	/* Every member's bytes must end before the central directory. */
	uint64_t central_directory_offset;
	kiki_host_archive_entry_t *entries;
	uint32_t entry_count;
	uint32_t symlink_count;
	/* Lazily validated member data offsets (UINT64_MAX = not yet validated). */
	_Atomic uint64_t *data_offsets;
	/* Lazily cached NUL-terminated symlink targets (allocated only when
	 * symlink_count > 0; indexed by entry index, capped by link_cache_bytes). */
	char *_Atomic *link_targets;
	_Atomic size_t link_cache_bytes;
	char *paths;
};

static atomic_flag g_archive_pool_lock = ATOMIC_FLAG_INIT;
static struct kiki_host_archive *g_archive_pool_head = NULL;
static _Atomic uint64_t g_archive_build_count = 0u;

uint64_t kiki_host_archive_build_count(void)
{
	return atomic_load_explicit(&g_archive_build_count, memory_order_relaxed);
}

static void archive_pool_lock(void)
{
	host_spin_lock(&g_archive_pool_lock);
}

static void archive_pool_unlock(void)
{
	atomic_flag_clear_explicit(&g_archive_pool_lock, memory_order_release);
}

static void archive_pool_yield(void)
{
#if defined(_WIN32)
	SwitchToThread();
#else
	sched_yield();
#endif
}

/* One explicit central-directory record. */
typedef struct {
	uint64_t size;
	uint64_t local_header_offset;
	int64_t modification_seconds;
	uint32_t mode;
	uint32_t kind;
} member_record_t;

/* A path the index must contain: a member, or a directory a member implies.
 * `text` points into the central-directory copy and is not NUL-terminated. */
typedef struct {
	const char *text;
	uint32_t length;
	uint32_t record;
} path_candidate_t;

static uint16_t read_le16(const uint8_t *bytes)
{
	return (uint16_t)(bytes[0] | (bytes[1] << 8));
}

static uint32_t read_le32(const uint8_t *bytes)
{
	return (uint32_t)read_le16(bytes) |
		((uint32_t)read_le16(bytes + 2) << 16);
}

static uint64_t read_le64(const uint8_t *bytes)
{
	return (uint64_t)read_le32(bytes) |
		((uint64_t)read_le32(bytes + 4) << 32);
}

static int fail_invalid(void)
{
	errno = EINVAL;
	return -1;
}

static uint64_t hash_identity_words(const uint64_t words[3])
{
	uint64_t hash = UINT64_C(1469598103934665603);
	const uint8_t *bytes = (const uint8_t *)words;
	for (size_t byte_index = 0; byte_index < sizeof(uint64_t) * 3u; byte_index++) {
		hash ^= bytes[byte_index];
		hash *= UINT64_C(1099511628211);
	}
	return hash ? hash : 1u;
}

#if defined(_WIN32)

static void windows_errno(DWORD error)
{
	switch (error) {
	case ERROR_FILE_NOT_FOUND:
	case ERROR_PATH_NOT_FOUND:
	case ERROR_INVALID_NAME:
		errno = ENOENT;
		break;
	case ERROR_ACCESS_DENIED:
	case ERROR_SHARING_VIOLATION:
	case ERROR_LOCK_VIOLATION:
		errno = EACCES;
		break;
	case ERROR_NOT_ENOUGH_MEMORY:
	case ERROR_OUTOFMEMORY:
		errno = ENOMEM;
		break;
	case ERROR_HANDLE_EOF:
		errno = EINVAL;
		break;
	default:
		errno = EIO;
		break;
	}
}

/* FILE_SHARE_READ only: the archive must not change while it is indexed and
 * mapped, so writers are refused until every handle closes. */
static archive_handle_t open_archive_handle_wide(const wchar_t *wide)
{
	HANDLE handle = CreateFileW(
		wide, GENERIC_READ, FILE_SHARE_READ, NULL, OPEN_EXISTING,
		FILE_ATTRIBUTE_NORMAL, NULL);
	if (handle == INVALID_HANDLE_VALUE) {
		windows_errno(GetLastError());
		return ARCHIVE_INVALID_HANDLE;
	}
	return handle;
}

static archive_handle_t open_archive_handle(const char *path_utf8)
{
	wchar_t *wide = kiki_path_windows_extended(path_utf8);
	if (!wide)
		return ARCHIVE_INVALID_HANDLE;
	archive_handle_t handle = open_archive_handle_wide(wide);
	int saved_errno = errno;
	free(wide);
	if (handle == ARCHIVE_INVALID_HANDLE)
		errno = saved_errno;
	return handle;
}

static void close_archive_handle(archive_handle_t handle)
{
	if (handle != ARCHIVE_INVALID_HANDLE)
		CloseHandle(handle);
}

static int archive_handle_facts(
	archive_handle_t handle, archive_file_facts_t *facts)
{
	BY_HANDLE_FILE_INFORMATION information;
	if (!GetFileInformationByHandle(handle, &information)) {
		windows_errno(GetLastError());
		return -1;
	}
	if (information.dwFileAttributes & FILE_ATTRIBUTE_DIRECTORY) {
		errno = EISDIR;
		return -1;
	}
	memset(facts, 0, sizeof(*facts));
	/* Prefer 128-bit FileIdInfo (collision-free on ReFS as well as NTFS),
	 * falling back to 64-bit nFileIndex when unsupported by the filesystem. */
	FILE_ID_INFO id_info;
	if (GetFileInformationByHandleEx(handle, FileIdInfo, &id_info, sizeof(id_info))) {
		facts->id_words[0] = (uint64_t)id_info.VolumeSerialNumber;
		memcpy(&facts->id_words[1], id_info.FileId.Identifier, 16u);
	} else {
		facts->id_words[0] = (uint64_t)information.dwVolumeSerialNumber;
		facts->id_words[1] = ((uint64_t)information.nFileIndexHigh << 32u) |
			information.nFileIndexLow;
		facts->id_words[2] = 0u;
	}
	facts->identity = hash_identity_words(facts->id_words);
	facts->mtime_sec = ((uint64_t)information.ftLastWriteTime.dwHighDateTime << 32u) |
		information.ftLastWriteTime.dwLowDateTime;
	facts->ctime_sec = ((uint64_t)information.ftCreationTime.dwHighDateTime << 32u) |
		information.ftCreationTime.dwLowDateTime;
	facts->size = ((uint64_t)information.nFileSizeHigh << 32u) |
		information.nFileSizeLow;
	return 0;
}

static int read_exact_at(
	archive_handle_t handle, uint64_t offset, void *buffer, size_t length)
{
	uint8_t *cursor = (uint8_t *)buffer;
	while (length) {
		DWORD chunk = length > 0x40000000u ? 0x40000000u : (DWORD)length;
		OVERLAPPED position;
		memset(&position, 0, sizeof(position));
		position.Offset = (DWORD)offset;
		position.OffsetHigh = (DWORD)(offset >> 32u);
		DWORD transferred = 0;
		if (!ReadFile(handle, cursor, chunk, &transferred, &position)) {
			windows_errno(GetLastError());
			return -1;
		}
		if (!transferred)
			return fail_invalid();
		cursor += transferred;
		offset += transferred;
		length -= transferred;
	}
	return 0;
}

static FILE *stream_from_handle(archive_handle_t handle)
{
	int descriptor = _open_osfhandle((intptr_t)handle, _O_RDONLY | _O_BINARY);
	if (descriptor < 0) {
		CloseHandle(handle);
		return NULL;
	}
	FILE *stream = _fdopen(descriptor, "rb");
	if (!stream)
		_close(descriptor);
	return stream;
}

static int seek_stream(FILE *stream, uint64_t offset)
{
	if (offset > (uint64_t)INT64_MAX)
		return fail_invalid();
	return _fseeki64(stream, (int64_t)offset, SEEK_SET);
}

#else

static archive_handle_t open_archive_handle(const char *path_utf8)
{
	int descriptor;
	do {
		descriptor = open(path_utf8, O_RDONLY | O_CLOEXEC);
	} while (descriptor < 0 && errno == EINTR);
	return descriptor;
}

static void close_archive_handle(archive_handle_t handle)
{
	if (handle >= 0)
		close(handle);
}

static int archive_handle_facts(
	archive_handle_t handle, archive_file_facts_t *facts)
{
	struct stat status;
	if (fstat(handle, &status) != 0)
		return -1;
	if (S_ISDIR(status.st_mode)) {
		errno = EISDIR;
		return -1;
	}
	if (!S_ISREG(status.st_mode))
		return fail_invalid();
	memset(facts, 0, sizeof(*facts));
	facts->id_words[0] = (uint64_t)status.st_dev;
	facts->id_words[1] = (uint64_t)status.st_ino;
	facts->id_words[2] = 0u;
	facts->identity = hash_identity_words(facts->id_words);
#if defined(__APPLE__)
	facts->mtime_sec = (uint64_t)status.st_mtimespec.tv_sec;
	facts->mtime_nsec = (uint64_t)status.st_mtimespec.tv_nsec;
	facts->ctime_sec = (uint64_t)status.st_ctimespec.tv_sec;
	facts->ctime_nsec = (uint64_t)status.st_ctimespec.tv_nsec;
#else
	facts->mtime_sec = (uint64_t)status.st_mtim.tv_sec;
	facts->mtime_nsec = (uint64_t)status.st_mtim.tv_nsec;
	facts->ctime_sec = (uint64_t)status.st_ctim.tv_sec;
	facts->ctime_nsec = (uint64_t)status.st_ctim.tv_nsec;
#endif
	facts->size = (uint64_t)status.st_size;
	return 0;
}

static int read_exact_at(
	archive_handle_t handle, uint64_t offset, void *buffer, size_t length)
{
	uint8_t *cursor = (uint8_t *)buffer;
	while (length) {
		if (offset > (uint64_t)INT64_MAX)
			return fail_invalid();
		ssize_t transferred = pread(handle, cursor, length, (off_t)offset);
		if (transferred < 0) {
			if (errno == EINTR)
				continue;
			return -1;
		}
		if (!transferred)
			return fail_invalid();
		cursor += transferred;
		offset += (uint64_t)transferred;
		length -= (size_t)transferred;
	}
	return 0;
}

static FILE *stream_from_handle(archive_handle_t handle)
{
	FILE *stream = fdopen(handle, "rb");
	if (!stream)
		close(handle);
	return stream;
}

static int seek_stream(FILE *stream, uint64_t offset)
{
	if (offset > (uint64_t)INT64_MAX)
		return fail_invalid();
	return fseeko(stream, (off_t)offset, SEEK_SET);
}

#endif

/* Days since 1970-01-01 for a proleptic Gregorian date (H. Hinnant). */
static int64_t days_from_civil(int64_t year, unsigned month, unsigned day)
{
	year -= month <= 2u;
	const int64_t era = (year >= 0 ? year : year - 399) / 400;
	const unsigned year_of_era = (unsigned)(year - era * 400);
	const unsigned shifted_month = month > 2u ? month - 3u : month + 9u;
	const unsigned day_of_year = (153u * shifted_month + 2u) / 5u + day - 1u;
	const unsigned day_of_era = year_of_era * 365u + year_of_era / 4u -
		year_of_era / 100u + day_of_year;
	return era * 146097 + (int64_t)day_of_era - 719468;
}

/* ZIP stores local wall time without a zone; read it as UTC so a set reports
 * the same times on every host. */
static int64_t dos_time_seconds(uint16_t time, uint16_t date)
{
	unsigned month = (date >> 5) & 15u;
	unsigned day = date & 31u;
	if (month < 1u || month > 12u || day < 1u)
		return 0;
	int64_t days = days_from_civil(1980 + (date >> 9), month, day);
	return days * 86400 + (int64_t)(time >> 11) * 3600 +
		(int64_t)((time >> 5) & 63u) * 60 + (int64_t)(time & 31u) * 2;
}

/* Valid member names are relative, '/'-separated, and free of NUL,
 * backslashes, empty, "." and ".." components. */
static int valid_member_path(const char *text, size_t length)
{
	if (!length || length > ARCHIVE_PATH_MAX || text[0] == '/')
		return 0;
	size_t component_start = 0;
	for (size_t byte_index = 0; byte_index <= length; byte_index++) {
		char value = byte_index < length ? text[byte_index] : '/';
		if (value == '\0' || value == '\\')
			return 0;
		if (value != '/')
			continue;
		size_t component_length = byte_index - component_start;
		const char *component = text + component_start;
		if (!component_length ||
		    (component_length == 1u && component[0] == '.') ||
		    (component_length == 2u && component[0] == '.' && component[1] == '.'))
			return 0;
		component_start = byte_index + 1u;
	}
	return 1;
}

static int parse_extra_fields(
	const uint8_t *extra, uint16_t extra_length, uint32_t compressed_marker,
	uint32_t size_marker, uint32_t offset_marker, uint16_t disk_marker,
	uint64_t *size, uint64_t *local_header_offset, uint32_t *disk_start,
	int64_t *modification_seconds)
{
	int needs_zip64 = compressed_marker == UINT32_MAX ||
		size_marker == UINT32_MAX || offset_marker == UINT32_MAX ||
		disk_marker == UINT16_MAX;
	int zip64_seen = 0;
	uint16_t cursor = 0;
	while (cursor < extra_length) {
		if (extra_length - cursor < 4u)
			return fail_invalid();
		uint16_t identifier = read_le16(extra + cursor);
		uint16_t field_length = read_le16(extra + cursor + 2u);
		const uint8_t *field = extra + cursor + 4u;
		if (field_length > extra_length - cursor - 4u)
			return fail_invalid();
		if (identifier == ZIP_EXTRA_ZIP64) {
			/* The ZIP64 values appear in this fixed order, each only when
			 * its 32-bit field holds the escape marker. */
			if (zip64_seen)
				return fail_invalid();
			zip64_seen = 1;
			uint16_t value_offset = 0;
			if (size_marker == UINT32_MAX) {
				if (field_length - value_offset < 8u)
					return fail_invalid();
				*size = read_le64(field + value_offset);
				value_offset = (uint16_t)(value_offset + 8u);
			}
			if (compressed_marker == UINT32_MAX) {
				if (field_length - value_offset < 8u)
					return fail_invalid();
				uint64_t compressed = read_le64(field + value_offset);
				if (size_marker != UINT32_MAX || compressed != *size)
					return fail_invalid();
				value_offset = (uint16_t)(value_offset + 8u);
			}
			if (offset_marker == UINT32_MAX) {
				if (field_length - value_offset < 8u)
					return fail_invalid();
				*local_header_offset = read_le64(field + value_offset);
				value_offset = (uint16_t)(value_offset + 8u);
			}
			if (disk_marker == UINT16_MAX) {
				if (field_length - value_offset < 4u)
					return fail_invalid();
				*disk_start = read_le32(field + value_offset);
			}
		} else if (identifier == ZIP_EXTRA_EXTENDED_TIMESTAMP &&
		           field_length >= 5u && (field[0] & 1u)) {
			*modification_seconds = (int64_t)(int32_t)read_le32(field + 1);
		}
		cursor = (uint16_t)(cursor + 4u + field_length);
	}
	/* An escape marker without its ZIP64 value is not a literal size. */
	if (needs_zip64 && !zip64_seen)
		return fail_invalid();
	return 0;
}

static int parse_member(
	const uint8_t *header, uint64_t available, uint64_t central_directory_offset,
	member_record_t *record, const char **name, uint32_t *name_length,
	uint64_t *record_length)
{
	if (available < ZIP_CENTRAL_HEADER_SIZE ||
	    read_le32(header) != ZIP_CENTRAL_HEADER_SIGNATURE)
		return fail_invalid();
	uint16_t made_by = read_le16(header + 4);
	uint16_t flags = read_le16(header + 8);
	uint16_t method = read_le16(header + 10);
	uint16_t dos_time = read_le16(header + 12);
	uint16_t dos_date = read_le16(header + 14);
	uint32_t compressed = read_le32(header + 20);
	uint32_t uncompressed = read_le32(header + 24);
	uint16_t raw_name_length = read_le16(header + 28);
	uint16_t extra_length = read_le16(header + 30);
	uint16_t comment_length = read_le16(header + 32);
	uint16_t disk = read_le16(header + 34);
	uint32_t external = read_le32(header + 38);
	uint32_t local_offset = read_le32(header + 42);
	uint64_t length = (uint64_t)ZIP_CENTRAL_HEADER_SIZE + raw_name_length +
		extra_length + comment_length;
	if (length > available)
		return fail_invalid();
	if (flags & (ZIP_FLAG_ENCRYPTED | ZIP_FLAG_STRONG_ENCRYPTION |
	             ZIP_FLAG_MASKED_HEADERS) ||
	    method != ZIP_METHOD_STORED)
		return fail_invalid();
	uint64_t size = uncompressed;
	uint64_t local_header_offset = local_offset;
	uint32_t disk_start = disk;
	int64_t modification_seconds = dos_time_seconds(dos_time, dos_date);
	if (parse_extra_fields(
	        header + ZIP_CENTRAL_HEADER_SIZE + raw_name_length, extra_length,
	        compressed, uncompressed, local_offset, disk, &size,
	        &local_header_offset, &disk_start, &modification_seconds) != 0)
		return -1;
	if (compressed != UINT32_MAX && compressed != uncompressed)
		return fail_invalid();
	if ((uncompressed == UINT32_MAX) != (compressed == UINT32_MAX) ||
	    disk_start != 0)
		return fail_invalid();

	const char *text = (const char *)header + ZIP_CENTRAL_HEADER_SIZE;
	uint32_t text_length = raw_name_length;
	int trailing_slash = text_length && text[text_length - 1u] == '/';
	if (trailing_slash)
		text_length--;
	if (!valid_member_path(text, text_length))
		return fail_invalid();

	uint32_t unix_mode = (made_by >> 8) == ZIP_HOST_UNIX ? external >> 16 : 0;
	uint32_t kind;
	switch (unix_mode & MODE_TYPE_MASK) {
	case MODE_DIRECTORY:
		kind = KIKI_HOST_ARCHIVE_DIRECTORY;
		break;
	case MODE_REGULAR:
		kind = KIKI_HOST_ARCHIVE_FILE;
		break;
	case MODE_SYMLINK:
		kind = KIKI_HOST_ARCHIVE_SYMLINK;
		break;
	case 0:
		kind = trailing_slash || (external & ZIP_DOS_DIRECTORY)
			? KIKI_HOST_ARCHIVE_DIRECTORY : KIKI_HOST_ARCHIVE_FILE;
		break;
	default:
		return fail_invalid(); /* devices, FIFOs and sockets */
	}
	if (trailing_slash && kind != KIKI_HOST_ARCHIVE_DIRECTORY)
		return fail_invalid();
	if (kind == KIKI_HOST_ARCHIVE_DIRECTORY && size != 0)
		return fail_invalid();
	if (kind == KIKI_HOST_ARCHIVE_SYMLINK &&
	    (!size || size > ARCHIVE_LINK_TARGET_MAX))
		return fail_invalid();
	if (kind != KIKI_HOST_ARCHIVE_DIRECTORY &&
	    (local_header_offset > central_directory_offset ||
	     central_directory_offset - local_header_offset < ZIP_LOCAL_HEADER_SIZE))
		return fail_invalid();
	uint32_t permissions = unix_mode & MODE_PERMISSION_MASK;
	if (!unix_mode)
		permissions = kind == KIKI_HOST_ARCHIVE_DIRECTORY ? 0755u : 0644u;

	record->size = size;
	record->local_header_offset = local_header_offset;
	record->modification_seconds = modification_seconds;
	record->kind = kind;
	record->mode = permissions | (kind == KIKI_HOST_ARCHIVE_DIRECTORY
		? MODE_DIRECTORY
		: kind == KIKI_HOST_ARCHIVE_SYMLINK ? MODE_SYMLINK : MODE_REGULAR);
	*name = text;
	*name_length = text_length;
	*record_length = length;
	return 0;
}

static int compare_candidates(const void *left_pointer, const void *right_pointer)
{
	const path_candidate_t *left = (const path_candidate_t *)left_pointer;
	const path_candidate_t *right = (const path_candidate_t *)right_pointer;
	uint32_t shorter = left->length < right->length ? left->length : right->length;
	int order = memcmp(left->text, right->text, shorter);
	if (order)
		return order;
	return left->length < right->length ? -1 : left->length > right->length;
}

/* strcmp(path, key[0..key_length)) without requiring a terminated key. */
static int compare_path_key(const char *path, const char *key, size_t key_length)
{
	int order = strncmp(path, key, key_length);
	if (order)
		return order;
	return path[key_length] != '\0';
}

static uint32_t find_path(
	const kiki_host_archive_t *archive, const char *key, size_t key_length)
{
	uint32_t low = 0;
	uint32_t high = archive->entry_count;
	while (low < high) {
		uint32_t middle = low + (high - low) / 2u;
		int order = compare_path_key(archive->entries[middle].path, key, key_length);
		if (!order)
			return middle;
		if (order < 0)
			low = middle + 1u;
		else
			high = middle;
	}
	return KIKI_HOST_ARCHIVE_NONE;
}

static int locate_central_directory(
	kiki_host_archive_t *archive, uint64_t *entry_total,
	uint64_t *central_directory_size)
{
	uint64_t tail_length = archive->file_size < ZIP_END_SIZE + ZIP_COMMENT_MAX
		? archive->file_size : ZIP_END_SIZE + ZIP_COMMENT_MAX;
	if (tail_length < ZIP_END_SIZE)
		return fail_invalid();
	uint8_t *tail = (uint8_t *)malloc((size_t)tail_length);
	if (!tail) {
		errno = ENOMEM;
		return -1;
	}
	uint64_t tail_offset = archive->file_size - tail_length;
	if (read_exact_at(archive->pin, tail_offset, tail, (size_t)tail_length) != 0) {
		free(tail);
		return -1;
	}
	/* The end record is the last signature whose comment ends the file. */
	uint64_t end_position = UINT64_MAX;
	for (uint64_t candidate = tail_length - ZIP_END_SIZE + 1u; candidate-- > 0;) {
		const uint8_t *record = tail + candidate;
		if (read_le32(record) == ZIP_END_SIGNATURE &&
		    candidate + ZIP_END_SIZE + read_le16(record + 20) == tail_length) {
			end_position = candidate;
			break;
		}
	}
	if (end_position == UINT64_MAX) {
		free(tail);
		return fail_invalid();
	}
	const uint8_t *end = tail + end_position;
	uint16_t disk = read_le16(end + 4);
	uint16_t central_disk = read_le16(end + 6);
	uint16_t disk_entries = read_le16(end + 8);
	uint64_t total = read_le16(end + 10);
	uint64_t size = read_le32(end + 12);
	uint64_t offset = read_le32(end + 16);
	uint64_t end_offset = tail_offset + end_position;
	uint64_t directory_limit = end_offset;
	uint8_t locator[ZIP64_LOCATOR_SIZE];
	int zip64 = 0;
	if (end_offset >= ZIP64_LOCATOR_SIZE) {
		if (read_exact_at(archive->pin, end_offset - ZIP64_LOCATOR_SIZE,
		                  locator, sizeof(locator)) != 0) {
			free(tail);
			return -1;
		}
		zip64 = read_le32(locator) == ZIP64_LOCATOR_SIGNATURE;
	}
	free(tail);
	if (zip64) {
		uint64_t record_offset = read_le64(locator + 8);
		uint64_t locator_offset = end_offset - ZIP64_LOCATOR_SIZE;
		uint8_t record[ZIP64_END_FIXED_SIZE];
		if (read_le32(locator + 4) != 0 || read_le32(locator + 16) != 1 ||
		    record_offset > locator_offset ||
		    locator_offset - record_offset < ZIP64_END_FIXED_SIZE ||
		    read_exact_at(archive->pin, record_offset, record, sizeof(record)) != 0 ||
		    read_le32(record) != ZIP64_END_SIGNATURE)
			return fail_invalid();
		uint64_t record_size = read_le64(record + 4);
		if (record_size < ZIP64_END_FIXED_SIZE - 12u ||
		    record_size > locator_offset - record_offset - 12u ||
		    read_le32(record + 16) != 0 || read_le32(record + 20) != 0 ||
		    read_le64(record + 24) != read_le64(record + 32))
			return fail_invalid();
		total = read_le64(record + 32);
		size = read_le64(record + 40);
		offset = read_le64(record + 48);
		directory_limit = record_offset;
	} else if (disk != 0 || central_disk != 0 || disk_entries != total) {
		return fail_invalid();
	}
	if (offset > directory_limit || size > directory_limit - offset ||
	    size > ARCHIVE_CENTRAL_DIRECTORY_MAX || total > ARCHIVE_ENTRY_MAX ||
	    total * ZIP_CENTRAL_HEADER_SIZE > size)
		return fail_invalid();
	archive->central_directory_offset = offset;
	*entry_total = total;
	*central_directory_size = size;
	return 0;
}

static int build_index(
	kiki_host_archive_t *archive, const uint8_t *directory,
	uint64_t directory_size, uint64_t entry_total)
{
	int result = -1;
	member_record_t *records = NULL;
	path_candidate_t *candidates = NULL;
	uint32_t *last_child = NULL;
	if (entry_total) {
		records = (member_record_t *)calloc((size_t)entry_total, sizeof(*records));
		if (!records)
			goto out_of_memory;
	}
	size_t candidate_capacity = 1024u;
	size_t candidate_count = 0;
	candidates = (path_candidate_t *)malloc(candidate_capacity * sizeof(*candidates));
	if (!candidates)
		goto out_of_memory;

	uint64_t cursor = 0;
	for (uint64_t record_index = 0; record_index < entry_total; record_index++) {
		const char *name = NULL;
		uint32_t name_length = 0;
		uint64_t record_length = 0;
		if (parse_member(directory + cursor, directory_size - cursor,
		                 archive->central_directory_offset, &records[record_index],
		                 &name, &name_length, &record_length) != 0)
			goto done;
		cursor += record_length;
		/* The member, then every directory its path implies. */
		for (uint32_t byte_index = name_length + 1u; byte_index-- > 0;) {
			if (byte_index != name_length && name[byte_index] != '/')
				continue;
			if (candidate_count == candidate_capacity) {
				if (candidate_capacity >= ARCHIVE_COMPONENT_MAX) {
					errno = EINVAL;
					goto done;
				}
				candidate_capacity *= 2u;
				path_candidate_t *grown = (path_candidate_t *)realloc(
					candidates, candidate_capacity * sizeof(*candidates));
				if (!grown)
					goto out_of_memory;
				candidates = grown;
			}
			candidates[candidate_count].text = name;
			candidates[candidate_count].length = byte_index;
			candidates[candidate_count].record = byte_index == name_length
				? (uint32_t)record_index : KIKI_HOST_ARCHIVE_NONE;
			candidate_count++;
		}
	}
	if (cursor != directory_size) {
		errno = EINVAL;
		goto done;
	}
	qsort(candidates, candidate_count, sizeof(*candidates), compare_candidates);

	/* One entry per distinct path, plus the root. */
	size_t unique_count = 0;
	size_t path_bytes = 1u;
	for (size_t start = 0; start < candidate_count;) {
		size_t end = start + 1u;
		while (end < candidate_count &&
		       !compare_candidates(&candidates[start], &candidates[end]))
			end++;
		uint32_t explicit_record = KIKI_HOST_ARCHIVE_NONE;
		for (size_t member = start; member < end; member++) {
			if (candidates[member].record == KIKI_HOST_ARCHIVE_NONE)
				continue;
			if (explicit_record != KIKI_HOST_ARCHIVE_NONE) {
				errno = EINVAL; /* the same path twice */
				goto done;
			}
			explicit_record = candidates[member].record;
		}
		/* A file or link that another member's path passes through. */
		if (explicit_record != KIKI_HOST_ARCHIVE_NONE && end - start > 1u &&
		    records[explicit_record].kind != KIKI_HOST_ARCHIVE_DIRECTORY) {
			errno = EINVAL;
			goto done;
		}
		candidates[unique_count] = candidates[start];
		candidates[unique_count].record = explicit_record;
		unique_count++;
		path_bytes += candidates[start].length + 1u;
		start = end;
	}

	archive->entry_count = (uint32_t)unique_count + 1u;
	archive->entries = (kiki_host_archive_entry_t *)calloc(
		archive->entry_count, sizeof(*archive->entries));
	archive->data_offsets = (_Atomic uint64_t *)malloc(
		archive->entry_count * sizeof(*archive->data_offsets));
	archive->paths = (char *)malloc(path_bytes);
	last_child = (uint32_t *)malloc(archive->entry_count * sizeof(*last_child));
	if (!archive->entries || !archive->data_offsets || !archive->paths || !last_child)
		goto out_of_memory;
	for (uint32_t i = 0; i < archive->entry_count; i++)
		atomic_init(&archive->data_offsets[i], UINT64_MAX);
	char *path_cursor = archive->paths;
	*path_cursor++ = '\0';
	kiki_host_archive_entry_t *root = &archive->entries[0];
	root->path = archive->paths;
	root->name = archive->paths;
	root->kind = KIKI_HOST_ARCHIVE_DIRECTORY;
	root->mode = MODE_DIRECTORY | 0755u;
	root->parent = KIKI_HOST_ARCHIVE_NONE;
	for (size_t unique_index = 0; unique_index < unique_count; unique_index++) {
		const path_candidate_t *candidate = &candidates[unique_index];
		kiki_host_archive_entry_t *entry = &archive->entries[unique_index + 1u];
		memcpy(path_cursor, candidate->text, candidate->length);
		path_cursor[candidate->length] = '\0';
		entry->path = path_cursor;
		const char *slash = strrchr(path_cursor, '/');
		entry->name = slash ? slash + 1 : path_cursor;
		path_cursor += candidate->length + 1u;
		if (candidate->record == KIKI_HOST_ARCHIVE_NONE) {
			entry->kind = KIKI_HOST_ARCHIVE_DIRECTORY;
			entry->mode = MODE_DIRECTORY | 0755u;
		} else {
			const member_record_t *record = &records[candidate->record];
			entry->kind = record->kind;
			entry->mode = record->mode;
			entry->size = record->size;
			entry->local_header_offset = record->local_header_offset;
			entry->modification_seconds = record->modification_seconds;
			if (record->kind == KIKI_HOST_ARCHIVE_SYMLINK)
				archive->symlink_count++;
		}
	}
	if (archive->symlink_count > 0) {
		archive->link_targets = (char *_Atomic *)malloc(
			archive->entry_count * sizeof(*archive->link_targets));
		if (!archive->link_targets)
			goto out_of_memory;
		for (uint32_t i = 0; i < archive->entry_count; i++)
			atomic_init(&archive->link_targets[i], NULL);
	}
	for (uint32_t entry_index = 0; entry_index < archive->entry_count; entry_index++) {
		archive->entries[entry_index].first_child = KIKI_HOST_ARCHIVE_NONE;
		archive->entries[entry_index].next_sibling = KIKI_HOST_ARCHIVE_NONE;
		last_child[entry_index] = KIKI_HOST_ARCHIVE_NONE;
	}
	/* Sorted full paths keep each directory's children in name order. */
	for (uint32_t entry_index = 1; entry_index < archive->entry_count; entry_index++) {
		kiki_host_archive_entry_t *entry = &archive->entries[entry_index];
		uint32_t parent = entry->name == entry->path
			? 0u
			: find_path(archive, entry->path,
			            (size_t)(entry->name - entry->path) - 1u);
		if (parent == KIKI_HOST_ARCHIVE_NONE ||
		    archive->entries[parent].kind != KIKI_HOST_ARCHIVE_DIRECTORY) {
			errno = EINVAL;
			goto done;
		}
		entry->parent = parent;
		if (last_child[parent] == KIKI_HOST_ARCHIVE_NONE)
			archive->entries[parent].first_child = entry_index;
		else
			archive->entries[last_child[parent]].next_sibling = entry_index;
		last_child[parent] = entry_index;
	}
	result = 0;
	goto done;

out_of_memory:
	errno = ENOMEM;
done:
	free(last_child);
	free(candidates);
	free(records);
	return result;
}

static void free_archive(kiki_host_archive_t *archive)
{
	if (!archive)
		return;
	close_archive_handle(archive->pin);
	if (archive->link_targets) {
		for (uint32_t i = 0; i < archive->entry_count; i++) {
			char *target = atomic_load_explicit(
				&archive->link_targets[i], memory_order_relaxed);
			free(target);
		}
		free((void *)archive->link_targets);
	}
	free((void *)archive->data_offsets);
	free(archive->entries);
	free(archive->paths);
#if defined(_WIN32)
	free(archive->host_path_wide);
#endif
	free(archive->host_path);
	free(archive);
}

static int archive_matches_pool(
	const kiki_host_archive_t *existing, const archive_file_facts_t *facts,
	const char *path_utf8
#if defined(_WIN32)
	, const wchar_t *path_wide
#endif
	)
{
	if (!archive_facts_equal(&existing->facts, facts))
		return 0;
	if (strcmp(existing->host_path, path_utf8) != 0)
		return 0;
#if defined(_WIN32)
	if (!existing->host_path_wide || !path_wide ||
	    wcscmp(existing->host_path_wide, path_wide) != 0)
		return 0;
#endif
	return existing->refcount < UINT32_MAX;
}

static void unlink_archive_locked(kiki_host_archive_t *archive)
{
	kiki_host_archive_t **link = &g_archive_pool_head;
	while (*link) {
		if (*link == archive) {
			*link = archive->pool_next;
			archive->pool_next = NULL;
			break;
		}
		link = &(*link)->pool_next;
	}
}

int kiki_host_archive_open(const char *path_utf8, kiki_host_archive_t **result)
{
	if (!result || !path_utf8 || !path_utf8[0]) {
		errno = EINVAL;
		return -1;
	}
	*result = NULL;
#if defined(_WIN32)
	wchar_t *wide = kiki_path_windows_extended(path_utf8);
	if (!wide)
		return -1;
	archive_handle_t pin = open_archive_handle_wide(wide);
#else
	archive_handle_t pin = open_archive_handle(path_utf8);
#endif
	if (pin == ARCHIVE_INVALID_HANDLE) {
#if defined(_WIN32)
		int saved_errno = errno;
		free(wide);
		errno = saved_errno;
#endif
		return -1;
	}
	archive_file_facts_t facts;
	if (archive_handle_facts(pin, &facts) != 0) {
		int saved_errno = errno;
		close_archive_handle(pin);
#if defined(_WIN32)
		free(wide);
#endif
		errno = saved_errno;
		return -1;
	}

	/* Reuse an already-indexed archive (or wait for an in-flight build of the
	 * exact same pinned file and reopen path) so concurrent cold opens do not
	 * duplicate central-directory I/O or index memory. */
	kiki_host_archive_t *placeholder = NULL;
	for (;;) {
		int wait_in_flight = 0;
		archive_pool_lock();
		for (kiki_host_archive_t *existing = g_archive_pool_head; existing;
		     existing = existing->pool_next) {
			if (!archive_matches_pool(existing, &facts, path_utf8
#if defined(_WIN32)
			                          , wide
#endif
			    ))
				continue;
			if (existing->pool_state == ARCHIVE_STATE_BUILDING) {
				wait_in_flight = 1;
				break;
			}
			existing->refcount++;
			archive_pool_unlock();
			if (placeholder) {
				placeholder->pin = ARCHIVE_INVALID_HANDLE;
#if defined(_WIN32)
				placeholder->host_path_wide = NULL;
#endif
				free_archive(placeholder);
			}
			close_archive_handle(pin);
#if defined(_WIN32)
			free(wide);
#endif
			*result = existing;
			return 0;
		}
		if (!wait_in_flight) {
			if (!placeholder) {
				archive_pool_unlock();
				placeholder = (kiki_host_archive_t *)calloc(1, sizeof(*placeholder));
				if (!placeholder) {
					close_archive_handle(pin);
#if defined(_WIN32)
					free(wide);
#endif
					errno = ENOMEM;
					return -1;
				}
				size_t path_length = strlen(path_utf8);
				placeholder->host_path = (char *)malloc(path_length + 1u);
				if (!placeholder->host_path) {
					free(placeholder);
					close_archive_handle(pin);
#if defined(_WIN32)
					free(wide);
#endif
					errno = ENOMEM;
					return -1;
				}
				memcpy(placeholder->host_path, path_utf8, path_length + 1u);
				placeholder->refcount = 1u;
				placeholder->pool_state = ARCHIVE_STATE_BUILDING;
				placeholder->pin = pin;
				placeholder->facts = facts;
				placeholder->identity = facts.identity;
				placeholder->file_size = facts.size;
				atomic_init(&placeholder->link_cache_bytes, 0u);
#if defined(_WIN32)
				placeholder->host_path_wide = wide;
#endif
				continue;
			}
			placeholder->pool_next = g_archive_pool_head;
			g_archive_pool_head = placeholder;
			archive_pool_unlock();
			break;
		}
		archive_pool_unlock();
		archive_pool_yield();
	}

	kiki_host_archive_t *archive = placeholder;
	uint8_t *directory = NULL;
	uint64_t entry_total = 0;
	uint64_t directory_size = 0;
	if (locate_central_directory(archive, &entry_total, &directory_size) != 0)
		goto failed;
	directory = (uint8_t *)malloc(directory_size ? (size_t)directory_size : 1u);
	if (!directory) {
		errno = ENOMEM;
		goto failed;
	}
	if (read_exact_at(archive->pin, archive->central_directory_offset,
	                  directory, (size_t)directory_size) != 0 ||
	    build_index(archive, directory, directory_size, entry_total) != 0)
		goto failed;
	atomic_fetch_add_explicit(&g_archive_build_count, 1u, memory_order_relaxed);
	free(directory);
	directory = NULL;

#if !defined(_WIN32)
	/* Recheck POSIX file generation after parsing so an in-place rewrite
	 * during indexing is never published into the shared pool. */
	archive_file_facts_t post_facts;
	if (archive_handle_facts(archive->pin, &post_facts) != 0)
		goto failed;
	if (!archive_facts_equal(&archive->facts, &post_facts)) {
		errno = ARCHIVE_REPLACED_ERROR;
		goto failed;
	}
#endif

	archive_pool_lock();
	archive->pool_state = ARCHIVE_STATE_READY;
	archive_pool_unlock();
	*result = archive;
	return 0;

failed:;
	int saved_errno = errno;
	free(directory);
	archive_pool_lock();
	unlink_archive_locked(archive);
	archive_pool_unlock();
	free_archive(archive);
	errno = saved_errno;
	return -1;
}

void kiki_host_archive_close(kiki_host_archive_t *archive)
{
	if (!archive)
		return;
	int should_free = 0;
	archive_pool_lock();
	if (archive->refcount > 1u) {
		archive->refcount--;
	} else {
		unlink_archive_locked(archive);
		archive->refcount = 0u;
		should_free = 1;
	}
	archive_pool_unlock();
	if (should_free)
		free_archive(archive);
}

const char *kiki_host_archive_host_path(const kiki_host_archive_t *archive)
{
	return archive ? archive->host_path : NULL;
}

uint64_t kiki_host_archive_identity(const kiki_host_archive_t *archive)
{
	return archive ? archive->identity : 0;
}

size_t kiki_host_archive_entry_count(const kiki_host_archive_t *archive)
{
	return archive ? archive->entry_count : 0;
}

const kiki_host_archive_entry_t *kiki_host_archive_entry(
	const kiki_host_archive_t *archive, uint32_t index)
{
	if (!archive || index >= archive->entry_count)
		return NULL;
	return &archive->entries[index];
}

uint32_t kiki_host_archive_entry_index(
	const kiki_host_archive_t *archive, const kiki_host_archive_entry_t *entry)
{
	if (!archive || !entry || entry < archive->entries ||
	    entry >= archive->entries + archive->entry_count)
		return KIKI_HOST_ARCHIVE_NONE;
	return (uint32_t)(entry - archive->entries);
}

const kiki_host_archive_entry_t *kiki_host_archive_lookup(
	const kiki_host_archive_t *archive, const char *path)
{
	if (!archive || !path) {
		errno = EINVAL;
		return NULL;
	}
	if (!strcmp(path, "."))
		path = "";
	uint32_t index = find_path(archive, path, strlen(path));
	if (index == KIKI_HOST_ARCHIVE_NONE) {
		errno = ENOENT;
		return NULL;
	}
	return &archive->entries[index];
}

static int archive_pin_unchanged(const kiki_host_archive_t *archive)
{
#if defined(_WIN32)
	/* Windows pins archive->pin with FILE_SHARE_READ only, denying all writers. */
	(void)archive;
	return 1;
#else
	archive_file_facts_t current;
	if (archive_handle_facts(archive->pin, &current) != 0)
		return 0;
	if (!archive_facts_equal(&archive->facts, &current)) {
		errno = ARCHIVE_REPLACED_ERROR;
		return 0;
	}
	return 1;
#endif
}

int kiki_host_archive_member_extent(
	const kiki_host_archive_t *archive, const kiki_host_archive_entry_t *entry,
	kiki_host_archive_extent_t *extent)
{
	uint32_t idx = kiki_host_archive_entry_index(archive, entry);
	if (!archive || !entry || !extent || idx == KIKI_HOST_ARCHIVE_NONE) {
		errno = EINVAL;
		return -1;
	}
	if (entry->kind == KIKI_HOST_ARCHIVE_DIRECTORY) {
		errno = EISDIR;
		return -1;
	}
	uint64_t cached = atomic_load_explicit(
		&archive->data_offsets[idx], memory_order_acquire);
	if (cached != UINT64_MAX) {
		if (!archive_pin_unchanged(archive))
			return -1;
		extent->offset = cached;
		extent->length = entry->size;
		return 0;
	}
	if (!archive_pin_unchanged(archive))
		return -1;
	size_t path_length = strlen(entry->path);
	if (path_length > ARCHIVE_PATH_MAX ||
	    entry->local_header_offset > archive->central_directory_offset ||
	    archive->central_directory_offset - entry->local_header_offset <
	        ZIP_LOCAL_HEADER_SIZE + path_length)
		return fail_invalid();
	uint8_t header_and_name[ZIP_LOCAL_HEADER_SIZE + ARCHIVE_PATH_MAX];
	if (read_exact_at(archive->pin, entry->local_header_offset,
	                  header_and_name, ZIP_LOCAL_HEADER_SIZE + path_length) != 0)
		return -1;
	const uint8_t *header = header_and_name;
	uint16_t name_length = read_le16(header + 26);
	uint16_t extra_length = read_le16(header + 28);
	if (read_le32(header) != ZIP_LOCAL_HEADER_SIGNATURE ||
	    (read_le16(header + 6) & ZIP_FLAG_ENCRYPTED) ||
	    read_le16(header + 8) != ZIP_METHOD_STORED ||
	    name_length != path_length)
		return fail_invalid();
	if (memcmp(header_and_name + ZIP_LOCAL_HEADER_SIZE, entry->path, path_length) != 0)
		return fail_invalid();
	uint64_t data_offset = entry->local_header_offset + ZIP_LOCAL_HEADER_SIZE +
		name_length + extra_length;
	if (data_offset > archive->central_directory_offset ||
	    entry->size > archive->central_directory_offset - data_offset)
		return fail_invalid();
	if (!archive_pin_unchanged(archive))
		return -1;
	atomic_store_explicit(
		&archive->data_offsets[idx], data_offset, memory_order_release);
	extent->offset = data_offset;
	extent->length = entry->size;
	return 0;
}

FILE *kiki_host_archive_open_member(
	const kiki_host_archive_t *archive, const kiki_host_archive_entry_t *entry,
	kiki_host_archive_extent_t *extent)
{
	kiki_host_archive_extent_t resolved;
	if (!extent)
		extent = &resolved;
	if (kiki_host_archive_member_extent(archive, entry, extent) != 0)
		return NULL;
	if (entry->kind != KIKI_HOST_ARCHIVE_FILE) {
		errno = ELOOP;
		return NULL;
	}
#if defined(_WIN32)
	archive_handle_t handle = archive->host_path_wide
		? open_archive_handle_wide(archive->host_path_wide)
		: open_archive_handle(archive->host_path);
#else
	archive_handle_t handle = open_archive_handle(archive->host_path);
#endif
	if (handle == ARCHIVE_INVALID_HANDLE)
		return NULL;
	archive_file_facts_t open_facts;
	if (archive_handle_facts(handle, &open_facts) != 0) {
		int saved_errno = errno;
		close_archive_handle(handle);
		errno = saved_errno;
		return NULL;
	}
	if (!archive_facts_equal(&archive->facts, &open_facts)) {
		close_archive_handle(handle);
		errno = ARCHIVE_REPLACED_ERROR;
		return NULL;
	}
	FILE *stream = stream_from_handle(handle);
	if (!stream)
		return NULL;
#if !defined(__GLIBC__)
	/* Use up to a 64 KiB stdio buffer for larger members instead of the 4 KiB
	 * CRT default (MSVC UCRT / macOS / musl). glibc ignores `size` when
	 * buf == NULL and requires a caller-owned buffer that outlives fclose(). */
	if (extent->length > 4096u) {
		size_t buf_size = extent->length >= 65536u
			? 65536u
			: (size_t)((extent->length + 4095u) & ~UINT64_C(4095));
		(void)setvbuf(stream, NULL, _IOFBF, buf_size);
	}
#endif
	if (seek_stream(stream, extent->offset) != 0) {
		int saved_errno = errno;
		fclose(stream);
		errno = saved_errno;
		return NULL;
	}
	return stream;
}

static int reserve_link_cache_bytes(
	const kiki_host_archive_t *archive, size_t bytes)
{
	_Atomic size_t *counter =
		(_Atomic size_t *)&((kiki_host_archive_t *)archive)->link_cache_bytes;
	size_t current = atomic_load_explicit(counter, memory_order_relaxed);
	for (;;) {
		if (bytes > ARCHIVE_LINK_CACHE_BYTES_MAX ||
		    current > ARCHIVE_LINK_CACHE_BYTES_MAX - bytes)
			return 0;
		if (atomic_compare_exchange_weak_explicit(
		        counter, &current, current + bytes,
		        memory_order_relaxed, memory_order_relaxed))
			return 1;
	}
}

static void release_link_cache_bytes(
	const kiki_host_archive_t *archive, size_t bytes)
{
	_Atomic size_t *counter =
		(_Atomic size_t *)&((kiki_host_archive_t *)archive)->link_cache_bytes;
	atomic_fetch_sub_explicit(counter, bytes, memory_order_relaxed);
}

int kiki_host_archive_read(
	const kiki_host_archive_t *archive, const kiki_host_archive_entry_t *entry,
	uint64_t position, void *buffer, size_t capacity, size_t *count)
{
	uint32_t idx = kiki_host_archive_entry_index(archive, entry);
	if (!buffer || !count || idx == KIKI_HOST_ARCHIVE_NONE) {
		errno = EINVAL;
		return -1;
	}
	if (entry->kind == KIKI_HOST_ARCHIVE_SYMLINK && archive->link_targets) {
		char *cached = atomic_load_explicit(
			&archive->link_targets[idx], memory_order_acquire);
		if (cached) {
			if (!archive_pin_unchanged(archive))
				return -1;
			uint64_t available = position < entry->size
				? entry->size - position : 0u;
			size_t length = available < capacity ? (size_t)available : capacity;
			if (length)
				memcpy(buffer, cached + position, length);
			*count = length;
			return 0;
		}
		kiki_host_archive_extent_t extent;
		if (kiki_host_archive_member_extent(archive, entry, &extent) != 0)
			return -1;
		size_t alloc_bytes = (size_t)extent.length + 1u;
		if (reserve_link_cache_bytes(archive, alloc_bytes)) {
			char *target = (char *)malloc(alloc_bytes);
			if (target) {
				if (extent.length &&
				    read_exact_at(archive->pin, extent.offset, target,
				                  (size_t)extent.length) != 0) {
					int saved_errno = errno;
					free(target);
					release_link_cache_bytes(archive, alloc_bytes);
					errno = saved_errno;
					return -1;
				}
				if (!archive_pin_unchanged(archive)) {
					int saved_errno = errno;
					free(target);
					release_link_cache_bytes(archive, alloc_bytes);
					errno = saved_errno;
					return -1;
				}
				target[extent.length] = '\0';
				char *expected = NULL;
				if (atomic_compare_exchange_strong_explicit(
				        &archive->link_targets[idx], &expected, target,
				        memory_order_acq_rel, memory_order_acquire)) {
					cached = target;
				} else {
					free(target);
					release_link_cache_bytes(archive, alloc_bytes);
					cached = expected;
				}
				uint64_t available = position < extent.length
					? extent.length - position : 0u;
				size_t length = available < capacity ? (size_t)available : capacity;
				if (length)
					memcpy(buffer, cached + position, length);
				*count = length;
				return 0;
			}
			release_link_cache_bytes(archive, alloc_bytes);
		}
		/* Cache cap exceeded or allocation failed: fall back to direct
		 * allocation-free positional read. */
		uint64_t available = position < extent.length ? extent.length - position : 0u;
		size_t length = available < capacity ? (size_t)available : capacity;
		if (length && read_exact_at(archive->pin, extent.offset + position,
		                            buffer, length) != 0)
			return -1;
		*count = length;
		return 0;
	}
	kiki_host_archive_extent_t extent;
	if (kiki_host_archive_member_extent(archive, entry, &extent) != 0)
		return -1;
	uint64_t available = position < extent.length ? extent.length - position : 0;
	size_t length = available < capacity ? (size_t)available : capacity;
	if (length && read_exact_at(archive->pin, extent.offset + position,
	                            buffer, length) != 0)
		return -1;
	*count = length;
	return 0;
}
