/* The backup of the saved game (tests/run.sh; sys/savekeep.c): a small game that saves as the three
 * games do is stopped at every step of a save, of the copy before it, and of going back to the copy.
 * Whatever the step, what is left must be a complete save, or be known as unfinished with a complete
 * save in the backup. Then the same on a full disk, where nothing stops but writes fail.
 *
 *   savekeep_test HOME      HOME: a scratch folder
 * A step runs in a process of its own, which ends there and then (_exit): fork, or on Windows this
 * program again (savekeep_test HOME JOB STEP). A full disk is a limit on a file's size: not Windows. */
static void step(void);
#define SAVEKEEP_STEP() step()
#include "../sys/savekeep.c"
#include <stdarg.h>
#ifdef _WIN32
#include <process.h>
#define getpid _getpid
#else
#include <signal.h>
#include <sys/resource.h>
#include <sys/stat.h>
#include <sys/wait.h>
#include <unistd.h>
#endif

const RtGame rt_game = {.name = "test", .save_size = 0x400, .save_mark = 0x3F0};
const char *plat_home_dir(void) { return "."; }
const char *plat_base_dir(void) { return "."; }
static int show_log;
void plat_log(const char *fmt, ...)
{
	va_list ap;
	if (!show_log)
		return;
	va_start(ap, fmt);
	vprintf(fmt, ap);
	va_end(ap);
	putchar('\n');
}

static int bad;
#define CHECK(c, ...) do { if (!(c)) { bad++; printf("FAILED line %d: ", __LINE__); printf(__VA_ARGS__); printf("\n"); } } while (0)

static int steps, stop_at;
#define STOPPED 77
static void step(void)
{
	if (++steps == stop_at)
		_exit(STOPPED);
}

static char root[900];
static const char *at(const char *name)
{
	static char p[4][1100];
	static int i;
	i = (i + 1) & 3;
	snprintf(p[i], sizeof p[i], "%s/%s", root, name);
	return p[i];
}

/* ---- the game: save number G changes three of eight areas and OBJLIST ---- */
#define AREAS 8
#define OBJECTS 40
static int changes(int g, int area) { return (area + g) % 3 == 0; }
static int last_change(int g, int area)
{
	while (g > 0 && !changes(g, area))
		g--;
	return g;
}

static void block_of(uint8_t *b, int g, int area)
{
	memset(b, g, 2 + 8 * OBJECTS);
	b[0] = OBJECTS;
	b[1] = 0;
	b[2] = (uint8_t)area;
}

static int write_dos(const char *name, const uint8_t *b, int size)
{
	int16_t h;
	uint16_t done;
	int at_, ok = 1;
	if (dosfs_create(name, &h) != 0)
		return 0;
	for (at_ = 0; at_ < size; at_ += 0x100) {
		int n = size - at_ < 0x100 ? size - at_ : 0x100;
		if (dosfs_write(h, b + at_, (uint16_t)n, &done) != 0 || done != n)
			ok = 0;
	}
	dosfs_close(h);
	return ok;
}

static void play_and_save(int g)
{
	uint8_t b[0x400];
	char tmp[40], sav[40];
	int i;
	for (i = 0; i < AREAS; i++)
		if (changes(g, i)) {
			snprintf(tmp, sizeof tmp, "savegame\\objblk%ca.tmp", 'a' + i);
			block_of(b, g, i);
			write_dos(tmp, b, 2 + 8 * OBJECTS);
		}
	for (i = 0; i < AREAS; i++)
		if (changes(g, i)) {
			snprintf(tmp, sizeof tmp, "savegame\\objblk%ca.tmp", 'a' + i);
			snprintf(sav, sizeof sav, "savegame\\objblk%ca", 'a' + i);
			dosfs_delete(sav);
			dosfs_rename(tmp, sav);
		}
	memset(b, g, sizeof b);
	b[0x3F0] = 1;
	write_dos("savegame\\objlist", b, sizeof b);
}

static int read_dos(const char *name, uint8_t *b, int size)
{
	int16_t h;
	uint16_t got = 0;
	if (dosfs_open(name, 0, &h) != 0)
		return -1;
	dosfs_read(h, b, (uint16_t)size, &got);
	dosfs_close(h);
	return got;
}

/* the number of the save the game would load now, or -1: files of two of them */
static int loaded(void)
{
	uint8_t b[0x500], want[0x500];
	char name[40];
	int i, g;
	if (read_dos("savegame\\objlist", b, sizeof b) != 0x400)
		return -1;
	g = b[0];
	for (i = 1; i < 0x400; i++)
		if (b[i] != (i == 0x3F0 ? 1 : g))
			return -1;
	for (i = 0; i < AREAS; i++) {
		snprintf(name, sizeof name, "savegame\\objblk%ca", 'a' + i);
		block_of(want, last_change(g, i), i);
		if (read_dos(name, b, sizeof b) != 2 + 8 * OBJECTS || memcmp(b, want, 2 + 8 * OBJECTS))
			return -1;
	}
	return g;
}

static void start(void)
{
	CHECK(dosfs_init(at("data"), at("home")) == 0, "init");
	savekeep_open(at("home"));
}

/* the game folder's own saved game (number 0), with or without a character; an empty home */
static void fresh(int character)
{
	uint8_t b[0x400];
	char name[60];
	FILE *f;
	int i;
	hostfs_remove_tree(at("data"));
	hostfs_remove_tree(at("home"));
	hostfs_mkdirs(at("data/SaveGame"));
	hostfs_mkdirs(at("home"));
	for (i = 0; i < AREAS; i++) {
		block_of(b, 0, i);
		snprintf(name, sizeof name, "data/SaveGame/objblk%ca", 'a' + i);
		f = fopen(at(name), "wb");
		fwrite(b, 1, 2 + 8 * OBJECTS, f);
		fclose(f);
	}
	memset(b, 0, sizeof b);
	b[0x3F0] = (uint8_t)character;
	f = fopen(at("data/SaveGame/objlist"), "wb");
	fwrite(b, 1, sizeof b, f);
	fclose(f);
	/* a file the saves never had: it must stay as it is */
	f = fopen(at("data/SaveGame/OBJBLKHH.TMP"), "wb");
	fclose(f);
}

/* ---- the jobs, each in a process of its own ---- */
static long limit;
static int job(const char *what)
{
	int g;
	start();
	if (!strncmp(what, "save", 4)) {
#ifndef _WIN32
		struct rlimit r;
		getrlimit(RLIMIT_FSIZE, &r);
		if (limit) {
			signal(SIGXFSZ, SIG_IGN);
			r.rlim_cur = (rlim_t)limit;
			setrlimit(RLIMIT_FSIZE, &r);
		}
#endif
		play_and_save(what[4] - '0');
		return savekeep_failed_now() ? 2 : 0;
	}
	if (!strcmp(what, "back"))
		return savekeep_restore() == 0 ? 0 : 1;
	/* look: 100: unfinished. else what is loaded; then what the backup gives */
	g = loaded();
	if (!strcmp(what, "look"))
		return savekeep_unfinished() ? 100 : g < 0 ? 101 : g;
	if (!savekeep_time(0, 0))
		return 102;
	if (savekeep_restore() != 0)
		return 103;
	g = loaded();
	return g < 0 ? 101 : g;
}

static const char *self;
static int run(const char *what, int at_step)
{
#ifdef _WIN32
	char n[20];
	snprintf(n, sizeof n, "%d", at_step);
	return (int)_spawnl(_P_WAIT, self, self, root, what, n, NULL);
#else
	int st = 0;
	pid_t p;
	fflush(stdout);
	p = fork();
	if (!p) {
		stop_at = at_step;
		_exit(job(what));
	}
	waitpid(p, &st, 0);
	return WIFEXITED(st) ? WEXITSTATUS(st) : -1;
#endif
}

static void keep_home(void)
{
	hostfs_remove_tree(at("kept"));
	hostfs_copy_tree(at("home"), at("kept"));
}

static void put_home(void)
{
	hostfs_remove_tree(at("home"));
	hostfs_copy_tree(at("kept"), at("home"));
}

struct count { const char *start, *end; int n; };
static void count_one(const char *name, int is_dir, void *ud)
{
	struct count *c = ud;
	size_t n = strlen(name), e = strlen(c->end);
	(void)is_dir;
	c->n += !strncmp(name, c->start, strlen(c->start)) && n >= e && !strcmp(name + n - e, c->end);
}
static int in_backups(const char *start_, const char *end_)
{
	struct count c;
	c.start = start_;
	c.end = end_;
	c.n = 0;
	hostfs_list(at("home/backups"), count_one, &c);
	return c.n;
}

/* what may be there after save G stopped anywhere, over save G - 1 with G - 2 in the backup */
static void check_after(const char *what, int n, int g)
{
	int now = run("look", 0), back;
	if (now == 100) {
		back = run("backup", 0);
		CHECK(back == g - 1, "%s stopped at %d: unfinished, and the backup is %d", what, n, back);
		CHECK(run("look", 0) == g - 1, "%s stopped at %d: back, and it is still unfinished", what, n);
	} else {
		CHECK(now == g - 1 || now == g, "%s stopped at %d: said to be whole, and it is %d", what, n, now);
		back = run("backup", 0);
		CHECK(back == g - 1 || (back == g - 2 && now == g - 1) || (g == 1 && back == 102), "%s stopped at %d: %d, and the backup is %d", what, n, now, back);
	}
}

static void every_step(int from)
{
	int n, r, unfinished_runs = 0;
	keep_home();
	for (n = 1; ; n++) {
		char what[8];
		put_home();
		snprintf(what, sizeof what, "save%d", from);
		r = run(what, n);
		if (r != STOPPED)
			break;
		unfinished_runs += run("look", 0) == 100;
		if (run("look", 0) == 100 && n % 5 == 0) {
			/* the player goes on without the backup, and saves: that is whole for the port,
			 * and the good save before stays, twice */
			char next[8];
			snprintf(next, sizeof next, "save%d", from + 1);
			CHECK(run(next, 0) == 0 && run("look", 0) != 100, "a save after an unfinished one");
			CHECK(in_backups("last-save-", ".tar") == 1, "the good save before an unfinished one is not kept");
			CHECK(run("backup", 0) == from - 1, "nor in the backup");
			put_home();
			run(what, n);
		}
		check_after(what, n, from);
	}
	CHECK(r == 0 && run("look", 0) == from, "save %d, not stopped: %d", from, r);
	CHECK(run("backup", 0) == from - 1, "the backup after save %d", from);
	printf("  save %d: stopped at %d steps, %d of them unfinished\n", from, n - 1, unfinished_runs);
}

static void test_back(void)
{
	int n, r;
	/* save 2 stopped half-way; then going back to save 1 stopped anywhere */
	for (n = 1; ; n++) {
		put_home();
		r = run("back", n);
		if (r != STOPPED)
			break;
		r = run("look", 0);
		CHECK(r == 100 || r == 1, "going back stopped at %d: %d", n, r);
		r = run("backup", 0);
		CHECK(r == 1, "going back stopped at %d, and again: %d", n, r);
	}
	CHECK(r == 0 && run("look", 0) == 1, "back: %d", r);
	CHECK(in_backups("SAVEGAME-", "") == 1, "the saved game that was replaced is not in backups/");
	printf("  back: stopped at %d steps\n", n - 1);
}

#ifndef _WIN32
static void test_full(void)
{
	int r, broke = 0, kept_old = 0;
	for (limit = 12; limit < 6000; limit += limit < 1200 ? 23 : 400) {
		int now;
		put_home();
		r = run("save3", 0);
		now = run("look", 0);
		if (r == 2) {
			broke++;
			CHECK(now == 100, "a save that failed at %ld bytes: %d", limit, now);
			now = run("backup", 0);
			CHECK(now == 2 || now == 1, "and its backup: %d", now);
		} else {
			CHECK(r == 0 && now == 3, "a disk with room for the save, %ld: %d, %d", limit, r, now);
			now = run("backup", 0);
			kept_old += now == 1;
			CHECK(now == 2 || now == 1, "and its backup: %d", now);
		}
	}
	limit = 0;
	/* an OBJLIST that cannot be written at all */
	put_home();
	CHECK(chmod(at("home/SaveGame/objlist"), 0444) == 0, "chmod");
	if (access(at("home/SaveGame/objlist"), W_OK) != 0) {	/* (root may write it) */
		CHECK(run("save3", 0) == 2, "a save without its OBJLIST is not told of");
		CHECK(run("look", 0) == 100 && run("backup", 0) == 2, "and what is left of it");
	}
	CHECK(broke > 5 && kept_old > 0, "full disks: %d failed saves, %d with no room for the backup", broke, kept_old);
	printf("  a full disk: %d saves failed, %d had no room for the backup\n", broke, kept_old);
}
#endif

int main(int argc, char **argv)
{
	FILE *f;
	int r;
	self = argv[0];
	snprintf(root, sizeof root, "%s", argc > 1 ? argv[1] : ".");
	show_log = getenv("SAVEKEEP_LOG") != 0;
	if (argc > 3) {
		stop_at = atoi(argv[3]);
		_exit(job(argv[2]));
	}

	/* a new game: nothing to keep before the character is there */
	fresh(0);
	CHECK(run("save1", 0) == 0 && run("backup", 0) == 102, "a saved game with no character is kept");
	/* the game folder's own save has one (played in DOS): it is kept, whole */
	fresh(1);
	every_step(1);
	fresh(1);
	run("save1", 0);
	CHECK(run("backup", 0) == 0, "the game folder's save");
	fresh(1);
	run("save1", 0);
	every_step(2);
	put_home();
	run("save2", 0);
	every_step(3);
#ifndef _WIN32
	test_full();
#endif

	/* half a save, then back */
	fresh(1);
	run("save1", 0);
	keep_home();
	for (r = 20; r < 200; r++) {
		put_home();
		run("save2", r);
		if (run("look", 0) == 100)
			break;
	}
	r += 6;
	put_home();
	run("save2", r);
	CHECK(run("look", 0) == 100, "no unfinished save to go back from");
	keep_home();
	test_back();

	/* a backup damaged or cut short is not offered, nor put back */
	put_home();
	f = fopen(at("home/backups/last-save.tar"), "r+b");
	fseek(f, BLOCK + 100, SEEK_SET);
	fputc(0x55, f);
	fclose(f);
	CHECK(run("backup", 0) == 102, "a damaged backup is offered");
	put_home();
	CHECK(run("backup", 0) == 1, "the same backup, not damaged");

	printf("savekeep_test: %s\n", bad ? "FAILED" : "ok");
	return bad != 0;
}
