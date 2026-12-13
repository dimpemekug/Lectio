/* CPU at full clock while keys come in; see cpuboost.h.
 * tests/unit/cpuboost_test.c builds this file alone. */
#include <stdio.h>
#include <string.h>
#include "cpuboost.h"

static int read_word(const char *dir, const char *name, char *out, int n)
{
	char path[256];
	FILE *f;

	snprintf(path, sizeof path, "%s/%s", dir, name);
	if (!(f = fopen(path, "r")))
		return -1;
	if (!fgets(out, n, f))
		out[0] = 0;
	fclose(f);
	out[strcspn(out, " \t\r\n")] = 0;
	return out[0] ? 0 : -1;
}

static void set_word(struct cpuboost *b, const char *name, const char *value)
{
	char path[256];
	FILE *f;

	snprintf(path, sizeof path, "%s/%s", b->dir, name);
	if ((f = fopen(path, "w"))) {
		fputs(value, f);
		fclose(f);
	}
}

static void set_min(struct cpuboost *b, const char *value)
{
	set_word(b, "scaling_min_freq", value);
}

int cpuboost_init(struct cpuboost *b, const char *dir)
{
	memset(b, 0, sizeof *b);
	if (!dir || !dir[0] || strlen(dir) >= sizeof b->dir)
		return -1;
	if (read_word(dir, "scaling_min_freq", b->min, sizeof b->min) ||
	    read_word(dir, "scaling_max_freq", b->max, sizeof b->max) ||
	    !strcmp(b->min, b->max))
		return -1;
	read_word(dir, "scaling_governor", b->governor, sizeof b->governor);
	strcpy(b->dir, dir);
	return 0;
}

int cpuboost_key(struct cpuboost *b, long now)
{
	if (!b->dir[0])
		return 0;
	b->last_key = now;
	if (b->on)
		return 0;
	set_min(b, b->max);
	b->on = 1;
	return 1;
}

int cpuboost_idle(struct cpuboost *b, long now, long idle_ms)
{
	if (!b->on || now - b->last_key < idle_ms)
		return 0;
	cpuboost_off(b);
	return 1;
}

void cpuboost_off(struct cpuboost *b)
{
	if (!b->on)
		return;
	set_min(b, b->min);
	b->on = 0;
}

void cpuboost_resync(struct cpuboost *b)
{
	if (!b->dir[0])
		return;
	cpuboost_off(b);
	if (b->governor[0])
		set_word(b, "scaling_governor", b->governor);
	set_word(b, "scaling_max_freq", b->min);   /* the driver sets the minimum for real */
	set_word(b, "scaling_max_freq", b->max);
}
