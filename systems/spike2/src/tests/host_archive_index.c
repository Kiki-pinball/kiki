/*
 * Stored-ZIP archive index gates (host/host_archive.c).
 *
 * ROM-set archives are user-supplied, so these tests pin the trust rules:
 *  - classic and ZIP64 archives index to the same tree, with implied parent
 *    directories, Unix modes, symbolic links and name-ordered children;
 *  - member bytes are reachable through an extent and a positioned stream
 *    that report exactly the stored data;
 *  - names are byte-exact (case-only pairs coexist);
 *  - compressed, encrypted, duplicate, nested-under-file, absolute, dot,
 *    backslash and empty-component members are refused at open;
 *  - a local header that disagrees with the central directory, or member
 *    bytes that would run into the central directory, are refused at member
 *    open, so no read can leave the archive.
 * The archives are generated here; no game asset is needed.
 */

#include "host/host_archive.h"
#include "zip_test_writer.h"

#include <errno.h>
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#if defined(_WIN32)
#include <windows.h>
#define get_pid() ((unsigned long)GetCurrentProcessId())
typedef volatile LONG barrier_flag_t;
static LONG barrier_inc(barrier_flag_t *v) { return InterlockedIncrement(v); }
static LONG barrier_load(barrier_flag_t *v) { return InterlockedCompareExchange(v, 0, 0); }
static void barrier_set(barrier_flag_t *v, LONG x) { InterlockedExchange(v, x); }
#else
#include <pthread.h>
#include <sched.h>
#include <stdatomic.h>
#include <unistd.h>
#define get_pid() ((unsigned long)getpid())
typedef atomic_int barrier_flag_t;
static int barrier_inc(barrier_flag_t *v) {
	return atomic_fetch_add_explicit(v, 1, memory_order_acq_rel) + 1;
}
static int barrier_load(barrier_flag_t *v) {
	return atomic_load_explicit(v, memory_order_acquire);
}
static void barrier_set(barrier_flag_t *v, int x) {
	atomic_store_explicit(v, x, memory_order_release);
}
#endif

static int failures;

static void check(int condition, const char *description)
{
	printf("  [%s] %s\n", condition ? "PASS" : "FAIL", description);
	if (!condition) failures++;
}

/* ---- checks ---- */

static int read_member_text(
	const kiki_host_archive_t *archive, const char *path, char *text, size_t capacity)
{
	const kiki_host_archive_entry_t *entry = kiki_host_archive_lookup(archive, path);
	if (!entry) return 0;
	kiki_host_archive_extent_t extent;
	FILE *stream = kiki_host_archive_open_member(archive, entry, &extent);
	if (!stream || extent.length >= capacity) {
		if (stream) fclose(stream);
		return 0;
	}
	size_t got = fread(text, 1, (size_t)extent.length, stream);
	fclose(stream);
	text[got] = '\0';
	return got == extent.length;
}

static void check_tree(const char *path, const char *label)
{
	printf("%s archive tree:\n", label);
	kiki_host_archive_t *archive = NULL;
	check(kiki_host_archive_open(path, &archive) == 0, "the archive opens");
	if (!archive) return;

	const kiki_host_archive_entry_t *root = kiki_host_archive_lookup(archive, ".");
	check(root && root->kind == KIKI_HOST_ARCHIVE_DIRECTORY && !root->path[0],
	      "\".\" selects the root directory");
	const kiki_host_archive_entry_t *game = kiki_host_archive_lookup(archive, "game");
	check(game && game->kind == KIKI_HOST_ARCHIVE_FILE && game->size == 11 &&
	      (game->mode & 0170777u) == 0100755u,
	      "a file member keeps its size, type and Unix permissions");
	check(game && game->modification_seconds ==
	          INT64_C(1795953600), /* 2026-11-29 12:00:00 UTC */
	      "a DOS timestamp reads as UTC");
	const kiki_host_archive_entry_t *implied =
		kiki_host_archive_lookup(archive, "assets/lcd");
	check(implied && implied->kind == KIKI_HOST_ARCHIVE_DIRECTORY &&
	      (implied->mode & 0170000u) == 0040000u,
	      "a parent directory without its own record is implied");
	const kiki_host_archive_entry_t *empty = kiki_host_archive_lookup(archive, "empty");
	check(empty && empty->kind == KIKI_HOST_ARCHIVE_DIRECTORY &&
	      empty->first_child == KIKI_HOST_ARCHIVE_NONE,
	      "an explicit empty directory is kept");
	const kiki_host_archive_entry_t *link =
		kiki_host_archive_lookup(archive, "root/lib/ld-linux.so.3");
	check(link && link->kind == KIKI_HOST_ARCHIVE_SYMLINK &&
	      (link->mode & 0170000u) == 0120000u && link->size == 10,
	      "a symbolic link member is a link whose size is its target length");
	char target[64] = {0};
	size_t target_length = 0;
	check(link && kiki_host_archive_read(archive, link, 0, target,
	                                     sizeof(target), &target_length) == 0 &&
	      target_length == 10 && !memcmp(target, "ld-2.21.so", 10),
	      "a link's target is its member data");
	check(kiki_host_archive_lookup(archive, "Readme") &&
	      kiki_host_archive_lookup(archive, "readme") &&
	      kiki_host_archive_lookup(archive, "Readme") !=
	          kiki_host_archive_lookup(archive, "readme"),
	      "case-only name pairs are distinct members");
	errno = 0;
	check(!kiki_host_archive_lookup(archive, "GAME") && errno == ENOENT,
	      "lookups are case-sensitive and report ENOENT");
	check(!kiki_host_archive_lookup(archive, "assets/lcd/") &&
	      !kiki_host_archive_lookup(archive, "/game"),
	      "lookups take normalized relative paths only");

	const char *expected_children[] = {"Readme", "assets", "empty", "game", "readme", "root"};
	size_t child_count = 0;
	int ordered = root != NULL;
	for (uint32_t child = root ? root->first_child : KIKI_HOST_ARCHIVE_NONE;
	     child != KIKI_HOST_ARCHIVE_NONE;
	     child = kiki_host_archive_entry(archive, child)->next_sibling) {
		const kiki_host_archive_entry_t *entry = kiki_host_archive_entry(archive, child);
		if (child_count >= 6 || strcmp(entry->name, expected_children[child_count]) ||
		    entry->parent != 0)
			ordered = 0;
		child_count++;
	}
	check(ordered && child_count == 6, "the root lists its children once, in name order");

	char text[64];
	check(read_member_text(archive, "game", text, sizeof(text)) &&
	      !strcmp(text, "\177ELF-binary"),
	      "a member stream starts at the member's first byte");
	check(read_member_text(archive, "assets/lcd/frame.png", text, sizeof(text)) &&
	      !strcmp(text, "png-bytes"),
	      "a nested member reads back exactly");
	kiki_host_archive_extent_t extent;
	check(empty && kiki_host_archive_member_extent(archive, empty, &extent) != 0 &&
	      errno == EISDIR,
	      "a directory has no extent");
	check(link && !kiki_host_archive_open_member(archive, link, NULL) && errno == ELOOP,
	      "a link is not opened as a file stream");
	/* Repeat extent + symlink reads must remain consistent via warm caches,
	 * including partial and EOF offsets, and a second open of the same archive
	 * must share the index safely. */
	kiki_host_archive_t *shared = NULL;
	check(kiki_host_archive_open(path, &shared) == 0 && shared == archive,
	      "opening the same immutable archive reuses the indexed instance");
	const kiki_host_archive_entry_t *shared_link =
		shared ? kiki_host_archive_lookup(shared, "root/lib/ld-linux.so.3") : NULL;
	char target_again[64] = {0};
	size_t target_again_length = 0;
	check(shared_link && kiki_host_archive_read(shared, shared_link, 0, target_again,
	                                            sizeof(target_again), &target_again_length) == 0 &&
	      target_again_length == 10 && !memcmp(target_again, "ld-2.21.so", 10),
	      "cached symlink target read matches on shared archive");
	char slice[8] = {0};
	size_t slice_length = 99;
	check(shared_link && kiki_host_archive_read(shared, shared_link, 3, slice, 4, &slice_length) == 0 &&
	      slice_length == 4 && !memcmp(slice, "2.21", 4),
	      "cached symlink partial mid-offset read returns exact slice");
	slice_length = 99;
	check(shared_link && kiki_host_archive_read(shared, shared_link, 10, slice, 4, &slice_length) == 0 &&
	      slice_length == 0,
	      "cached symlink read at EOF returns 0 bytes");
	slice_length = 99;
	check(shared_link && kiki_host_archive_read(shared, shared_link, 100, slice, 4, &slice_length) == 0 &&
	      slice_length == 0,
	      "cached symlink read past EOF returns 0 bytes");
	/* One-past-end entry pointer must fail with EINVAL without dereferencing. */
	const kiki_host_archive_entry_t *one_past =
		kiki_host_archive_entry(shared, 0) + kiki_host_archive_entry_count(shared);
	errno = 0;
	check(kiki_host_archive_read(shared, one_past, 0, slice, 4, &slice_length) != 0 &&
	      errno == EINVAL,
	      "one-past-end entry pointer is rejected cleanly");
	kiki_host_archive_close(archive);
	check(shared && read_member_text(shared, "assets/lcd/frame.png", text, sizeof(text)) &&
	      !strcmp(text, "png-bytes"),
	      "shared archive remains readable after one handle closes");
	kiki_host_archive_close(shared);
}

typedef struct {
	const char *path;
	barrier_flag_t *ready_count;
	barrier_flag_t *go;
	kiki_host_archive_t *archive;
	int ok;
} concurrent_open_arg_t;

#if defined(_WIN32)
static DWORD WINAPI concurrent_open_worker(LPVOID raw)
#else
static void *concurrent_open_worker(void *raw)
#endif
{
	concurrent_open_arg_t *arg = (concurrent_open_arg_t *)raw;
	arg->ok = 0;
	barrier_inc(arg->ready_count);
	while (!barrier_load(arg->go)) {
#if defined(_WIN32)
		SwitchToThread();
#else
		sched_yield();
#endif
	}
	if (kiki_host_archive_open(arg->path, &arg->archive) == 0 && arg->archive) {
		const kiki_host_archive_entry_t *link =
			kiki_host_archive_lookup(arg->archive, "root/lib/ld-linux.so.3");
		char target[32] = {0};
		size_t n = 0;
		if (link && kiki_host_archive_read(arg->archive, link, 0, target, sizeof(target), &n) == 0 &&
		    n == 10 && !memcmp(target, "ld-2.21.so", 10))
			arg->ok = 1;
	}
#if defined(_WIN32)
	return 0;
#else
	return NULL;
#endif
}

static void check_concurrent_and_replacement(const char *path)
{
	printf("concurrent cold opens and replacement:\n");
	uint64_t builds_before = kiki_host_archive_build_count();
	barrier_flag_t ready_count = 0;
	barrier_flag_t go = 0;
	concurrent_open_arg_t args[4];
	memset(args, 0, sizeof(args));
	for (int i = 0; i < 4; i++) {
		args[i].path = path;
		args[i].ready_count = &ready_count;
		args[i].go = &go;
	}
#if defined(_WIN32)
	/* Only the workers that started are waited for, so a failed start fails the
	 * check below without leaving the barrier waiting. */
	int started = 0;
	HANDLE threads[4];
	for (int i = 0; i < 4; i++) {
		threads[started] = CreateThread(NULL, 0, concurrent_open_worker, &args[i], 0, NULL);
		if (threads[started])
			started++;
	}
	while (barrier_load(&ready_count) < started)
		SwitchToThread();
	barrier_set(&go, 1);
	if (started)
		WaitForMultipleObjects((DWORD)started, threads, TRUE, INFINITE);
	for (int i = 0; i < started; i++)
		CloseHandle(threads[i]);
#else
	int started = 0;
	pthread_t threads[4];
	for (int i = 0; i < 4; i++) {
		if (pthread_create(&threads[started], NULL, concurrent_open_worker, &args[i]) == 0)
			started++;
	}
	while (barrier_load(&ready_count) < started)
		sched_yield();
	barrier_set(&go, 1);
	for (int i = 0; i < started; i++)
		pthread_join(threads[i], NULL);
#endif
	check(started == 4, "four workers started");
	uint64_t builds_delta = kiki_host_archive_build_count() - builds_before;
	int all_ok = 1;
	int all_shared = 1;
	for (int i = 0; i < 4; i++) {
		if (!args[i].ok) all_ok = 0;
		if (args[i].archive != args[0].archive) all_shared = 0;
	}
	check(all_ok && all_shared && builds_delta == 1u,
	      "four overlapping cold opens build only one index, coalesce to one shared archive, and read links safely");
	for (int i = 0; i < 4; i++)
		kiki_host_archive_close(args[i].archive);

#if !defined(_WIN32)
	/* POSIX replacement: replacing the path with a new inode must fail ESTALE
	 * when the old handle opens a member, while a new open sees the new file. */
	kiki_host_archive_t *old_ar = NULL;
	check(kiki_host_archive_open(path, &old_ar) == 0 && old_ar,
	      "open archive before POSIX replacement");
	const kiki_host_archive_entry_t *old_game =
		old_ar ? kiki_host_archive_lookup(old_ar, "game") : NULL;
	kiki_host_archive_extent_t ext;
	check(old_game && kiki_host_archive_member_extent(old_ar, old_game, &ext) == 0,
	      "warm member extent cache before POSIX replacement");
	char alt_path[300];
	snprintf(alt_path, sizeof(alt_path), "%s.new", path);
	const member_spec_t replacement[] = {
		{"game", MEMBER_FILE, "new-payload", 0755u, 0, 0, NULL, 0},
	};
	check(write_archive(alt_path, replacement, 1, 0, NULL, 0) &&
	      rename(alt_path, path) == 0,
	      "atomically replace archive path on POSIX");
	errno = 0;
	check(old_game && !kiki_host_archive_open_member(old_ar, old_game, NULL) &&
	      errno == ESTALE,
	      "old archive handle rejects member open with ESTALE after replacement");
	kiki_host_archive_t *new_ar = NULL;
	char text[32] = {0};
	check(kiki_host_archive_open(path, &new_ar) == 0 && new_ar && new_ar != old_ar &&
	      read_member_text(new_ar, "game", text, sizeof(text)) &&
	      !strcmp(text, "new-payload"),
	      "fresh open after POSIX replacement indexes the new archive");
	kiki_host_archive_close(new_ar);
	kiki_host_archive_close(old_ar);
#endif
}

static void check_refused(const char *path, const char *description,
                          const member_spec_t *members, size_t count)
{
	if (!write_archive(path, members, count, 0, NULL, 0)) {
		check(0, "write a test archive");
		return;
	}
	kiki_host_archive_t *archive = NULL;
	errno = 0;
	int opened = kiki_host_archive_open(path, &archive);
	check(opened != 0 && !archive && errno == EINVAL, description);
	kiki_host_archive_close(archive);
}

static void check_member_refused(const char *path, const char *description,
                                 const member_spec_t *members, size_t count,
                                 const char *member)
{
	if (!write_archive(path, members, count, 0, NULL, 0)) {
		check(0, "write a test archive");
		return;
	}
	kiki_host_archive_t *archive = NULL;
	int opened = kiki_host_archive_open(path, &archive) == 0;
	const kiki_host_archive_entry_t *entry =
		opened ? kiki_host_archive_lookup(archive, member) : NULL;
	errno = 0;
	int refused = entry && !kiki_host_archive_open_member(archive, entry, NULL) &&
		errno == EINVAL;
	char byte;
	size_t count_read = 0;
	errno = 0;
	refused = refused &&
		kiki_host_archive_read(archive, entry, 0, &byte, 1, &count_read) != 0 &&
		errno == EINVAL;
	check(opened && refused, description);
	kiki_host_archive_close(archive);
}

int main(void)
{
	char path[256];
	snprintf(path, sizeof(path), "host_archive_index_%lu.zip", get_pid());

	const member_spec_t tree[] = {
		{"game", MEMBER_FILE, "\177ELF-binary", 0755u, 0, 0, NULL, 0},
		{"assets/lcd/frame.png", MEMBER_FILE, "png-bytes", 0644u, 0, 0, NULL, 0},
		{"empty/", MEMBER_DIRECTORY, NULL, 0755u, 0, 0, NULL, 0},
		{"root/lib/ld-2.21.so", MEMBER_FILE, "loader", 0755u, 0, 0, NULL, 0},
		{"root/lib/ld-linux.so.3", MEMBER_SYMLINK, "ld-2.21.so", 0777u, 0, 0, NULL, 0},
		{"Readme", MEMBER_FILE, "upper", 0644u, 0, 0, NULL, 0},
		{"readme", MEMBER_FILE, "lower", 0644u, 0, 0, NULL, 0},
	};
	const size_t tree_count = sizeof(tree) / sizeof(tree[0]);
	check(write_archive(path, tree, tree_count, 0, "set comment", 0),
	      "write a classic archive");
	check_tree(path, "classic");
	check(write_archive(path, tree, tree_count, 1, NULL, 0), "write a ZIP64 archive");
	check_tree(path, "ZIP64");
	check_concurrent_and_replacement(path);

	printf("refused archives:\n");
	{
		member_spec_t compressed[] = {{"game", MEMBER_FILE, "x", 0644u, 8, 0, NULL, 0}};
		check_refused(path, "a compressed member is refused", compressed, 1);
		member_spec_t encrypted[] = {{"game", MEMBER_FILE, "x", 0644u, 0, 1, NULL, 0}};
		check_refused(path, "an encrypted member is refused", encrypted, 1);
		member_spec_t duplicate[] = {
			{"game", MEMBER_FILE, "a", 0644u, 0, 0, NULL, 0},
			{"game", MEMBER_FILE, "b", 0644u, 0, 0, NULL, 0}};
		check_refused(path, "a duplicate path is refused", duplicate, 2);
		member_spec_t nested[] = {
			{"game", MEMBER_FILE, "a", 0644u, 0, 0, NULL, 0},
			{"game/inner", MEMBER_FILE, "b", 0644u, 0, 0, NULL, 0}};
		check_refused(path, "a path below a file is refused", nested, 2);
		member_spec_t below_link[] = {
			{"lib", MEMBER_SYMLINK, "usr/lib", 0777u, 0, 0, NULL, 0},
			{"lib/libc.so.6", MEMBER_FILE, "b", 0644u, 0, 0, NULL, 0}};
		check_refused(path, "a path below a link is refused", below_link, 2);
		const char *bad_names[] = {
			"../escape", "/absolute", "a\\b", "./x", "a//b", "a/./b", "a/../b", "a/.."};
		for (size_t name_index = 0; name_index < sizeof(bad_names) / sizeof(bad_names[0]);
		     name_index++) {
			member_spec_t bad[] = {{bad_names[name_index], MEMBER_FILE, "x", 0644u, 0, 0, NULL, 0}};
			char description[96];
			snprintf(description, sizeof(description), "member name \"%s\" is refused",
			         bad_names[name_index]);
			check_refused(path, description, bad, 1);
		}
		member_spec_t directory_data[] = {{"dir/", MEMBER_DIRECTORY, "x", 0755u, 0, 0, NULL, 0}};
		check_refused(path, "a directory with data is refused", directory_data, 1);
		member_spec_t file_slash[] = {{"file/", MEMBER_FILE, NULL, 0644u, 0, 0, NULL, 0}};
		check_refused(path, "a trailing slash on a file is refused", file_slash, 1);
	}
	{
		member_spec_t ok[] = {{"game", MEMBER_FILE, "x", 0644u, 0, 0, NULL, 0}};
		check(write_archive(path, ok, 1, 0, "comment", 1), "write an archive with a bad comment length");
		kiki_host_archive_t *archive = NULL;
		errno = 0;
		check(kiki_host_archive_open(path, &archive) != 0 && errno == EINVAL,
		      "an end record whose comment does not end the file is refused");
		kiki_host_archive_close(archive);
		FILE *truncated = fopen(path, "wb");
		if (truncated) { fputs("not a zip", truncated); fclose(truncated); }
		errno = 0;
		check(kiki_host_archive_open(path, &archive) != 0 && errno == EINVAL,
		      "a file without an end record is refused");
	}

	printf("refused members:\n");
	{
		member_spec_t mismatch[] = {{"game", MEMBER_FILE, "x", 0644u, 0, 0, "gamf", 0}};
		check_member_refused(path, "a local header naming another member is refused",
		                     mismatch, 1, "game");
		member_spec_t overrun[] = {{"game", MEMBER_FILE, "x", 0644u, 0, 0, NULL, 4096}};
		check_member_refused(path, "member bytes that reach the central directory are refused",
		                     overrun, 1, "game");
	}

	printf("ZIP64 escape markers:\n");
	{
		/* A classic archive, then both central sizes patched to the ZIP64
		 * marker with no ZIP64 field to resolve them. */
		member_spec_t ok[] = {{"game", MEMBER_FILE, "x", 0644u, 0, 0, NULL, 0}};
		check(write_archive(path, ok, 1, 0, NULL, 0), "write a classic archive");
		FILE *patched = fopen(path, "r+b");
		/* local header + name + data, then the central header's sizes */
		long central_sizes_at = 30 + 4 + 1 + 20;
		int ok_patch = patched && fseek(patched, central_sizes_at, SEEK_SET) == 0 &&
			fwrite("\xff\xff\xff\xff\xff\xff\xff\xff", 1, 8, patched) == 8;
		if (patched) fclose(patched);
		kiki_host_archive_t *archive = NULL;
		errno = 0;
		check(ok_patch && kiki_host_archive_open(path, &archive) != 0 && errno == EINVAL,
		      "a ZIP64 marker without a ZIP64 value is refused");
		kiki_host_archive_close(archive);
	}

	kiki_host_archive_t *missing = NULL;
	errno = 0;
	check(kiki_host_archive_open("no-such-archive.zip", &missing) != 0 && errno == ENOENT,
	      "a missing archive reports ENOENT");

	remove(path);
	if (failures) {
		printf("host_archive_index: %d failure(s)\n", failures);
		return 1;
	}
	printf("host_archive_index: all checks passed\n");
	return 0;
}
