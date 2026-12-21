#ifndef KIKI_UTF8_PATH_H
#define KIKI_UTF8_PATH_H

#include <stddef.h>
#include <stdint.h>
#include <stdio.h>

#if defined(_WIN32)
#include <wchar.h>
#endif

typedef struct {
	uint64_t size;
	uint32_t mode;
	int is_directory;
	int is_read_only;
	int is_reparse_point;
} kiki_path_metadata_t;

typedef struct kiki_path_directory kiki_path_directory_t;

/* Every path accepted here is UTF-8. On failure, the functions return the
 * conventional C error value and set errno. Returned FILE and directory
 * handles remain caller-owned. These helpers allocate only at filesystem
 * boundaries; runtime input and output hot paths never call them. */
int kiki_utf8_validate(const char *text);
/* Strict, allocation-free validation for protocol and semantic text. Unlike
 * host paths on Unix, these strings must be well-formed UTF-8. */
int kiki_utf8_validate_text(const char *text);
FILE *kiki_path_fopen(const char *path_utf8, const char *mode);
int kiki_path_stat(const char *path_utf8, kiki_path_metadata_t *metadata);
int kiki_path_mkdir(const char *path_utf8, uint32_t mode);
int kiki_path_rmdir(const char *path_utf8);
int kiki_path_remove_file(const char *path_utf8);
int kiki_path_rename_replace(
	const char *source_utf8, const char *destination_utf8);
int kiki_path_set_writable(const char *path_utf8, int writable);

int kiki_path_directory_open(
	const char *path_utf8, kiki_path_directory_t **directory);
/* Returns 1 for an entry, 0 at end of enumeration, and -1 on error. */
int kiki_path_directory_next(
	kiki_path_directory_t *directory, char *name_utf8, size_t capacity,
	uint8_t *type);
void kiki_path_directory_close(kiki_path_directory_t *directory);

#if defined(_WIN32)
/* Strict UTF-8 to UTF-16 conversion without path normalization. */
wchar_t *kiki_utf8_windows(const char *text);

/* Strictly converts UTF-8 to an absolute, normalized extended-length Windows
 * path. The caller owns the returned allocation and releases it with free(). */
wchar_t *kiki_path_windows_extended(const char *path_utf8);

/* Converts a Windows filename component to strict UTF-8. */
int kiki_path_windows_name_utf8(
	const wchar_t *name, char *destination, size_t capacity);
#endif

#endif
