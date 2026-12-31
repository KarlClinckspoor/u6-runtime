/* The files the port writes for the player (tests/run.sh): the saved games through the DOS file
 * system (sys/dosfs.c) and the copies of them (platform/hostfs.c), above all when the disk is full.
 *
 *   files_test HOME      HOME: a scratch folder
 * A full disk is a limit on the size of a file (setrlimit), so those parts run on POSIX only. */
#include "../sys/dosfs.h"
#include "../platform/hostfs.h"
#include <stdarg.h>
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#ifndef _WIN32
#include <signal.h>
#include <sys/resource.h>
#include <unistd.h>
#endif

const char *plat_home_dir(void) { return "."; }
const char *plat_base_dir(void) { return "."; }
void plat_log(const char *fmt, ...) { (void)fmt; }

static int bad;
#define CHECK(c, ...) do { if (!(c)) { bad++; printf("FAILED line %d: ", __LINE__); printf(__VA_ARGS__); printf("\n"); } } while (0)

static char root[1024];
static const char *at(const char *name)
{
	static char p[4][1100];
	static int i;
	i = (i + 1) & 3;
	snprintf(p[i], sizeof p[i], "%s/%s", root, name);
	return p[i];
}

static void put(const char *path, int size, int byte)
{
	FILE *f = fopen(path, "wb");
	while (f && size-- > 0)
		putc(byte, f);
	if (f)
		fclose(f);
}

static long size_of(const char *path)
{
	FILE *f = fopen(path, "rb");
	long n = -1;
	if (f) {
		fseek(f, 0, SEEK_END);
		n = ftell(f);
		fclose(f);
	}
	return n;
}

/* the DOS file as the game reads it: its size, and its first byte in *byte */
static long dos_size(const char *name, int *byte)
{
	int16_t h;
	uint32_t n = 0;
	uint16_t got;
	uint8_t b = 0;
	if (dosfs_open(name, 0, &h) != 0)
		return -1;
	dosfs_read(h, &b, 1, &got);
	dosfs_seek(h, 2, 0, &n);
	dosfs_close(h);
	*byte = got ? b : -1;
	return (long)n;
}

#ifndef _WIN32
static void disk_full_past(long size)	/* 0: no longer */
{
	struct rlimit r;
	getrlimit(RLIMIT_FSIZE, &r);
	r.rlim_cur = size ? (rlim_t)size : r.rlim_max;
	setrlimit(RLIMIT_FSIZE, &r);
}

static void test_full_disk(void)
{
	static uint8_t block[0x3000];
	int16_t h;
	uint16_t done;
	int b, err;

	signal(SIGXFSZ, SIG_IGN);
	/* a write that does not fit says so: the game's own check of the count then finds it */
	CHECK(dosfs_create("SAVEGAME\\NEW", &h) == 0, "create");
	memset(block, 7, sizeof block);
	disk_full_past(0x1000);
	err = dosfs_write(h, block, 0x800, &done);
	CHECK(!err && done == 0x800, "a write that fits: error %d, %u bytes", err, done);
	err = dosfs_write(h, block, 0xC00, &done);
	CHECK(err || done < 0xC00, "a write past the end of the disk gives %u bytes and no error", done);
	disk_full_past(0);
	/* room again: the same write, tried again, is whole */
	CHECK(dosfs_seek(h, 0, 0x800, 0) == 0 && dosfs_write(h, block, 0xC00, &done) == 0 && done == 0xC00, "with room again: %u", done);
	dosfs_close(h);
	CHECK(dos_size("SAVEGAME\\NEW", &b) == 0x1400 && b == 7, "its size after that");

	/* the first write to a file of the game folder copies it; a copy that does not fit must not
	 * take the original's place */
	CHECK(dosfs_open("SAVEGAME\\OBJLIST", 2, &h) == 0, "open");
	disk_full_past(0x1000);
	CHECK(dosfs_write(h, block, 1, &done) != 0 || done == 0, "a write that cannot copy the file");
	dosfs_close(h);
	CHECK(dosfs_rename("SAVEGAME\\OBJLIST", "SAVEGAME\\OTHER") != 0, "a rename that cannot copy the file");
	disk_full_past(0);
	CHECK(dos_size("SAVEGAME\\OBJLIST", &b) == 0x2000 && b == 1, "the original after a copy that failed: %ld bytes, %d", dos_size("SAVEGAME\\OBJLIST", &b), b);
	CHECK(!dosfs_exists("SAVEGAME\\OTHER"), "half a file under the new name");

	/* copies of saved games: New game removes the player's only when its copy is whole */
	disk_full_past(0x1000);
	CHECK(hostfs_copy_file(at("data/SAVEGAME/OBJLIST"), at("copy")) != 0, "a copy that does not fit is reported whole");
	CHECK(hostfs_copy_tree(at("data/SAVEGAME"), at("backup")) != 0, "a tree's copy that does not fit is reported whole");
	disk_full_past(0);
	CHECK(hostfs_copy_file(at("data/SAVEGAME/OBJLIST"), at("copy")) == 0 && size_of(at("copy")) == 0x2000, "a copy");

	/* the list of deleted files: the old one stays when the new one cannot be written */
	CHECK(dosfs_delete("SAVEGAME\\GONE") == 0, "delete");
	disk_full_past(1);
	dosfs_delete("SAVEGAME\\GONE2");
	disk_full_past(0);
	dosfs_init(at("data"), at("home"));
	CHECK(!dosfs_exists("SAVEGAME\\GONE"), "a deleted file is back after the list could not be written");
}

static void test_links(void)
{
	/* a link in a folder that is removed (a recording, a replay's home): the link goes, not what it names */
	hostfs_mkdirs(at("kept"));
	put(at("kept/file"), 10, 1);
	hostfs_mkdirs(at("rec/stage"));
	put(at("rec/stage/a"), 10, 1);
	CHECK(symlink(at("kept"), at("rec/link")) == 0, "symlink");
	hostfs_remove_tree(at("rec"));
	CHECK(!hostfs_exists(at("rec")), "the folder is still there");
	CHECK(size_of(at("kept/file")) == 10, "what a link named was removed with it");
}
#endif

int main(int argc, char **argv)
{
	static uint8_t block[0x1800];
	char *t1, t2[1100];
	int16_t h;
	uint16_t done;
	int b;

	snprintf(root, sizeof root, "%s", argc > 1 ? argv[1] : ".");
	hostfs_mkdirs(at("data/SAVEGAME"));
	hostfs_mkdirs(at("home"));
	put(at("data/SAVEGAME/OBJLIST"), 0x2000, 1);
	put(at("data/SAVEGAME/GONE"), 5, 1);
	put(at("data/SAVEGAME/GONE2"), 5, 1);
	CHECK(dosfs_init(at("data"), at("home")) == 0, "init");

	/* the overlay: the game folder is never written, a deleted file stays deleted at the next start */
	CHECK(dosfs_open("SAVEGAME\\GONE2", 2, &h) == 0 && dosfs_write(h, "xyz", 3, &done) == 0 && done == 3, "write");
	dosfs_close(h);
	CHECK(dos_size("savegame/gone2", &b) == 5 && b == 'x' && size_of(at("data/SAVEGAME/GONE2")) == 5, "copy on write");
	CHECK(dosfs_delete("SAVEGAME\\GONE2") == 0 && !dosfs_exists("SAVEGAME\\GONE2"), "delete");
	dosfs_init(at("data"), at("home"));
	CHECK(!dosfs_exists("SAVEGAME\\GONE2") && size_of(at("data/SAVEGAME/GONE2")) == 5, "deleted at the next start");
	CHECK(dosfs_create("SAVEGAME\\GONE2", &h) == 0 && dosfs_write(h, block, sizeof block, &done) == 0 && done == sizeof block, "create again");
	dosfs_close(h);
	dosfs_init(at("data"), at("home"));
	CHECK(dos_size("SAVEGAME\\GONE2", &b) == sizeof block && b == 0, "created again, at the next start");
#ifndef _WIN32
	test_full_disk();
	test_links();
#endif
	/* what is not there cannot be copied */
	CHECK(hostfs_copy_tree(at("nothing"), at("backup2")) != 0, "a folder that is not there is copied");
	/* a replay's home is empty at first, also after a run with the same number that left its own */
	t1 = strcpy(t2, hostfs_temp_dir("filestest-"));
	CHECK(hostfs_is_dir(t1), "a temporary folder");
	hostfs_remove_tree(t1);
	CHECK(!hostfs_exists(t1), "and its end");

	printf("files_test: %s\n", bad ? "FAILED" : "ok");
	return bad != 0;
}
