/* replaces nothing: the backup of the saved game (savekeep.h).
 *
 * The backup is one .tar file: one file takes another's place in one step on every system, needs the
 * disk to be waited for once, and the player can open it without the port. The state is a file that
 * is written in place, with as many bytes each time, so a full disk cannot stop it. */
#include "savekeep.h"
#include "dosfs.h"
#include "../include/rtgame.h"
#include "../platform/hostfs.h"
#include "../platform/plat.h"

#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <time.h>

#define DIR_DOS "SAVEGAME"
#define OBJLIST DIR_DOS "\\OBJLIST"
#define BACKUP "last-save.tar"
#define STATE "last-save.state"
#define DELETED_LIST ".dosfs-deleted"

#ifndef SAVEKEEP_STEP           /* the tests stop the program here (tests/savekeep_test.c) */
#define SAVEKEEP_STEP() ((void)0)
#endif

static char home[1024], tar_path[1200], state_path[1200];
static int unfinished;          /* what the state file says */
static int saving;              /* between a save's first change and its OBJLIST's end */
static int was_unfinished;      /* the save under way began over an unfinished one */
static int failed_now;
static int kept;                /* there is a backup, */
static time_t kept_time;        /* and when its save was made */

/* ---- names ---- */
#define MAX_NAMES 512
struct set { char n[MAX_NAMES][32]; int count; };
static struct set broken;       /* files whose last change failed */
static struct set touched;      /* those the save under way has changed */

static int find(const struct set *s, const char *canon)
{
	int i;
	for (i = 0; i < s->count; i++)
		if (!strcmp(s->n[i], canon))
			return i;
	return -1;
}

static void put(struct set *s, const char *canon)
{
	if (find(s, canon) < 0 && s->count < MAX_NAMES)
		snprintf(s->n[s->count++], sizeof s->n[0], "%.31s", canon);
}

static void take(struct set *s, const char *canon)
{
	int i = find(s, canon);
	if (i >= 0 && i != --s->count)
		memcpy(s->n[i], s->n[s->count], sizeof s->n[0]);
}

static int in_savegame(const char *canon) { return !strncmp(canon, DIR_DOS "\\", sizeof DIR_DOS); }

static int is_tmp(const char *canon)
{
	size_t n = strlen(canon);
	return n > 4 && !strcmp(canon + n - 4, ".TMP");
}

/* ---- the state ---- */
static void set_state(int on)
{
	const char *text = on ? "unfinished\n" : "whole     \n";    /* as long as each other */
	char dir[1100];
	FILE *f = fopen(state_path, "r+b");
	int bad;
	unfinished = on;
	if (!f) {
		hostfs_join(dir, sizeof dir, home, "backups");
		hostfs_mkdirs(dir);
		f = fopen(state_path, "wb");
		if (f)
			hostfs_sync_dir(dir);
	}
	bad = !f || fwrite(text, 1, strlen(text), f) != strlen(text) || hostfs_sync(f) != 0;
	if (f && fclose(f) != 0)
		bad = 1;
	if (bad)
		plat_log("backup: cannot write %s", state_path);
	SAVEKEEP_STEP();
}

static void read_state(void)
{
	char s[16] = "";
	FILE *f = fopen(state_path, "rb");
	unfinished = 0;
	if (f) {
		if (fread(s, 1, sizeof s - 1, f) > 0)
			unfinished = !strncmp(s, "unfinished", 10);
		fclose(f);
	}
}

/* ---- is a saved game whole? ---- */
/* OBJLIST has its size and a character; an OBJBLKxx its count of objects, 8 bytes each */
static int whole_file(const char *name, const uint8_t *b, long size)
{
	if (!strcmp(name, "OBJLIST"))
		return size >= rt_game.save_size && b[rt_game.save_mark] != 0;
	if (!strncmp(name, "OBJBLK", 6) && strlen(name) == 8)
		return size >= 2 && size >= 2 + 8L * (b[0] | b[1] << 8);
	return 1;
}

static uint8_t *read_file(const char *path, long *size)
{
	FILE *f = fopen(path, "rb");
	uint8_t *b = 0;
	long n;
	if (!f)
		return 0;
	if (fseek(f, 0, SEEK_END) == 0 && (n = ftell(f)) >= 0 && fseek(f, 0, SEEK_SET) == 0 && (b = malloc((size_t)n + 1)) != 0) {
		if (fread(b, 1, (size_t)n, f) != (size_t)n) {
			free(b);
			b = 0;
		} else
			*size = n;
	}
	fclose(f);
	return b;
}

/* ---- the .tar ---- */
#define BLOCK 512

static void octal(char *at, int digits, unsigned long long v)
{
	at[digits] = 0;
	while (digits-- > 0) {
		at[digits] = (char)('0' + (v & 7));
		v >>= 3;
	}
}

static unsigned header_sum(const uint8_t *h)
{
	unsigned sum = 0;
	int i;
	for (i = 0; i < BLOCK; i++)
		sum += i >= 148 && i < 156 ? ' ' : h[i];
	return sum;
}

/* the file's bytes, in the 12 of a header that .tar leaves free */
#define SUM_AT 500
static void put_sum(char *at, const uint8_t *b, long size)
{
	uint32_t s = 2166136261u;
	long i;
	for (i = 0; i < size; i++)
		s = (s ^ b[i]) * 16777619u;
	snprintf(at, 9, "%08x", (unsigned)s);
}

struct maker { FILE *f; int err, has_list; };

static void add_file(const char *canon, const char *host, void *ud)
{
	static const uint8_t zero[BLOCK];
	struct maker *m = ud;
	const char *name = canon + sizeof DIR_DOS;
	uint8_t h[BLOCK];
	uint8_t *b;
	long size = 0;
	if (m->err || is_tmp(canon))
		return;
	b = read_file(host, &size);
	if (!b || !whole_file(name, b, size)) {
		if (b && strcmp(name, "OBJLIST"))
			plat_log("backup: %s is not whole", host);
		m->err = 1;
		free(b);
		return;
	}
	memset(h, 0, sizeof h);
	snprintf((char *)h, 100, "%s/%s", DIR_DOS, name);
	octal((char *)h + 100, 7, 0644);
	octal((char *)h + 108, 7, 0);
	octal((char *)h + 116, 7, 0);
	octal((char *)h + 124, 11, (unsigned long long)size);
	octal((char *)h + 136, 11, (unsigned long long)hostfs_time(host));
	h[156] = '0';
	memcpy(h + 257, "ustar\00000", 8);
	put_sum((char *)h + SUM_AT, b, size);
	octal((char *)h + 148, 6, header_sum(h));
	h[155] = ' ';
	m->err |= fwrite(h, 1, BLOCK, m->f) != BLOCK;
	m->err |= fwrite(b, 1, (size_t)size, m->f) != (size_t)size;
	if (size % BLOCK)
		m->err |= fwrite(zero, 1, (size_t)(BLOCK - size % BLOCK), m->f) != (size_t)(BLOCK - size % BLOCK);
	if (!strcmp(name, "OBJLIST"))
		m->has_list = 1;
	free(b);
	SAVEKEEP_STEP();
}

/* goes through the .tar and calls FN with each file's name and bytes, those of SAVEGAME that are whole;
 * the time its OBJLIST was written, or -1 when anything is wrong with it. FN 0: only looks */
static time_t read_tar(int (*fn)(const char *name, const uint8_t *b, long size, void *ud), void *ud)
{
	long size = 0, at, n;
	uint8_t *t = read_file(tar_path, &size);
	time_t made = -1;
	int ok = 1;
	if (!t)
		return -1;
	for (at = 0; ok; at += BLOCK + (n + BLOCK - 1) / BLOCK * BLOCK) {
		const uint8_t *h = t + at;
		const char *name = (const char *)h + sizeof DIR_DOS, *canon;
		char full[128], dos[128], sum[9];
		if (at + BLOCK > size) {
			ok = 0;         /* no end block: cut short */
			break;
		}
		if (!h[0])
			break;
		n = strtol((const char *)h + 124, 0, 8);
		if (h[99] || strncmp((const char *)h, DIR_DOS "/", sizeof DIR_DOS) || strtoul((const char *)h + 148, 0, 8) != header_sum(h) ||
				n < 0 || n > size - at - BLOCK || !whole_file(name, h + BLOCK, n)) {
			ok = 0;
			break;
		}
		put_sum(sum, h + BLOCK, n);
		if (strncmp(sum, (const char *)h + SUM_AT, sizeof sum)) {
			ok = 0;
			break;
		}
		/* the name must be a plain DOS name: it becomes a file of the player's folder */
		snprintf(full, sizeof full, DIR_DOS "\\%s", name);
		canon = dosfs_canonical(full);
		snprintf(dos, sizeof dos, "%s", canon ? canon : "");
		if (strcmp(dos, full)) {
			ok = 0;
			break;
		}
		if (!strcmp(name, "OBJLIST"))
			made = (time_t)strtoll((const char *)h + 136, 0, 8);
		if (fn && fn(name, h + BLOCK, n, ud) != 0)
			ok = 0;
	}
	free(t);
	return ok ? made : -1;
}

/* the saved game as it is now becomes the backup */
static void make_backup(void)
{
	static const uint8_t end[2 * BLOCK];
	struct maker m = {0, 0, 0};
	char tmp[1210], dir[1100];
	int listed;
	hostfs_join(dir, sizeof dir, home, "backups");
	hostfs_mkdirs(dir);
	snprintf(tmp, sizeof tmp, "%s.new", tar_path);
	m.f = fopen(tmp, "wb");
	if (!m.f) {
		plat_log("backup: cannot write %s: the backup before stays", tmp);
		return;
	}
	listed = dosfs_list(DIR_DOS, add_file, &m);
	m.err |= listed < 0;
	if (!m.err && m.has_list)
		m.err |= fwrite(end, 1, sizeof end, m.f) != sizeof end || hostfs_sync(m.f) != 0;
	if (fclose(m.f) != 0)
		m.err = 1;
	SAVEKEEP_STEP();
	if (m.err || !m.has_list || hostfs_replace(tmp, tar_path) != 0) {
		remove(tmp);
		plat_log("backup: the saved game before this save was not kept (no character, not whole, or no room): the backup before stays");
		return;
	}
	SAVEKEEP_STEP();
	hostfs_sync_dir(dir);
	kept_time = read_tar(0, 0);
	kept = kept_time != -1;
	plat_log("backup: the save before this one is in %s", tar_path);
}

/* ---- the watch ---- */
static void begin(void)
{
	saving = 1;
	touched.count = 0;
	was_unfinished = unfinished;
	SAVEKEEP_STEP();
	if (unfinished)
		plat_log("backup: the saved game is unfinished: the backup before stays");
	else {
		make_backup();
		set_state(1);
	}
}

/* what the save wrote is on the disk before the state says so: a power cut keeps the order */
static void sync_touched(void)
{
	char dir[1100];
	const char *host;
	int i;
	for (i = 0; i < touched.count; i++) {
		FILE *f;
		host = dosfs_host_path(touched.n[i]);
		f = host ? fopen(host, "r+b") : 0;
		if (f) {
			hostfs_sync(f);
			fclose(f);
		}
	}
	host = dosfs_host_path(OBJLIST);
	if (host) {
		char *slash;
		snprintf(dir, sizeof dir, "%s", host);
		slash = strrchr(dir, '/');
		if (slash) {
			*slash = 0;
			hostfs_sync_dir(dir);
		}
	}
}

/* a complete save made on from a broken one: what was good before it is not lost at the next save */
static void keep_for_good(void)
{
	char dir[1100], to[1200], name[64];
	time_t t = time(0);
	if (!kept)
		return;
	hostfs_join(dir, sizeof dir, home, "backups");
	strftime(name, sizeof name, "last-save-%Y%m%d-%H%M%S.tar", localtime(&t));
	hostfs_join(to, sizeof to, dir, name);
	if (hostfs_copy_file(tar_path, to) == 0)
		plat_log("backup: the last save before the broken one stays in %s", to);
}

static void end(void)
{
	int i, bad = 0;
	saving = 0;
	for (i = 0; i < broken.count; i++)
		bad |= !is_tmp(broken.n[i]);
	if (bad) {
		plat_log("backup: this save could not be written whole");
		failed_now = 1;
		return;
	}
	sync_touched();
	SAVEKEEP_STEP();
	if (was_unfinished)
		keep_for_good();
	set_state(0);
	failed_now = 0;
}

static void before_change(int op, const char *canon)
{
	(void)op;
	if (in_savegame(canon) && !is_tmp(canon)) {
		if (!saving)
			begin();
		put(&touched, canon);
	}
	SAVEKEEP_STEP();
}

static void after_change(int op, const char *canon, const char *to, int ok)
{
	const char *name = op == DOSFS_RENAME ? to : canon;
	if (!in_savegame(name))
		return;
	SAVEKEEP_STEP();
	switch (op) {
	case DOSFS_CREATE:
		(ok ? take : put)(&broken, name);
		if (!ok && saving && !strcmp(name, OBJLIST))
			end();          /* no close will come */
		break;
	case DOSFS_WRITE:
		if (!ok)
			put(&broken, name);
		break;
	case DOSFS_DELETE:
		if (ok)
			take(&broken, name);
		break;
	case DOSFS_RENAME:
		(ok && find(&broken, canon) < 0 ? take : put)(&broken, name);
		if (ok)
			take(&broken, canon);
		break;
	case DOSFS_CLOSE:
		if (!ok)
			put(&broken, name);
		if (saving && !strcmp(name, OBJLIST))
			end();
		break;
	}
}

void savekeep_open(const char *h)
{
	static const DosfsWatch w = {before_change, after_change};
	char dir[1100];
	if (!rt_game.save_size)
		return;
	snprintf(home, sizeof home, "%s", h);
	hostfs_join(dir, sizeof dir, home, "backups");
	hostfs_join(tar_path, sizeof tar_path, dir, BACKUP);
	hostfs_join(state_path, sizeof state_path, dir, STATE);
	read_state();
	if (!hostfs_exists(state_path))
		set_state(0);           /* now, when there is room for it */
	kept_time = read_tar(0, 0);
	kept = kept_time != -1;
	dosfs_set_watch(&w);
}

int savekeep_time(char *when, size_t size)
{
	if (kept && when) {
		struct tm *t = localtime(&kept_time);
		if (!t || !strftime(when, size, "%b %d, %H:%M", t))
			snprintf(when, size, "?");
	}
	return kept;
}

int savekeep_unfinished(void) { return unfinished && !saving; }

int savekeep_failed_now(void)
{
	int r = failed_now;
	failed_now = 0;
	return r;
}

void savekeep_forget(void)
{
	broken.count = 0;
	if (unfinished)
		set_state(0);
}

/* ---- back to the backup ---- */
struct unpack { const char *dir; struct set names; };

static int unpack_one(const char *name, const uint8_t *b, long size, void *ud)
{
	struct unpack *u = ud;
	char path[1300], canon[128];
	FILE *f;
	int bad;
	hostfs_join(path, sizeof path, u->dir, name);
	f = fopen(path, "wb");
	if (!f)
		return -1;
	bad = fwrite(b, 1, (size_t)size, f) != (size_t)size || hostfs_sync(f) != 0;
	if (fclose(f) != 0)
		bad = 1;
	snprintf(canon, sizeof canon, DIR_DOS "\\%s", name);
	put(&u->names, canon);
	SAVEKEEP_STEP();
	return bad || find(&u->names, canon) < 0 ? -1 : 0;
}

static int in_backup(const char *canon, void *ud) { return find(&((struct unpack *)ud)->names, canon) >= 0; }

static void find_dir(const char *name, int is_dir, void *ud)
{
	const char *want = DIR_DOS;
	int i;
	for (i = 0; name[i] && want[i] && (name[i] & ~32) == want[i]; i++)
		;
	if (is_dir && !name[i] && !want[i])
		snprintf((char *)ud, 16, "%s", name);
}

int savekeep_restore(void)
{
	static struct unpack u;
	char fresh[1100], now[1100], dir[1100], old[1200], a[1300], b[1300], name[64], own[16] = "";
	int was = unfinished;
	time_t t = time(0);
	if (!kept)
		return -1;
	/* the whole of it beside the saved game first */
	hostfs_join(fresh, sizeof fresh, home, DIR_DOS ".new");
	hostfs_remove_tree(fresh);
	u.dir = fresh;
	u.names.count = 0;
	if (hostfs_mkdirs(fresh) != 0 || read_tar(unpack_one, &u) == -1) {
		plat_log("backup: cannot unpack %s to %s", tar_path, fresh);
		hostfs_remove_tree(fresh);
		return -1;
	}
	hostfs_sync_dir(fresh);
	/* the saved game goes to backups/, and the new one takes its place. A crash between the two is
	 * an unfinished save: the next start offers the backup, which is still there */
	hostfs_list(home, find_dir, own);
	hostfs_join(now, sizeof now, home, own[0] ? own : DIR_DOS);
	hostfs_join(dir, sizeof dir, home, "backups");
	for (;; t++) {
		strftime(name, sizeof name, "SAVEGAME-%Y%m%d-%H%M%S", localtime(&t));
		hostfs_join(old, sizeof old, dir, name);
		if (!hostfs_exists(old))
			break;
	}
	dosfs_close_below(DIR_DOS);
	set_state(1);
	if (own[0] && hostfs_replace(now, old) != 0) {
		plat_log("backup: cannot move %s to %s", now, old);
		hostfs_remove_tree(fresh);
		set_state(was);
		return -1;
	}
	SAVEKEEP_STEP();
	if (hostfs_replace(fresh, now) != 0) {
		plat_log("backup: cannot move %s to %s", fresh, now);
		if (own[0] && hostfs_replace(old, now) != 0)
			return -1;      /* (the state stays "unfinished") */
		hostfs_remove_tree(fresh);
		set_state(was);
		return -1;
	}
	SAVEKEEP_STEP();
	hostfs_join(a, sizeof a, home, DELETED_LIST);
	hostfs_join(b, sizeof b, old, DELETED_LIST);
	if (own[0] && hostfs_exists(a))
		hostfs_copy_file(a, b);
	dosfs_deleted_below(DIR_DOS, in_backup, &u);
	SAVEKEEP_STEP();
	hostfs_sync_dir(home);
	hostfs_sync_dir(dir);
	broken.count = 0;
	saving = 0;
	set_state(0);
	if (own[0])
		plat_log("backup: put back; the saved game before that is in %s", old);
	else
		plat_log("backup: put back");
	return 0;
}
