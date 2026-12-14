/* User settings, kept in SETTINGS_FILE as "key value" lines. Unknown keys
 * and bad values are ignored, so an old or hand-edited file never stops
 * lectio: every setting falls back to its default.
 * No MuPDF or screen here, so tests/settings_test.c can build it alone. */
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include "settings.h"

const int set_font_px[SET_FONTS] = SET_FONT_PX;
const int set_margin_px[SET_MARGINS] = SET_MARGIN_PX;
const int set_spacing_pct[SET_SPACINGS] = SET_SPACING_PCT;
const int set_refresh_pages[SET_REFRESHES] = SET_REFRESH_PAGES;

struct settings set = SET_DEFAULTS;

struct field {
	const char *key;
	int *(*ptr)(struct settings *);
	int max;                                   /* values are 0 .. max-1 */
};

static int *f_font(struct settings *s)    { return &s->font; }
static int *f_margin(struct settings *s)  { return &s->margin; }
static int *f_spacing(struct settings *s) { return &s->spacing; }
static int *f_refresh(struct settings *s) { return &s->refresh; }
static int *f_status(struct settings *s)  { return &s->status_bar; }
static int *f_sort(struct settings *s)    { return &s->sort; }
static int *f_saver(struct settings *s)   { return &s->saver; }
static int *f_face(struct settings *s)    { return &s->face; }
static int *f_align(struct settings *s)   { return &s->align; }
static int *f_style(struct settings *s)   { return &s->book_style; }
static int *f_view(struct settings *s)    { return &s->view; }
static int *f_reverse(struct settings *s) { return &s->reverse; }
static int *f_lr(struct settings *s)      { return &s->lr_keys; }
static int *f_night(struct settings *s)   { return &s->night; }
static int *f_time(struct settings *s)    { return &s->time_left; }
static int *f_deep(struct settings *s)    { return &s->deep_sleep; }
static int *f_theme(struct settings *s)   { return &s->theme; }
static int *f_net_time(struct settings *s) { return &s->net_time; }

static const struct field fields[] = {
	{ "font", f_font, SET_FONTS },
	{ "margin", f_margin, SET_MARGINS },
	{ "spacing", f_spacing, SET_SPACINGS },
	{ "refresh", f_refresh, SET_REFRESHES },
	{ "status_bar", f_status, 2 },
	{ "sort", f_sort, SORT_AUTHOR + 1 },        /* the library tabs */
	{ "sleep_screen", f_saver, SAVER_MODES },
	{ "face", f_face, FACES },
	{ "align", f_align, ALIGNS },
	{ "book_style", f_style, 2 },
	{ "view", f_view, VIEWS },
	{ "reverse", f_reverse, 2 },
	{ "lr_keys", f_lr, LR_MODES },
	{ "night", f_night, 2 },
	{ "time_left", f_time, 2 },
	{ "deep_sleep", f_deep, SLEEP_MODES },
	{ "theme", f_theme, THEMES },
	{ "net_time", f_net_time, 2 },
};
#define NFIELDS (int)(sizeof fields / sizeof *fields)

void settings_parse(struct settings *s, const char *text)
{
	struct settings def = SET_DEFAULTS;
	const char *line = text;

	*s = def;
	while (line && *line) {
		char key[32];
		int v, i;

		if (sscanf(line, "%31s %d", key, &v) == 2)
			for (i = 0; i < NFIELDS; i++)
				if (!strcmp(key, fields[i].key) && v >= 0 && v < fields[i].max)
					*fields[i].ptr(s) = v;
		line = strchr(line, '\n');
		if (line)
			line++;
	}
}

int settings_format(const struct settings *s, char *buf, size_t n)
{
	size_t used = 0;
	int i;

	buf[0] = 0;
	for (i = 0; i < NFIELDS; i++) {
		int w = snprintf(buf + used, n - used, "%s %d\n", fields[i].key,
		                 *fields[i].ptr((struct settings *)s));
		if (w < 0 || (size_t)w >= n - used)
			return -1;
		used += w;
	}
	return 0;
}

/* Identifies a text layout: positions saved under another key are mapped
 * through their fraction of the chapter instead of the page number. */
int settings_layout_key(const struct settings *s)
{
	int k = s->font;

	k = k * SET_MARGINS + s->margin;
	k = k * SET_SPACINGS + s->spacing;
	k = k * 2 + s->status_bar;
	k = k * FACES + s->face;
	k = k * ALIGNS + s->align;
	return k * 2 + s->book_style;
}
