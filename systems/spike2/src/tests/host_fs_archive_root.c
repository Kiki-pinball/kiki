/*
 * Archive-backed kiki_host_fs roots (host/host_fs_archive.c).
 *
 * A ROM set serves two views: the game directory (the archive's top level
 * with root/ and boot/ hidden) and, for a self-contained set, the Stern root
 * (the archive's root/ directory). These tests pin the rules both views need:
 *  - lookups, listings and metadata come from the archive; hidden children
 *    neither resolve nor list;
 *  - links resolve inside the view (relative "..", absolute targets from the
 *    view's top), refuse to climb out (EACCES) and stop looping (ELOOP);
 *  - files open only through kiki_host_fs_open_extent, as bounded member
 *    streams; a plain open is ENOTSUP and every mutation is EROFS;
 *  - overlap: two views of one archive overlap unless the outer view hides
 *    the inner one, and a directory root overlaps an archive it contains.
 */

#include "host/host_fs.h"
#include "zip_test_writer.h"

#include <errno.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#if defined(_WIN32)
#include <direct.h>
#include <windows.h>
#define mkdir_test(path) _mkdir(path)
#define rmdir_test(path) _rmdir(path)
#define get_pid() ((unsigned long)GetCurrentProcessId())
#else
#include <sys/stat.h>
#include <unistd.h>
#define mkdir_test(path) mkdir(path, 0775)
#define rmdir_test(path) rmdir(path)
#define get_pid() ((unsigned long)getpid())
#endif

static int failures;

static void check(int condition, const char *description)
{
	printf("  [%s] %s\n", condition ? "PASS" : "FAIL", description);
	if (!condition) failures++;
}

static int read_extent_text(
	const kiki_host_fs_root_t *root, const char *relative, int follow_links,
	char *text, size_t capacity)
{
	kiki_host_fs_extent_t extent;
	FILE *stream = kiki_host_fs_open_extent(root, relative, follow_links, "rb", &extent);
	if (!stream) return 0;
	int ok = extent.bounded && extent.length < capacity &&
		fread(text, 1, (size_t)extent.length, stream) == extent.length;
	fclose(stream);
	if (ok) text[extent.length] = '\0';
	return ok;
}

static int lists_exactly(
	const kiki_host_fs_root_t *root, const char *relative,
	const char *const *expected, size_t expected_count)
{
	kiki_host_fs_directory_t *directory = NULL;
	if (kiki_host_fs_directory_open(root, relative, 1, &directory) != 0)
		return 0;
	char name[256];
	uint8_t type = 0;
	size_t count = 0;
	int ok = 1;
	int next;
	while ((next = kiki_host_fs_directory_next(
	            directory, name, sizeof(name), &type, NULL)) == 1) {
		if (count >= expected_count || strcmp(name, expected[count]))
			ok = 0;
		count++;
	}
	kiki_host_fs_directory_close(directory);
	return ok && next == 0 && count == expected_count;
}

static void check_game_view(const char *archive)
{
	printf("game view (top level, root/ and boot/ hidden):\n");
	const char *const hidden[] = {"root", "boot", NULL};
	kiki_host_fs_root_t root;
	check(kiki_host_fs_root_init_archive(&root, archive, "", hidden) == 0 &&
	      kiki_host_fs_root_is_archive(&root),
	      "the game view opens as an archive root");
	kiki_host_fs_metadata_t metadata;
	check(kiki_host_fs_metadata(&root, "game", 1, &metadata) == 0 &&
	      !metadata.is_directory && metadata.size == 11 &&
	      (metadata.mode & 0170000u) == 0100000u,
	      "a member reports its size and type");
	errno = 0;
	check(kiki_host_fs_metadata(&root, "root", 1, &metadata) != 0 && errno == ENOENT,
	      "a hidden child does not resolve");
	errno = 0;
	check(kiki_host_fs_metadata(&root, "boot/zImage", 1, &metadata) != 0 &&
	      errno == ENOENT,
	      "a path below a hidden child does not resolve");
	const char *const top[] = {"assets", "empty", "game", "image.bin"};
	check(lists_exactly(&root, ".", top, 4), "the listing omits hidden children");
	const char *const nested[] = {"frame.png"};
	check(lists_exactly(&root, "assets/lcd", nested, 1), "a nested directory lists");

	kiki_host_fs_metadata_t again;
	check(kiki_host_fs_metadata(&root, "game", 1, &metadata) == 0 &&
	      kiki_host_fs_metadata(&root, "game", 1, &again) == 0 &&
	      metadata.identity == again.identity &&
	      kiki_host_fs_metadata(&root, "image.bin", 1, &again) == 0 &&
	      metadata.identity != again.identity,
	      "identities are stable per member and distinct between members");

	char text[64];
	check(read_extent_text(&root, "game", 1, text, sizeof(text)) &&
	      !strcmp(text, "\177ELF-binary"),
	      "a bounded member stream reads exactly the member");
	kiki_host_fs_extent_t extent;
	FILE *stream = kiki_host_fs_open_extent(&root, "image.bin", 1, "rb", &extent);
	check(stream && extent.bounded && extent.length == 9 && extent.offset > 0,
	      "an extent locates the member inside the archive file");
	if (stream) fclose(stream);

	errno = 0;
	check(!kiki_host_fs_open(&root, "game", 1, "rb") && errno == ENOTSUP,
	      "a plain open is refused so no reader misses the extent");
	errno = 0;
	check(!kiki_host_fs_open_extent(&root, "game", 1, "r+b", &extent) && errno == EROFS,
	      "a writable open is EROFS");
	errno = 0;
	check(!kiki_host_fs_open_extent(&root, "assets", 1, "rb", &extent) && errno == EISDIR,
	      "a directory does not open as a file");
	errno = 0;
	check(kiki_host_fs_mkdir(&root, "new", 0755u) != 0 && errno == EROFS,
	      "mkdir is EROFS");
	errno = 0;
	check(kiki_host_fs_unlink(&root, "game") != 0 && errno == EROFS, "unlink is EROFS");
	errno = 0;
	check(kiki_host_fs_rename(&root, "game", "moved", 1) != 0 && errno == EROFS,
	      "rename is EROFS");
	errno = 0;
	check(kiki_host_fs_chmod(&root, "game", 0777u, 0) != 0 && errno == EROFS,
	      "chmod is EROFS");
	kiki_host_fs_lock_t lock;
	errno = 0;
	check(kiki_host_fs_lock(&root, "lock", &lock) != 0 && errno == EROFS && !lock.locked,
	      "a writer lock is EROFS");
	kiki_host_fs_directory_t *directory = NULL;
	check(kiki_host_fs_directory_open(&root, ".", 1, &directory) == 0, "open the top directory");
	if (directory) {
		kiki_host_fs_metadata_t directory_metadata;
		kiki_host_fs_space_t space;
		errno = 0;
		check(kiki_host_fs_directory_chmod(directory, 0777u) != 0 && errno == EROFS,
		      "a directory chmod is EROFS");
		check(kiki_host_fs_directory_metadata(directory, &directory_metadata) == 0 &&
		      directory_metadata.is_directory,
		      "a directory handle reports directory metadata");
		check(kiki_host_fs_directory_space(directory, &space) == 0 && space.read_only,
		      "the archive reports read-only space");
		kiki_host_fs_directory_close(directory);
	}
	kiki_host_fs_root_destroy(&root);
}

static void check_system_view(const char *archive)
{
	printf("Stern root view (the archive's root/):\n");
	kiki_host_fs_root_t root;
	check(kiki_host_fs_root_init_archive(&root, archive, "root", NULL) == 0,
	      "the root/ view opens");
	kiki_host_fs_metadata_t metadata;
	check(kiki_host_fs_lstat(&root, "lib/ld-linux.so.3", &metadata) == 0 &&
	      (metadata.mode & 0170000u) == 0120000u && metadata.size == 10,
	      "lstat reports the link itself");
	char target[64];
	size_t length = 0;
	check(kiki_host_fs_readlink(&root, "lib/ld-linux.so.3", target, sizeof(target),
	                            &length) == 0 &&
	      length == 10 && !strcmp(target, "ld-2.21.so"),
	      "readlink returns the stored target");
	char tiny[4];
	errno = 0;
	check(kiki_host_fs_readlink(&root, "lib/ld-linux.so.3", tiny, sizeof(tiny),
	                            &length) != 0 && errno == ENAMETOOLONG,
	      "readlink refuses a target that does not fit");
	char text[64];
	check(read_extent_text(&root, "lib/ld-linux.so.3", 1, text, sizeof(text)) &&
	      !strcmp(text, "loader"),
	      "a followed link opens its target");
	check(read_extent_text(&root, "boot/zImage", 1, text, sizeof(text)) &&
	      !strcmp(text, "kernel"),
	      "a compact root opens the single kernel from the boot partition");
	kiki_host_fs_extent_t extent;
	errno = 0;
	check(!kiki_host_fs_open_extent(&root, "lib/ld-linux.so.3", 0, "rb", &extent) &&
	      errno == ELOOP,
	      "an unfollowed final link does not open");
	check(read_extent_text(&root, "usr/lib/libc-alias.so", 1, text, sizeof(text)) &&
	      !strcmp(text, "libc"),
	      "a relative link climbs with .. inside the view");
	check(read_extent_text(&root, "etc/absolute", 1, text, sizeof(text)) &&
	      !strcmp(text, "libc"),
	      "an absolute link target starts at the view's top");
	check(kiki_host_fs_metadata(&root, "usr/link-dir/libc.so.6", 1, &metadata) == 0 &&
	      metadata.size == 4,
	      "an intermediate directory link is followed");
	errno = 0;
	check(kiki_host_fs_metadata(&root, "escape", 1, &metadata) != 0 && errno == EACCES,
	      "a link that climbs out of the view is EACCES");
	errno = 0;
	check(kiki_host_fs_metadata(&root, "loop-a", 1, &metadata) != 0 && errno == ELOOP,
	      "a link cycle stops with ELOOP");
	errno = 0;
	check(kiki_host_fs_metadata(&root, "../game", 1, &metadata) != 0 && errno == EINVAL,
	      "a dot-dot request path is refused before resolution");
	kiki_host_fs_root_destroy(&root);
}

static void check_overlap(const char *archive, const char *container, const char *unrelated)
{
	printf("overlap rules:\n");
	const char *const hidden[] = {"root", "boot", NULL};
	kiki_host_fs_root_t game, system, whole, holder, other;
	int ready =
		kiki_host_fs_root_init_archive(&game, archive, "", hidden) == 0 &&
		kiki_host_fs_root_init_archive(&system, archive, "root", NULL) == 0 &&
		kiki_host_fs_root_init_archive(&whole, archive, "", NULL) == 0 &&
		kiki_host_fs_root_init(&holder, container, 0) == 0 &&
		kiki_host_fs_root_init(&other, unrelated, 0) == 0;
	check(ready, "open archive and directory roots");
	if (!ready) return;
	check(kiki_host_fs_roots_overlap(&game, &system) == 0,
	      "the game view and the root/ view it hides are separate");
	check(kiki_host_fs_roots_overlap(&whole, &system) == 1,
	      "a view that shows root/ overlaps the root/ view");
	check(kiki_host_fs_roots_overlap(&holder, &game) == 1 &&
	      kiki_host_fs_roots_overlap(&game, &holder) == 1,
	      "a directory root that holds the archive overlaps it");
	check(kiki_host_fs_roots_overlap(&other, &game) == 0,
	      "an unrelated directory root does not overlap");
	kiki_host_fs_root_destroy(&game);
	kiki_host_fs_root_destroy(&system);
	kiki_host_fs_root_destroy(&whole);
	kiki_host_fs_root_destroy(&holder);
	kiki_host_fs_root_destroy(&other);
}

int main(void)
{
	char container[128], unrelated[128], archive[256];
	snprintf(container, sizeof(container), "host_fs_archive_root_%lu", get_pid());
	snprintf(unrelated, sizeof(unrelated), "host_fs_archive_other_%lu", get_pid());
	snprintf(archive, sizeof(archive), "%s/set.zip", container);
	mkdir_test(container);
	mkdir_test(unrelated);

	const member_spec_t set[] = {
		{"game", MEMBER_FILE, "\177ELF-binary", 0755u, 0, 0, NULL, 0},
		{"image.bin", MEMBER_FILE, "image-bin", 0644u, 0, 0, NULL, 0},
		{"assets/lcd/frame.png", MEMBER_FILE, "png", 0644u, 0, 0, NULL, 0},
		{"empty/", MEMBER_DIRECTORY, NULL, 0755u, 0, 0, NULL, 0},
		{"boot/zImage", MEMBER_FILE, "kernel", 0644u, 0, 0, NULL, 0},
		{"root/lib/ld-2.21.so", MEMBER_FILE, "loader", 0755u, 0, 0, NULL, 0},
		{"root/lib/ld-linux.so.3", MEMBER_SYMLINK, "ld-2.21.so", 0777u, 0, 0, NULL, 0},
		{"root/lib/libc.so.6", MEMBER_FILE, "libc", 0755u, 0, 0, NULL, 0},
		{"root/usr/lib/libc-alias.so", MEMBER_SYMLINK, "../../lib/libc.so.6", 0777u, 0, 0, NULL, 0},
		{"root/usr/link-dir", MEMBER_SYMLINK, "../lib", 0777u, 0, 0, NULL, 0},
		{"root/etc/absolute", MEMBER_SYMLINK, "/lib/libc.so.6", 0777u, 0, 0, NULL, 0},
		{"root/escape", MEMBER_SYMLINK, "../game", 0777u, 0, 0, NULL, 0},
		{"root/loop-a", MEMBER_SYMLINK, "loop-b", 0777u, 0, 0, NULL, 0},
		{"root/loop-b", MEMBER_SYMLINK, "loop-a", 0777u, 0, 0, NULL, 0},
	};
	check(write_archive(archive, set, sizeof(set) / sizeof(set[0]), 1, NULL, 0),
	      "write a ZIP64 ROM-set archive");
	check_game_view(archive);
	check_system_view(archive);
	check_overlap(archive, container, unrelated);

	remove(archive);
	rmdir_test(container);
	rmdir_test(unrelated);
	if (failures) {
		printf("host_fs_archive_root: %d failure(s)\n", failures);
		return 1;
	}
	printf("host_fs_archive_root: all checks passed\n");
	return 0;
}
