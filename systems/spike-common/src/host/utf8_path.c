#include "host/utf8_path.h"

#include <errno.h>
#include <stdlib.h>
#include <string.h>

static int utf8_continuation(unsigned char value)
{
	return value >= 0x80u && value <= 0xbfu;
}

int kiki_utf8_validate_text(const char *text)
{
	if (!text)
		goto invalid;
	const unsigned char *cursor = (const unsigned char *)text;
	while (*cursor) {
		if (*cursor <= 0x7fu) {
			cursor++;
			continue;
		}
		if (*cursor >= 0xc2u && *cursor <= 0xdfu) {
			if (!cursor[1] || !utf8_continuation(cursor[1]))
				goto invalid;
			cursor += 2;
			continue;
		}
		if (*cursor >= 0xe0u && *cursor <= 0xefu) {
			if (!cursor[1] ||
			    (*cursor == 0xe0u && cursor[1] < 0xa0u) ||
			    (*cursor == 0xedu && cursor[1] > 0x9fu) ||
			    !utf8_continuation(cursor[1]) || !cursor[2] ||
			    !utf8_continuation(cursor[2]))
				goto invalid;
			cursor += 3;
			continue;
		}
		if (*cursor >= 0xf0u && *cursor <= 0xf4u) {
			if (!cursor[1] ||
			    (*cursor == 0xf0u && cursor[1] < 0x90u) ||
			    (*cursor == 0xf4u && cursor[1] > 0x8fu) ||
			    !utf8_continuation(cursor[1]) || !cursor[2] ||
			    !utf8_continuation(cursor[2]) || !cursor[3] ||
			    !utf8_continuation(cursor[3]))
				goto invalid;
			cursor += 4;
			continue;
		}
		goto invalid;
	}
	return 0;

invalid:
	errno = EINVAL;
	return -1;
}

#if defined(_WIN32)
#include <windows.h>

struct kiki_path_directory {
	HANDLE find;
	WIN32_FIND_DATAW data;
	int has_current;
	int exhausted;
};

static int windows_error(DWORD error)
{
	switch (error) {
	case ERROR_FILE_NOT_FOUND:
	case ERROR_PATH_NOT_FOUND:
	case ERROR_INVALID_DRIVE:
		errno = ENOENT;
		break;
	case ERROR_ACCESS_DENIED:
	case ERROR_SHARING_VIOLATION:
	case ERROR_LOCK_VIOLATION:
		errno = EACCES;
		break;
	case ERROR_ALREADY_EXISTS:
	case ERROR_FILE_EXISTS:
		errno = EEXIST;
		break;
	case ERROR_NOT_SAME_DEVICE:
		errno = EXDEV;
		break;
	case ERROR_DISK_FULL:
	case ERROR_HANDLE_DISK_FULL:
		errno = ENOSPC;
		break;
	case ERROR_FILENAME_EXCED_RANGE:
		errno = ENAMETOOLONG;
		break;
	case ERROR_DIR_NOT_EMPTY:
		errno = ENOTEMPTY;
		break;
	case ERROR_NO_UNICODE_TRANSLATION:
	case ERROR_INVALID_NAME:
	case ERROR_BAD_PATHNAME:
	case ERROR_INVALID_PARAMETER:
		errno = EINVAL;
		break;
	default:
		errno = EIO;
		break;
	}
	return -1;
}

wchar_t *kiki_utf8_windows(const char *text)
{
	if (!text) {
		errno = EINVAL;
		return NULL;
	}
	int count = MultiByteToWideChar(
		CP_UTF8, MB_ERR_INVALID_CHARS, text, -1, NULL, 0);
	if (count <= 0) {
		windows_error(GetLastError());
		return NULL;
	}
	if ((size_t)count > SIZE_MAX / sizeof(wchar_t)) {
		errno = ENOMEM;
		return NULL;
	}
	wchar_t *wide = (wchar_t *)malloc((size_t)count * sizeof(wchar_t));
	if (!wide) {
		errno = ENOMEM;
		return NULL;
	}
	if (MultiByteToWideChar(
		    CP_UTF8, MB_ERR_INVALID_CHARS, text, -1, wide, count) != count) {
		DWORD error = GetLastError();
		free(wide);
		windows_error(error);
		return NULL;
	}
	return wide;
}

static wchar_t *absolute_wide_path(const wchar_t *path)
{
	DWORD required = GetFullPathNameW(path, 0, NULL, NULL);
	if (!required) {
		windows_error(GetLastError());
		return NULL;
	}
	if ((size_t)required > SIZE_MAX / sizeof(wchar_t)) {
		errno = ENOMEM;
		return NULL;
	}
	wchar_t *absolute =
		(wchar_t *)malloc((size_t)required * sizeof(wchar_t));
	if (!absolute) {
		errno = ENOMEM;
		return NULL;
	}
	DWORD copied = GetFullPathNameW(path, required, absolute, NULL);
	if (!copied || copied >= required) {
		DWORD error = GetLastError();
		free(absolute);
		windows_error(error ? error : ERROR_FILENAME_EXCED_RANGE);
		return NULL;
	}
	for (wchar_t *cursor = absolute; *cursor; ++cursor)
		if (*cursor == L'/')
			*cursor = L'\\';
	return absolute;
}

wchar_t *kiki_path_windows_extended(const char *path_utf8)
{
	wchar_t *wide = kiki_utf8_windows(path_utf8);
	if (!wide)
		return NULL;
	if (!wide[0]) {
		free(wide);
		errno = ENOENT;
		return NULL;
	}
	wchar_t *absolute = absolute_wide_path(wide);
	free(wide);
	if (!absolute)
		return NULL;
	if (wcsncmp(absolute, L"\\\\?\\", 4u) == 0)
		return absolute;

	const wchar_t *prefix = L"\\\\?\\";
	size_t skip = 0;
	if (wcsncmp(absolute, L"\\\\", 2u) == 0) {
		prefix = L"\\\\?\\UNC\\";
		skip = 2u;
	}
	size_t prefix_length = wcslen(prefix);
	size_t length = wcslen(absolute);
	if (length < skip || length - skip >
	    SIZE_MAX / sizeof(wchar_t) - prefix_length - 1u) {
		free(absolute);
		errno = ENAMETOOLONG;
		return NULL;
	}
	wchar_t *extended = (wchar_t *)malloc(
		(prefix_length + length - skip + 1u) * sizeof(wchar_t));
	if (!extended) {
		free(absolute);
		errno = ENOMEM;
		return NULL;
	}
	memcpy(extended, prefix, prefix_length * sizeof(wchar_t));
	memcpy(extended + prefix_length, absolute + skip,
	       (length - skip + 1u) * sizeof(wchar_t));
	free(absolute);
	return extended;
}

int kiki_path_windows_name_utf8(
	const wchar_t *name, char *destination, size_t capacity)
{
	if (!name || !destination || !capacity) {
		errno = EINVAL;
		return -1;
	}
	int required = WideCharToMultiByte(
		CP_UTF8, WC_ERR_INVALID_CHARS, name, -1, NULL, 0, NULL, NULL);
	if (required <= 0)
		return windows_error(GetLastError());
	if ((size_t)required > capacity) {
		errno = ENAMETOOLONG;
		return -1;
	}
	if (WideCharToMultiByte(
		    CP_UTF8, WC_ERR_INVALID_CHARS, name, -1, destination,
		    (int)capacity, NULL, NULL) != required)
		return windows_error(GetLastError());
	return 0;
}

int kiki_utf8_validate(const char *text)
{
	wchar_t *wide = kiki_utf8_windows(text);
	if (!wide)
		return -1;
	free(wide);
	return 0;
}

FILE *kiki_path_fopen(const char *path_utf8, const char *mode)
{
	if (!mode || !mode[0]) {
		errno = EINVAL;
		return NULL;
	}
	wchar_t *path = kiki_path_windows_extended(path_utf8);
	if (!path)
		return NULL;
	wchar_t wide_mode[16];
	size_t mode_length = strlen(mode);
	if (mode_length >= sizeof(wide_mode) / sizeof(wide_mode[0])) {
		free(path);
		errno = EINVAL;
		return NULL;
	}
	for (size_t index = 0; index <= mode_length; ++index)
		wide_mode[index] = (unsigned char)mode[index];
	FILE *file = _wfopen(path, wide_mode);
	free(path);
	return file;
}

int kiki_path_stat(const char *path_utf8, kiki_path_metadata_t *metadata)
{
	if (!metadata) {
		errno = EINVAL;
		return -1;
	}
	wchar_t *path = kiki_path_windows_extended(path_utf8);
	if (!path)
		return -1;
	WIN32_FILE_ATTRIBUTE_DATA data;
	if (!GetFileAttributesExW(path, GetFileExInfoStandard, &data)) {
		DWORD error = GetLastError();
		free(path);
		return windows_error(error);
	}
	free(path);
	metadata->size = ((uint64_t)data.nFileSizeHigh << 32) |
	                 data.nFileSizeLow;
	metadata->is_directory =
		(data.dwFileAttributes & FILE_ATTRIBUTE_DIRECTORY) != 0;
	metadata->is_read_only =
		(data.dwFileAttributes & FILE_ATTRIBUTE_READONLY) != 0;
	metadata->is_reparse_point =
		(data.dwFileAttributes & FILE_ATTRIBUTE_REPARSE_POINT) != 0;
	metadata->mode = metadata->is_directory ? 0040555u : 0100444u;
	if (!metadata->is_read_only)
		metadata->mode |= metadata->is_directory ? 0222u : 0222u;
	return 0;
}

int kiki_path_mkdir(const char *path_utf8, uint32_t mode)
{
	(void)mode;
	wchar_t *path = kiki_path_windows_extended(path_utf8);
	if (!path)
		return -1;
	if (!CreateDirectoryW(path, NULL)) {
		DWORD error = GetLastError();
		free(path);
		return windows_error(error);
	}
	free(path);
	return 0;
}

int kiki_path_rmdir(const char *path_utf8)
{
	wchar_t *path = kiki_path_windows_extended(path_utf8);
	if (!path)
		return -1;
	if (!RemoveDirectoryW(path)) {
		DWORD error = GetLastError();
		free(path);
		return windows_error(error);
	}
	free(path);
	return 0;
}

int kiki_path_set_writable(const char *path_utf8, int writable)
{
	wchar_t *path = kiki_path_windows_extended(path_utf8);
	if (!path)
		return -1;
	DWORD attributes = GetFileAttributesW(path);
	if (attributes == INVALID_FILE_ATTRIBUTES) {
		DWORD error = GetLastError();
		free(path);
		return windows_error(error);
	}
	DWORD replacement = writable
		? attributes & ~FILE_ATTRIBUTE_READONLY
		: attributes | FILE_ATTRIBUTE_READONLY;
	if (replacement != attributes && !SetFileAttributesW(path, replacement)) {
		DWORD error = GetLastError();
		free(path);
		return windows_error(error);
	}
	free(path);
	return 0;
}

int kiki_path_remove_file(const char *path_utf8)
{
	wchar_t *path = kiki_path_windows_extended(path_utf8);
	if (!path)
		return -1;
	DWORD attributes = GetFileAttributesW(path);
	int was_read_only = attributes != INVALID_FILE_ATTRIBUTES &&
		(attributes & FILE_ATTRIBUTE_READONLY) != 0;
	if (was_read_only &&
	    !SetFileAttributesW(path, attributes & ~FILE_ATTRIBUTE_READONLY)) {
		DWORD error = GetLastError();
		free(path);
		return windows_error(error);
	}
	if (!DeleteFileW(path)) {
		DWORD error = GetLastError();
		if (was_read_only)
			(void)SetFileAttributesW(path, attributes);
		free(path);
		return windows_error(error);
	}
	free(path);
	return 0;
}

int kiki_path_rename_replace(
	const char *source_utf8, const char *destination_utf8)
{
	wchar_t *source = kiki_path_windows_extended(source_utf8);
	wchar_t *destination = kiki_path_windows_extended(destination_utf8);
	if (!source || !destination) {
		free(source);
		free(destination);
		return -1;
	}
	DWORD attributes = GetFileAttributesW(destination);
	int was_read_only = attributes != INVALID_FILE_ATTRIBUTES &&
		(attributes & FILE_ATTRIBUTE_READONLY) != 0;
	if (was_read_only && !SetFileAttributesW(
	        destination, attributes & ~FILE_ATTRIBUTE_READONLY)) {
		DWORD error = GetLastError();
		free(source);
		free(destination);
		return windows_error(error);
	}
	if (!MoveFileExW(source, destination, MOVEFILE_REPLACE_EXISTING)) {
		DWORD error = GetLastError();
		if (was_read_only)
			(void)SetFileAttributesW(destination, attributes);
		free(source);
		free(destination);
		return windows_error(error);
	}
	free(source);
	free(destination);
	return 0;
}

int kiki_path_directory_open(
	const char *path_utf8, kiki_path_directory_t **out_directory)
{
	if (!out_directory) {
		errno = EINVAL;
		return -1;
	}
	*out_directory = NULL;
	wchar_t *path = kiki_path_windows_extended(path_utf8);
	if (!path)
		return -1;
	size_t length = wcslen(path);
	if (length > SIZE_MAX / sizeof(wchar_t) - 3u) {
		free(path);
		errno = ENAMETOOLONG;
		return -1;
	}
	wchar_t *pattern = (wchar_t *)realloc(
		path, (length + 3u) * sizeof(wchar_t));
	if (!pattern) {
		free(path);
		errno = ENOMEM;
		return -1;
	}
	if (length && pattern[length - 1u] != L'\\')
		pattern[length++] = L'\\';
	pattern[length++] = L'*';
	pattern[length] = L'\0';
	kiki_path_directory_t *directory =
		(kiki_path_directory_t *)calloc(1, sizeof(*directory));
	if (!directory) {
		free(pattern);
		errno = ENOMEM;
		return -1;
	}
	directory->find = FindFirstFileExW(
		pattern, FindExInfoBasic, &directory->data,
		FindExSearchNameMatch, NULL, FIND_FIRST_EX_LARGE_FETCH);
	if (directory->find == INVALID_HANDLE_VALUE &&
	    GetLastError() == ERROR_INVALID_PARAMETER)
		directory->find = FindFirstFileExW(
			pattern, FindExInfoBasic, &directory->data,
			FindExSearchNameMatch, NULL, 0);
	free(pattern);
	if (directory->find == INVALID_HANDLE_VALUE) {
		DWORD error = GetLastError();
		if (error == ERROR_FILE_NOT_FOUND) {
			directory->exhausted = 1;
			*out_directory = directory;
			return 0;
		}
		free(directory);
		return windows_error(error);
	}
	directory->has_current = 1;
	*out_directory = directory;
	return 0;
}

int kiki_path_directory_next(
	kiki_path_directory_t *directory, char *name_utf8, size_t capacity,
	uint8_t *type)
{
	if (!directory || !name_utf8 || !capacity || !type) {
		errno = EINVAL;
		return -1;
	}
	for (;;) {
		if (directory->exhausted)
			return 0;
		if (!directory->has_current) {
			if (!FindNextFileW(directory->find, &directory->data)) {
				DWORD error = GetLastError();
				if (error == ERROR_NO_MORE_FILES) {
					directory->exhausted = 1;
					return 0;
				}
				return windows_error(error);
			}
		} else {
			directory->has_current = 0;
		}
		if (wcscmp(directory->data.cFileName, L".") == 0 ||
		    wcscmp(directory->data.cFileName, L"..") == 0)
			continue;
		if (kiki_path_windows_name_utf8(
		        directory->data.cFileName, name_utf8, capacity) != 0)
			return -1;
		*type = (directory->data.dwFileAttributes &
		         FILE_ATTRIBUTE_REPARSE_POINT) ? 10u :
		        (directory->data.dwFileAttributes &
		         FILE_ATTRIBUTE_DIRECTORY) ? 4u : 8u;
		return 1;
	}
}

void kiki_path_directory_close(kiki_path_directory_t *directory)
{
	if (!directory)
		return;
	if (directory->find != INVALID_HANDLE_VALUE)
		FindClose(directory->find);
	free(directory);
}

#else

#include <dirent.h>
#include <sys/stat.h>
#include <unistd.h>

struct kiki_path_directory {
	DIR *directory;
};

int kiki_utf8_validate(const char *text)
{
	if (!text) {
		errno = EINVAL;
		return -1;
	}
	/* Unix host paths are byte strings. Preserve their existing behavior. */
	return 0;
}

FILE *kiki_path_fopen(const char *path_utf8, const char *mode)
{
	return fopen(path_utf8, mode);
}

int kiki_path_stat(const char *path_utf8, kiki_path_metadata_t *metadata)
{
	if (!metadata) {
		errno = EINVAL;
		return -1;
	}
	struct stat status;
	if (stat(path_utf8, &status) != 0)
		return -1;
	metadata->size = (uint64_t)status.st_size;
	metadata->is_directory = S_ISDIR(status.st_mode);
	metadata->is_read_only = (status.st_mode & 0222u) == 0;
	metadata->is_reparse_point = 0;
	metadata->mode = (uint32_t)status.st_mode;
	return 0;
}

int kiki_path_mkdir(const char *path_utf8, uint32_t mode)
{
	return mkdir(path_utf8, (mode_t)mode);
}

int kiki_path_rmdir(const char *path_utf8)
{
	return rmdir(path_utf8);
}

int kiki_path_remove_file(const char *path_utf8)
{
	return unlink(path_utf8);
}

int kiki_path_rename_replace(
	const char *source_utf8, const char *destination_utf8)
{
	return rename(source_utf8, destination_utf8);
}

int kiki_path_set_writable(const char *path_utf8, int writable)
{
	struct stat status;
	if (stat(path_utf8, &status) != 0)
		return -1;
	mode_t mode = status.st_mode;
	mode = writable ? mode | S_IWUSR : mode & ~(S_IWUSR | S_IWGRP | S_IWOTH);
	return chmod(path_utf8, mode);
}

int kiki_path_directory_open(
	const char *path_utf8, kiki_path_directory_t **out_directory)
{
	if (!out_directory) {
		errno = EINVAL;
		return -1;
	}
	*out_directory = NULL;
	DIR *host = opendir(path_utf8);
	if (!host)
		return -1;
	kiki_path_directory_t *directory =
		(kiki_path_directory_t *)calloc(1, sizeof(*directory));
	if (!directory) {
		closedir(host);
		errno = ENOMEM;
		return -1;
	}
	directory->directory = host;
	*out_directory = directory;
	return 0;
}

int kiki_path_directory_next(
	kiki_path_directory_t *directory, char *name_utf8, size_t capacity,
	uint8_t *type)
{
	if (!directory || !name_utf8 || !capacity || !type) {
		errno = EINVAL;
		return -1;
	}
	for (;;) {
		errno = 0;
		struct dirent *entry = readdir(directory->directory);
		if (!entry)
			return errno ? -1 : 0;
		if (strcmp(entry->d_name, ".") == 0 ||
		    strcmp(entry->d_name, "..") == 0)
			continue;
		size_t length = strlen(entry->d_name);
		if (length >= capacity) {
			errno = ENAMETOOLONG;
			return -1;
		}
		memcpy(name_utf8, entry->d_name, length + 1u);
#if defined(DT_DIR)
		if (entry->d_type == DT_DIR)
			*type = 4u;
		else if (entry->d_type == DT_REG)
			*type = 8u;
		else if (entry->d_type == DT_LNK)
			*type = 10u;
		else
			*type = 0u;
#else
		*type = 0u;
#endif
		return 1;
	}
}

void kiki_path_directory_close(kiki_path_directory_t *directory)
{
	if (!directory)
		return;
	closedir(directory->directory);
	free(directory);
}

#endif
