/* See tmpdir.h. */
#ifndef __APPLE__
#define _XOPEN_SOURCE 700                       /* nftw, mkdtemp on Linux */
#endif
#include <ftw.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <unistd.h>
#include "tmpdir.h"

int tmpdir_make(struct tmpdir *t, const char *prefix)
{
	const char *base = getenv("TMPDIR");

	snprintf(t->path, sizeof t->path, "%s/lectio-%s-XXXXXX", base && *base ? base : "/tmp", prefix);
	return mkdtemp(t->path) ? 0 : -1;
}

const char *tmpdir_file(const struct tmpdir *t, const char *name)
{
	static char bufs[4][768];
	static int next;
	char *b = bufs[next++ % 4];

	snprintf(b, sizeof bufs[0], "%s/%s", t->path, name);
	return b;
}

int tmpdir_write(const struct tmpdir *t, const char *name, const char *text)
{
	FILE *f = fopen(tmpdir_file(t, name), "w");

	if (!f)
		return -1;
	fputs(text, f);
	return fclose(f);
}

int tmpdir_read(const struct tmpdir *t, const char *name, char *out, int n)
{
	FILE *f = fopen(tmpdir_file(t, name), "r");
	size_t got;

	if (!f)
		return -1;
	got = fread(out, 1, n - 1, f);
	out[got] = 0;
	fclose(f);
	return (int)got;
}

static int rm_one(const char *path, const struct stat *st, int flag, struct FTW *ftw)
{
	return remove(path);
}

void tmpdir_remove(struct tmpdir *t)
{
	if (t->path[0])
		nftw(t->path, rm_one, 16, FTW_DEPTH | FTW_PHYS);
	t->path[0] = 0;
}
