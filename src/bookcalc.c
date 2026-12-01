/* The reader's arithmetic without MuPDF: page numbers and percentages over
 * the chapters, the time left at the reader's speed, the page counts and
 * bookmarks kept on the drive, and when to write the reading position.
 * reader.c calls these; tests/unit/bookcalc_test.c builds this file alone. */
#include <stdio.h>
#include <string.h>
#include "book.h"

int bk_total(const int *pages, int nch)
{
	int c, t = 0;

	for (c = 0; c < nch; c++)
		t += pages[c];
	return t;
}

int bk_page_index(const int *pages, int nch, int chapter, int page)
{
	int c, t = 0;

	for (c = 0; c < chapter && c < nch; c++)
		t += pages[c];
	return t + page;
}

int bk_percent(const int *pages, int nch, int chapter, int page)
{
	int total = bk_total(pages, nch);

	return total > 1 ? bk_page_index(pages, nch, chapter, page) * 100 / (total - 1) : 100;
}

int bk_percent_estimate(int nch, int chapter, int page, int chapter_pages)
{
	float f = (chapter + (float)page / (chapter_pages > 0 ? chapter_pages : 1)) / (nch ? nch : 1);

	return (int)(f * 100);
}

void bk_at_percent(const int *pages, int nch, int pct, int *chapter, int *page)
{
	int target = (bk_total(pages, nch) - 1) * pct / 100, c;

	for (c = 0; c < nch - 1 && target >= pages[c]; c++)
		target -= pages[c];
	*chapter = c;
	*page = target < pages[c] ? target : pages[c] - 1;
}

int bk_chapter_at_percent(int nch, int pct, float *frac)
{
	float f = pct / 100.0f * nch;
	int c = (int)f < nch ? (int)f : nch - 1;

	*frac = f - c;
	return c;
}

void bk_fmt_time(int pages, int speed_ms, char *out, size_t n)
{
	long min = (long)pages * speed_ms / 60000;

	if (min < 1)
		snprintf(out, n, "< 1 min");
	else if (min < 60)
		snprintf(out, n, "%ld min", min);
	else
		snprintf(out, n, "%ld h %ld min", min / 60, min % 60);
}

/* Pauses and quick flicks do not count. */
int bk_speed_add(int speed_ms, int ms)
{
	if (ms >= SPEED_MIN_MS && ms <= SPEED_MAX_MS)
		return (speed_ms * 4 + ms) / 5;
	return speed_ms;
}

int bk_counts_parse(const char *line, int layout, int *pages, int nch)
{
	int key, i, v, used;
	const char *p;

	for (i = 0; i < nch; i++)
		pages[i] = -1;
	if (!line || sscanf(line, "%d%n", &key, &used) != 1 || key != layout)
		return 0;
	p = line + used;
	for (i = 0; i < nch && sscanf(p, "%d%n", &v, &used) == 1; i++, p += used)
		pages[i] = v;
	if (i == nch)
		return 1;
	for (i = 0; i < nch; i++)                  /* another book version: count again */
		pages[i] = -1;
	return 0;
}

int bk_counts_format(int layout, const int *pages, int nch, char *out, size_t n)
{
	size_t used = snprintf(out, n, "%d\t", layout);
	int i;

	for (i = 0; i < nch && used < n - 12; i++)
		used += snprintf(out + used, n - used, "%d ", pages[i]);
	return i == nch ? 0 : -1;
}

int bk_marks_parse(const char *line, struct mark *marks, int max)
{
	const char *p, *e;
	int n = 0;

	for (p = line; *p && n < max; p = *e ? e + 1 : e) {
		struct mark *m = &marks[n];
		int used = 0;
		e = p + strcspn(p, "\t");
		if (sscanf(p, "%d|%f|%d|%n", &m->chapter, &m->frac, &m->percent, &used) >= 3 && used &&
		    p + used <= e) {
			snprintf(m->label, sizeof m->label, "%.*s", (int)(e - p - used), p + used);
			n++;
		}
	}
	return n;
}

void bk_marks_format(const struct mark *m, int n, char *out, size_t size)
{
	size_t used = 0;
	int i;

	out[0] = 0;
	for (i = 0; i < n && used < size - 192; i++)
		used += snprintf(out + used, size - used, "%s%d|%.5f|%d|%s", i ? "\t" : "", m[i].chapter,
		                 m[i].frac, m[i].percent, m[i].label);
}

int bk_pos_due(int turns, int ms_since_write)
{
	return turns >= POS_SAVE_PAGES || ms_since_write >= POS_SAVE_MS;
}
