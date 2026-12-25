#include "host/host_fs.h"
#include "host/host_archive.h"
#include "host/host_fs_archive.h"
#include "host/utf8_path.h"

#include <errno.h>
#include <stdatomic.h>
#include <stdlib.h>
#include <string.h>
#include <time.h>

#if defined(_WIN32)
#include <fcntl.h>
#include <io.h>
#include <windows.h>
#include <winternl.h>
#else
#include <dirent.h>
#include <fcntl.h>
#include <limits.h>
#include <sys/stat.h>
#include <sys/statvfs.h>
#include <sys/file.h>
#include <sys/types.h>
#include <unistd.h>
#endif
#include "host/host_spin.h"

/* Per-platform implementations, renamed so the shared wrappers at the end of
 * this file can own the public kiki_host_fs_* entry points: the probe cache,
 * and the dispatch of archive-backed roots to host_fs_archive.c. */
static int host_fs_root_init_uncached(
	kiki_host_fs_root_t *root, const char *path, int create);
static void host_fs_root_destroy_uncached(kiki_host_fs_root_t *root);
static int host_fs_roots_overlap_uncached(
	const kiki_host_fs_root_t *first, const kiki_host_fs_root_t *second);
/* 1 when the host file lies beneath a directory root, 0 when not. */
static int host_fs_file_beneath_root(
	const kiki_host_fs_root_t *root, const char *path_utf8);
static int host_fs_lock_uncached(
	const kiki_host_fs_root_t *root, const char *relative,
	kiki_host_fs_lock_t *lock);
static int host_fs_space_uncached(
	const kiki_host_fs_root_t *root, const char *relative, int follow_links,
	kiki_host_fs_space_t *space);
static int host_fs_directory_open_uncached(
	const kiki_host_fs_root_t *root, const char *relative, int follow_links,
	kiki_host_fs_directory_t **result);
static int host_fs_directory_next_uncached(
	kiki_host_fs_directory_t *directory, char *name, size_t capacity,
	uint8_t *type, uint64_t *identity);
static int host_fs_directory_metadata_uncached(
	kiki_host_fs_directory_t *directory, kiki_host_fs_metadata_t *metadata);
static int host_fs_directory_space_uncached(
	kiki_host_fs_directory_t *directory, kiki_host_fs_space_t *space);
static void host_fs_directory_close_uncached(kiki_host_fs_directory_t *directory);
static int host_fs_metadata_uncached(
	const kiki_host_fs_root_t *root, const char *relative, int follow_links,
	kiki_host_fs_metadata_t *metadata);
static int host_fs_lstat_uncached(
	const kiki_host_fs_root_t *root, const char *relative,
	kiki_host_fs_metadata_t *metadata);
static int host_fs_readlink_uncached(
	const kiki_host_fs_root_t *root, const char *relative,
	char *target, size_t capacity, size_t *length);
static FILE *host_fs_open_uncached(
	const kiki_host_fs_root_t *root, const char *relative, int follow_links,
	const char *mode);
static int host_fs_set_times_uncached(
	const kiki_host_fs_root_t *root, const char *relative, int follow_links,
	const kiki_host_fs_time_update_t times[2]);
static int host_fs_stream_set_times_uncached(
	FILE *stream, const kiki_host_fs_time_update_t times[2]);
static int host_fs_stream_chmod_uncached(FILE *stream, uint32_t mode);
static int host_fs_mkdir_uncached(
	const kiki_host_fs_root_t *root, const char *relative, uint32_t mode);
static int host_fs_unlink_uncached(
	const kiki_host_fs_root_t *root, const char *relative);
static int host_fs_rmdir_uncached(
	const kiki_host_fs_root_t *root, const char *relative);
static int host_fs_rename_uncached(
	const kiki_host_fs_root_t *root, const char *source,
	const char *destination, int replace);
static int host_fs_link_uncached(
	const kiki_host_fs_root_t *root, const char *source,
	const char *destination);
static int host_fs_chmod_uncached(
	const kiki_host_fs_root_t *root, const char *relative, uint32_t mode,
	int is_directory);
static int host_fs_directory_set_times_uncached(
	kiki_host_fs_directory_t *directory,
	const kiki_host_fs_time_update_t times[2]);
static int host_fs_directory_chmod_uncached(
	kiki_host_fs_directory_t *directory, uint32_t mode);
/* Probe-cache invalidation (defined with the cache at the end of the file);
 * called by any in-place code path that can materialize a file. */
static void probe_root_bump(const kiki_host_fs_root_t *root);

static int valid_relative(const char *relative)
{
	if (!relative || !relative[0] || relative[0] == '/' ||
	    relative[0] == '\\') {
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

static uint64_t hash_identity_words(const uint64_t words[2])
{
	uint64_t hash = UINT64_C(1469598103934665603);
	const uint8_t *bytes = (const uint8_t *)words;
	for (size_t index = 0; index < sizeof(uint64_t) * 2u; index++) {
		hash ^= bytes[index];
		hash *= UINT64_C(1099511628211);
	}
	return hash ? hash : 1u;
}

#if defined(_WIN32)

#ifndef OBJ_DONT_REPARSE
#define OBJ_DONT_REPARSE 0x00001000L
#endif
#ifndef FILE_OPEN_REPARSE_POINT
#define FILE_OPEN_REPARSE_POINT 0x00200000
#endif
#ifndef FILE_READ_ONLY_VOLUME
#define FILE_READ_ONLY_VOLUME 0x00080000
#endif

struct kiki_host_fs_directory {
	/* Set for an archive-backed root's directory; the other fields are then
	 * unused and the shared wrappers dispatch to host_fs_archive.c. */
	struct host_fs_archive_directory *archive;
	HANDLE handle;
	uint32_t volume_serial;
	const FILE_ID_BOTH_DIR_INFO *current;
	_Alignas(8) unsigned char buffer[65536];
	DWORD offset;
	DWORD available;
	int restart;
	int exhausted;
};

typedef NTSTATUS (NTAPI *kiki_nt_create_file_t)(
	PHANDLE, ACCESS_MASK, POBJECT_ATTRIBUTES, PIO_STATUS_BLOCK,
	PLARGE_INTEGER, ULONG, ULONG, ULONG, ULONG, PVOID, ULONG);
typedef NTSTATUS (NTAPI *kiki_nt_set_information_file_t)(
	HANDLE, PIO_STATUS_BLOCK, PVOID, ULONG, FILE_INFORMATION_CLASS);
typedef NTSTATUS (NTAPI *kiki_nt_query_volume_information_file_t)(
	HANDLE, PIO_STATUS_BLOCK, PVOID, ULONG, ULONG);
typedef ULONG (WINAPI *kiki_rtl_status_to_dos_error_t)(NTSTATUS);

typedef struct {
	LARGE_INTEGER total_allocation_units;
	LARGE_INTEGER available_allocation_units;
	ULONG sectors_per_allocation_unit;
	ULONG bytes_per_sector;
} kiki_file_fs_size_information_t;

typedef struct {
	ULONG filesystem_attributes;
	LONG maximum_component_name_length;
	ULONG filesystem_name_length;
	wchar_t filesystem_name[64];
} kiki_file_fs_attribute_information_t;

static INIT_ONCE nt_once = INIT_ONCE_STATIC_INIT;
static kiki_nt_create_file_t nt_create;
static kiki_rtl_status_to_dos_error_t nt_to_dos;

static BOOL CALLBACK resolve_nt_files(PINIT_ONCE once, PVOID parameter, PVOID *context)
{
	(void)once;
	(void)parameter;
	(void)context;
	HMODULE module = GetModuleHandleW(L"ntdll.dll");
	if (module) {
		nt_create = (kiki_nt_create_file_t)(void *)GetProcAddress(module, "NtCreateFile");
		nt_to_dos = (kiki_rtl_status_to_dos_error_t)(void *)GetProcAddress(module, "RtlNtStatusToDosError");
	}
	return TRUE;
}

static kiki_nt_create_file_t nt_create_file(void)
{
	InitOnceExecuteOnce(&nt_once, resolve_nt_files, NULL, NULL);
	return nt_create;
}

static void windows_errno(DWORD error)
{
	switch (error) {
	case ERROR_FILE_NOT_FOUND:
	case ERROR_PATH_NOT_FOUND: errno = ENOENT; break;
	case ERROR_ACCESS_DENIED:
	case ERROR_SHARING_VIOLATION: errno = EACCES; break;
	case ERROR_ALREADY_EXISTS:
	case ERROR_FILE_EXISTS: errno = EEXIST; break;
	case ERROR_DIR_NOT_EMPTY: errno = ENOTEMPTY; break;
	case ERROR_DIRECTORY: errno = ENOTDIR; break;
	case ERROR_NOT_SAME_DEVICE: errno = EXDEV; break;
	case ERROR_DISK_FULL: errno = ENOSPC; break;
	default: errno = EIO; break;
	}
}

static void windows_file_time(
	LARGE_INTEGER value, int64_t *seconds, uint32_t *nanoseconds)
{
	const int64_t epoch = INT64_C(116444736000000000);
	const int64_t ticks_per_second = INT64_C(10000000);
	int64_t delta = value.QuadPart - epoch;
	int64_t whole = delta / ticks_per_second;
	int64_t remainder = delta % ticks_per_second;
	if (remainder < 0) {
		whole--;
		remainder += ticks_per_second;
	}
	*seconds = whole;
	*nanoseconds = (uint32_t)remainder * 100u;
}

/* exFAT rejects FileAttributeTagInfo with ERROR_INVALID_PARAMETER. The
 * directory and reparse bits are in FileBasicInfo on both NTFS and exFAT.
 * Always query the opened handle so a renamed path cannot change the result. */
static BOOL windows_basic_info(HANDLE handle, FILE_BASIC_INFO *basic)
{
	return GetFileInformationByHandleEx(
		handle, FileBasicInfo, basic, sizeof(*basic));
}

static int windows_metadata_from_handle(
	HANDLE handle, kiki_host_fs_metadata_t *metadata, DWORD *attributes)
{
	FILE_STANDARD_INFO standard;
	FILE_BASIC_INFO basic;
	BY_HANDLE_FILE_INFORMATION information;
	if (!GetFileInformationByHandleEx(
	        handle, FileStandardInfo, &standard, sizeof(standard)) ||
	    !windows_basic_info(handle, &basic) ||
	    !GetFileInformationByHandle(handle, &information)) {
		windows_errno(GetLastError());
		return -1;
	}
	if (attributes) *attributes = basic.FileAttributes;
	memset(metadata, 0, sizeof(*metadata));
	metadata->size = standard.EndOfFile.QuadPart > 0
		? (uint64_t)standard.EndOfFile.QuadPart : 0;
	metadata->blocks = standard.AllocationSize.QuadPart > 0
		? ((uint64_t)standard.AllocationSize.QuadPart + 511u) / 512u : 0;
	metadata->block_size = 4096u;
	metadata->link_count = standard.NumberOfLinks;
	metadata->is_directory = standard.Directory != 0;
	metadata->mode = (metadata->is_directory ? 0040000u : 0100000u) |
		(metadata->is_directory
			? ((basic.FileAttributes & FILE_ATTRIBUTE_READONLY)
				? 0555u : 0777u)
			: ((basic.FileAttributes & FILE_ATTRIBUTE_READONLY)
				? 0444u : 0666u));
	uint64_t words[2] = {
		(uint64_t)information.dwVolumeSerialNumber,
		((uint64_t)information.nFileIndexHigh << 32u) |
			information.nFileIndexLow
	};
	metadata->identity = hash_identity_words(words);
	windows_file_time(
		basic.LastAccessTime, &metadata->access_seconds,
		&metadata->access_nanoseconds);
	windows_file_time(
		basic.LastWriteTime, &metadata->modification_seconds,
		&metadata->modification_nanoseconds);
	windows_file_time(
		basic.ChangeTime, &metadata->change_seconds,
		&metadata->change_nanoseconds);
	metadata->has_timestamps = 1;
	if (basic.CreationTime.QuadPart != 0) {
		windows_file_time(
			basic.CreationTime, &metadata->birth_seconds,
			&metadata->birth_nanoseconds);
		metadata->has_birth_time = 1;
	}
	return 0;
}

static int nt_status_errno(NTSTATUS status)
{
	InitOnceExecuteOnce(&nt_once, resolve_nt_files, NULL, NULL);
	ULONG error = nt_to_dos ? nt_to_dos(status) : ERROR_ACCESS_DENIED;
	windows_errno((DWORD)error);
	return -1;
}

static wchar_t *relative_wide(const char *relative, UNICODE_STRING *name)
{
	if (!valid_relative(relative)) return NULL;
	wchar_t *wide = kiki_utf8_windows(relative);
	if (!wide) return NULL;
	wchar_t *cursor = wide;
	for (; *cursor; cursor++)
		if (*cursor == L'/') *cursor = L'\\';
	size_t length = (size_t)(cursor - wide);
	if (length > UINT16_MAX / sizeof(wchar_t)) {
		free(wide);
		errno = ENAMETOOLONG;
		return NULL;
	}
	name->Buffer = wide;
	name->Length = (USHORT)(length * sizeof(wchar_t));
	name->MaximumLength = name->Length;
	return wide;
}

static int path_beneath(const wchar_t *root, const wchar_t *path)
{
	size_t length = wcslen(root);
	/* Handle-derived NT paths retain the filesystem's canonical spelling. A
	 * case-sensitive comparison avoids accepting sibling names on directories
	 * which have NTFS per-directory case sensitivity enabled. */
	return wcsncmp(root, path, length) == 0 &&
	       (path[length] == L'\0' || path[length] == L'\\' ||
	        path[length] == L'/');
}

static wchar_t *final_path(HANDLE handle)
{
	DWORD required = GetFinalPathNameByHandleW(
		handle, NULL, 0, FILE_NAME_NORMALIZED);
	if (!required || (size_t)required > SIZE_MAX / sizeof(wchar_t)) {
		windows_errno(GetLastError());
		return NULL;
	}
	wchar_t *path = (wchar_t *)malloc((size_t)required * sizeof(wchar_t));
	if (!path) { errno = ENOMEM; return NULL; }
	DWORD length = GetFinalPathNameByHandleW(
		handle, path, required, FILE_NAME_NORMALIZED);
	if (!length || length >= required) {
		DWORD error = GetLastError();
		free(path);
		windows_errno(error ? error : ERROR_FILENAME_EXCED_RANGE);
		return NULL;
	}
	return path;
}

static int check_open_path(
	const kiki_host_fs_root_t *root, HANDLE handle, kiki_host_fs_image_read_t *read)
{
	/* Resolve both live handles on every open, including after a rename.
	 * Most paths fit on the stack. Asking for NT device names also avoids
	 * translating the same volume to a drive letter for every asset. */
	wchar_t root_name[512], object_name[512];
	const DWORD flags = FILE_NAME_NORMALIZED | VOLUME_NAME_NT;
	uint64_t start = read ? read->now_ms() : 0;
	DWORD root_length = GetFinalPathNameByHandleW(
		(HANDLE)root->handle, root_name, ARRAYSIZE(root_name), flags);
	uint64_t root_done = read ? read->now_ms() : 0;
	DWORD object_length = GetFinalPathNameByHandleW(
		handle, object_name, ARRAYSIZE(object_name), flags);
	if (read) {
		read->root_ms += root_done - start;
		read->path_ms += read->now_ms() - root_done;
	}
	if (root_length && root_length < ARRAYSIZE(root_name) &&
	    object_length && object_length < ARRAYSIZE(object_name)) {
		int beneath = path_beneath(root_name, object_name);
		if (!beneath) errno = EACCES;
		return beneath;
	}
	/* Long paths and providers without NT names use the original pair of
	 * dynamically sized queries. Never compare different name formats. */
	if (read) start = read->now_ms();
	wchar_t *root_path = final_path((HANDLE)root->handle);
	wchar_t *object_path = final_path(handle);
	if (read) read->fallback_ms += read->now_ms() - start;
	int beneath = root_path && object_path &&
		path_beneath(root_path, object_path);
	free(object_path);
	free(root_path);
	if (!beneath) errno = EACCES;
	return beneath;
}

static int handle_beneath_root(const kiki_host_fs_root_t *root, HANDLE handle)
{
	return check_open_path(root, handle, NULL);
}

static HANDLE open_relative_timed(
	const kiki_host_fs_root_t *root, const char *relative,
	ACCESS_MASK access, ULONG disposition, ULONG options, int follow_links,
	kiki_host_fs_image_read_t *read)
{
	if (!root || !root->initialized)
		return INVALID_HANDLE_VALUE;
	UNICODE_STRING name;
	wchar_t *wide = relative_wide(relative, &name);
	if (!wide) return INVALID_HANDLE_VALUE;
	kiki_nt_create_file_t create = nt_create_file();
	if (!create) {
		free(wide);
		errno = ENOSYS;
		return INVALID_HANDLE_VALUE;
	}
	OBJECT_ATTRIBUTES attributes;
	InitializeObjectAttributes(
		&attributes, &name,
		OBJ_CASE_INSENSITIVE | (follow_links ? 0 : OBJ_DONT_REPARSE),
		(HANDLE)root->handle, NULL);
	IO_STATUS_BLOCK status_block;
	HANDLE handle = INVALID_HANDLE_VALUE;
	uint64_t start = read ? read->now_ms() : 0;
	NTSTATUS status = create(
		&handle, access, &attributes, &status_block, NULL,
		FILE_ATTRIBUTE_NORMAL,
		FILE_SHARE_READ | FILE_SHARE_WRITE | FILE_SHARE_DELETE,
		disposition,
		options | FILE_SYNCHRONOUS_IO_NONALERT |
			(follow_links ? 0 : FILE_OPEN_REPARSE_POINT),
		NULL, 0);
	if (read) read->create_ms += read->now_ms() - start;
	if (status < 0) {
		free(wide);
		nt_status_errno(status);
		return INVALID_HANDLE_VALUE;
	}
	free(wide);
	FILE_BASIC_INFO basic;
	/* Following links checks the final handle below. Only no-follow opens
	 * consume the reparse bit. */
	if (!follow_links && !windows_basic_info(handle, &basic)) {
		DWORD error = GetLastError();
		CloseHandle(handle);
		windows_errno(error);
		return INVALID_HANDLE_VALUE;
	}
	if (!follow_links && (basic.FileAttributes & FILE_ATTRIBUTE_REPARSE_POINT)) {
		CloseHandle(handle);
		errno = ELOOP;
		return INVALID_HANDLE_VALUE;
	}
	if (!check_open_path(root, handle, read)) {
		CloseHandle(handle);
		return INVALID_HANDLE_VALUE;
	}
	return handle;
}

static HANDLE open_relative(
	const kiki_host_fs_root_t *root, const char *relative,
	ACCESS_MASK access, ULONG disposition, ULONG options, int follow_links)
{
	return open_relative_timed(root, relative, access, disposition, options, follow_links, NULL);
}

static HANDLE open_nofollow_final_access(
	const kiki_host_fs_root_t *root, const char *relative, ACCESS_MASK access)
{
	if (!root || !root->initialized || !valid_relative(relative))
		return INVALID_HANDLE_VALUE;
	const char *slash = strrchr(relative, '/');
	const char *backslash = strrchr(relative, '\\');
	if (!slash || (backslash && backslash > slash))
		slash = backslash;
	char parent_path[KIKI_HOST_FS_PATH_MAX];
	const char *name = relative;
	HANDLE parent = (HANDLE)root->handle;
	int close_parent = 0;
	if (slash) {
		size_t length = (size_t)(slash - relative);
		if (!length || length >= sizeof(parent_path)) {
			errno = EINVAL;
			return INVALID_HANDLE_VALUE;
		}
		memcpy(parent_path, relative, length);
		parent_path[length] = '\0';
		name = slash + 1;
		parent = open_relative(
			root, parent_path,
			FILE_LIST_DIRECTORY | FILE_READ_ATTRIBUTES | SYNCHRONIZE,
			FILE_OPEN, FILE_DIRECTORY_FILE, 1);
		if (parent == INVALID_HANDLE_VALUE)
			return INVALID_HANDLE_VALUE;
		close_parent = 1;
	}
	UNICODE_STRING unicode_name;
	wchar_t *wide = relative_wide(name, &unicode_name);
	kiki_nt_create_file_t create = nt_create_file();
	if (!wide || !create) {
		free(wide);
		if (close_parent) CloseHandle(parent);
		if (!create) errno = ENOSYS;
		return INVALID_HANDLE_VALUE;
	}
	OBJECT_ATTRIBUTES attributes;
	InitializeObjectAttributes(
		&attributes, &unicode_name,
		OBJ_CASE_INSENSITIVE, parent, NULL);
	IO_STATUS_BLOCK status_block;
	HANDLE handle = INVALID_HANDLE_VALUE;
	NTSTATUS status = create(
		&handle, access | FILE_READ_ATTRIBUTES | FILE_READ_EA | SYNCHRONIZE,
		&attributes, &status_block, NULL, FILE_ATTRIBUTE_NORMAL,
		FILE_SHARE_READ | FILE_SHARE_WRITE | FILE_SHARE_DELETE,
		FILE_OPEN,
		FILE_SYNCHRONOUS_IO_NONALERT | FILE_OPEN_REPARSE_POINT,
		NULL, 0);
	free(wide);
	if (close_parent) CloseHandle(parent);
	if (status < 0) {
		nt_status_errno(status);
		return INVALID_HANDLE_VALUE;
	}
	if (!handle_beneath_root(root, handle)) {
		CloseHandle(handle);
		return INVALID_HANDLE_VALUE;
	}
	return handle;
}

static HANDLE open_nofollow_final(
	const kiki_host_fs_root_t *root, const char *relative)
{
	return open_nofollow_final_access(root, relative, 0);
}

typedef struct {
	DWORD tag;
	WORD data_length;
	WORD reserved;
	union {
		struct {
			WORD substitute_offset;
			WORD substitute_length;
			WORD print_offset;
			WORD print_length;
			DWORD flags;
			WCHAR path[1];
		} symlink;
		struct {
			WORD substitute_offset;
			WORD substitute_length;
			WORD print_offset;
			WORD print_length;
			WCHAR path[1];
		} mount_point;
		unsigned char generic[1];
	} value;
} kiki_reparse_data_t;

static int readlink_handle(
	HANDLE handle, char *target, size_t capacity, size_t *length)
{
	if (!target || !capacity || !length) {
		errno = EINVAL;
		return -1;
	}
	unsigned char storage[MAXIMUM_REPARSE_DATA_BUFFER_SIZE];
	DWORD returned = 0;
	if (!DeviceIoControl(
	        handle, FSCTL_GET_REPARSE_POINT, NULL, 0,
	        storage, sizeof(storage), &returned, NULL)) {
		windows_errno(GetLastError());
		return -1;
	}
	kiki_reparse_data_t *data = (kiki_reparse_data_t *)storage;
	const WCHAR *wide = NULL;
	size_t wide_length = 0;
	if (data->tag == IO_REPARSE_TAG_SYMLINK) {
		WORD offset = data->value.symlink.print_length
			? data->value.symlink.print_offset
			: data->value.symlink.substitute_offset;
		WORD bytes = data->value.symlink.print_length
			? data->value.symlink.print_length
			: data->value.symlink.substitute_length;
		wide = data->value.symlink.path + offset / sizeof(WCHAR);
		wide_length = bytes / sizeof(WCHAR);
	} else if (data->tag == IO_REPARSE_TAG_MOUNT_POINT) {
		WORD offset = data->value.mount_point.print_length
			? data->value.mount_point.print_offset
			: data->value.mount_point.substitute_offset;
		WORD bytes = data->value.mount_point.print_length
			? data->value.mount_point.print_length
			: data->value.mount_point.substitute_length;
		wide = data->value.mount_point.path + offset / sizeof(WCHAR);
		wide_length = bytes / sizeof(WCHAR);
	} else {
		errno = EINVAL;
		return -1;
	}
	int required = WideCharToMultiByte(
		CP_UTF8, WC_ERR_INVALID_CHARS, wide, (int)wide_length,
		NULL, 0, NULL, NULL);
	if (required <= 0) {
		windows_errno(GetLastError());
		return -1;
	}
	if ((size_t)required >= capacity) {
		errno = ENAMETOOLONG;
		return -1;
	}
	int written = WideCharToMultiByte(
		CP_UTF8, WC_ERR_INVALID_CHARS, wide, (int)wide_length,
		target, required, NULL, NULL);
	if (written != required) {
		windows_errno(GetLastError());
		return -1;
	}
	for (int index = 0; index < written; index++)
		if (target[index] == '\\') target[index] = '/';
	target[written] = '\0';
	*length = (size_t)written;
	return 0;
}

int host_fs_root_init_uncached(
	kiki_host_fs_root_t *root, const char *path, int create)
{
	if (!root || !path || !path[0]) {
		errno = EINVAL;
		return -1;
	}
	memset(root, 0, sizeof(*root));
	root->handle = INVALID_HANDLE_VALUE;
	root->path_wide = kiki_path_windows_extended(path);
	if (!root->path_wide)
		return -1;
	if (create && !CreateDirectoryW(root->path_wide, NULL) &&
	    GetLastError() != ERROR_ALREADY_EXISTS) {
		windows_errno(GetLastError());
		free(root->path_wide);
		root->path_wide = NULL;
		return -1;
	}
	DWORD attributes = GetFileAttributesW(root->path_wide);
	if (attributes == INVALID_FILE_ATTRIBUTES ||
	    !(attributes & FILE_ATTRIBUTE_DIRECTORY) ||
	    (attributes & FILE_ATTRIBUTE_REPARSE_POINT)) {
		errno = attributes == INVALID_FILE_ATTRIBUTES ? ENOENT : ELOOP;
		free(root->path_wide);
		root->path_wide = NULL;
		return -1;
	}
	HANDLE handle = CreateFileW(
		root->path_wide, FILE_LIST_DIRECTORY | FILE_READ_ATTRIBUTES,
		FILE_SHARE_READ | FILE_SHARE_WRITE | FILE_SHARE_DELETE, NULL,
		OPEN_EXISTING, FILE_FLAG_BACKUP_SEMANTICS | FILE_FLAG_OPEN_REPARSE_POINT,
		NULL);
	if (handle == INVALID_HANDLE_VALUE) {
		windows_errno(GetLastError());
		free(root->path_wide);
		root->path_wide = NULL;
		return -1;
	}
	FILE_BASIC_INFO basic;
	FILE_STANDARD_INFO standard;
	if (!windows_basic_info(handle, &basic) ||
	    !GetFileInformationByHandleEx(
	        handle, FileStandardInfo, &standard, sizeof(standard)) ||
	    !standard.Directory ||
	    (basic.FileAttributes & FILE_ATTRIBUTE_REPARSE_POINT)) {
		CloseHandle(handle);
		free(root->path_wide);
		root->path_wide = NULL;
		errno = ELOOP;
		return -1;
	}
	root->final_path = final_path(handle);
	if (!root->final_path) {
		CloseHandle(handle);
		free(root->path_wide);
		root->path_wide = NULL;
		return -1;
	}
	if (strlen(path) < sizeof(root->path)) strcpy(root->path, path);
	root->handle = handle;
	root->initialized = 1;
	return 0;
}

void host_fs_root_destroy_uncached(kiki_host_fs_root_t *root)
{
	if (!root) return;
	if (root->initialized && root->handle != INVALID_HANDLE_VALUE)
		CloseHandle((HANDLE)root->handle);
	free(root->final_path);
	free(root->path_wide);
	memset(root, 0, sizeof(*root));
}

int host_fs_roots_overlap_uncached(
	const kiki_host_fs_root_t *first, const kiki_host_fs_root_t *second)
{
	if (!first || !second || !first->initialized || !second->initialized ||
	    !first->final_path || !second->final_path) {
		errno = EINVAL;
		return -1;
	}
	return path_beneath(first->final_path, second->final_path) ||
	       path_beneath(second->final_path, first->final_path);
}

int host_fs_file_beneath_root(
	const kiki_host_fs_root_t *root, const char *path_utf8)
{
	if (!root || !root->initialized || !root->final_path || !path_utf8) {
		errno = EINVAL;
		return -1;
	}
	wchar_t *wide = kiki_path_windows_extended(path_utf8);
	if (!wide)
		return -1;
	HANDLE handle = CreateFileW(
		wide, FILE_READ_ATTRIBUTES,
		FILE_SHARE_READ | FILE_SHARE_WRITE | FILE_SHARE_DELETE, NULL,
		OPEN_EXISTING, FILE_FLAG_BACKUP_SEMANTICS, NULL);
	DWORD error = GetLastError();
	free(wide);
	if (handle == INVALID_HANDLE_VALUE) {
		windows_errno(error);
		return -1;
	}
	wchar_t *object_path = final_path(handle);
	CloseHandle(handle);
	if (!object_path)
		return -1;
	int beneath = path_beneath(root->final_path, object_path);
	free(object_path);
	return beneath;
}

int host_fs_lock_uncached(
	const kiki_host_fs_root_t *root, const char *relative,
	kiki_host_fs_lock_t *lock)
{
	if (!lock) { errno = EINVAL; return -1; }
	memset(lock, 0, sizeof(*lock));
	probe_root_bump(root); /* "a+b" below can materialize the lock file */
	FILE *stream = host_fs_open_uncached(root, relative, 0, "a+b");
	probe_root_bump(root); /* close the pre-bump/operation race window */
	if (!stream) return -1;
	intptr_t descriptor = _fileno(stream);
	HANDLE handle = descriptor >= 0
		? (HANDLE)_get_osfhandle((int)descriptor) : INVALID_HANDLE_VALUE;
	OVERLAPPED overlap;
	memset(&overlap, 0, sizeof(overlap));
	if (handle == INVALID_HANDLE_VALUE ||
	    !LockFileEx(
	        handle, LOCKFILE_EXCLUSIVE_LOCK | LOCKFILE_FAIL_IMMEDIATELY,
	        0, MAXDWORD, MAXDWORD, &overlap)) {
		DWORD error = GetLastError();
		fclose(stream);
		windows_errno(error ? error : ERROR_LOCK_VIOLATION);
		return -1;
	}
	lock->stream = stream;
	lock->locked = 1;
	return 0;
}

void kiki_host_fs_unlock(kiki_host_fs_lock_t *lock)
{
	if (!lock) return;
	if (lock->locked && lock->stream) {
		intptr_t descriptor = _fileno(lock->stream);
		HANDLE handle = descriptor >= 0
			? (HANDLE)_get_osfhandle((int)descriptor) : INVALID_HANDLE_VALUE;
		OVERLAPPED overlap;
		memset(&overlap, 0, sizeof(overlap));
		if (handle != INVALID_HANDLE_VALUE)
			(void)UnlockFileEx(handle, 0, MAXDWORD, MAXDWORD, &overlap);
	}
	if (lock->stream) fclose(lock->stream);
	memset(lock, 0, sizeof(*lock));
}

int host_fs_metadata_uncached(
	const kiki_host_fs_root_t *root, const char *relative, int follow_links,
	kiki_host_fs_metadata_t *metadata)
{
	if (!metadata) { errno = EINVAL; return -1; }
	HANDLE handle = relative && !strcmp(relative, ".")
		? (HANDLE)root->handle
		: open_relative(
			root, relative, FILE_READ_ATTRIBUTES | SYNCHRONIZE, FILE_OPEN, 0,
			follow_links);
	if (handle == INVALID_HANDLE_VALUE) return -1;
	int result = windows_metadata_from_handle(handle, metadata, NULL);
	if (handle != root->handle) CloseHandle(handle);
	return result;
}

int host_fs_lstat_uncached(
	const kiki_host_fs_root_t *root, const char *relative,
	kiki_host_fs_metadata_t *metadata)
{
	if (!metadata) { errno = EINVAL; return -1; }
	if (relative && !strcmp(relative, "."))
		return host_fs_metadata_uncached(root, relative, 0, metadata);
	HANDLE handle = open_nofollow_final(root, relative);
	if (handle == INVALID_HANDLE_VALUE)
		return -1;
	DWORD attributes;
	if (windows_metadata_from_handle(handle, metadata, &attributes) != 0) {
		CloseHandle(handle);
		return -1;
	}
	if (attributes & FILE_ATTRIBUTE_REPARSE_POINT) {
		char target[KIKI_HOST_FS_PATH_MAX];
		size_t target_length = 0;
		if (readlink_handle(
		        handle, target, sizeof(target), &target_length) != 0) {
			CloseHandle(handle);
			return -1;
		}
		metadata->size = target_length;
		metadata->is_directory = 0;
		metadata->mode = 0120777u;
	}
	CloseHandle(handle);
	return 0;
}

int host_fs_readlink_uncached(
	const kiki_host_fs_root_t *root, const char *relative,
	char *target, size_t capacity, size_t *length)
{
	HANDLE handle = open_nofollow_final(root, relative);
	if (handle == INVALID_HANDLE_VALUE)
		return -1;
	int result = readlink_handle(handle, target, capacity, length);
	CloseHandle(handle);
	return result;
}

static FILE *stream_from_handle(HANDLE handle, const char *mode, int write,
	kiki_host_fs_image_read_t *read)
{
	uint64_t start = read ? read->now_ms() : 0;
	int descriptor = _open_osfhandle(
		(intptr_t)handle, (write ? _O_RDWR : _O_RDONLY) | _O_BINARY);
	if (read) read->descriptor_ms += read->now_ms() - start;
	if (descriptor < 0) { CloseHandle(handle); return NULL; }
	char stream_mode[16];
	size_t stream_length = 0;
	for (const char *cursor = mode; *cursor; cursor++)
		if (*cursor != 'x' && stream_length + 1u < sizeof(stream_mode))
			stream_mode[stream_length++] = *cursor;
	stream_mode[stream_length] = '\0';
	if (read) start = read->now_ms();
	FILE *file = _fdopen(descriptor, stream_mode);
	if (read) read->stream_ms += read->now_ms() - start;
	if (!file) { _close(descriptor); return NULL; }
	if (strchr(mode, 'a')) (void)_fseeki64(file, 0, SEEK_END);
	return file;
}

FILE *host_fs_open_uncached(
	const kiki_host_fs_root_t *root, const char *relative, int follow_links,
	const char *mode)
{
	if (!mode) { errno = EINVAL; return NULL; }
	int exclusive = strchr(mode, 'x') != NULL;
	int write = strchr(mode, 'w') || strchr(mode, 'a') || strchr(mode, '+');
	ACCESS_MASK access = GENERIC_READ;
	if (write) access |= GENERIC_WRITE;
	int may_create = strchr(mode, 'w') || strchr(mode, 'a');
	/* A host that opts in to positive caching guarantees an immutable
	 * tree. Its game assets never need a writable-attributes handle.
	 * Retain that capability for mutable state, even on read descriptors. */
	const ACCESS_MASK attributes = !write && root && root->cache_positives
		? 0 : FILE_WRITE_ATTRIBUTES;
	HANDLE handle = open_relative(
		root, relative, access | attributes | SYNCHRONIZE,
		exclusive ? FILE_CREATE : FILE_OPEN,
		FILE_NON_DIRECTORY_FILE, follow_links);
	if (handle == INVALID_HANDLE_VALUE && attributes && errno == EACCES)
		handle = open_relative(
			root, relative, access | SYNCHRONIZE,
			exclusive ? FILE_CREATE : FILE_OPEN,
			FILE_NON_DIRECTORY_FILE, follow_links);
	if (handle == INVALID_HANDLE_VALUE && may_create && errno == ENOENT)
		handle = open_relative(
			root, relative,
			access | FILE_WRITE_ATTRIBUTES | SYNCHRONIZE, FILE_CREATE,
			FILE_NON_DIRECTORY_FILE, follow_links);
	if (handle == INVALID_HANDLE_VALUE && may_create && errno == EACCES)
		handle = open_relative(
			root, relative, access | SYNCHRONIZE, FILE_CREATE,
			FILE_NON_DIRECTORY_FILE, follow_links);
	if (handle == INVALID_HANDLE_VALUE) return NULL;
	if (strchr(mode, 'w')) {
		LARGE_INTEGER beginning;
		beginning.QuadPart = 0;
		if (!SetFilePointerEx(handle, beginning, NULL, FILE_BEGIN) ||
		    !SetEndOfFile(handle)) {
			DWORD error = GetLastError();
			CloseHandle(handle);
			windows_errno(error);
			return NULL;
		}
	}
	return stream_from_handle(handle, mode, write, NULL);
}

int kiki_host_fs_stream_identity(FILE *stream, uint64_t *identity)
{
	if (!stream || !identity) { errno = EINVAL; return -1; }
	intptr_t descriptor = _get_osfhandle(_fileno(stream));
	if (descriptor == -1) { errno = EBADF; return -1; }
	BY_HANDLE_FILE_INFORMATION information;
	if (!GetFileInformationByHandle(
	        (HANDLE)descriptor, &information)) {
		windows_errno(GetLastError());
		return -1;
	}
	uint64_t words[2] = {
		(uint64_t)information.dwVolumeSerialNumber,
		((uint64_t)information.nFileIndexHigh << 32u) |
			information.nFileIndexLow
	};
	*identity = hash_identity_words(words);
	return 0;
}

int kiki_host_fs_stream_metadata(
	FILE *stream, kiki_host_fs_metadata_t *metadata)
{
	if (!stream || !metadata) { errno = EINVAL; return -1; }
	intptr_t descriptor = _get_osfhandle(_fileno(stream));
	if (descriptor == -1) { errno = EBADF; return -1; }
	return windows_metadata_from_handle((HANDLE)descriptor, metadata, NULL);
}

int kiki_host_fs_stream_sync(FILE *stream)
{
	if (!stream) { errno = EINVAL; return -1; }
	if (fflush(stream) != 0)
		return -1;
	intptr_t descriptor = _get_osfhandle(_fileno(stream));
	if (descriptor == -1) { errno = EBADF; return -1; }
	if (!FlushFileBuffers((HANDLE)descriptor)) {
		windows_errno(GetLastError());
		return -1;
	}
	return 0;
}

static int windows_time_value(
	const kiki_host_fs_time_update_t *update, FILETIME *storage,
	const FILETIME *now, const FILETIME **value)
{
	if (update->kind == KIKI_HOST_FS_TIME_OMIT) {
		*value = NULL;
		return 0;
	}
	if (update->kind == KIKI_HOST_FS_TIME_NOW) {
		*storage = *now;
		*value = storage;
		return 0;
	}
	if (update->kind != KIKI_HOST_FS_TIME_EXPLICIT ||
	    update->nanoseconds >= UINT32_C(1000000000) ||
	    update->seconds < INT64_C(-11644473600)) {
		errno = EINVAL;
		return -1;
	}
	const int64_t epoch = INT64_C(116444736000000000);
	const int64_t ticks_per_second = INT64_C(10000000);
	int64_t subsecond = (int64_t)(update->nanoseconds / 100u);
	if (update->seconds >
	    (INT64_MAX - epoch - subsecond) / ticks_per_second) {
		errno = EOVERFLOW;
		return -1;
	}
	int64_t ticks = update->seconds * ticks_per_second + epoch + subsecond;
	if (ticks == 0) {
		errno = EOVERFLOW;
		return -1;
	}
	ULARGE_INTEGER encoded;
	encoded.QuadPart = (uint64_t)ticks;
	storage->dwLowDateTime = encoded.LowPart;
	storage->dwHighDateTime = encoded.HighPart;
	*value = storage;
	return 0;
}

static int windows_set_times_handle(
	HANDLE handle, const kiki_host_fs_time_update_t times[2])
{
	FILETIME storage[2];
	FILETIME now;
	GetSystemTimeAsFileTime(&now);
	const FILETIME *access = NULL;
	const FILETIME *modification = NULL;
	if (windows_time_value(&times[0], &storage[0], &now, &access) != 0 ||
	    windows_time_value(
		    &times[1], &storage[1], &now, &modification) != 0)
		return -1;
	if (!SetFileTime(handle, NULL, access, modification)) {
		windows_errno(GetLastError());
		return -1;
	}
	return 0;
}

static int windows_chmod_handle(HANDLE handle, uint32_t mode)
{
	FILE_BASIC_INFO basic;
	int ok = windows_basic_info(handle, &basic);
	if (ok) {
		if (mode & 0222u) basic.FileAttributes &= ~FILE_ATTRIBUTE_READONLY;
		else basic.FileAttributes |= FILE_ATTRIBUTE_READONLY;
		if (!basic.FileAttributes) basic.FileAttributes = FILE_ATTRIBUTE_NORMAL;
		ok = SetFileInformationByHandle(
			handle, FileBasicInfo, &basic, sizeof(basic));
	}
	if (!ok) {
		windows_errno(GetLastError());
		return -1;
	}
	return 0;
}

static int windows_space_handle(HANDLE handle, kiki_host_fs_space_t *space)
{
	HMODULE module = GetModuleHandleW(L"ntdll.dll");
	kiki_nt_query_volume_information_file_t query = module
		? (kiki_nt_query_volume_information_file_t)(void *)
			GetProcAddress(module, "NtQueryVolumeInformationFile")
		: NULL;
	IO_STATUS_BLOCK status_block;
	kiki_file_fs_size_information_t size;
	kiki_file_fs_attribute_information_t attributes;
	NTSTATUS size_status = query
		? query(handle, &status_block, &size, sizeof(size),
		        3u) : (NTSTATUS)0xc0000002L;
	NTSTATUS attribute_status = query
		? query(handle, &status_block, &attributes, sizeof(attributes),
		        5u) : (NTSTATUS)0xc0000002L;
	if (size_status < 0) return nt_status_errno(size_status);
	if (attribute_status < 0) return nt_status_errno(attribute_status);
	memset(space, 0, sizeof(*space));
	space->block_size =
		(uint64_t)size.sectors_per_allocation_unit * size.bytes_per_sector;
	space->fragment_size = space->block_size;
	space->blocks = (uint64_t)size.total_allocation_units.QuadPart;
	space->blocks_free = (uint64_t)size.available_allocation_units.QuadPart;
	space->blocks_available = space->blocks_free;
	space->name_max = attributes.maximum_component_name_length > 0
		? (uint32_t)attributes.maximum_component_name_length : 255u;
	space->read_only =
		(attributes.filesystem_attributes & FILE_READ_ONLY_VOLUME) != 0;
	return space->block_size ? 0 : -1;
}

int host_fs_set_times_uncached(
	const kiki_host_fs_root_t *root, const char *relative, int follow_links,
	const kiki_host_fs_time_update_t times[2])
{
	if (!root || !root->initialized || !relative || !times) {
		errno = EINVAL;
		return -1;
	}
	HANDLE handle;
	if (!strcmp(relative, ".")) {
		handle = CreateFileW(
			root->path_wide, FILE_WRITE_ATTRIBUTES | FILE_READ_ATTRIBUTES |
				SYNCHRONIZE,
			FILE_SHARE_READ | FILE_SHARE_WRITE | FILE_SHARE_DELETE, NULL,
			OPEN_EXISTING,
			FILE_FLAG_BACKUP_SEMANTICS | FILE_FLAG_OPEN_REPARSE_POINT, NULL);
		if (handle == INVALID_HANDLE_VALUE) {
			windows_errno(GetLastError());
			return -1;
		}
		if (!handle_beneath_root(root, handle)) {
			CloseHandle(handle);
			return -1;
		}
	} else if (follow_links) {
		handle = open_relative(
			root, relative, FILE_WRITE_ATTRIBUTES | FILE_READ_ATTRIBUTES |
				SYNCHRONIZE,
			FILE_OPEN, 0, 1);
	} else {
		handle = open_nofollow_final_access(
			root, relative, FILE_WRITE_ATTRIBUTES);
	}
	if (handle == INVALID_HANDLE_VALUE)
		return -1;
	int result = windows_set_times_handle(handle, times);
	CloseHandle(handle);
	return result;
}

int host_fs_stream_set_times_uncached(
	FILE *stream, const kiki_host_fs_time_update_t times[2])
{
	if (!stream || !times) { errno = EINVAL; return -1; }
	intptr_t descriptor = _get_osfhandle(_fileno(stream));
	if (descriptor == -1) { errno = EBADF; return -1; }
	return windows_set_times_handle((HANDLE)descriptor, times);
}

int host_fs_stream_chmod_uncached(FILE *stream, uint32_t mode)
{
	if (!stream) { errno = EINVAL; return -1; }
	intptr_t descriptor = _get_osfhandle(_fileno(stream));
	if (descriptor == -1) { errno = EBADF; return -1; }
	return windows_chmod_handle((HANDLE)descriptor, mode);
}

int kiki_host_fs_stream_space(FILE *stream, kiki_host_fs_space_t *space)
{
	if (!stream || !space) { errno = EINVAL; return -1; }
	intptr_t descriptor = _get_osfhandle(_fileno(stream));
	if (descriptor == -1) { errno = EBADF; return -1; }
	return windows_space_handle((HANDLE)descriptor, space);
}

int host_fs_mkdir_uncached(
	const kiki_host_fs_root_t *root, const char *relative, uint32_t mode)
{
	(void)mode;
	HANDLE handle = open_relative(
		root, relative, FILE_LIST_DIRECTORY | FILE_READ_ATTRIBUTES | SYNCHRONIZE,
		FILE_CREATE, FILE_DIRECTORY_FILE, 0);
	if (handle == INVALID_HANDLE_VALUE) return -1;
	CloseHandle(handle);
	return 0;
}

int host_fs_unlink_uncached(
	const kiki_host_fs_root_t *root, const char *relative)
{
	HANDLE handle = open_nofollow_final_access(
		root, relative,
		DELETE | FILE_READ_ATTRIBUTES | FILE_WRITE_ATTRIBUTES | SYNCHRONIZE);
	if (handle == INVALID_HANDLE_VALUE) return -1;
	FILE_BASIC_INFO basic;
	if (!windows_basic_info(handle, &basic)) {
		DWORD error = GetLastError();
		CloseHandle(handle);
		windows_errno(error);
		return -1;
	}
	if ((basic.FileAttributes & FILE_ATTRIBUTE_DIRECTORY) &&
	    !(basic.FileAttributes & FILE_ATTRIBUTE_REPARSE_POINT)) {
		CloseHandle(handle);
		errno = EISDIR;
		return -1;
	}
	if (basic.FileAttributes & FILE_ATTRIBUTE_READONLY) {
		basic.FileAttributes &= ~FILE_ATTRIBUTE_READONLY;
		if (!basic.FileAttributes) basic.FileAttributes = FILE_ATTRIBUTE_NORMAL;
		(void)SetFileInformationByHandle(
			handle, FileBasicInfo, &basic, sizeof(basic));
	}
	/* POSIX deletion removes the directory entry immediately while existing
	 * handles and mapped sections keep the file contents alive. A guest's
	 * shm_open helper closes and unlinks each double-mapped /dev/shm object
	 * before using its views, so legacy delete-on-close semantics reject a
	 * valid construction on Windows. FileDispositionInfoEx is class 21 even
	 * when building against an older SDK which does not name the enum. */
	typedef struct {
		DWORD flags;
	} kiki_file_disposition_info_ex_t;
	kiki_file_disposition_info_ex_t extended = {
		0x00000001u | /* FILE_DISPOSITION_FLAG_DELETE */
		0x00000002u   /* FILE_DISPOSITION_FLAG_POSIX_SEMANTICS */
	};
	int ok = SetFileInformationByHandle(
		handle, (FILE_INFO_BY_HANDLE_CLASS)21, &extended,
		sizeof(extended));
	DWORD error = ok ? ERROR_SUCCESS : GetLastError();
	if (!ok &&
	    (error == ERROR_INVALID_PARAMETER ||
	     error == ERROR_NOT_SUPPORTED ||
	     error == ERROR_INVALID_FUNCTION)) {
		FILE_DISPOSITION_INFO disposition = { TRUE };
		ok = SetFileInformationByHandle(
			handle, FileDispositionInfo, &disposition,
			sizeof(disposition));
		error = ok ? ERROR_SUCCESS : GetLastError();
	}
	CloseHandle(handle);
	if (!ok) { windows_errno(error); return -1; }
	return 0;
}

int host_fs_rmdir_uncached(
	const kiki_host_fs_root_t *root, const char *relative)
{
	HANDLE handle = open_nofollow_final_access(
		root, relative, DELETE | FILE_READ_ATTRIBUTES | SYNCHRONIZE);
	if (handle == INVALID_HANDLE_VALUE) return -1;
	FILE_BASIC_INFO basic;
	if (!windows_basic_info(handle, &basic)) {
		DWORD error = GetLastError();
		CloseHandle(handle);
		windows_errno(error);
		return -1;
	}
	if (!(basic.FileAttributes & FILE_ATTRIBUTE_DIRECTORY) ||
	    (basic.FileAttributes & FILE_ATTRIBUTE_REPARSE_POINT)) {
		CloseHandle(handle);
		errno = ENOTDIR;
		return -1;
	}
	typedef struct {
		DWORD flags;
	} kiki_file_disposition_info_ex_t;
	kiki_file_disposition_info_ex_t extended = {
		0x00000001u | 0x00000002u
	};
	int ok = SetFileInformationByHandle(
		handle, (FILE_INFO_BY_HANDLE_CLASS)21, &extended,
		sizeof(extended));
	DWORD error = ok ? ERROR_SUCCESS : GetLastError();
	if (!ok &&
	    (error == ERROR_INVALID_PARAMETER ||
	     error == ERROR_NOT_SUPPORTED ||
	     error == ERROR_INVALID_FUNCTION)) {
		FILE_DISPOSITION_INFO disposition = { TRUE };
		ok = SetFileInformationByHandle(
			handle, FileDispositionInfo, &disposition,
			sizeof(disposition));
		error = ok ? ERROR_SUCCESS : GetLastError();
	}
	CloseHandle(handle);
	if (!ok) { windows_errno(error); return -1; }
	return 0;
}

static int split_parent(
	const char *relative, char *parent, size_t parent_capacity,
	const char **name)
{
	if (!valid_relative(relative)) return -1;
	const char *slash = strrchr(relative, '/');
	const char *backslash = strrchr(relative, '\\');
	if (!slash || (backslash && backslash > slash)) slash = backslash;
	if (!slash) {
		if (parent_capacity < 2) { errno = ENAMETOOLONG; return -1; }
		strcpy(parent, ".");
		*name = relative;
		return 0;
	}
	size_t length = (size_t)(slash - relative);
	if (!length || length >= parent_capacity) {
		errno = ENAMETOOLONG;
		return -1;
	}
	memcpy(parent, relative, length);
	parent[length] = '\0';
	*name = slash + 1;
	return 0;
}

int host_fs_rename_uncached(
	const kiki_host_fs_root_t *root, const char *source,
	const char *destination, int replace)
{
	HANDLE source_handle = open_nofollow_final_access(
		root, source, DELETE | FILE_READ_ATTRIBUTES | SYNCHRONIZE);
	if (source_handle == INVALID_HANDLE_VALUE) return -1;
	HANDLE destination_handle = open_nofollow_final(root, destination);
	if (destination_handle != INVALID_HANDLE_VALUE) {
		CloseHandle(destination_handle);
		if (!replace) {
			CloseHandle(source_handle);
			errno = EEXIST;
			return -1;
		}
	} else if (errno != ENOENT) {
		CloseHandle(source_handle);
		return -1;
	}
	char parent[KIKI_HOST_FS_PATH_MAX];
	const char *name;
	if (split_parent(destination, parent, sizeof(parent), &name) != 0) {
		CloseHandle(source_handle);
		return -1;
	}
	HANDLE parent_handle;
	if (!strcmp(parent, ".")) {
		parent_handle = (HANDLE)root->handle;
	} else {
		parent_handle = open_relative(
			root, parent,
			FILE_LIST_DIRECTORY | FILE_READ_ATTRIBUTES | SYNCHRONIZE, FILE_OPEN,
			FILE_DIRECTORY_FILE, 0);
		if (parent_handle == INVALID_HANDLE_VALUE) {
			CloseHandle(source_handle);
			return -1;
		}
	}
	wchar_t *wide = kiki_utf8_windows(name);
	if (!wide) {
		if (parent_handle != root->handle) CloseHandle(parent_handle);
		CloseHandle(source_handle);
		return -1;
	}
	size_t name_bytes = wcslen(wide) * sizeof(wchar_t);
	size_t allocation = sizeof(FILE_RENAME_INFO) + name_bytes;
	FILE_RENAME_INFO *rename_info = (FILE_RENAME_INFO *)calloc(1, allocation);
	if (!rename_info) {
		free(wide);
		if (parent_handle != root->handle) CloseHandle(parent_handle);
		CloseHandle(source_handle);
		return -1;
	}
	rename_info->ReplaceIfExists = replace ? TRUE : FALSE;
	rename_info->RootDirectory = parent_handle;
	rename_info->FileNameLength = (DWORD)name_bytes;
	memcpy(rename_info->FileName, wide, name_bytes);
	free(wide);
	HMODULE module = GetModuleHandleW(L"ntdll.dll");
	kiki_nt_set_information_file_t set_information = module
		? (kiki_nt_set_information_file_t)(void *)
			GetProcAddress(module, "NtSetInformationFile")
		: NULL;
	IO_STATUS_BLOCK status_block;
	NTSTATUS status = set_information
		? set_information(
			source_handle, &status_block, rename_info, (ULONG)allocation,
			(FILE_INFORMATION_CLASS)10)
		: (NTSTATUS)0xc0000002L;
	int ok = status >= 0;
	free(rename_info);
	if (parent_handle != root->handle) CloseHandle(parent_handle);
	CloseHandle(source_handle);
	if (!ok) return nt_status_errno(status);
	return 0;
}

int host_fs_link_uncached(
	const kiki_host_fs_root_t *root, const char *source,
	const char *destination)
{
	HANDLE source_handle = open_nofollow_final_access(
		root, source, FILE_READ_ATTRIBUTES | SYNCHRONIZE);
	if (source_handle == INVALID_HANDLE_VALUE) return -1;
	HANDLE destination_handle = open_nofollow_final(root, destination);
	if (destination_handle != INVALID_HANDLE_VALUE) {
		CloseHandle(destination_handle);
		CloseHandle(source_handle);
		errno = EEXIST;
		return -1;
	} else if (errno != ENOENT) {
		CloseHandle(source_handle);
		return -1;
	}
	char parent[KIKI_HOST_FS_PATH_MAX];
	const char *name;
	if (split_parent(destination, parent, sizeof(parent), &name) != 0) {
		CloseHandle(source_handle);
		return -1;
	}
	HANDLE parent_handle;
	if (!strcmp(parent, ".")) {
		parent_handle = (HANDLE)root->handle;
	} else {
		parent_handle = open_relative(
			root, parent,
			FILE_LIST_DIRECTORY | FILE_READ_ATTRIBUTES | SYNCHRONIZE, FILE_OPEN,
			FILE_DIRECTORY_FILE, 0);
		if (parent_handle == INVALID_HANDLE_VALUE) {
			CloseHandle(source_handle);
			return -1;
		}
	}
	wchar_t *wide = kiki_utf8_windows(name);
	if (!wide) {
		if (parent_handle != root->handle) CloseHandle(parent_handle);
		CloseHandle(source_handle);
		return -1;
	}
	size_t name_bytes = wcslen(wide) * sizeof(wchar_t);
	size_t allocation = sizeof(FILE_RENAME_INFO) + name_bytes;
	/* FILE_LINK_INFORMATION (class 11) shares FILE_RENAME_INFO's layout —
	 * the NT spelling of CreateHardLink against an already-open source
	 * handle and a handle-relative destination, matching rename above. */
	FILE_RENAME_INFO *link_info = (FILE_RENAME_INFO *)calloc(1, allocation);
	if (!link_info) {
		free(wide);
		if (parent_handle != root->handle) CloseHandle(parent_handle);
		CloseHandle(source_handle);
		return -1;
	}
	link_info->ReplaceIfExists = FALSE;
	link_info->RootDirectory = parent_handle;
	link_info->FileNameLength = (DWORD)name_bytes;
	memcpy(link_info->FileName, wide, name_bytes);
	free(wide);
	HMODULE module = GetModuleHandleW(L"ntdll.dll");
	kiki_nt_set_information_file_t set_information = module
		? (kiki_nt_set_information_file_t)(void *)
			GetProcAddress(module, "NtSetInformationFile")
		: NULL;
	IO_STATUS_BLOCK status_block;
	NTSTATUS status = set_information
		? set_information(
			source_handle, &status_block, link_info, (ULONG)allocation,
			(FILE_INFORMATION_CLASS)11)
		: (NTSTATUS)0xc0000002L;
	int ok = status >= 0;
	free(link_info);
	if (parent_handle != root->handle) CloseHandle(parent_handle);
	CloseHandle(source_handle);
	if (!ok) return nt_status_errno(status);
	return 0;
}

int host_fs_chmod_uncached(
	const kiki_host_fs_root_t *root, const char *relative, uint32_t mode,
	int is_directory)
{
	HANDLE handle = open_relative(
		root, relative, FILE_READ_ATTRIBUTES | FILE_WRITE_ATTRIBUTES | SYNCHRONIZE,
		FILE_OPEN, is_directory ? FILE_DIRECTORY_FILE : FILE_NON_DIRECTORY_FILE, 0);
	if (handle == INVALID_HANDLE_VALUE) return -1;
	int result = windows_chmod_handle(handle, mode);
	CloseHandle(handle);
	return result;
}

int host_fs_space_uncached(
	const kiki_host_fs_root_t *root, const char *relative, int follow_links,
	kiki_host_fs_space_t *space)
{
	if (!root || !root->initialized || !relative || !space) {
		errno = EINVAL;
		return -1;
	}
	HANDLE handle = !strcmp(relative, ".")
		? (HANDLE)root->handle
		: open_relative(
			root, relative, FILE_READ_ATTRIBUTES | SYNCHRONIZE,
			FILE_OPEN, 0, follow_links);
	if (handle == INVALID_HANDLE_VALUE) return -1;
	int result = windows_space_handle(handle, space);
	if (handle != root->handle) CloseHandle(handle);
	return result;
}

int host_fs_directory_open_uncached(
	const kiki_host_fs_root_t *root, const char *relative, int follow_links,
	kiki_host_fs_directory_t **result)
{
	if (!root || !root->initialized || !relative || !result) {
		errno = EINVAL;
		return -1;
	}
	*result = NULL;
	HANDLE handle = INVALID_HANDLE_VALUE;
	if (!strcmp(relative, ".")) {
		handle = CreateFileW(
			root->path_wide,
			FILE_LIST_DIRECTORY | FILE_READ_ATTRIBUTES |
				FILE_WRITE_ATTRIBUTES | SYNCHRONIZE,
			FILE_SHARE_READ | FILE_SHARE_WRITE | FILE_SHARE_DELETE, NULL,
			OPEN_EXISTING,
			FILE_FLAG_BACKUP_SEMANTICS | FILE_FLAG_OPEN_REPARSE_POINT, NULL);
		if (handle == INVALID_HANDLE_VALUE &&
		    !DuplicateHandle(
		        GetCurrentProcess(), (HANDLE)root->handle,
		        GetCurrentProcess(), &handle, 0, FALSE,
		        DUPLICATE_SAME_ACCESS)) {
			windows_errno(GetLastError());
			return -1;
		}
		if (!handle_beneath_root(root, handle)) {
			CloseHandle(handle);
			return -1;
		}
	} else {
		handle = open_relative(
			root, relative,
			FILE_LIST_DIRECTORY | FILE_READ_ATTRIBUTES |
				FILE_WRITE_ATTRIBUTES | SYNCHRONIZE,
			FILE_OPEN, FILE_DIRECTORY_FILE, follow_links);
		if (handle == INVALID_HANDLE_VALUE && errno == EACCES)
			handle = open_relative(
				root, relative,
				FILE_LIST_DIRECTORY | FILE_READ_ATTRIBUTES | SYNCHRONIZE,
				FILE_OPEN, FILE_DIRECTORY_FILE, follow_links);
		if (handle == INVALID_HANDLE_VALUE) return -1;
	}
	kiki_host_fs_directory_t *directory =
		(kiki_host_fs_directory_t *)calloc(1, sizeof(*directory));
	if (!directory) { CloseHandle(handle); errno = ENOMEM; return -1; }
	BY_HANDLE_FILE_INFORMATION information;
	if (!GetFileInformationByHandle(handle, &information)) {
		DWORD error = GetLastError();
		CloseHandle(handle);
		free(directory);
		windows_errno(error);
		return -1;
	}
	directory->handle = handle;
	directory->volume_serial = information.dwVolumeSerialNumber;
	directory->offset = UINT32_MAX;
	directory->restart = 1;
	*result = directory;
	return 0;
}

int host_fs_directory_next_uncached(
	kiki_host_fs_directory_t *directory, char *name, size_t capacity,
	uint8_t *type, uint64_t *identity)
{
	if (!directory || !name || !capacity || !type) {
		errno = EINVAL;
		return -1;
	}
	for (;;) {
		if (directory->exhausted) return 0;
		if (directory->offset == UINT32_MAX) {
			FILE_INFO_BY_HANDLE_CLASS info_class = directory->restart
				? FileIdBothDirectoryRestartInfo : FileIdBothDirectoryInfo;
			if (!GetFileInformationByHandleEx(
			        directory->handle, info_class, directory->buffer,
			        sizeof(directory->buffer))) {
				DWORD error = GetLastError();
				if (error == ERROR_NO_MORE_FILES) {
					directory->exhausted = 1;
					return 0;
				}
				windows_errno(error);
				return -1;
			}
			directory->restart = 0;
			directory->offset = 0;
		}
		FILE_ID_BOTH_DIR_INFO *entry = (FILE_ID_BOTH_DIR_INFO *)
			(directory->buffer + directory->offset);
		directory->offset = entry->NextEntryOffset
			? directory->offset + entry->NextEntryOffset : UINT32_MAX;
		size_t characters = entry->FileNameLength / sizeof(wchar_t);
		wchar_t *wide = (wchar_t *)malloc(
			(characters + 1u) * sizeof(wchar_t));
		if (!wide) { errno = ENOMEM; return -1; }
		memcpy(wide, entry->FileName, characters * sizeof(wchar_t));
		wide[characters] = L'\0';
		int converted = kiki_path_windows_name_utf8(wide, name, capacity);
		free(wide);
		if (converted != 0) return -1;
		if (!strcmp(name, ".") || !strcmp(name, "..")) continue;
		directory->current = entry;
		*type = (entry->FileAttributes & FILE_ATTRIBUTE_REPARSE_POINT) ? 10u :
			((entry->FileAttributes & FILE_ATTRIBUTE_DIRECTORY) ? 4u : 8u);
		if (identity) {
			uint64_t words[2] = {
				directory->volume_serial,
				(uint64_t)entry->FileId.QuadPart,
			};
			*identity = hash_identity_words(words);
		}
		return 1;
	}
}

int kiki_host_fs_directory_entry_info(
	const kiki_host_fs_directory_t *directory, kiki_host_fs_entry_info_t *info)
{
	if (!directory || directory->archive || !directory->current || !info) return -1;
	const FILE_ID_BOTH_DIR_INFO *entry = directory->current;
	info->file_id = (uint64_t)entry->FileId.QuadPart;
	info->last_write = (uint64_t)entry->LastWriteTime.QuadPart;
	info->change = (uint64_t)entry->ChangeTime.QuadPart;
	info->bytes = (uint64_t)entry->EndOfFile.QuadPart;
	return 0;
}

int host_fs_directory_metadata_uncached(
	kiki_host_fs_directory_t *directory, kiki_host_fs_metadata_t *metadata)
{
	if (!directory || directory->handle == INVALID_HANDLE_VALUE || !metadata) {
		errno = EINVAL;
		return -1;
	}
	return windows_metadata_from_handle(directory->handle, metadata, NULL);
}

int host_fs_directory_set_times_uncached(
	kiki_host_fs_directory_t *directory,
	const kiki_host_fs_time_update_t times[2])
{
	if (!directory || directory->handle == INVALID_HANDLE_VALUE || !times) {
		errno = EINVAL;
		return -1;
	}
	return windows_set_times_handle(directory->handle, times);
}

int host_fs_directory_chmod_uncached(
	kiki_host_fs_directory_t *directory, uint32_t mode)
{
	if (!directory || directory->handle == INVALID_HANDLE_VALUE) {
		errno = EINVAL;
		return -1;
	}
	return windows_chmod_handle(directory->handle, mode);
}

int host_fs_directory_space_uncached(
	kiki_host_fs_directory_t *directory, kiki_host_fs_space_t *space)
{
	if (!directory || directory->handle == INVALID_HANDLE_VALUE || !space) {
		errno = EINVAL;
		return -1;
	}
	return windows_space_handle(directory->handle, space);
}

void host_fs_directory_close_uncached(kiki_host_fs_directory_t *directory)
{
	if (!directory) return;
	if (directory->handle != INVALID_HANDLE_VALUE)
		CloseHandle(directory->handle);
	free(directory);
}

#else

struct kiki_host_fs_directory {
	/* As on Windows: set only for an archive-backed root's directory. */
	struct host_fs_archive_directory *archive;
	DIR *stream;
	uint64_t device;
};

static void posix_metadata_from_stat(
	const struct stat *status, kiki_host_fs_metadata_t *metadata)
{
	memset(metadata, 0, sizeof(*metadata));
	metadata->size = status->st_size > 0 ? (uint64_t)status->st_size : 0;
	metadata->blocks = status->st_blocks > 0
		? (uint64_t)status->st_blocks : 0;
	metadata->block_size = status->st_blksize > 0
		? (uint32_t)status->st_blksize : 4096u;
	metadata->link_count = (uint64_t)status->st_nlink;
	metadata->is_directory = S_ISDIR(status->st_mode);
	metadata->mode = (uint32_t)status->st_mode;
	uint64_t words[2] = {
		(uint64_t)status->st_dev,
		(uint64_t)status->st_ino
	};
	metadata->identity = hash_identity_words(words);
#if defined(__APPLE__)
	metadata->access_seconds = status->st_atimespec.tv_sec;
	metadata->access_nanoseconds = (uint32_t)status->st_atimespec.tv_nsec;
	metadata->modification_seconds = status->st_mtimespec.tv_sec;
	metadata->modification_nanoseconds = (uint32_t)status->st_mtimespec.tv_nsec;
	metadata->change_seconds = status->st_ctimespec.tv_sec;
	metadata->change_nanoseconds = (uint32_t)status->st_ctimespec.tv_nsec;
	metadata->birth_seconds = status->st_birthtimespec.tv_sec;
	metadata->birth_nanoseconds = (uint32_t)status->st_birthtimespec.tv_nsec;
	metadata->has_birth_time = 1;
#else
	metadata->access_seconds = status->st_atim.tv_sec;
	metadata->access_nanoseconds = (uint32_t)status->st_atim.tv_nsec;
	metadata->modification_seconds = status->st_mtim.tv_sec;
	metadata->modification_nanoseconds = (uint32_t)status->st_mtim.tv_nsec;
	metadata->change_seconds = status->st_ctim.tv_sec;
	metadata->change_nanoseconds = (uint32_t)status->st_ctim.tv_nsec;
#endif
	metadata->has_timestamps = 1;
}

static int posix_space_fd(int fd, kiki_host_fs_space_t *space)
{
	struct statvfs status;
	if (fstatvfs(fd, &status) != 0)
		return -1;
	memset(space, 0, sizeof(*space));
	space->block_size = status.f_bsize;
	space->fragment_size = status.f_frsize
		? status.f_frsize : status.f_bsize;
	space->blocks = status.f_blocks;
	space->blocks_free = status.f_bfree;
	space->blocks_available = status.f_bavail;
	space->files = status.f_files;
	space->files_free = status.f_ffree;
	space->name_max = status.f_namemax
		? (uint32_t)status.f_namemax : 255u;
#if defined(ST_RDONLY)
	space->read_only = (status.f_flag & ST_RDONLY) != 0;
#endif
	return space->block_size && space->fragment_size ? 0 : -1;
}

static int duplicate_fd(int fd)
{
	int copy = fcntl(fd, F_DUPFD_CLOEXEC, 3);
	return copy;
}

static int next_component(
	char **cursor, char *component, size_t capacity, int *last)
{
	while (**cursor == '/') (*cursor)++;
	if (!**cursor) return 0;
	char *end = strchr(*cursor, '/');
	size_t length = end ? (size_t)(end - *cursor) : strlen(*cursor);
	if (!length || length >= capacity) { errno = ENAMETOOLONG; return -1; }
	memcpy(component, *cursor, length);
	component[length] = '\0';
	*cursor = end ? end + 1 : *cursor + length;
	*last = !end || !**cursor;
	return 1;
}

static int open_walk(
	const kiki_host_fs_root_t *root, const char *relative, int follow_links,
	int final_flags, mode_t mode)
{
	if (!root || !root->initialized || !valid_relative(relative))
		return -1;
	char pending[KIKI_HOST_FS_PATH_MAX];
	if (strlen(relative) >= sizeof(pending)) { errno = ENAMETOOLONG; return -1; }
	strcpy(pending, relative);
	int directories[256];
	size_t depth = 0;
	directories[0] = duplicate_fd(root->fd);
	if (directories[0] < 0) return -1;
	unsigned links = 0;
	char *cursor = pending;
	for (;;) {
		char component[256];
		int last = 0;
		int next = next_component(&cursor, component, sizeof(component), &last);
		if (next <= 0) { errno = next == 0 ? EINVAL : errno; break; }
		if (!strcmp(component, ".")) continue;
		if (!strcmp(component, "..")) {
			if (!depth) { errno = EACCES; break; }
			close(directories[depth--]);
			continue;
		}
		struct stat status;
		if (fstatat(
		        directories[depth], component, &status,
		        AT_SYMLINK_NOFOLLOW) == 0 && S_ISLNK(status.st_mode)) {
			if (!follow_links || ++links > 40) { errno = ELOOP; break; }
			char target[KIKI_HOST_FS_PATH_MAX];
			ssize_t count = readlinkat(
				directories[depth], component, target, sizeof(target) - 1u);
			if (count < 0) break;
			target[count] = '\0';
			char combined[KIKI_HOST_FS_PATH_MAX];
			int written = snprintf(
				combined, sizeof(combined), "%s%s%s",
				target, *cursor ? "/" : "", cursor);
			if (written < 0 || written >= (int)sizeof(combined)) {
				errno = ENAMETOOLONG;
				break;
			}
			if (target[0] == '/')
				while (depth) close(directories[depth--]);
			strcpy(pending, target[0] == '/' ? combined + 1 : combined);
			cursor = pending;
			continue;
		}
		if (last) {
			int fd = openat(
				directories[depth], component,
				final_flags | O_CLOEXEC | O_NOFOLLOW, mode);
			while (depth) close(directories[depth--]);
			close(directories[0]);
			return fd;
		}
		int child = openat(
			directories[depth], component,
			O_RDONLY | O_DIRECTORY | O_CLOEXEC | O_NOFOLLOW);
		if (child < 0) break;
		if (depth + 1u >= sizeof(directories) / sizeof(directories[0])) {
			close(child);
			errno = ENAMETOOLONG;
			break;
		}
		directories[++depth] = child;
	}
	while (depth) close(directories[depth--]);
	close(directories[0]);
	return -1;
}

static int open_parent_with_links(
	const kiki_host_fs_root_t *root, const char *relative,
	char *name, size_t capacity, int follow_links)
{
	if (!root || !root->initialized || !valid_relative(relative)) return -1;
	const char *slash = strrchr(relative, '/');
	if (!slash) {
		if (strlen(relative) >= capacity) { errno = ENAMETOOLONG; return -1; }
		strcpy(name, relative);
		return duplicate_fd(root->fd);
	}
	if (strlen(slash + 1) >= capacity) { errno = ENAMETOOLONG; return -1; }
	strcpy(name, slash + 1);
	char parent[KIKI_HOST_FS_PATH_MAX];
	size_t length = (size_t)(slash - relative);
	if (!length || length >= sizeof(parent)) { errno = EINVAL; return -1; }
	memcpy(parent, relative, length);
	parent[length] = '\0';
	return open_walk(
		root, parent, follow_links, O_RDONLY | O_DIRECTORY, 0);
}

static int open_parent(
	const kiki_host_fs_root_t *root, const char *relative,
	char *name, size_t capacity)
{
	return open_parent_with_links(
		root, relative, name, capacity, 0);
}

int host_fs_root_init_uncached(
	kiki_host_fs_root_t *root, const char *path, int create)
{
	if (!root || !path || !path[0]) { errno = EINVAL; return -1; }
	memset(root, 0, sizeof(*root));
	root->fd = -1;
	if (create && mkdir(path, 0775) != 0 && errno != EEXIST)
		return -1;
	struct stat status;
	if (lstat(path, &status) != 0) return -1;
	if (!S_ISDIR(status.st_mode) || S_ISLNK(status.st_mode)) {
		errno = ELOOP;
		return -1;
	}
	int fd = open(path, O_RDONLY | O_DIRECTORY | O_CLOEXEC | O_NOFOLLOW);
	if (fd < 0) return -1;
	if (!realpath(path, root->path)) {
		close(fd);
		return -1;
	}
	root->fd = fd;
	root->initialized = 1;
	return 0;
}

void host_fs_root_destroy_uncached(kiki_host_fs_root_t *root)
{
	if (!root) return;
	if (root->initialized && root->fd >= 0) close(root->fd);
	memset(root, 0, sizeof(*root));
	root->fd = -1;
}

static int unix_path_beneath(const char *root, const char *path)
{
	size_t length = strlen(root);
	return strncmp(root, path, length) == 0 &&
	       (path[length] == '\0' || path[length] == '/');
}

int host_fs_roots_overlap_uncached(
	const kiki_host_fs_root_t *first, const kiki_host_fs_root_t *second)
{
	if (!first || !second || !first->initialized || !second->initialized) {
		errno = EINVAL;
		return -1;
	}
	return unix_path_beneath(first->path, second->path) ||
	       unix_path_beneath(second->path, first->path);
}

int host_fs_file_beneath_root(
	const kiki_host_fs_root_t *root, const char *path_utf8)
{
	if (!root || !root->initialized || !path_utf8) {
		errno = EINVAL;
		return -1;
	}
	char resolved[PATH_MAX];
	if (!realpath(path_utf8, resolved))
		return -1;
	return unix_path_beneath(root->path, resolved);
}

int host_fs_lock_uncached(
	const kiki_host_fs_root_t *root, const char *relative,
	kiki_host_fs_lock_t *lock)
{
	if (!lock) { errno = EINVAL; return -1; }
	memset(lock, 0, sizeof(*lock));
	probe_root_bump(root); /* "a+b" below can materialize the lock file */
	FILE *stream = host_fs_open_uncached(root, relative, 0, "a+b");
	probe_root_bump(root); /* close the pre-bump/operation race window */
	if (!stream) return -1;
	if (flock(fileno(stream), LOCK_EX | LOCK_NB) != 0) {
		int saved = errno;
		fclose(stream);
		errno = saved;
		return -1;
	}
	lock->stream = stream;
	lock->locked = 1;
	return 0;
}

void kiki_host_fs_unlock(kiki_host_fs_lock_t *lock)
{
	if (!lock) return;
	if (lock->locked && lock->stream)
		(void)flock(fileno(lock->stream), LOCK_UN);
	if (lock->stream) fclose(lock->stream);
	memset(lock, 0, sizeof(*lock));
}

int host_fs_metadata_uncached(
	const kiki_host_fs_root_t *root, const char *relative, int follow_links,
	kiki_host_fs_metadata_t *metadata)
{
	if (!metadata) { errno = EINVAL; return -1; }
	int fd = relative && !strcmp(relative, ".")
		? duplicate_fd(root->fd)
		: open_walk(root, relative, follow_links, O_RDONLY, 0);
	if (fd < 0 && errno == EISDIR)
		fd = open_walk(root, relative, follow_links, O_RDONLY | O_DIRECTORY, 0);
	if (fd < 0) return -1;
	struct stat status;
	int result = fstat(fd, &status);
	close(fd);
	if (result != 0) return -1;
	posix_metadata_from_stat(&status, metadata);
	return 0;
}

int host_fs_lstat_uncached(
	const kiki_host_fs_root_t *root, const char *relative,
	kiki_host_fs_metadata_t *metadata)
{
	if (!root || !root->initialized || !metadata || !relative ||
	    (strcmp(relative, ".") != 0 && !valid_relative(relative)))
		return -1;
	struct stat status;
	int result;
	if (!strcmp(relative, ".")) {
		result = fstat(root->fd, &status);
	} else {
		char name[256];
		int parent = open_parent_with_links(
			root, relative, name, sizeof(name), 1);
		if (parent < 0)
			return -1;
		result = fstatat(parent, name, &status, AT_SYMLINK_NOFOLLOW);
		close(parent);
	}
	if (result != 0)
		return -1;
	posix_metadata_from_stat(&status, metadata);
	return 0;
}

int host_fs_readlink_uncached(
	const kiki_host_fs_root_t *root, const char *relative,
	char *target, size_t capacity, size_t *length)
{
	if (!root || !root->initialized || !target || !capacity || !length ||
	    !valid_relative(relative)) {
		errno = EINVAL;
		return -1;
	}
	char name[256];
	int parent = open_parent_with_links(
		root, relative, name, sizeof(name), 1);
	if (parent < 0)
		return -1;
	struct stat status;
	if (fstatat(parent, name, &status, AT_SYMLINK_NOFOLLOW) != 0) {
		int saved = errno;
		close(parent);
		errno = saved;
		return -1;
	}
	if (!S_ISLNK(status.st_mode)) {
		close(parent);
		errno = EINVAL;
		return -1;
	}
	if ((uint64_t)status.st_size >= capacity) {
		close(parent);
		errno = ENAMETOOLONG;
		return -1;
	}
	ssize_t count = readlinkat(parent, name, target, capacity - 1u);
	int saved = errno;
	close(parent);
	if (count < 0) {
		errno = saved;
		return -1;
	}
	target[count] = '\0';
	*length = (size_t)count;
	return 0;
}

FILE *host_fs_open_uncached(
	const kiki_host_fs_root_t *root, const char *relative, int follow_links,
	const char *mode)
{
	if (!mode) { errno = EINVAL; return NULL; }
	int flags;
	if (strchr(mode, 'w')) flags = O_RDWR | O_CREAT | O_TRUNC;
	else if (strchr(mode, 'a')) flags = O_RDWR | O_CREAT | O_APPEND;
	else if (strchr(mode, '+')) flags = O_RDWR;
	else flags = O_RDONLY;
	if (strchr(mode, 'x')) flags |= O_EXCL;
	int fd = open_walk(root, relative, follow_links, flags, 0666);
	if (fd < 0) return NULL;
	char stream_mode[16];
	size_t stream_length = 0;
	for (const char *cursor = mode; *cursor; cursor++)
		if (*cursor != 'x' && stream_length + 1u < sizeof(stream_mode))
			stream_mode[stream_length++] = *cursor;
	stream_mode[stream_length] = '\0';
	FILE *file = fdopen(fd, stream_mode);
	if (!file) close(fd);
	return file;
}

int kiki_host_fs_stream_identity(FILE *stream, uint64_t *identity)
{
	if (!stream || !identity) { errno = EINVAL; return -1; }
	int fd = fileno(stream);
	if (fd < 0) { errno = EBADF; return -1; }
	struct stat status;
	if (fstat(fd, &status) != 0)
		return -1;
	uint64_t words[2] = {
		(uint64_t)status.st_dev,
		(uint64_t)status.st_ino
	};
	*identity = hash_identity_words(words);
	return 0;
}

int kiki_host_fs_stream_metadata(
	FILE *stream, kiki_host_fs_metadata_t *metadata)
{
	if (!stream || !metadata) { errno = EINVAL; return -1; }
	int fd = fileno(stream);
	if (fd < 0) { errno = EBADF; return -1; }
	struct stat status;
	if (fstat(fd, &status) != 0)
		return -1;
	posix_metadata_from_stat(&status, metadata);
	return 0;
}

int kiki_host_fs_stream_sync(FILE *stream)
{
	if (!stream) { errno = EINVAL; return -1; }
	if (fflush(stream) != 0)
		return -1;
	int fd = fileno(stream);
	if (fd < 0) { errno = EBADF; return -1; }
	return fsync(fd);
}

static int posix_time_values(
	const kiki_host_fs_time_update_t updates[2], struct timespec values[2])
{
	for (size_t index = 0; index < 2u; index++) {
		if (updates[index].kind == KIKI_HOST_FS_TIME_NOW) {
			values[index].tv_sec = 0;
			values[index].tv_nsec = UTIME_NOW;
		} else if (updates[index].kind == KIKI_HOST_FS_TIME_OMIT) {
			values[index].tv_sec = 0;
			values[index].tv_nsec = UTIME_OMIT;
		} else if (updates[index].kind == KIKI_HOST_FS_TIME_EXPLICIT &&
		           updates[index].nanoseconds < UINT32_C(1000000000)) {
			values[index].tv_sec = (time_t)updates[index].seconds;
			if ((int64_t)values[index].tv_sec != updates[index].seconds) {
				errno = EOVERFLOW;
				return -1;
			}
			values[index].tv_nsec = (long)updates[index].nanoseconds;
		} else {
			errno = EINVAL;
			return -1;
		}
	}
	return 0;
}

int host_fs_set_times_uncached(
	const kiki_host_fs_root_t *root, const char *relative, int follow_links,
	const kiki_host_fs_time_update_t updates[2])
{
	if (!root || !root->initialized || !relative || !updates ||
	    (strcmp(relative, ".") != 0 && !valid_relative(relative))) {
		errno = EINVAL;
		return -1;
	}
	struct timespec values[2];
	if (posix_time_values(updates, values) != 0)
		return -1;
	if (!strcmp(relative, "."))
		return futimens(root->fd, values);
	if (!follow_links) {
		char name[256];
		int parent = open_parent_with_links(
			root, relative, name, sizeof(name), 1);
		if (parent < 0)
			return -1;
		int result = utimensat(parent, name, values, AT_SYMLINK_NOFOLLOW);
		int saved = errno;
		close(parent);
		errno = saved;
		return result;
	}
	int fd = open_walk(root, relative, 1, O_RDONLY, 0);
	if (fd < 0 && errno == EISDIR)
		fd = open_walk(root, relative, 1, O_RDONLY | O_DIRECTORY, 0);
	if (fd < 0)
		return -1;
	int result = futimens(fd, values);
	int saved = errno;
	close(fd);
	errno = saved;
	return result;
}

int host_fs_stream_set_times_uncached(
	FILE *stream, const kiki_host_fs_time_update_t updates[2])
{
	if (!stream || !updates) { errno = EINVAL; return -1; }
	struct timespec values[2];
	if (posix_time_values(updates, values) != 0)
		return -1;
	int fd = fileno(stream);
	if (fd < 0) { errno = EBADF; return -1; }
	return futimens(fd, values);
}

int host_fs_stream_chmod_uncached(FILE *stream, uint32_t mode)
{
	if (!stream) { errno = EINVAL; return -1; }
	int fd = fileno(stream);
	if (fd < 0) { errno = EBADF; return -1; }
	return fchmod(fd, (mode_t)(mode & 07777u));
}

int kiki_host_fs_stream_space(FILE *stream, kiki_host_fs_space_t *space)
{
	if (!stream || !space) { errno = EINVAL; return -1; }
	int fd = fileno(stream);
	if (fd < 0) { errno = EBADF; return -1; }
	return posix_space_fd(fd, space);
}

int host_fs_mkdir_uncached(
	const kiki_host_fs_root_t *root, const char *relative, uint32_t mode)
{
	char name[256];
	int parent = open_parent(root, relative, name, sizeof(name));
	if (parent < 0) return -1;
	int result = mkdirat(parent, name, (mode_t)(mode & 0777u));
	close(parent);
	return result;
}

int host_fs_unlink_uncached(
	const kiki_host_fs_root_t *root, const char *relative)
{
	char name[256];
	int parent = open_parent(root, relative, name, sizeof(name));
	if (parent < 0) return -1;
	struct stat status;
	int result = fstatat(parent, name, &status, AT_SYMLINK_NOFOLLOW);
	if (result == 0 && S_ISDIR(status.st_mode)) { errno = EISDIR; result = -1; }
	/* Confinement never mutates through a symlink final component; reject
	 * with ELOOP to match the Windows reparse-point rejection. */
	if (result == 0 && S_ISLNK(status.st_mode)) { errno = ELOOP; result = -1; }
	if (result == 0) result = unlinkat(parent, name, 0);
	close(parent);
	return result;
}

int host_fs_rmdir_uncached(
	const kiki_host_fs_root_t *root, const char *relative)
{
	char name[256];
	int parent = open_parent(root, relative, name, sizeof(name));
	if (parent < 0) return -1;
	struct stat status;
	int result = fstatat(parent, name, &status, AT_SYMLINK_NOFOLLOW);
	if (result == 0 && !S_ISDIR(status.st_mode)) { errno = ENOTDIR; result = -1; }
	if (result == 0) result = unlinkat(parent, name, AT_REMOVEDIR);
	close(parent);
	return result;
}

int host_fs_rename_uncached(
	const kiki_host_fs_root_t *root, const char *source,
	const char *destination, int replace)
{
	char source_name[256], destination_name[256];
	int source_parent = open_parent(
		root, source, source_name, sizeof(source_name));
	if (source_parent < 0) return -1;
	int destination_parent = open_parent(
		root, destination, destination_name, sizeof(destination_name));
	if (destination_parent < 0) { close(source_parent); return -1; }
	struct stat status;
	int result = fstatat(
		source_parent, source_name, &status, AT_SYMLINK_NOFOLLOW);
	/* Symlink sources and destinations are rejected before the replace
	 * check: confinement never renames a link or replaces one, even with
	 * replace set (matches the Windows reparse-point rejection). */
	if (result == 0 && S_ISLNK(status.st_mode)) { errno = ELOOP; result = -1; }
	if (result == 0) {
		int destination_result = fstatat(
			destination_parent, destination_name, &status,
			AT_SYMLINK_NOFOLLOW);
		if (destination_result == 0) {
			if (S_ISLNK(status.st_mode)) {
				errno = ELOOP;
				result = -1;
			} else if (!replace) {
				errno = EEXIST;
				result = -1;
			}
		} else if (errno != ENOENT) {
			result = -1;
		}
	}
	if (result == 0)
		result = renameat(
			source_parent, source_name,
			destination_parent, destination_name);
	close(destination_parent);
	close(source_parent);
	return result;
}

int host_fs_link_uncached(
	const kiki_host_fs_root_t *root, const char *source,
	const char *destination)
{
	char source_name[256], destination_name[256];
	int source_parent = open_parent(
		root, source, source_name, sizeof(source_name));
	if (source_parent < 0) return -1;
	int destination_parent = open_parent(
		root, destination, destination_name, sizeof(destination_name));
	if (destination_parent < 0) { close(source_parent); return -1; }
	struct stat status;
	int result = fstatat(
		source_parent, source_name, &status, AT_SYMLINK_NOFOLLOW);
	/* Hard-linking a symlink source is rejected like unlink/rename. */
	if (result == 0 && S_ISLNK(status.st_mode)) { errno = ELOOP; result = -1; }
	if (result == 0)
		result = linkat(
			source_parent, source_name,
			destination_parent, destination_name, 0);
	close(destination_parent);
	close(source_parent);
	return result;
}

int host_fs_chmod_uncached(
	const kiki_host_fs_root_t *root, const char *relative, uint32_t mode,
	int is_directory)
{
	int fd = open_walk(
		root, relative, 0,
		O_RDONLY | (is_directory ? O_DIRECTORY : 0), 0);
	if (fd < 0) return -1;
	int result = fchmod(fd, (mode_t)(mode & 07777u));
	close(fd);
	return result;
}

int host_fs_space_uncached(
	const kiki_host_fs_root_t *root, const char *relative, int follow_links,
	kiki_host_fs_space_t *space)
{
	if (!root || !root->initialized || !relative || !space) {
		errno = EINVAL;
		return -1;
	}
	int fd = !strcmp(relative, ".")
		? duplicate_fd(root->fd)
		: open_walk(root, relative, follow_links, O_RDONLY, 0);
	if (fd < 0 && errno == EISDIR)
		fd = open_walk(
			root, relative, follow_links, O_RDONLY | O_DIRECTORY, 0);
	if (fd < 0) return -1;
	int result = posix_space_fd(fd, space);
	close(fd);
	return result;
}

int host_fs_directory_open_uncached(
	const kiki_host_fs_root_t *root, const char *relative, int follow_links,
	kiki_host_fs_directory_t **result)
{
	if (!root || !root->initialized || !relative || !result) {
		errno = EINVAL;
		return -1;
	}
	*result = NULL;
	/* Enumerating the root must not dup the pinned root fd: a dup shares
	 * its file offset, so one enumeration would leave every later "."
	 * enumeration at EOF. A fresh openat description starts at offset
	 * zero and keeps concurrent enumerations independent. */
	int fd = !strcmp(relative, ".")
		? openat(root->fd, ".", O_RDONLY | O_DIRECTORY | O_CLOEXEC)
		: open_walk(
			root, relative, follow_links, O_RDONLY | O_DIRECTORY, 0);
	if (fd < 0) return -1;
	struct stat directory_status;
	if (fstat(fd, &directory_status) != 0) {
		int saved = errno;
		close(fd);
		errno = saved;
		return -1;
	}
	DIR *stream = fdopendir(fd);
	if (!stream) { close(fd); return -1; }
	kiki_host_fs_directory_t *directory =
		(kiki_host_fs_directory_t *)calloc(1, sizeof(*directory));
	if (!directory) { closedir(stream); errno = ENOMEM; return -1; }
	directory->stream = stream;
	directory->device = (uint64_t)directory_status.st_dev;
	*result = directory;
	return 0;
}

int host_fs_directory_next_uncached(
	kiki_host_fs_directory_t *directory, char *name, size_t capacity,
	uint8_t *type, uint64_t *identity)
{
	if (!directory || !directory->stream || !name || !capacity || !type) {
		errno = EINVAL;
		return -1;
	}
	for (;;) {
		errno = 0;
		struct dirent *entry = readdir(directory->stream);
		if (!entry) return errno ? -1 : 0;
		if (!strcmp(entry->d_name, ".") || !strcmp(entry->d_name, ".."))
			continue;
		size_t length = strlen(entry->d_name);
		if (length >= capacity) { errno = ENAMETOOLONG; return -1; }
		memcpy(name, entry->d_name, length + 1u);
		*type = 0u;
#if defined(DT_DIR)
		if (entry->d_type == DT_DIR) *type = 4u;
		else if (entry->d_type == DT_REG) *type = 8u;
		else if (entry->d_type == DT_LNK) *type = 10u;
#endif
		if (identity && entry->d_ino) {
			uint64_t words[2] = {
				directory->device,
				(uint64_t)entry->d_ino,
			};
			*identity = hash_identity_words(words);
		} else if (identity) {
			*identity = 0;
		}
		return 1;
	}
}

int host_fs_directory_metadata_uncached(
	kiki_host_fs_directory_t *directory, kiki_host_fs_metadata_t *metadata)
{
	if (!directory || !directory->stream || !metadata) {
		errno = EINVAL;
		return -1;
	}
	struct stat status;
	if (fstat(dirfd(directory->stream), &status) != 0)
		return -1;
	posix_metadata_from_stat(&status, metadata);
	return 0;
}

int host_fs_directory_set_times_uncached(
	kiki_host_fs_directory_t *directory,
	const kiki_host_fs_time_update_t updates[2])
{
	if (!directory || !directory->stream || !updates) {
		errno = EINVAL;
		return -1;
	}
	struct timespec values[2];
	if (posix_time_values(updates, values) != 0)
		return -1;
	return futimens(dirfd(directory->stream), values);
}

int host_fs_directory_chmod_uncached(
	kiki_host_fs_directory_t *directory, uint32_t mode)
{
	if (!directory || !directory->stream) {
		errno = EINVAL;
		return -1;
	}
	return fchmod(
		dirfd(directory->stream), (mode_t)(mode & 07777u));
}

int host_fs_directory_space_uncached(
	kiki_host_fs_directory_t *directory, kiki_host_fs_space_t *space)
{
	if (!directory || !directory->stream || !space) {
		errno = EINVAL;
		return -1;
	}
	return posix_space_fd(dirfd(directory->stream), space);
}

void host_fs_directory_close_uncached(kiki_host_fs_directory_t *directory)
{
	if (!directory) return;
	if (directory->stream) closedir(directory->stream);
	free(directory);
}

#endif

/* ===================== probe result cache (dcache parity) ====================
 * One guest openat costs 15-25 path probes through the overlay (per-component
 * link records, whiteout markers, three-root candidates); at Windows probe
 * cost that measured ~3.3 ms per open and dominated boot, while the QEMU-user
 * oracle pays ~nothing because the Linux dcache memoizes the same lookups.
 * This layer memoizes host FACTS only - existence, metadata, link targets -
 * never guest_vfs decisions, with validity rules that make staleness
 * impossible from inside the process:
 * - Positive results are cached only for roots whose owner declared the tree
 *   contract-immutable (kiki_host_fs_root_enable_positive_cache; the
 *   read-only game/sysroot roots). Mutable-tree content changes through
 *   FILE* handles this layer cannot observe, so its positives are never
 *   cached.
 * - Negative results (ENOENT/ENOTDIR only) are cached for every root but
 *   validate against a process-global negative generation bumped by every
 *   namespace- or metadata-mutating entry point below on ANY root.
 *   Tree-wide rather than per-root because several root objects may pin the
 *   same directory (the runtime and a kernel each hold a state root), and a
 *   mutation through one alias must invalidate negatives cached under
 *   another.
 * - Handle-based mutators that cannot name their root (stream/directory
 *   chmod and set_times) bump a global epoch that invalidates everything.
 * - Every mutator bumps before AND after its host operation so a concurrent
 *   probe cannot store an entry stamped with the post-mutation generation
 *   while observing pre-mutation filesystem state.
 * External processes mutating a root mid-run are outside the run contract,
 * exactly as they are for the kernel dcache this mirrors. */

/* Scene bundle paths reach 193 bytes in current guest images. Keep every
 * supported guest-relative path cacheable and enough direct-mapped slots for
 * both follow and no-follow facts from a full preload walk. */
#define HOST_FS_PROBE_BUCKETS 65536u
#define HOST_FS_PROBE_PATH_MAX 256u

enum host_fs_probe_kind {
	HOST_FS_PROBE_METADATA_FOLLOW = 1,
	HOST_FS_PROBE_METADATA_NOFOLLOW,
	HOST_FS_PROBE_LSTAT,
	HOST_FS_PROBE_READLINK,
};

typedef struct {
	uint64_t root_id; /* 0 = empty slot */
	uint64_t root_stamp;
	uint64_t global_epoch;
	uint32_t kind;
	int32_t result;
	int32_t saved_errno;
	uint32_t target_length;
	union {
		kiki_host_fs_metadata_t metadata;
		char target[HOST_FS_PROBE_PATH_MAX];
	} payload;
	char path[HOST_FS_PROBE_PATH_MAX];
} host_fs_probe_entry_t;

static host_fs_probe_entry_t *g_probe_entries;
static int g_probe_disabled;
static atomic_flag g_probe_lock = ATOMIC_FLAG_INIT;
static uint64_t g_probe_global_epoch = 1;
/* Negative entries validate against this process-global generation rather
 * than the owning root's stamp: multiple kiki_host_fs_root_t objects can pin
 * the SAME directory (the runtime and a kernel each hold a state root), and a
 * per-object stamp would let a mutation through one alias leave a stale
 * ENOENT cached under the other. Positives are unaffected - they are only
 * cached for contract-immutable trees that no mutating alias exists for. */
static uint64_t g_probe_negative_generation = 1;
static uint64_t g_probe_next_root_id = 1;
static uint64_t g_probe_hits;
static uint64_t g_probe_misses;

static void probe_lock(void)
{
	host_spin_lock(&g_probe_lock);
}

static void probe_unlock(void)
{
	atomic_flag_clear_explicit(&g_probe_lock, memory_order_release);
}

/* Callers hold the probe lock. */
static host_fs_probe_entry_t *probe_slot(
	uint64_t root_identity, uint32_t kind, const char *path)
{
	if (!g_probe_entries) {
		if (g_probe_disabled)
			return NULL;
		g_probe_entries = (host_fs_probe_entry_t *)calloc(
			HOST_FS_PROBE_BUCKETS, sizeof(host_fs_probe_entry_t));
		if (!g_probe_entries) {
			g_probe_disabled = 1; /* degrade to uncached, once */
			return NULL;
		}
	}
	uint64_t hash = UINT64_C(1469598103934665603) ^ kind;
	hash *= UINT64_C(1099511628211);
	/* The root is part of the cache key: overlay roots routinely probe the
	 * same relative paths and must not systematically evict each other. */
	for (unsigned root_byte_index = 0;
	     root_byte_index < sizeof(root_identity); ++root_byte_index) {
		hash ^= (root_identity >> (root_byte_index * 8u)) & UINT64_C(0xff);
		hash *= UINT64_C(1099511628211);
	}
	for (const char *cursor = path; *cursor; cursor++) {
		hash ^= (uint8_t)*cursor;
		hash *= UINT64_C(1099511628211);
	}
	return &g_probe_entries[hash & (HOST_FS_PROBE_BUCKETS - 1u)];
}

static int probe_entry_valid(
	const host_fs_probe_entry_t *entry, const kiki_host_fs_root_t *root,
	uint32_t kind, const char *path)
{
	if (!entry || !entry->root_id ||
	    entry->root_id != root->probe_root_id ||
	    entry->global_epoch != g_probe_global_epoch ||
	    entry->kind != kind || strcmp(entry->path, path) != 0)
		return 0;
	/* Positives validate against the owning root's stamp; negatives against
	 * the tree-wide generation (see g_probe_negative_generation). */
	return entry->result == 0
		? entry->root_stamp == root->mutation_stamp
		: entry->root_stamp == g_probe_negative_generation;
}

/* Returns 1 with *result/*saved_errno (and metadata when positive) on hit. */
static int probe_lookup_metadata(
	const kiki_host_fs_root_t *root, uint32_t kind, const char *path,
	kiki_host_fs_metadata_t *metadata, int *result, int32_t *saved_errno)
{
	int hit = 0;
	probe_lock();
	host_fs_probe_entry_t *entry = probe_slot(root->probe_root_id, kind, path);
	if (probe_entry_valid(entry, root, kind, path)) {
		*result = entry->result;
		*saved_errno = entry->saved_errno;
		if (entry->result == 0 && metadata)
			*metadata = entry->payload.metadata;
		hit = 1;
		g_probe_hits++;
	} else {
		g_probe_misses++;
	}
	probe_unlock();
	return hit;
}

static void probe_store_metadata(
	const kiki_host_fs_root_t *root, uint32_t kind, const char *path,
	int result, int32_t saved_errno, const kiki_host_fs_metadata_t *metadata)
{
	if (strlen(path) >= HOST_FS_PROBE_PATH_MAX)
		return;
	if (result == 0 && (!root->cache_positives || !metadata))
		return;
	if (result != 0 && saved_errno != ENOENT && saved_errno != ENOTDIR)
		return;
	probe_lock();
	host_fs_probe_entry_t *entry = probe_slot(root->probe_root_id, kind, path);
	if (entry) {
		entry->root_id = root->probe_root_id;
		entry->root_stamp = result == 0 ? root->mutation_stamp
		                                : g_probe_negative_generation;
		entry->global_epoch = g_probe_global_epoch;
		entry->kind = kind;
		entry->result = result;
		entry->saved_errno = saved_errno;
		entry->target_length = 0;
		if (result == 0)
			entry->payload.metadata = *metadata;
		strcpy(entry->path, path);
	}
	probe_unlock();
}

#ifdef _WIN32
int kiki_host_fs_try_image_read(const kiki_host_fs_root_t *root,
	const char *relative, kiki_host_fs_image_read_t *read)
{
	if (!root->initialized || root->archive || !root->cache_positives ||
	    !strcmp(relative, ".")) return 0;

	/* Honour cached misses without manufacturing incomplete stat entries.
	 * A successful non-directory open already tells us the file type. */
	int result;
	int32_t saved;
	int cached = probe_lookup_metadata(root, HOST_FS_PROBE_METADATA_FOLLOW,
		relative, NULL, &result, &saved);
	if (cached && result != 0) {
		errno = saved;
		return -1;
	}
	kiki_host_fs_image_read_t *timing = read->now_ms ? read : NULL;
	if (timing && !timing->started_ms) timing->started_ms = timing->now_ms();
	HANDLE handle = open_relative_timed(root, relative, GENERIC_READ | SYNCHRONIZE,
		FILE_OPEN, FILE_NON_DIRECTORY_FILE, 1, timing);
	if (handle == INVALID_HANDLE_VALUE) {
		/* Directories and permission errors still need the normal resolver
		 * to preserve directory opens and game-before-sysroot precedence. */
		if (cached || (errno != ENOENT && errno != ENOTDIR)) return 0;
		saved = errno;
		probe_store_metadata(root, HOST_FS_PROBE_METADATA_FOLLOW, relative,
			-1, saved, NULL);
		errno = saved;
		return -1;
	}
	read->opened = 1;
	read->file = stream_from_handle(handle, "rb", 0, timing);
	return 1;
}
#endif

/* The stamp write serializes under the probe lock; the root object is owned
 * by a single runtime but its const-qualified pointer flows through every
 * read-only signature, so the mutation stamp is deliberately written through
 * a cast here rather than de-consting the whole public API. */
static void probe_root_bump(const kiki_host_fs_root_t *root)
{
	if (!root)
		return;
	probe_lock();
	((kiki_host_fs_root_t *)(uintptr_t)root)->mutation_stamp++;
	g_probe_negative_generation++;
	probe_unlock();
}

static void probe_global_bump(void)
{
	probe_lock();
	g_probe_global_epoch++;
	probe_unlock();
}

void kiki_host_fs_root_enable_positive_cache(kiki_host_fs_root_t *root)
{
	if (root)
		root->cache_positives = 1;
}

void kiki_host_fs_probe_cache_counters(uint64_t *hits, uint64_t *misses)
{
	probe_lock();
	if (hits)
		*hits = g_probe_hits;
	if (misses)
		*misses = g_probe_misses;
	probe_unlock();
}

int kiki_host_fs_root_init(
	kiki_host_fs_root_t *root, const char *path, int create)
{
	int result = host_fs_root_init_uncached(root, path, create);
	if (result == 0) {
		probe_lock();
		root->probe_root_id = g_probe_next_root_id++;
		probe_unlock();
		root->mutation_stamp = 1;
		root->cache_positives = 0;
	}
	return result;
}

/* Archive-backed roots answer from an in-memory index and never change, so
 * they bypass the probe cache entirely. */
int kiki_host_fs_root_init_archive(
	kiki_host_fs_root_t *root, const char *archive_path,
	const char *member_root, const char *const *hidden_names)
{
	int result = host_fs_archive_root_init(
		root, archive_path, member_root, hidden_names);
	if (result == 0) {
		probe_lock();
		root->probe_root_id = g_probe_next_root_id++;
		probe_unlock();
		root->mutation_stamp = 1;
	}
	return result;
}

int kiki_host_fs_root_is_archive(const kiki_host_fs_root_t *root)
{
	return root && root->initialized && root->archive != NULL;
}

void kiki_host_fs_root_destroy(kiki_host_fs_root_t *root)
{
	if (root && root->archive) {
		host_fs_archive_root_destroy(root);
		return;
	}
	host_fs_root_destroy_uncached(root);
}

int kiki_host_fs_roots_overlap(
	const kiki_host_fs_root_t *first, const kiki_host_fs_root_t *second)
{
	if (!first || !second || !first->initialized || !second->initialized) {
		errno = EINVAL;
		return -1;
	}
	if (first->archive && second->archive)
		return host_fs_archive_roots_overlap(first, second);
	/* A directory root that holds the archive file could change what an
	 * archive root serves, so it overlaps. */
	if (first->archive)
		return host_fs_file_beneath_root(
			second, kiki_host_archive_host_path(first->archive));
	if (second->archive)
		return host_fs_file_beneath_root(
			first, kiki_host_archive_host_path(second->archive));
	return host_fs_roots_overlap_uncached(first, second);
}

int kiki_host_fs_lock(
	const kiki_host_fs_root_t *root, const char *relative,
	kiki_host_fs_lock_t *lock)
{
	if (root && root->archive) {
		if (lock)
			memset(lock, 0, sizeof(*lock));
		errno = EROFS;
		return -1;
	}
	return host_fs_lock_uncached(root, relative, lock);
}

int kiki_host_fs_space(
	const kiki_host_fs_root_t *root, const char *relative, int follow_links,
	kiki_host_fs_space_t *space)
{
	if (root && root->archive)
		return host_fs_archive_space(root, relative, follow_links, space);
	return host_fs_space_uncached(root, relative, follow_links, space);
}

int kiki_host_fs_directory_open(
	const kiki_host_fs_root_t *root, const char *relative, int follow_links,
	kiki_host_fs_directory_t **result)
{
	if (!root || !root->archive)
		return host_fs_directory_open_uncached(
			root, relative, follow_links, result);
	if (!result) {
		errno = EINVAL;
		return -1;
	}
	*result = NULL;
	struct host_fs_archive_directory *archive_directory = NULL;
	if (host_fs_archive_directory_open(
	        root, relative, follow_links, &archive_directory) != 0)
		return -1;
	kiki_host_fs_directory_t *directory =
		(kiki_host_fs_directory_t *)calloc(1, sizeof(*directory));
	if (!directory) {
		host_fs_archive_directory_close(archive_directory);
		errno = ENOMEM;
		return -1;
	}
	directory->archive = archive_directory;
	*result = directory;
	return 0;
}

int kiki_host_fs_directory_next(
	kiki_host_fs_directory_t *directory, char *name, size_t capacity,
	uint8_t *type, uint64_t *identity)
{
	if (directory && directory->archive)
		return host_fs_archive_directory_next(
			directory->archive, name, capacity, type, identity);
	return host_fs_directory_next_uncached(
		directory, name, capacity, type, identity);
}

int kiki_host_fs_directory_metadata(
	kiki_host_fs_directory_t *directory, kiki_host_fs_metadata_t *metadata)
{
	if (directory && directory->archive)
		return host_fs_archive_directory_metadata(directory->archive, metadata);
	return host_fs_directory_metadata_uncached(directory, metadata);
}

int kiki_host_fs_directory_space(
	kiki_host_fs_directory_t *directory, kiki_host_fs_space_t *space)
{
	if (directory && directory->archive)
		return host_fs_archive_directory_space(directory->archive, space);
	return host_fs_directory_space_uncached(directory, space);
}

void kiki_host_fs_directory_close(kiki_host_fs_directory_t *directory)
{
	if (directory && directory->archive) {
		host_fs_archive_directory_close(directory->archive);
		free(directory);
		return;
	}
	host_fs_directory_close_uncached(directory);
}

int kiki_host_fs_metadata(
	const kiki_host_fs_root_t *root, const char *relative, int follow_links,
	kiki_host_fs_metadata_t *metadata)
{
	if (root && root->archive)
		return host_fs_archive_metadata(root, relative, follow_links, metadata);
	if (!root || !root->initialized || !relative || !metadata)
		return host_fs_metadata_uncached(
			root, relative, follow_links, metadata);
	uint32_t kind = follow_links ? HOST_FS_PROBE_METADATA_FOLLOW
	                             : HOST_FS_PROBE_METADATA_NOFOLLOW;
	int result;
	int32_t saved_errno;
	if (probe_lookup_metadata(
	        root, kind, relative, metadata, &result, &saved_errno)) {
		if (result != 0)
			errno = saved_errno;
		return result;
	}
	result = host_fs_metadata_uncached(
		root, relative, follow_links, metadata);
	saved_errno = errno; /* the store's lazy allocation must not leak errno */
	probe_store_metadata(
		root, kind, relative, result, result != 0 ? saved_errno : 0,
		metadata);
	errno = saved_errno;
	return result;
}

int kiki_host_fs_lstat(
	const kiki_host_fs_root_t *root, const char *relative,
	kiki_host_fs_metadata_t *metadata)
{
	if (root && root->archive)
		return host_fs_archive_lstat(root, relative, metadata);
	if (!root || !root->initialized || !relative || !metadata)
		return host_fs_lstat_uncached(root, relative, metadata);
	int result;
	int32_t saved_errno;
	if (probe_lookup_metadata(
	        root, HOST_FS_PROBE_LSTAT, relative, metadata, &result,
	        &saved_errno)) {
		if (result != 0)
			errno = saved_errno;
		return result;
	}
	result = host_fs_lstat_uncached(root, relative, metadata);
	saved_errno = errno; /* the store's lazy allocation must not leak errno */
	probe_store_metadata(
		root, HOST_FS_PROBE_LSTAT, relative, result,
		result != 0 ? saved_errno : 0, metadata);
	errno = saved_errno;
	return result;
}

int kiki_host_fs_readlink(
	const kiki_host_fs_root_t *root, const char *relative,
	char *target, size_t capacity, size_t *length)
{
	if (root && root->archive)
		return host_fs_archive_readlink(root, relative, target, capacity, length);
	if (!root || !root->initialized || !relative || !target || !capacity)
		return host_fs_readlink_uncached(
			root, relative, target, capacity, length);
	int hit = 0;
	int result = -1;
	int32_t saved_errno = 0;
	size_t cached_length = 0;
	probe_lock();
	host_fs_probe_entry_t *entry =
		probe_slot(root->probe_root_id, HOST_FS_PROBE_READLINK, relative);
	if (probe_entry_valid(entry, root, HOST_FS_PROBE_READLINK, relative) &&
	    (entry->result != 0 || entry->target_length < capacity)) {
		result = entry->result;
		saved_errno = entry->saved_errno;
		if (result == 0) {
			cached_length = entry->target_length;
			memcpy(target, entry->payload.target, cached_length);
			target[cached_length] = '\0';
		}
		hit = 1;
		g_probe_hits++;
	} else {
		g_probe_misses++;
	}
	probe_unlock();
	if (hit) {
		if (result != 0)
			errno = saved_errno;
		else if (length)
			*length = cached_length;
		return result;
	}
	size_t resolved_length = 0;
	result = host_fs_readlink_uncached(
		root, relative, target, capacity, &resolved_length);
	int32_t final_errno = errno;
	saved_errno = result != 0 ? final_errno : 0;
	if (length)
		*length = resolved_length;
	if (strlen(relative) < HOST_FS_PROBE_PATH_MAX &&
	    (result == 0
	         ? (root->cache_positives &&
	            resolved_length < HOST_FS_PROBE_PATH_MAX)
	         : (saved_errno == ENOENT || saved_errno == ENOTDIR ||
	            saved_errno == EINVAL))) {
		probe_lock();
		entry = probe_slot(root->probe_root_id, HOST_FS_PROBE_READLINK, relative);
		if (entry) {
			entry->root_id = root->probe_root_id;
			entry->root_stamp = result == 0
				? root->mutation_stamp
				: g_probe_negative_generation;
			entry->global_epoch = g_probe_global_epoch;
			entry->kind = HOST_FS_PROBE_READLINK;
			entry->result = result;
			entry->saved_errno = saved_errno;
			entry->target_length = (uint32_t)resolved_length;
			if (result == 0)
				memcpy(entry->payload.target, target,
				       resolved_length + 1u);
			strcpy(entry->path, relative);
		}
		probe_unlock();
	}
	errno = final_errno; /* the store's lazy allocation must not leak errno */
	return result;
}

/* Every mutator bumps BEFORE and AFTER the host operation. The pre-bump
 * invalidates entries observed before the mutation; the post-bump closes the
 * race where a concurrent probe lands between the pre-bump and the host
 * operation and would otherwise store a poisoned entry stamped with the
 * already-bumped generation. Bumps do not modify errno. */

/* Archive-backed roots are read-only for their whole lifetime. */
static int archive_refuses_mutation(const kiki_host_fs_root_t *root)
{
	if (!root || !root->archive)
		return 0;
	errno = EROFS;
	return 1;
}

FILE *kiki_host_fs_open(
	const kiki_host_fs_root_t *root, const char *relative, int follow_links,
	const char *mode)
{
	if (archive_refuses_mutation(root)) {
		/* A member stream's file position is inside the archive; only a
		 * caller that takes the extent may receive one. */
		if (mode && !strpbrk(mode, "wax+"))
			errno = ENOTSUP;
		return NULL;
	}
	/* Create/truncate/append-capable modes can materialize a path. */
	int mutates = mode && strpbrk(mode, "wa") != NULL;
	if (mutates)
		probe_root_bump(root);
	FILE *stream = host_fs_open_uncached(root, relative, follow_links, mode);
	if (mutates) {
		int saved_errno = errno;
		probe_root_bump(root);
		errno = saved_errno;
	}
	return stream;
}

FILE *kiki_host_fs_open_extent(
	const kiki_host_fs_root_t *root, const char *relative, int follow_links,
	const char *mode, kiki_host_fs_extent_t *extent)
{
	if (!extent) {
		errno = EINVAL;
		return NULL;
	}
	memset(extent, 0, sizeof(*extent));
	if (root && root->archive)
		return host_fs_archive_open(root, relative, follow_links, mode, extent);
	return kiki_host_fs_open(root, relative, follow_links, mode);
}

int kiki_host_fs_set_times(
	const kiki_host_fs_root_t *root, const char *relative, int follow_links,
	const kiki_host_fs_time_update_t times[2])
{
	if (archive_refuses_mutation(root))
		return -1;
	probe_root_bump(root);
	int result = host_fs_set_times_uncached(
		root, relative, follow_links, times);
	int saved_errno = errno;
	probe_root_bump(root);
	errno = saved_errno;
	return result;
}

int kiki_host_fs_stream_set_times(
	FILE *stream, const kiki_host_fs_time_update_t times[2])
{
	probe_global_bump();
	int result = host_fs_stream_set_times_uncached(stream, times);
	int saved_errno = errno;
	probe_global_bump();
	errno = saved_errno;
	return result;
}

int kiki_host_fs_stream_chmod(FILE *stream, uint32_t mode)
{
	probe_global_bump();
	int result = host_fs_stream_chmod_uncached(stream, mode);
	int saved_errno = errno;
	probe_global_bump();
	errno = saved_errno;
	return result;
}

int kiki_host_fs_mkdir(
	const kiki_host_fs_root_t *root, const char *relative, uint32_t mode)
{
	if (archive_refuses_mutation(root))
		return -1;
	probe_root_bump(root);
	int result = host_fs_mkdir_uncached(root, relative, mode);
	int saved_errno = errno;
	probe_root_bump(root);
	errno = saved_errno;
	return result;
}

int kiki_host_fs_unlink(
	const kiki_host_fs_root_t *root, const char *relative)
{
	if (archive_refuses_mutation(root))
		return -1;
	probe_root_bump(root);
	int result = host_fs_unlink_uncached(root, relative);
	int saved_errno = errno;
	probe_root_bump(root);
	errno = saved_errno;
	return result;
}

int kiki_host_fs_rmdir(
	const kiki_host_fs_root_t *root, const char *relative)
{
	if (archive_refuses_mutation(root))
		return -1;
	probe_root_bump(root);
	int result = host_fs_rmdir_uncached(root, relative);
	int saved_errno = errno;
	probe_root_bump(root);
	errno = saved_errno;
	return result;
}

int kiki_host_fs_rename(
	const kiki_host_fs_root_t *root, const char *source,
	const char *destination, int replace)
{
	if (archive_refuses_mutation(root))
		return -1;
	probe_root_bump(root);
	int result = host_fs_rename_uncached(root, source, destination, replace);
	int saved_errno = errno;
	probe_root_bump(root);
	errno = saved_errno;
	return result;
}

int kiki_host_fs_link(
	const kiki_host_fs_root_t *root, const char *source,
	const char *destination)
{
	if (archive_refuses_mutation(root))
		return -1;
	probe_root_bump(root);
	int result = host_fs_link_uncached(root, source, destination);
	int saved_errno = errno;
	probe_root_bump(root);
	errno = saved_errno;
	return result;
}

int kiki_host_fs_chmod(
	const kiki_host_fs_root_t *root, const char *relative, uint32_t mode,
	int is_directory)
{
	if (archive_refuses_mutation(root))
		return -1;
	probe_root_bump(root);
	int result = host_fs_chmod_uncached(root, relative, mode, is_directory);
	int saved_errno = errno;
	probe_root_bump(root);
	errno = saved_errno;
	return result;
}

int kiki_host_fs_directory_set_times(
	kiki_host_fs_directory_t *directory,
	const kiki_host_fs_time_update_t times[2])
{
	if (directory && directory->archive) {
		errno = EROFS;
		return -1;
	}
	probe_global_bump();
	int result = host_fs_directory_set_times_uncached(directory, times);
	int saved_errno = errno;
	probe_global_bump();
	errno = saved_errno;
	return result;
}

int kiki_host_fs_directory_chmod(
	kiki_host_fs_directory_t *directory, uint32_t mode)
{
	if (directory && directory->archive) {
		errno = EROFS;
		return -1;
	}
	probe_global_bump();
	int result = host_fs_directory_chmod_uncached(directory, mode);
	int saved_errno = errno;
	probe_global_bump();
	errno = saved_errno;
	return result;
}
