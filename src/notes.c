/* See notes.h. */
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <time.h>
#include "../config.h"
#include "notes.h"

/* ---- reading order --------------------------------------------------------- */

static const struct box *order_boxes;

static int by_reading(const void *pa, const void *pb)
{
	const struct box *a = &order_boxes[*(const int *)pa], *b = &order_boxes[*(const int *)pb];
	float h = (a->y1 - a->y0) < (b->y1 - b->y0) ? a->y1 - a->y0 : b->y1 - b->y0;

	if (a->y0 < b->y0 - h / 3)
		return -1;
	if (b->y0 < a->y0 - h / 3)
		return 1;
	return a->x0 < b->x0 ? -1 : a->x0 > b->x0;
}

int boxes_reading_order(const struct box *b, int n, int *idx)
{
	int i;

	for (i = 0; i < n; i++)
		idx[i] = i;
	order_boxes = b;
	qsort(idx, n, sizeof *idx, by_reading);
	return n;
}

/* ---- the way back ------------------------------------------------------------ */

void trail_push(struct trail *t, int chapter, int page, int piece)
{
	if (t->n == TRAIL_MAX) {
		memmove(t->stop, t->stop + 1, (TRAIL_MAX - 1) * sizeof *t->stop);
		t->n--;
	}
	t->stop[t->n].chapter = chapter;
	t->stop[t->n].page = page;
	t->stop[t->n].piece = piece;
	t->n++;
}

int trail_pop(struct trail *t, struct trail_stop *out)
{
	if (t->n <= 0)
		return 0;
	*out = t->stop[--t->n];
	return 1;
}

/* ---- words ----------------------------------------------------------------- */

static int is_space(int c)
{
	return c == ' ' || c == '\t' || c == '\n' || c == '\r' || c == 0xA0 || c == 0x2009 || c == 0x200A;
}

int words_from_glyphs(const struct glyph *g, int n, struct word *w, int max)
{
	int i, k = 0, open = 0;

	for (i = 0; i < n; i++) {
		if (is_space(g[i].rune)) {
			open = 0;
			continue;
		}
		if (open && g[i].line == g[w[k - 1].last].line) {   /* the same word goes on */
			struct box *b = &w[k - 1].box;
			w[k - 1].last = i;
			if (g[i].box.x0 < b->x0) b->x0 = g[i].box.x0;
			if (g[i].box.y0 < b->y0) b->y0 = g[i].box.y0;
			if (g[i].box.x1 > b->x1) b->x1 = g[i].box.x1;
			if (g[i].box.y1 > b->y1) b->y1 = g[i].box.y1;
			continue;
		}
		if (k == max)
			break;
		w[k].first = w[k].last = i;
		w[k].box = g[i].box;
		k++;
		open = 1;
	}
	return k;
}

/* ---- highlights --------------------------------------------------------------- */

void hl_normalize(char *s)
{
	char *o = s, *p = s;
	int space = 0;
	size_t n;

	for (; *p; p++) {
		if (*p == ' ' || *p == '\t' || *p == '\n' || *p == '\r') {
			space = o > s;                     /* none at the start */
			continue;
		}
		if (space)
			*o++ = ' ';
		space = 0;
		*o++ = *p;
	}
	*o = 0;
	n = strlen(s);
	if (n >= HL_TEXT) {                        /* cut on a UTF-8 boundary */
		n = HL_TEXT - 1;
		while (n > 0 && ((unsigned char)s[n] & 0xC0) == 0x80)
			n--;
		s[n] = 0;
	}
}

int hl_parse(const char *line, struct highlight *h, int max)
{
	const char *p, *e;
	int n = 0;

	for (p = line; p && *p && n < max; p = *e ? e + 1 : e) {
		int used = 0;
		e = p + strcspn(p, "\t");
		if (sscanf(p, "%d|%f|%d|%d|%d|%n", &h[n].chapter, &h[n].frac, &h[n].percent, &h[n].layout,
		           &h[n].nth, &used) >= 5 && used && p + used < e) {
			snprintf(h[n].text, sizeof h[n].text, "%.*s", (int)(e - p - used), p + used);
			n++;
		}
	}
	return n;
}

int hl_format(const struct highlight *h, int n, char *out, size_t size)
{
	size_t used = 0;
	int i, w;

	out[0] = 0;
	for (i = 0; i < n; i++) {
		w = snprintf(out + used, size - used, "%s%d|%.5f|%d|%d|%d|%s", i ? "\t" : "", h[i].chapter,
		             h[i].frac, h[i].percent, h[i].layout, h[i].nth, h[i].text);
		if (w < 0 || (size_t)w >= size - used)
			return -1;
		used += w;
	}
	return 0;
}

/* ---- My Clippings.txt -------------------------------------------------------- */

void clip_format(enum clip_kind kind, const char *title, const char *author, int percent, const char *date,
                 const char *text, int it, char *out, size_t size)
{
	static const char *lines[2][2] = {
		{ "- Your Highlight at %d%% | Added on %s", "- La tua evidenziazione al %d%% | Aggiunto il %s" },
		{ "- Your Bookmark at %d%% | Added on %s", "- Il tuo segnalibro al %d%% | Aggiunto il %s" },
	};
	const char *line = lines[kind == CLIP_BOOKMARK][it != 0];
	char head[512], info[160];

	if (author && *author)
		snprintf(head, sizeof head, "%s (%s)", title, author);
	else
		snprintf(head, sizeof head, "%s", title);
	snprintf(info, sizeof info, line, percent, date);
	snprintf(out, size, "%s\r\n%s\r\n\r\n%s\r\n==========\r\n", head, info, kind == CLIP_BOOKMARK || !text ? "" : text);
}

void clip_date(const struct tm *t, int it, char *out, size_t size)
{
	static const char *day_en[7] = { "Sunday", "Monday", "Tuesday", "Wednesday", "Thursday", "Friday", "Saturday" };
	static const char *month_en[12] = { "January", "February", "March", "April", "May", "June", "July",
	                                     "August", "September", "October", "November", "December" };
	static const char *day_it[7] = { "domenica", "lunedì", "martedì", "mercoledì", "giovedì", "venerdì", "sabato" };
	static const char *month_it[12] = { "gennaio", "febbraio", "marzo", "aprile", "maggio", "giugno", "luglio",
	                                     "agosto", "settembre", "ottobre", "novembre", "dicembre" };
	int wd = t->tm_wday >= 0 && t->tm_wday < 7 ? t->tm_wday : 0;
	int mo = t->tm_mon >= 0 && t->tm_mon < 12 ? t->tm_mon : 0;

	if (it)                                    /* "domenica 3 luglio 16 11:16:42", as the Kindle */
		snprintf(out, size, "%s %d %s %02d %02d:%02d:%02d", day_it[wd], t->tm_mday, month_it[mo],
		         (t->tm_year + 1900) % 100, t->tm_hour, t->tm_min, t->tm_sec);
	else
		snprintf(out, size, "%s, %02d %s %d %02d:%02d:%02d", day_en[wd], t->tm_mday, month_en[mo],
		         t->tm_year + 1900, t->tm_hour, t->tm_min, t->tm_sec);
}

const char *clip_file(int it)
{
	return it ? CLIPPINGS_IT : CLIPPINGS_EN;
}
