/* The screens around the books, in the style of CrossPoint's RoundedRaff
 * theme: Home (continue reading + menu), the Library (Recent / Title /
 * Author tabs, list or covers, letter and author groups), Folders, the
 * options of a book, and Settings. Each *_run() returns the next screen. */
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <strings.h>
#include <dirent.h>
#include <ftw.h>
#include <time.h>
#include <sys/stat.h>
#include "lectio.h"
#include "clock.h"

static struct book all[MAX_BOOKS], list[MAX_BOOKS], before[MAX_BOOKS];
static int n_all, scanned, scan_gen;
static int unchecked;                          /* all[] came from LIBRARY_INDEX, not the drive */
static char last_read[256];                    /* lib_last_read(), as of the last scan */

/* What list[] holds now: rebuilt only when this changes, not on every key. */
static char list_key[300];

/* Write LIBRARY_INDEX if it says something else than all[]. */
static void index_save(void)
{
	size_t size = (size_t)n_all * 640 + 1;
	char *text = malloc(size), *old = file_read(LIBRARY_INDEX);

	if (text && !lib_index_format(all, n_all, text, size) && (!old || strcmp(old, text)))
		if (file_put(LIBRARY_INDEX, text))
			logmsg("could not save the library index");
	free(text);
	free(old);
}

void browse_rescan(void)
{
	const char *last;

	profile_check();                           /* .lectio/profile may have come over USB */
	TIMED("lib_scan", n_all = lib_scan(all, MAX_BOOKS));
	last = lib_last_read();                    /* POS_FILE changes only around a rescan */
	snprintf(last_read, sizeof last_read, "%s", last ? last : "");
	scanned = 1;
	unchecked = 0;
	scan_gen++;
	index_save();
}

/* At start: the books of the last scan, from LIBRARY_INDEX, so Home shows at
 * once; home_run() checks them against the drive right after (browse_check).
 * Without an index: a scan, as before. */
void browse_start(void)
{
	char *text = file_read(LIBRARY_INDEX);
	const char *last;
	int n = text ? lib_index_parse(text, all, MAX_BOOKS) : 0;

	free(text);
	if (n <= 0) {
		browse_rescan();
		return;
	}
	n_all = n;
	lib_progress(all, n_all);
	last = lib_last_read();
	snprintf(last_read, sizeof last_read, "%s", last ? last : "");
	scanned = unchecked = 1;
	scan_gen++;
}

/* With the first screen up: scan the drive after all. 1 if the books changed
 * (or covers were prepared on screen) and the screen must be drawn again. */
static int browse_check(void)
{
	int n = n_all;

	if (!unchecked)
		return 0;
	memcpy(before, all, sizeof *all * n);
	browse_rescan();
	return !lib_same_books(before, n, all, n_all);
}

/* After reading or marking a book: only the reading order and progress
 * change, so the drive is not scanned again (that is for start, USB, delete). */
static void browse_progress(void)
{
	const char *last;

	lib_progress(all, n_all);
	last = lib_last_read();
	snprintf(last_read, sizeof last_read, "%s", last ? last : "");
	scan_gen++;
}

/* 1 if list[] must be built again for key (and remembers key). */
static int list_stale(const char *key)
{
	if (!strcmp(list_key, key))
		return 0;
	snprintf(list_key, sizeof list_key, "%s", key);
	return 1;
}

int browse_count(void)
{
	return n_all;
}

static const struct book *find_book(const char *name)
{
	int i;

	for (i = 0; name && i < n_all; i++)
		if (!strcmp(all[i].name, name))
			return &all[i];
	return NULL;
}

/* Where a closing key takes us: -1 = stay on this screen. */
int browse_reading(char *title, size_t n)
{
	const struct book *b = last_read[0] ? find_book(last_read) : NULL;

	if (!b)
		return -1;
	snprintf(title, n, "%s", b->title);
	return b->finished ? 100 : b->percent > 0 ? b->percent : 0;
}

static int after_key(int key)
{
	if (key == KPOWER)
		return SCR_POWER;
	if (key == KNONE)
		return SCR_USB;
	if (key == KHOME)
		return SCR_HOME;
	return -1;
}

static int open_book(const char *name)
{
	char keep[256];
	int key;

	snprintf(keep, sizeof keep, "%s", name);   /* the lists are rebuilt below */
	key = reader_run(keep);
	browse_progress();                         /* progress and reading order changed */
	return after_key(key);
}

static void progress_note(const struct book *b, char *out, size_t n)
{
	if (b->is_dir && b->percent > 0)
		snprintf(out, n, "%d", b->percent);       /* books inside */
	else if (b->is_dir)
		out[0] = 0;
	else if (b->finished)
		snprintf(out, n, "%s", tr("Finished"));
	else if (b->percent >= 0)
		snprintf(out, n, "%d%%", b->percent);
	else
		out[0] = 0;
}

/* ---- options of one book ------------------------------------------------------ */

static void book_info(const struct book *b)
{
	char l[7][200], full[512], layout_pages[32] = "", *pg = malloc(8192);
	const char *lines[7];
	const char *ext = strrchr(b->name, '.');
	struct stat st = { 0 };
	int n = 0, key, i, v, used;

	snprintf(full, sizeof full, "%s/%s", USERSTORE_MNT, b->name);
	stat(full, &st);
	if (pg && rec_get(PAGES_FILE, b->name, pg, 8192) && sscanf(pg, "%d%n", &key, &used) == 1 &&
	    key == settings_layout_key(&set)) {
		int total = 0;
		char *p = pg + used;
		while (sscanf(p, "%d%n", &v, &used) == 1)
			total += v, p += used;
		snprintf(layout_pages, sizeof layout_pages, "%d", total);
	}
	free(pg);
	snprintf(l[n++], 200, "%s: %s", tr("Title"), b->title);
	snprintf(l[n++], 200, "%s: %s", tr("Author"), b->author[0] ? b->author : "-");
	snprintf(l[n++], 200, "%s: %s, %.1f MB", tr("File"), ext ? ext + 1 : "?", st.st_size / 1048576.0);
	snprintf(l[n++], 200, "%s: %s", tr("Where"), b->name);
	if (b->finished)
		snprintf(l[n++], 200, "%s: %s", tr("Read"), tr("Finished"));
	else if (b->percent >= 0)
		snprintf(l[n++], 200, "%s: %d%%", tr("Read"), b->percent);
	else
		snprintf(l[n++], 200, "%s: %s", tr("Read"), tr("not started"));
	if (layout_pages[0])
		snprintf(l[n++], 200, "%s: %s", tr("Pages"), layout_pages);
	for (i = 0; i < n; i++)
		lines[i] = l[i];
	gfx_info("Book information", lines, n);
}

/* Delete the file and everything lectio kept about it. */
static void book_delete(const struct book *b)
{
	char full[512];

	snprintf(full, sizeof full, "%s/%s", USERSTORE_MNT, b->name);
	lib_forget(b->name);                       /* first: the cover's name needs the file's size and time */
	if (remove(full))
		logmsg("delete %s failed", b->name);
}

/* Menu on a book. Returns 1 to open it, 0 when done (lists may have
 * changed), or SCR_POWER/SCR_USB/SCR_HOME + 10 to leave. */
static int book_options(const struct book *b)
{
	enum { O_OPEN, O_INFO, O_FINISH, O_RECENT, O_DELETE };
	const char *items[5];
	int act[5], n = 0, key, r;

	items[n] = "Open", act[n++] = O_OPEN;
	items[n] = "Information", act[n++] = O_INFO;
	items[n] = b->finished ? "Mark as not finished" : "Mark as finished", act[n++] = O_FINISH;
	if (b->recent >= 0)
		items[n] = "Remove from recents", act[n++] = O_RECENT;
	items[n] = "Delete", act[n++] = O_DELETE;
	r = menu_run_w(b->title, items, n, 0, &key, MENU_WIDE);
	if (r < 0)
		return after_key(key) >= 0 ? after_key(key) + 10 : 0;
	switch (act[r]) {
	case O_OPEN:
		return 1;
	case O_INFO:
		gfx_fill(0, 0, SCREEN_W, SCREEN_H, 255);   /* on a clean page, not over the menu */
		gfx_header(b->title);
		book_info(b);
		break;
	case O_FINISH:
		rec_put(FINISHED_FILE, b->name, b->finished ? NULL : "1");
		break;
	case O_RECENT:
		rec_put(POS_FILE, b->name, NULL);
		break;
	case O_DELETE: {
		static const char *yn[] = { "Cancel", "Delete" };
		gfx_fill(0, 0, SCREEN_W, SCREEN_H, 255);
		gfx_header(b->title);
		if (menu_run("Delete this book?", yn, 2, 0, &key) == 1)
			book_delete(b);
		break;
	}
	}
	if (act[r] == O_DELETE)
		browse_rescan();                       /* a book less on the drive */
	else
		browse_progress();
	return 0;
}

/* ---- Home ---------------------------------------------------------------------- */

/* The cover in the home tile, kept between visits (rendering it is slow). */
#define TH_TILE_H   380                        /* the tactical Home's picture, as wide as the screen */
static uint8_t tile_px[SCREEN_W * TH_TILE_H];  /* the cover on Home, kept between draws */
static char tile_name[256];
static int tile_theme = -1;                    /* which theme the kept pixels are for */

/* ---- Home, tactical theme: a picture with the day on black plates, the
 * book you are reading on a card over its foot, then rows with icons ---- */

#define TH_TILE_Y   (UI_HEADER_H - 2)
#define TH_CARD_H   68
#define TH_STRIP_Y  (TH_TILE_Y + TH_TILE_H + 8)   /* books, reading, finished */
#define TH_ROWS_Y   (TH_STRIP_Y + 36)
#define TH_ROW_H    52


static void chevron(int cx, int cy, int fg)
{
	int k;

	for (k = 0; k <= 6; k++) {
		gfx_fill(cx + k, cy - 7 + k, 3, 1, fg);
		gfx_fill(cx + k, cy + 7 - k, 3, 1, fg);
	}
}

enum { TI_BOOK, TI_LIBRARY, TI_FOLDERS, TI_WIFI, TI_GAMES, TI_SETTINGS };

/* A 24-px line icon at x, centred on cy, in fg. */
static void row_icon(int kind, int x, int cy, int fg)
{
	int bg = 255 - fg, dx, dy;

	switch (kind) {
	case TI_BOOK:                              /* a book: cover and spine */
		gfx_frame(x + 2, cy - 12, 20, 24, 2, fg);
		gfx_fill(x + 6, cy - 12, 2, 24, fg);
		break;
	case TI_LIBRARY:                           /* three spines, the last one shorter */
		gfx_frame(x, cy - 11, 7, 22, 2, fg);
		gfx_frame(x + 8, cy - 11, 7, 22, 2, fg);
		gfx_frame(x + 16, cy - 7, 7, 18, 2, fg);
		break;
	case TI_FOLDERS:                           /* a folder with its tab */
		gfx_fill(x, cy - 10, 10, 4, fg);
		gfx_frame(x, cy - 7, 24, 18, 2, fg);
		break;
	case TI_WIFI:                              /* a dot and two arcs */
		for (dy = 0; dy <= 16; dy++)
			for (dx = -16; dx <= 16; dx++) {
				int d2 = dx * dx + dy * dy, ax = dx < 0 ? -dx : dx;
				if (ax <= dy + 2 && (d2 <= 9 || (d2 >= 49 && d2 <= 90) || (d2 >= 169 && d2 <= 240)))
					gfx_fill(x + 12 + dx, cy + 9 - dy, 1, 1, fg);
			}
		break;
	case TI_GAMES:                             /* a board, two squares black */
		gfx_frame(x + 1, cy - 11, 22, 22, 2, fg);
		gfx_fill(x + 3, cy - 9, 9, 9, fg);
		gfx_fill(x + 12, cy, 9, 9, fg);
		break;
	default:                                   /* settings: two sliders */
		gfx_fill(x, cy - 6, 24, 2, fg);
		gfx_fill(x, cy + 5, 24, 2, fg);
		gfx_fill(x + 4, cy - 11, 8, 11, bg);
		gfx_frame(x + 4, cy - 11, 8, 11, 2, fg);
		gfx_fill(x + 13, cy + 1, 8, 11, bg);
		gfx_frame(x + 13, cy + 1, 8, 11, 2, fg);
		break;
	}
}

/* The picture: the cover across the whole width, its top part (like key
 * art), made once and kept like the classic tile; a light screen of dots
 * when there is no book or no cover. The day and the progress on plates. */
static void tactical_tile(const struct book *b, int x, int y, int w, int h)
{
	int r, py = y + 16;
	time_t t = time(NULL);
	struct tm *tm = localtime(&t);
	char day[24], line[48];

	if (!b) {                                  /* no book: a grid of dots and a sight */
		int gx, gy, cx = x + w / 2, cy = y + h / 2 + 20, k;
		gfx_fill(x, y, w, h, 255);
		for (gy = y + 10; gy < y + h; gy += 20)
			for (gx = x + 10; gx < x + w; gx += 20)
				gfx_fill(gx, gy, 2, 2, 0);
		for (k = -1; k <= 1; k += 2) {
			gfx_fill(cx + k * 18 - (k < 0 ? 40 : 0), cy - 1, 40, 3, 0);
			gfx_fill(cx - 1, cy + k * 18 - (k < 0 ? 40 : 0), 3, 40, 0);
		}
		gfx_brackets(cx - 70, cy - 70, 140, 140, 22, 3, 0);
		tile_name[0] = 0;
	} else if (strcmp(tile_name, b->name) || tile_theme != gfx_theme) {
		gfx_dither(x, y, w, h);                /* left where the cover is narrower or short */
		lib_cover_top(b->name, x, y, w, h);
		for (r = 0; r < h; r++)
			memcpy(tile_px + r * w, screen + (y + r) * SCREEN_W + x, w);
		snprintf(tile_name, sizeof tile_name, "%s", b->name);
		tile_theme = gfx_theme;
	} else
		gfx_blit(tile_px, w, h, w, x, y);
	if (b) {                                   /* the corners of a sight on the picture, */
		gfx_brackets(x + 7, y + 7, w - 14, h - 14, 30, 6, 255);   /* white under black to show */
		gfx_brackets(x + 8, y + 8, w - 16, h - 16, 28, 4, 0);     /* on light and dark covers */
	}
	if (clock_valid((long long)t) && tm &&
	    !clock_day_label(tm->tm_wday, tm->tm_mday, tm->tm_mon, lang_italian(), day, sizeof day))
		py += gfx_plate(x + UI_SIDE, py, 30, day, 2) + 6;
	else
		py += gfx_plate(x + UI_SIDE, py, 30, "Lectio", 3) + 6;
	if (!b)
		snprintf(line, sizeof line, "%s", tr("No book started yet"));
	else if (b->finished)
		snprintf(line, sizeof line, "%s", tr("Finished"));
	else
		snprintf(line, sizeof line, tr("%d%% read"), b->percent > 0 ? b->percent : 0);
	gfx_plate(x + UI_SIDE, py, UI_SMALL_PX, line, 2);
}

/* Continue reading: a card on the picture, near its foot. */
static void tactical_card(const struct book *b, int x, int y, int w, int selected)
{
	int fg = selected ? 255 : 0, h = TH_CARD_H;

	gfx_cut(x, y, w, h, 12, 12, 0);
	if (!selected)
		gfx_cut(x + 3, y + 3, w - 6, h - 6, 10, 10, 255);
	row_icon(TI_BOOK, x + 18, y + h / 2, fg);       /* the progress is on the plate above */
	gfx_caps(x + 58, y + 27, UI_SMALL_PX, fg, "Continue reading", w - 58 - 50, 1);
	gfx_text_fit(x + 58, y + 53, UI_ROW_PX, fg, b->title, w - 58 - 50);
	chevron(x + w - 30, y + h / 2, fg);
}

/* Under the picture: how many books, how many begun, how many finished. */
static void tactical_strip(int y)
{
	int i, reading = 0, done = 0, x = UI_SIDE, w = SCREEN_W - 2 * UI_SIDE, px = UI_SMALL_PX - 2, tw;
	char line[96], a[32], b[32], c[32];

	for (i = 0; i < n_all; i++)
		if (all[i].finished)
			done++;
		else if (all[i].percent > 0)
			reading++;
	snprintf(a, sizeof a, tr("%d books"), n_all);
	snprintf(b, sizeof b, tr("%d reading"), reading);
	snprintf(c, sizeof c, tr("%d finished"), done);
	snprintf(line, sizeof line, "%s  /  %s  /  %s", a, b, c);
	gfx_fill(x, y, w, 1, 0);
	gfx_fill(x, y + 25, w, 1, 0);
	gfx_fill(x, y, 6, 26, 0);                  /* square ends, as a scale */
	gfx_fill(x + w - 6, y, 6, 26, 0);
	tw = gfx_caps_w(line, px, 2);
	gfx_caps(x + (w - (tw < w - 30 ? tw : w - 30)) / 2, y + 13 + px / 3, px, 0, line, w - 30, 2);
}

static void home_tactical(const struct book *cur, const int *items, int n, int sel, const char **labels)
{
	static const int icon[] = { TI_BOOK, TI_LIBRARY, TI_FOLDERS, TI_WIFI, TI_GAMES, TI_SETTINGS };
	int i, row = 0, x = UI_SIDE, w = SCREEN_W - 2 * UI_SIDE;

	tactical_tile(cur, 0, TH_TILE_Y, SCREEN_W, TH_TILE_H);   /* from edge to edge */
	tactical_strip(TH_STRIP_Y);
	for (i = 0; i < n; i++) {
		int y, fg = i == sel ? 255 : 0;
		if (items[i] == 0) {                   /* H_CONTINUE */
			tactical_card(cur, x, TH_TILE_Y + TH_TILE_H - TH_CARD_H - 16, w, i == sel);
			continue;
		}
		y = TH_ROWS_Y + row++ * TH_ROW_H;
		if (i == sel)
			gfx_cut(x, y, w, TH_ROW_H - 6, 10, 10, 0);
		else if (i + 1 < n && i + 1 != sel)
			gfx_fill(x + 10, y + TH_ROW_H - 3, w - 20, 1, 0);
		{                                      /* a code, the icon, the name */
			char code[4];
			snprintf(code, sizeof code, "%02d", row);
			gfx_caps(x + 12, y + (TH_ROW_H - 6) / 2 + 5, UI_SMALL_PX - 2, fg, code, 30, 1);
		}
		row_icon(icon[items[i]], x + 44, y + (TH_ROW_H - 6) / 2, fg);
		gfx_text(x + 84, y + (TH_ROW_H - 6) / 2 + (UI_ROW_PX + 4) / 3, UI_ROW_PX + 4, fg, labels[items[i]]);
		chevron(x + w - 26, y + (TH_ROW_H - 6) / 2, fg);
	}
}

/* ---- Home, Codex theme: a title page for the book you are reading (the
 * cover in a ruled frame, title, author, how far), then an index with
 * line icons; a ribbon marks the choice ---- */

#define CX_TOP      62
#define CX_COVER_W  UI_HOME_COVER_W
#define CX_COVER_H  UI_HOME_COVER_H
#define CX_INDEX_Y  382
#define CX_ROW_H    54

/* Up to max lines of s at px, in bold or roman, broken between words. */
static int text_w_as(const char *s, int px, int bold)
{
	return bold ? gfx_text_w_bold(s, px) : gfx_text_w(s, px);
}

static int wrap_text(const char *s, int px, int maxw, char out[][96], int max, int bold)
{
	int n = 0;

	while (*s && n < max) {
		int len = (int)strlen(s), cut = len, i;
		char tmp[96];
		while (*s == ' ')
			s++;
		len = (int)strlen(s);
		if (len >= (int)sizeof tmp)
			len = sizeof tmp - 1;
		memcpy(tmp, s, len);
		tmp[len] = 0;
		if (n == max - 1 || text_w_as(tmp, px, bold) <= maxw)
			cut = len;                         /* all of it (the last line is cut with "...") */
		else
			for (cut = 0, i = 1; i < len; i++)
				if (s[i] == ' ') {
					tmp[i] = 0;
					if (text_w_as(tmp, px, bold) > maxw)
						break;
					cut = i;
					tmp[i] = ' ';
				}
		if (cut == 0)                          /* one word wider than the line */
			for (cut = 1; cut < len && s[cut] != ' '; cut++)
				;
		memcpy(out[n], s, cut);
		out[n++][cut] = 0;
		s += cut;
	}
	return n;
}

static void codex_title_page(const struct book *b)
{
	int x = UI_SIDE + 14, y = CX_TOP + 36, tx = x + CX_COVER_W + 30, tw = SCREEN_W - UI_SIDE - tx, r, i, n;
	time_t t = time(NULL);
	struct tm *tm = localtime(&t);
	char day[24], lines[3][96], note[24];

	if (clock_valid((long long)t) && tm &&
	    !clock_day_label(tm->tm_wday, tm->tm_mday, tm->tm_mon, lang_italian(), day, sizeof day)) {
		int w = gfx_caps_w(day, 14, 3);
		gfx_caps((SCREEN_W - w) / 2, CX_TOP + 14, 14, 0, day, SCREEN_W, 3);
	}
	if (!b) {
		const char *s = "No book started yet";
		gfx_fleuron(SCREEN_W / 2, CX_TOP + 130, 40, 0);
		gfx_text_fit_italic((SCREEN_W - gfx_text_w_italic(s, 24)) / 2, CX_TOP + 210, 24, 0, s, SCREEN_W);
		return;
	}
	gfx_frame(x - 6, y - 6, CX_COVER_W + 12, CX_COVER_H + 12, 1, 0);   /* a plate in a book */
	if (strcmp(tile_name, b->name) || tile_theme != gfx_theme) {
		gfx_fill(x, y, CX_COVER_W, CX_COVER_H, 255);
		lib_cover(b->name, x, y, CX_COVER_W, CX_COVER_H);
		for (r = 0; r < CX_COVER_H; r++)
			memcpy(tile_px + r * CX_COVER_W, screen + (y + r) * SCREEN_W + x, CX_COVER_W);
		snprintf(tile_name, sizeof tile_name, "%s", b->name);
		tile_theme = gfx_theme;
	} else
		gfx_blit(tile_px, CX_COVER_W, CX_COVER_H, CX_COVER_W, x, y);

	gfx_caps(tx, y + 14, 14, 0, "Now reading", tw, 3);
	gfx_fill(tx, y + 24, 40, 1, 0);
	n = wrap_text(b->title, 28, tw, lines, 3, 1);
	for (i = 0; i < n; i++)
		gfx_text_fit_bold(tx, y + 62 + i * 32, 28, 0, lines[i], tw);
	if (b->author[0]) {
		char by[160];
		snprintf(by, sizeof by, tr("by %s"), b->author);
		gfx_text_fit_italic(tx, y + 62 + n * 32 + 6, 20, 0, by, tw);
	}
	gfx_progress(tx, y + CX_COVER_H - 34, tw, b->finished ? 100 : b->percent > 0 ? b->percent : 0);
	progress_note(b, note, sizeof note);
	gfx_text_fit_italic(tx, y + CX_COVER_H - 2, 18, 0, note, tw);
}

/* The wider of s in roman at px and in italic at ipx: index dots start
 * after it, so moving the ribbon redraws only the words. */
static int codex_wider(const char *s, int px, int ipx)
{
	int a = gfx_text_w(s, px), b = gfx_text_w_italic(s, ipx);

	return a > b ? a : b;
}

static void home_codex(const struct book *cur, const int *items, int n, int sel, const char **labels)
{
	static const int icon[] = { TI_BOOK, TI_LIBRARY, TI_FOLDERS, TI_WIFI, TI_GAMES, TI_SETTINGS };
	int i, x = UI_SIDE, w = SCREEN_W - 2 * UI_SIDE, mid = SCREEN_W / 2;

	codex_title_page(cur);
	gfx_fill(x + 40, CX_INDEX_Y - 22, mid - 30 - x - 40, 1, 0);       /* a fleuron between rules */
	gfx_fill(mid + 30, CX_INDEX_Y - 22, SCREEN_W - x - 40 - mid - 30, 1, 0);
	gfx_fleuron(mid, CX_INDEX_Y - 22, 20, 0);
	for (i = 0; i < n; i++) {
		int y = CX_INDEX_Y + i * CX_ROW_H, base = y + CX_ROW_H / 2 + 8, px = UI_ROW_PX + 6, tx = x + 80;
		const char *s = labels[items[i]];
		char note[24] = "";
		int sw;
		if (items[i] == 0 && cur)                  /* H_CONTINUE: how far */
			progress_note(cur, note, sizeof note);
		else if (items[i] == 1)                    /* H_LIBRARY: how many books */
			snprintf(note, sizeof note, "%d", n_all);
		row_icon(icon[items[i]], tx - 46, y + CX_ROW_H / 2, 0);
		if (i == sel) {
			gfx_ribbon(x + 6, y + 4, CX_ROW_H - 8, 0);
			gfx_text_fit_italic(tx, base, px + 1, 0, s, w - 160);
		} else
			gfx_text_fit(tx, base, px, 0, s, w - 160);
		sw = codex_wider(s, px, px + 1);           /* the dots stay put when the choice moves */
		if (note[0]) {
			int nw = gfx_text_w_italic(note, 20);
			gfx_leader(tx + sw + 4, x + w - nw - 10, base, 0);
			gfx_text_fit_italic(x + w - nw, base, 20, 0, note, nw);
		}
	}
}

/* ---- Home, classic theme: a gray card with the cover and the book you are
 * reading, then the entries as pills with icons ---- */

#define CL_CARD_Y   (UI_HEADER_H + 6)
#define CL_CARD_H   258
#define CL_COVER_W  UI_HOME_COVER_W
#define CL_COVER_H  UI_HOME_COVER_H
#define CL_MENU_Y   (CL_CARD_Y + CL_CARD_H + 18)
#define CL_PILL_H   50

static void classic_card(const struct book *b)
{
	int x = UI_SIDE, w = SCREEN_W - 2 * UI_SIDE, cx = x + 18, cy = CL_CARD_Y + (CL_CARD_H - CL_COVER_H) / 2;
	int tx = cx + CL_COVER_W + 22, tw = x + w - 20 - tx, r, i, n, pct;
	char lines[3][96], note[24];

	gfx_shape(x, CL_CARD_Y, w, CL_CARD_H, UI_TILE_R, UI_TILE_GRAY);
	if (!b) {
		const char *s = "No book started yet";
		gfx_text_bold(x + (w - gfx_text_w_bold(s, UI_ROW_PX)) / 2, CL_CARD_Y + CL_CARD_H / 2, UI_ROW_PX, 0, s);
		return;
	}
	if (strcmp(tile_name, b->name) || tile_theme != gfx_theme) {   /* render once, then keep the pixels */
		gfx_fill(cx, cy, CL_COVER_W, CL_COVER_H, UI_TILE_GRAY);
		lib_cover(b->name, cx, cy, CL_COVER_W, CL_COVER_H);
		for (r = 0; r < CL_COVER_H; r++)
			memcpy(tile_px + r * CL_COVER_W, screen + (cy + r) * SCREEN_W + cx, CL_COVER_W);
		snprintf(tile_name, sizeof tile_name, "%s", b->name);
		tile_theme = gfx_theme;
	} else
		gfx_blit(tile_px, CL_COVER_W, CL_COVER_H, CL_COVER_W, cx, cy);
	n = wrap_text(b->title, UI_TITLE_PX, tw, lines, 3, 1);
	for (i = 0; i < n; i++)
		gfx_text_fit_bold(tx, cy + 26 + i * 30, UI_TITLE_PX, 0, lines[i], tw);
	gfx_text_fit(tx, cy + 26 + n * 30 + 2, UI_SMALL_PX + 2, 0, b->author, tw);
	pct = b->finished ? 100 : b->percent > 0 ? b->percent : 0;
	progress_note(b, note, sizeof note);
	gfx_text_bold(tx, cy + CL_COVER_H - 30, UI_SMALL_PX + 2, 0, note);
	gfx_progress(tx, cy + CL_COVER_H - 16, tw, pct);
}

static void home_classic(const struct book *cur, const int *items, int n, int sel, const char **labels)
{
	static const int icon[] = { TI_BOOK, TI_LIBRARY, TI_FOLDERS, TI_WIFI, TI_GAMES, TI_SETTINGS };
	int i, x = UI_SIDE, w = SCREEN_W - 2 * UI_SIDE;

	classic_card(cur);
	for (i = 0; i < n; i++) {                  /* the choice is a black pill as wide as the list */
		int y = CL_MENU_Y + i * (CL_PILL_H + 4), fg = i == sel ? 255 : 0;
		if (i == sel)
			gfx_shape(x, y, w, CL_PILL_H, CL_PILL_H / 2, 0);
		row_icon(icon[items[i]], x + 20, y + CL_PILL_H / 2, fg);
		gfx_text_bold(x + 60, y + CL_PILL_H / 2 + (UI_ROW_PX + 2) / 3, UI_ROW_PX + 2, fg, labels[items[i]]);
	}
}

int home_run(void)
{
	enum { H_CONTINUE, H_LIBRARY, H_FOLDERS, H_WIFI, H_GAMES, H_SETTINGS };
	static const char *labels[] = { "Continue reading", "Library", "Folders", "Wi-Fi transfer", "Games",
	                                "Settings" };
	const struct book *cur;
	int items[6], n, sel = 0, key, full = 1;

	if (!scanned)
		browse_rescan();
	for (;;) {
		cur = last_read[0] ? find_book(last_read) : NULL;
		n = 0;
		if (cur)
			items[n++] = H_CONTINUE;
		items[n++] = H_LIBRARY;
		items[n++] = H_FOLDERS;
		items[n++] = H_WIFI;
		items[n++] = H_GAMES;
		items[n++] = H_SETTINGS;
		if (sel >= n)
			sel = 0;

		gfx_fill(0, 0, SCREEN_W, SCREEN_H, 255);
		if (CODEX) {
			gfx_header("Lectio");
			home_codex(cur, items, n, sel, labels);
			goto hints;
		}
		if (TACTICAL) {
			gfx_header("Lectio");
			home_tactical(cur, items, n, sel, labels);
			goto hints;
		}
		gfx_header("Lectio");
		home_classic(cur, items, n, sel, labels);
hints:
		gfx_hints(NULL, "Open", "Settings", NULL);
		disp_update(full);                 /* only what changed, unless full */
		full = 0;
		if (browse_check()) {              /* started from the index and the drive differs */
			full = 1;
			continue;
		}
		key = key_wait();
		switch (key) {
		case KUP:   sel = (sel + n - 1) % n; break;
		case KDOWN: sel = (sel + 1) % n; break;
		case KMENU: return SCR_SETTINGS;
		case KPOWER: return SCR_POWER;
		case KNONE: return SCR_USB;
		case KOK:
			switch (items[sel]) {
			case H_CONTINUE: {
				int r = open_book(cur->name);
				if (r >= 0 && r != SCR_HOME)
					return r;
				full = 1;
				break;
			}
			case H_LIBRARY:  return SCR_LIBRARY;
			case H_FOLDERS:  return SCR_FOLDERS;
			case H_WIFI:     return SCR_WIFI;
			case H_SETTINGS: return SCR_SETTINGS;
			case H_GAMES: {
				static const char *games[] = { "Sudoku", "Checkers", "Chess" };   /* enum game order */
				int g = menu_run("Games", games, 3, 0, &key);
				if (g >= 0)
					key = games_run(g);
				if (key == KPOWER)
					return SCR_POWER;
				if (key == KNONE)
					return SCR_USB;
				full = 1;
				break;
			}
			}
			break;
		}
	}
}

/* ---- lists ------------------------------------------------------------------- */

#define LIST_TOP(tabs) (UI_HEADER_H + ((tabs) ? UI_TAB_H + 6 : 4))
#define LIST_BOTTOM (SCREEN_H - UI_HINTS_H - 26)

static int rows_per_page(int tabs)
{
	return (LIST_BOTTOM - LIST_TOP(tabs)) / UI_ROW_H;
}

/* Rows title/sub/note, the page holding sel, page number and arrows. */
/* An empty library or drive: what to do, in two lines. */
static void draw_no_books(int y)
{
	gfx_text(UI_SIDE, y, UI_ROW_PX, 0, "No books yet. Connect to a PC and copy");
	gfx_text(UI_SIDE, y + UI_ROW_PX + 10, UI_ROW_PX, 0, "EPUB, MOBI, FB2, TXT or PDF books onto it.");
}

static void draw_rows(int tabs, int n, int sel, const char *(*title)(int), const char *(*sub)(int),
                      void (*note)(int, char *, size_t))
{
	int rpp = rows_per_page(tabs), first = (sel < 0 ? 0 : sel) / rpp * rpp, i, y = LIST_TOP(tabs);
	char foot[32], nt[32];

	for (i = first; i < n && i < first + rpp; i++, y += UI_ROW_H) {
		nt[0] = 0;
		if (note)
			note(i, nt, sizeof nt);
		gfx_row(UI_SIDE - 8, y, SCREEN_W - 2 * (UI_SIDE - 8), UI_ROW_H - 6, title(i), sub ? sub(i) : NULL,
		        nt, i == sel);
	}
	if (n > rpp) {
		snprintf(foot, sizeof foot, "%d / %d", first / rpp + 1, (n + rpp - 1) / rpp);
		gfx_text((SCREEN_W - gfx_text_w(foot, UI_SMALL_PX)) / 2, SCREEN_H - UI_HINTS_H - 8, UI_SMALL_PX, 0,
		         foot);
	}
}

/* ---- Library ------------------------------------------------------------------- */

static int n_list;
static struct group { char name[96]; int first, count; } groups[MAX_BOOKS];
static int n_groups;

static const char *row_title(int i) { return list[i].title; }
static const char *row_author(int i) { return list[i].author; }
static void row_note(int i, char *o, size_t n) { progress_note(&list[i], o, n); }
static const char *group_title(int i) { return groups[i].name; }
static void group_note(int i, char *o, size_t n) { snprintf(o, n, "%d", groups[i].count); }

static void build_groups(int tab)
{
	int i;

	n_groups = 0;
	for (i = 0; i < n_list; i++) {
		char k[96];
		lib_group(&list[i], tab, k, sizeof k);
		if (n_groups && !strcmp(groups[n_groups - 1].name, k)) {
			groups[n_groups - 1].count++;
			continue;
		}
		snprintf(groups[n_groups].name, sizeof groups[0].name, "%s", k);
		groups[n_groups].first = i;
		groups[n_groups].count = 1;
		n_groups++;
	}
}

static int group_of(int i)
{
	int g;

	for (g = n_groups - 1; g > 0 && groups[g].first > i; g--)
		;
	return g;
}

/* Codex tabs: small capitals; the open one underlined, or in a black box
 * when the keys are on the tabs; a hairline under all of them. */
static void codex_tabs(const char *const *names, int n, int cur, int focused, int arrow)
{
	int i, gap = 6, w = (SCREEN_W - 2 * UI_SIDE - (n - 1) * gap) / n, y = UI_HEADER_H + 2,
	    h = UI_TAB_H - 10, px = UI_SMALL_PX;

	for (i = 0; i < n; i++) {
		int x = UI_SIDE + i * (w + gap), tw = gfx_caps_w(names[i], px, 2), fg = 0;
		int a = i == cur && arrow ? 14 : 0, tx;
		if (tw > w - 12 - a)
			tw = w - 12 - a;
		tx = x + (w - tw - a) / 2;
		if (i == cur && focused) {
			gfx_fill(x, y, w, h, 0);
			fg = 255;
		} else if (i == cur)
			gfx_fill(tx - 4, y + h - 4, tw + a + 8, 3, 0);
		gfx_caps(tx, y + h / 2 + px / 3, px, fg, names[i], w - 12 - a, 2);
		if (a)
			gfx_arrow(tx + tw + 12, y + h / 2 - 3, arrow, fg);
	}
	gfx_fill(UI_SIDE, y + h + 3, SCREEN_W - 2 * UI_SIDE, 1, 0);
}

static void draw_tabs(int tab, int reverse, int focused)
{
	static const char *names[] = { "Recent", "Title", "Author" };
	int i, w = (SCREEN_W - 2 * UI_SIDE - 2 * 10) / 3, y = UI_HEADER_H, h = UI_TAB_H - 8;

	if (CODEX) {
		codex_tabs(names, 3, tab, focused, reverse ? -1 : 1);
		return;
	}

	if (TACTICAL) {                           /* tactical: as the Settings tabs; the tab of */
		int gap = 6, px = UI_SMALL_PX + 2;     /* the list a frame, a black plate when chosen */
		w = (SCREEN_W - 2 * UI_SIDE - 2 * gap) / 3, y = UI_HEADER_H + 2, h = UI_TAB_H - 10;
		px = UI_SMALL_PX - 1;                  /* spaced capitals, as the header */
		for (i = 0; i < 3; i++) {
			int x = UI_SIDE + i * (w + gap), tw = gfx_caps_w(names[i], px, 2), fg = 0;
			if (i == tab && focused) {
				gfx_cut(x, y, w, h, 6, 6, 0);
				fg = 255;
			} else if (i == tab) {
				gfx_cut(x, y, w, h, 6, 6, 0);
				gfx_cut(x + 2, y + 2, w - 4, h - 4, 5, 5, 255);
			}
			gfx_caps(x + (w - tw) / 2 - (i == tab ? 8 : 0), y + h / 2 + px / 3 + 1, px, fg, names[i], w - 30, 2);
			if (i == tab)
				gfx_arrow(x + (w + tw) / 2 + 4, y + h / 2 - 3, reverse ? -1 : 1, fg);
		}
		gfx_fill(UI_SIDE, y + h + 3, SCREEN_W - 2 * UI_SIDE, 2, 0);
		return;
	}

	for (i = 0; i < 3; i++) {
		int x = UI_SIDE + i * (w + 10), tw = gfx_text_w_bold(names[i], UI_SMALL_PX + 2), fg = 0;
		if (i == tab && focused) {
			gfx_shape(x, y, w, h, h / 2, 0);
			fg = 255;
		} else if (i == tab)
			gfx_shape_box(x, y, w, h, h / 2, 2, 0, 255);
		gfx_text_bold(x + (w - tw) / 2 - (i == tab ? 8 : 0), y + h / 2 + (UI_SMALL_PX + 2) / 3,
		              UI_SMALL_PX + 2, fg, names[i]);
		if (i == tab)                          /* the sort direction */
			gfx_arrow(x + (w + tw) / 2 + 4, y + h / 2 - 3, reverse ? -1 : 1, fg);
	}
}

int library_run(void)
{
	int tab = set.sort, sel = 0, key, full = 1, tabs_focus = 0, grouped = 0, per;
	char keep[256] = "";

	if (!scanned)
		browse_rescan();
	for (;;) {
		int grid = set.view == VIEW_COVERS && !grouped;
		char lk[32];
		snprintf(lk, sizeof lk, "L %d %d %d", scan_gen, tab, set.reverse);
		if (list_stale(lk)) {                  /* sorting copies every book: not per key */
			TIMED("lib_sorted", n_list = lib_sorted(all, n_all, tab, set.reverse, list));
			build_groups(tab);
		}
		if (keep[0]) {                         /* find the book again after a change */
			for (sel = 0; sel < n_list && strcmp(list[sel].name, keep); sel++)
				;
			if (sel == n_list)
				sel = 0;
			keep[0] = 0;
		}
		per = grid ? lib_grid_per_page() : rows_per_page(1);
		if (sel >= (grouped ? n_groups : n_list))
			sel = 0;

		gfx_fill(0, 0, SCREEN_W, SCREEN_H, 255);
		gfx_header("Library");
		draw_tabs(tab, set.reverse, tabs_focus);
		if (!n_list)
			draw_no_books(LIST_TOP(1) + 40);
		else if (grouped)
			draw_rows(1, n_groups, tabs_focus ? -1 : sel, group_title, NULL, group_note);
		else if (grid)
			TIMED("lib_draw_grid", lib_draw_grid(list, n_list, tabs_focus ? -1 : sel));
		else
			draw_rows(1, n_list, tabs_focus ? -1 : sel, row_title, row_author, row_note);
		gfx_hints(grouped || tab == SORT_RECENT ? "Home" : "Groups", tabs_focus ? "Reverse" : "Open",
		          grouped || tabs_focus ? NULL : "Options", "Home");
		disp_update(full);                 /* only what changed, unless full */
		full = 0;
		key = key_wait();
		if (key == KHOME)
			return SCR_HOME;
		if (key == KPOWER)
			return SCR_POWER;
		if (key == KNONE)
			return SCR_USB;
		if (tabs_focus) {                      /* on the tabs: change, reverse, leave */
			switch (key) {
			case KLEFT:  tab = (tab + 2) % 3, sel = 0, grouped = 0, full = 1; break;
			case KRIGHT: tab = (tab + 1) % 3, sel = 0, grouped = 0, full = 1; break;
			case KOK:    set.reverse = !set.reverse, sel = 0, full = 1; break;
			case KDOWN:  tabs_focus = 0; break;
			case KBACK:  return SCR_HOME;
			}
			if (tab != set.sort || key == KOK) {
				set.sort = tab;
				settings_save();
			}
			continue;
		}
		if (grouped) {
			switch (key) {
			case KUP:   if (sel > 0) sel--; else tabs_focus = 1; break;
			case KDOWN: if (sel < n_groups - 1) sel++; break;
			case KNEXT: case KRIGHT: sel = sel + per < n_groups ? sel + per : n_groups - 1; break;
			case KPREV: case KLEFT:  sel = sel > per ? sel - per : 0; break;
			case KOK:   sel = groups[sel].first, grouped = 0, full = 1; break;
			case KBACK: return SCR_HOME;
			}
			continue;
		}
		switch (key) {
		case KUP:
			if (grid ? sel < GRID_COLS : sel == 0)
				tabs_focus = 1;
			else
				sel -= grid ? GRID_COLS : 1;
			break;
		case KDOWN:
			if (sel + (grid ? GRID_COLS : 1) < n_list)
				sel += grid ? GRID_COLS : 1;
			break;
		case KLEFT:
			if (grid) {
				if (sel > 0)
					sel--;
			} else
				tab = (tab + 2) % 3, sel = 0, full = 1, set.sort = tab, settings_save();
			break;
		case KRIGHT:
			if (grid) {
				if (sel < n_list - 1)
					sel++;
			} else
				tab = (tab + 1) % 3, sel = 0, full = 1, set.sort = tab, settings_save();
			break;
		case KNEXT: if ((sel / per + 1) * per < n_list) sel = (sel / per + 1) * per, full = 1; break;
		case KPREV: if (sel / per > 0) sel = (sel / per - 1) * per, full = 1; break;
		case KBACK:
			if (tab == SORT_RECENT || !n_list)
				return SCR_HOME;
			sel = group_of(sel);               /* collapse to the letters / authors */
			grouped = 1;
			full = 1;
			break;
		case KOK:
		case KMENU: {
			int r = 1;
			if (!n_list)
				break;
			snprintf(keep, sizeof keep, "%s", list[sel].name);
			if (key == KMENU && (r = book_options(&list[sel])) >= 10)
				return r - 10;
			if (r == 1 && (r = open_book(keep)) >= 0)
				return r;
			full = 1;
			break;
		}
		}
	}
}

/* ---- Folders --------------------------------------------------------------------- */

static const char *folder_sub(int i)
{
	if (list[i].is_dir)                        /* lectio-flash: say so before anyone tries */
		return tr(lib_protected(list[i].name) ? "Protected folder" : "Folder");
	return list[i].author;
}

/* ---- Folders as a file explorer: every file, not only books ------------------- */

/* Add to list[0..n) what is in dir on the drive and is not there yet: folders
 * without books and files that are not books ("JPG · 12 KB" under the name). */
static int folder_files(const char *dir, int n)
{
	char path[512], rel[256];
	DIR *d;
	struct dirent *e;
	struct stat st;
	int i;

	snprintf(path, sizeof path, "%s/%s", USERSTORE_MNT, dir);
	if (!(d = opendir(path)))
		return n;
	while ((e = readdir(d)) && n < MAX_BOOKS) {
		if (e->d_name[0] == '.')
			continue;                          /* hidden, .lectio */
		if (snprintf(rel, sizeof rel, "%s%s%s", dir, *dir ? "/" : "", e->d_name) >= (int)sizeof rel)
			continue;
		for (i = 0; i < n && strcmp(list[i].name, rel); i++)
			;
		if (i < n)
			continue;                          /* a book or a folder of books, listed already */
		snprintf(path, sizeof path, "%s/%s", USERSTORE_MNT, rel);
		if (stat(path, &st))
			continue;
		memset(&list[n], 0, sizeof list[n]);
		snprintf(list[n].name, sizeof list[n].name, "%s", rel);
		snprintf(list[n].title, sizeof list[n].title, "%s", e->d_name);
		list[n].recent = -1;
		list[n].mtime = (long)st.st_mtime;
		if (S_ISDIR(st.st_mode)) {
			list[n].is_dir = 1;
			list[n].percent = 0;               /* no books inside */
		} else {
			char size[24], ext[16] = "";
			const char *dot = strrchr(e->d_name, '.');
			lib_size_text((long long)st.st_size, size, sizeof size);
			for (i = 0; dot && dot[i + 1] && i < (int)sizeof ext - 1; i++)
				ext[i] = (char)(dot[i + 1] >= 'a' && dot[i + 1] <= 'z' ? dot[i + 1] - 32 : dot[i + 1]);
			ext[i] = 0;
			snprintf(list[n].author, sizeof list[n].author, "%s%s%s", ext, *ext ? "  \xc2\xb7  " : "", size);
			list[n].is_file = 1;
			list[n].percent = -1;
		}
		n++;
	}
	closedir(d);
	lib_sort_title(list, n);
	return n;
}

static int yes_no(const char *title, const char *yes, int *key)
{
	const char *items[2] = { "Cancel", yes };

	return menu_run(title, items, 2, 0, key) == 1;
}

/* Deleting a folder: count first, then remove; a book inside also loses its
 * cover, position and the rest (lib_forget). */
static int tree_files;

static int count_one(const char *path, const struct stat *st, int flag, struct FTW *ftw)
{
	tree_files += flag == FTW_F;
	return 0;
}

static int remove_one(const char *path, const struct stat *st, int flag, struct FTW *ftw)
{
	const char *rel = path + strlen(USERSTORE_MNT) + 1;

	if (flag == FTW_F && lib_is_book_file(path + ftw->base))
		lib_forget(rel);
	if (remove(path))
		logmsg("delete %s failed", rel);
	return 0;
}

/* Information on a file that is not a book. */
static int file_info(const struct book *b)
{
	char l[3][200], date[40];
	const char *lines[3] = { l[0], l[1], l[2] };
	time_t t = b->mtime;

	strftime(date, sizeof date, "%d/%m/%Y %H:%M", localtime(&t));
	snprintf(l[0], 200, "%s: %s", tr("File"), b->author);
	snprintf(l[1], 200, "%s: %s", tr("Where"), b->name);
	snprintf(l[2], 200, "%s: %s", tr("Changed"), date);
	gfx_fill(0, 0, SCREEN_W, SCREEN_H, 255);
	gfx_header(b->title);
	return gfx_info(b->title, lines, 3);
}

/* Options of a file or folder that is not a book: Information, Delete.
 * 1 if something was deleted; *key gets the closing key. */
static int file_options(const struct book *b, int *key)
{
	char full[512], q[96];
	int r;

	*key = KNONE + 100;                        /* nothing special */
	if (lib_protected(b->name)) {
		const char *lines[1] = { "Lectio keeps its backup and restore images here." };
		gfx_info("Protected folder", lines, 1);
		return 0;
	}
	snprintf(full, sizeof full, "%s/%s", USERSTORE_MNT, b->name);
	if (b->is_dir) {
		static const char *items[] = { "Delete folder" };
		if (menu_run_w(b->title, items, 1, 0, key, MENU_WIDE) != 0)
			return 0;
		tree_files = 0;
		nftw(full, count_one, 16, FTW_PHYS);
		snprintf(q, sizeof q, tr("Delete it and its %d files?"), tree_files);
		gfx_fill(0, 0, SCREEN_W, SCREEN_H, 255);
		gfx_header(b->title);
		if (!yes_no(q, "Delete", key))
			return 0;
		nftw(full, remove_one, 16, FTW_DEPTH | FTW_PHYS);
		return 1;
	} else {
		static const char *items[] = { "Information", "Delete" };
		r = menu_run_w(b->title, items, 2, 0, key, MENU_WIDE);
		if (r == 0)
			*key = file_info(b);
		if (r != 1)
			return 0;
		gfx_fill(0, 0, SCREEN_W, SCREEN_H, 255);
		gfx_header(b->title);
		if (!yes_no("Delete this file?", "Delete", key))
			return 0;
		if (remove(full))
			logmsg("delete %s failed", b->name);
		return 1;
	}
}

int folders_run(void)
{
	char dir[256] = "", keep[256] = "";
	int sel = 0, key, full = 1, per = rows_per_page(0);

	if (!scanned)
		browse_rescan();
	for (;;) {
		char lk[300];
		snprintf(lk, sizeof lk, "F %d %s", scan_gen, dir);
		if (list_stale(lk)) {
			n_list = lib_folder(all, n_all, dir, list, MAX_BOOKS);
			n_list = folder_files(dir, n_list);    /* and everything else in the folder */
		}
		if (keep[0]) {
			for (sel = 0; sel < n_list && strcmp(list[sel].name, keep); sel++)
				;
			if (sel == n_list)
				sel = 0;
			keep[0] = 0;
		}
		if (sel >= n_list)
			sel = 0;
		gfx_fill(0, 0, SCREEN_W, SCREEN_H, 255);
		gfx_header(dir[0] ? dir : "Folders");
		if (!n_list)
			draw_no_books(LIST_TOP(0) + 40);
		else
			draw_rows(0, n_list, sel, row_title, folder_sub, row_note);
		gfx_hints(dir[0] ? "Up" : "Home", "Open", n_list ? "Options" : NULL, "Home");
		disp_update(full);                 /* only what changed, unless full */
		full = 0;
		key = key_wait();
		switch (key) {
		case KHOME:  return SCR_HOME;
		case KPOWER: return SCR_POWER;
		case KNONE:  return SCR_USB;
		case KUP:    if (sel > 0) sel--; break;
		case KDOWN:  if (sel < n_list - 1) sel++; break;
		case KNEXT: case KRIGHT: if ((sel / per + 1) * per < n_list) sel = (sel / per + 1) * per, full = 1; break;
		case KPREV: case KLEFT:  if (sel / per > 0) sel = (sel / per - 1) * per, full = 1; break;
		case KBACK: {
			char *slash;
			if (!dir[0])
				return SCR_HOME;
			snprintf(keep, sizeof keep, "%s", dir);   /* come back onto the folder we left */
			if ((slash = strrchr(dir, '/')))
				*slash = 0;
			else
				dir[0] = 0;
			full = 1;
			break;
		}
		case KOK:
		case KMENU: {
			int r = 1;
			if (!n_list)
				break;
			if (list[sel].is_dir && key == KOK) {
				snprintf(dir, sizeof dir, "%s", list[sel].name);
				sel = 0;
				full = 1;
				break;
			}
			if (list[sel].is_dir || list[sel].is_file) {   /* not a book: its own options */
				int k, gone;
				if (key == KOK) {
					k = file_info(&list[sel]);
					gone = 0;
				} else
					gone = file_options(&list[sel], &k);
				if (k == KPOWER)
					return SCR_POWER;
				if (k == KNONE && usb_online())
					return SCR_USB;
				if (gone) {
					list_key[0] = 0;           /* list the folder again */
					if (list[sel].is_dir)
						browse_rescan();       /* books may have gone with it */
				}
				full = 1;
				break;
			}
			snprintf(keep, sizeof keep, "%s", list[sel].name);
			if (key == KMENU && (r = book_options(&list[sel])) >= 10)
				return r - 10;
			if (r == 1 && (r = open_book(keep)) >= 0)
				return r;
			full = 1;
			break;
		}
		}
	}
}

/* ---- Settings ------------------------------------------------------------------- */

enum { S_LANG, S_VIEW, S_THEME, S_FONT, S_FACE, S_ALIGN, S_STYLE, S_MARGIN, S_SPACING, S_REFRESH, S_STATUS,
       S_TIME, S_LR, S_NIGHT, S_SAVER, S_DEEP, S_BATTERY, S_NETTIME, S_COUNT };

static const char *s_titles[S_COUNT] = {
	"Language", "Library view", "Theme", "Font size", "Typeface", "Alignment", "Book's own style", "Margins",
	"Line spacing", "Full refresh", "Status bar", "Time left", "5-way left/right", "Night mode",
	"Sleep screen", "Deep sleep", "Battery", "Time from the network",
};
static const char *view_names[VIEWS] = { "List", "Covers" };
static const char *theme_names[THEMES] = { "Classic", "Tactical", "Codex" };
static const char *face_names[FACES] = { "Book's own", "Serif", "Sans serif" };
static const char *align_names[ALIGNS] = { "Book's own", "Justified", "Left" };
static const char *margin_names[SET_MARGINS] = { "Narrow", "Standard", "Broad" };
static const char *spacing_names[SET_SPACINGS] = { "Original", "Wide", "Extra wide" };
static const char *saver_names[SAVER_MODES] = { "Book cover while reading", "Own picture", "Lectio logo",
                                                "Kindle pictures" };
static const char *lr_names[LR_MODES] = { "Chapter", "Page" };
static const char *onoff[2] = { "off", "on" };
/* What each setting does, under the tactical Settings. */
static const char *s_help[S_COUNT] = {
	"The language of menus and messages. Books keep their own.",
	"The Library as a list of titles or as a grid of covers.",
	"How the screens around the books look. The pages of the books do not change.",
	"The size of the text in books that reflow (not in PDFs).",
	"The book's own fonts, or one with or without serifs for every book.",
	"Lines as the book sets them, justified, or flush left.",
	"The book's own styles (CSS). Off: every book looks alike.",
	"The white space around the text.",
	"The space between the lines.",
	"How often the whole screen flashes, to clear what earlier pages left.",
	"The line under the page: chapter, page, how far.",
	"An estimate of the minutes left, in the line under the page.",
	"What left and right on the 5-way do while reading: a chapter or a page.",
	"White text on black.",
	"What the screen shows while the Kindle sleeps.",
	"Sleep with the CPU off: the battery lasts longer, and only the power key wakes it.",
	"The charge, and what the battery is doing now. OK shows the details.",
	"At start, with the network saved for Wi-Fi transfer, Lectio connects for a few seconds to set the clock, at most once a week.",
};

/* 0: OK switches it; 1: OK opens a list; 2: OK shows a box. */
static int s_kind(int item)
{
	switch (item) {
	case S_STYLE: case S_STATUS: case S_TIME: case S_NIGHT: case S_DEEP: case S_NETTIME: return 0;
	case S_BATTERY: return 2;
	default: return 1;
	}
}

static char s_values[S_COUNT][48];

static int lang_is_it(void)
{
	char code[8] = "";
	FILE *f = fopen(LANG_FILE, "r");

	if (f) {
		if (fscanf(f, "%7s", code) != 1)
			code[0] = 0;
		fclose(f);
	}
	return !strcmp(code, "it");
}


static void s_fill(void)
{
	int pct, mah, ma;

	snprintf(s_values[S_LANG], 48, "%s", lang_is_it() ? "Italiano" : "English");
	snprintf(s_values[S_VIEW], 48, "%s", tr(view_names[set.view]));
	snprintf(s_values[S_THEME], 48, "%s", tr(theme_names[set.theme]));
	snprintf(s_values[S_FONT], 48, "%d px", set_font_px[set.font]);
	snprintf(s_values[S_FACE], 48, "%s", tr(face_names[set.face]));
	snprintf(s_values[S_ALIGN], 48, "%s", tr(align_names[set.align]));
	snprintf(s_values[S_STYLE], 48, "%s", tr(onoff[set.book_style]));
	snprintf(s_values[S_MARGIN], 48, "%s", tr(margin_names[set.margin]));
	snprintf(s_values[S_SPACING], 48, "%s", tr(spacing_names[set.spacing]));
	snprintf(s_values[S_REFRESH], 48, tr(set_refresh_pages[set.refresh] == 1 ? "Every page" : "Every %d pages"),
	         set_refresh_pages[set.refresh]);
	snprintf(s_values[S_STATUS], 48, "%s", tr(onoff[set.status_bar]));
	snprintf(s_values[S_TIME], 48, "%s", tr(onoff[set.time_left]));
	snprintf(s_values[S_LR], 48, "%s", tr(lr_names[set.lr_keys]));
	snprintf(s_values[S_NIGHT], 48, "%s", tr(onoff[set.night]));
	snprintf(s_values[S_SAVER], 48, "%s", tr(saver_names[set.saver]));
	snprintf(s_values[S_DEEP], 48, "%s", tr(onoff[set.deep_sleep == SLEEP_MEM]));
	snprintf(s_values[S_NETTIME], 48, "%s", tr(onoff[set.net_time]));
	if (!battery_read(&pct, &mah, &ma))
		snprintf(s_values[S_BATTERY], 48, "%d%%", pct);
	else
		snprintf(s_values[S_BATTERY], 48, "-");
}

/* Tactical theme: the settings in four tabs, as indexes into s_titles. */
static const struct s_tab { const char *name; int n; int items[8]; } s_tabs[] = {
	{ "Text",    6, { S_FONT, S_FACE, S_ALIGN, S_STYLE, S_MARGIN, S_SPACING } },
	{ "Reader",  5, { S_STATUS, S_TIME, S_LR, S_NIGHT, S_REFRESH } },
	{ "Display", 4, { S_LANG, S_THEME, S_VIEW, S_SAVER } },
	{ "System",  3, { S_DEEP, S_NETTIME, S_BATTERY } },
};
#define S_TABS (int)(sizeof s_tabs / sizeof *s_tabs)

/* One line each: the name on the left, its value on the right, hairlines
 * between them; the chosen one is a black bar with cut corners. */
#define S_LINE_H 50

static void setting_lines(const struct s_tab *t, int sel)
{
	int i, x = UI_SIDE - 8, w = SCREEN_W - 2 * (UI_SIDE - 8), y = LIST_TOP(1) + 2, h = S_LINE_H - 6;

	if (CODEX) {                               /* index lines: ribbon, dots, the value in italic */
		y += 4;
		for (i = 0; i < t->n; i++, y += S_LINE_H + 4) {
			const char *v = s_values[t->items[i]], *ti = s_titles[t->items[i]];
			int base = y + h / 2 + UI_ROW_PX / 3, px = UI_ROW_PX + 3, tx = x + 30, tw;
			int vw = gfx_text_w_italic(v, UI_ROW_PX);
			if (vw > w / 2)
				vw = w / 2;
			if (i == sel) {
				gfx_ribbon(x + 8, y + 2, h - 4, 0);
				gfx_text_fit_italic(tx, base, px, 0, ti, w - 60 - vw);
			} else
				gfx_text_fit(tx, base, px, 0, ti, w - 60 - vw);
			tw = codex_wider(ti, px, px);
			if (tx + tw < x + w - vw - 24)
				gfx_leader(tx + tw + 2, x + w - 10 - vw - 4, base, 0);
			gfx_text_fit_italic(x + w - 10 - vw, base, UI_ROW_PX, 0, v, vw);
		}
		return;
	}
	if (gfx_theme == LOOK_CLASSIC) {           /* a pill per line, the value in a pill on the right */
		x = UI_SIDE - 6, w = SCREEN_W - 2 * x;
		for (i = 0; i < t->n; i++, y += S_LINE_H + 4) {
			int fg = i == sel ? 255 : 0, pw;
			if (i == sel)
				gfx_shape(x, y, w, S_LINE_H, S_LINE_H / 2, 0);
			pw = gfx_pill_label(x + w - 10, y + S_LINE_H / 2, s_values[t->items[i]], i == sel);
			gfx_text_fit_bold(x + 22, y + S_LINE_H / 2 + UI_ROW_PX / 3, UI_ROW_PX, fg,
			                  s_titles[t->items[i]], w - 44 - pw);
		}
		return;
	}
	for (i = 0; i < t->n; i++, y += S_LINE_H) {
		const char *v = s_values[t->items[i]];
		int fg = i == sel ? 255 : 0, vw = gfx_text_w_as_is(v, UI_SMALL_PX + 2, 0), it = t->items[i];
		int menu = i == sel && s_kind(it) == 1;   /* a list to choose from: an arrow */
		if (vw > w / 2)
			vw = w / 2;
		if (i == sel)
			gfx_cut(x, y, w, h, 8, 8, 0);
		else if (i + 1 < t->n && i + 1 != sel)
			gfx_fill(x + 10, y + h + 2, w - 20, 1, 0);
		gfx_text_fit(x + 16, y + h / 2 + UI_ROW_PX / 3, UI_ROW_PX, fg, s_titles[it], w - 48 - vw - 40);
		if (i == sel) {                        /* the value in a white box: OK changes it */
			int bw = vw + 24 + (menu ? 20 : 0), bx = x + w - 8 - bw;
			gfx_cut(bx, y + 7, bw, h - 14, 5, 5, 255);
			gfx_text_fit_as_is(bx + 12, y + h / 2 + (UI_SMALL_PX + 2) / 3, UI_SMALL_PX + 2, 0, v, vw, 0);
			if (menu)
				gfx_arrow(bx + bw - 18, y + h / 2 - 3, 1, 0);
		} else
			gfx_text_fit_as_is(x + w - 16 - vw, y + h / 2 + (UI_SMALL_PX + 2) / 3, UI_SMALL_PX + 2, fg, v, vw, 0);
	}
	if (sel >= 0 && sel < t->n) {               /* what the chosen setting does */
		int py = LIST_TOP(1) + 2 + 6 * S_LINE_H + 24, ph = 170, px = 18, n, k, ax = x + 8, aw = w - 16;
		char lines[4][96];
		gfx_brackets(ax, py, aw, ph, 20, 3, 0);
		gfx_plate(ax + 18, py + 16, UI_SMALL_PX - 3, "Info", 2);
		gfx_caps(ax + 18 + gfx_caps_w("Info", UI_SMALL_PX - 3, 2) + 36, py + 16 + (UI_SMALL_PX + 11) / 2 + 4,
		         UI_SMALL_PX - 1, 0, s_titles[t->items[sel]], aw - 140, 2);
		n = wrap_text(tr(s_help[t->items[sel]]), px, aw - 40, lines, 4, 0);
		for (k = 0; k < n; k++)
			gfx_text_fit_as_is(ax + 20, py + 74 + k * (px + 8), px, 0, lines[k], aw - 40, 0);
	}
}


/* The tabs. Classic: as in the Library, the open one a black pill.
 * Tactical: square, the open one a black plate, a rule under all of them. */
static void settings_tabs(int cur)
{
	int i, gap = 6, w = (SCREEN_W - 2 * UI_SIDE - (S_TABS - 1) * gap) / S_TABS, y = UI_HEADER_H + 2,
	    h = UI_TAB_H - 10, px = UI_SMALL_PX + 2;

	if (CODEX) {
		const char *names[S_TABS];
		for (i = 0; i < S_TABS; i++)
			names[i] = s_tabs[i].name;
		codex_tabs(names, S_TABS, cur, 0, 0);
		return;
	}
	if (!TACTICAL) {
		y = UI_HEADER_H, h = UI_TAB_H - 8;
		for (i = 0; i < S_TABS; i++) {
			int x = UI_SIDE + i * (w + gap), tw = gfx_text_w_bold(s_tabs[i].name, px);
			if (i == cur)
				gfx_round(x, y, w, h, h / 2, 0);
			gfx_text_fit_bold(x + (w - (tw < w - 12 ? tw : w - 12)) / 2, y + h / 2 + px / 3, px,
			                  i == cur ? 255 : 0, s_tabs[i].name, w - 12);
		}
		return;
	}
	px = UI_SMALL_PX - 1;                      /* spaced capitals, as the header */
	for (i = 0; i < S_TABS; i++) {
		int x = UI_SIDE + i * (w + gap), tw = gfx_caps_w(s_tabs[i].name, px, 2);
		if (i == cur)
			gfx_cut(x, y, w, h, 6, 6, 0);
		else                                   /* the others framed, lighter */
			gfx_cut(x, y + h - 3, w, 1, 0, 0, 0);
		gfx_caps(x + (w - (tw < w - 12 ? tw : w - 12)) / 2, y + h / 2 + px / 3 + 1, px,
		         i == cur ? 255 : 0, s_tabs[i].name, w - 12, 2);
	}
	gfx_fill(UI_SIDE, y + h + 3, SCREEN_W - 2 * UI_SIDE, 2, 0);
}

/* Choose one of n names for *v; 1 if it changed. */
static int choose(const char *title, const char **names, int n, int *v, int *key)
{
	int r = menu_run(title, names, n, *v, key);

	if (r < 0 || r == *v)
		return 0;
	*v = r;
	return 1;
}

int settings_run(void)
{
	int sel = 0, key, full = 1, changed, i, tab = 0, tsel = 0, n;

	list_key[0] = 0;                           /* the language may change the group names */
	for (;;) {
		s_fill();
		gfx_fill(0, 0, SCREEN_W, SCREEN_H, 255);
		gfx_header("Settings");
		n = s_tabs[tab].n;                     /* one tab at a time */
		tsel = tsel < n ? tsel : n - 1;
		sel = s_tabs[tab].items[tsel];
		settings_tabs(tab);
		setting_lines(&s_tabs[tab], tsel);     /* one line each, in every theme */
		gfx_hints("Home", "Change", NULL, "Home");
		disp_update_gray(full);            /* only what changed, with no 1-bit ghosts */
		full = 0;
		key = key_wait();
		switch (key) {                         /* up/down in the tab, left/right between tabs */
		case KUP:   tsel = (tsel + n - 1) % n; continue;
		case KDOWN: tsel = (tsel + 1) % n; continue;
		case KPREV: case KLEFT:  tab = (tab + S_TABS - 1) % S_TABS, tsel = 0; continue;
		case KNEXT: case KRIGHT: tab = (tab + 1) % S_TABS, tsel = 0; continue;
		}
		switch (key) {
		case KHOME: case KBACK: return SCR_HOME;
		case KPOWER: return SCR_POWER;
		case KNONE:  return SCR_USB;
		case KOK:
			changed = 0;
			switch (sel) {
			case S_LANG: {
				static const char *langs[] = { "English", "Italiano" };
				int v = lang_is_it();
				if (choose(s_titles[sel], langs, 2, &v, &key)) {
					if (v)
						file_put(LANG_FILE, "it\n");
					else
						remove(LANG_FILE);
					lang_init();
				}
				break;
			}
			case S_VIEW:    changed = choose(s_titles[sel], view_names, VIEWS, &set.view, &key); break;
			case S_THEME:
				if ((changed = choose(s_titles[sel], theme_names, THEMES, &set.theme, &key))) {
					gfx_theme = set.theme;
					tab = 2, tsel = 1;     /* stay on Theme, in Display */
				}
				break;
			case S_FACE:    changed = choose(s_titles[sel], face_names, FACES, &set.face, &key); break;
			case S_ALIGN:   changed = choose(s_titles[sel], align_names, ALIGNS, &set.align, &key); break;
			case S_MARGIN:  changed = choose(s_titles[sel], margin_names, SET_MARGINS, &set.margin, &key); break;
			case S_SPACING: changed = choose(s_titles[sel], spacing_names, SET_SPACINGS, &set.spacing, &key); break;
			case S_SAVER:   changed = choose(s_titles[sel], saver_names, SAVER_MODES, &set.saver, &key); break;
			case S_LR:      changed = choose(s_titles[sel], lr_names, LR_MODES, &set.lr_keys, &key); break;
			case S_STYLE:   set.book_style = !set.book_style, changed = 1; break;
			case S_STATUS:  set.status_bar = !set.status_bar, changed = 1; break;
			case S_TIME:    set.time_left = !set.time_left, changed = 1; break;
			case S_NIGHT:   set.night = !set.night, changed = 1; break;
			case S_DEEP:    set.deep_sleep = set.deep_sleep == SLEEP_MEM ? SLEEP_OFF : SLEEP_MEM, changed = 1; break;
			case S_NETTIME:
				set.net_time = !set.net_time, changed = 1;
				if (set.net_time)          /* at once, if it is due */
					net_time_start();
				else
					net_time_stop();
				break;
			case S_FONT: {
				char lines[SET_FONTS][16];
				const char *names[SET_FONTS];
				for (i = 0; i < SET_FONTS; i++)
					snprintf(lines[i], sizeof lines[i], "%d px", set_font_px[i]), names[i] = lines[i];
				changed = choose(s_titles[sel], names, SET_FONTS, &set.font, &key);
				break;
			}
			case S_REFRESH: {
				char lines[SET_REFRESHES][32];
				const char *names[SET_REFRESHES];
				for (i = 0; i < SET_REFRESHES; i++) {
					snprintf(lines[i], sizeof lines[i], tr(set_refresh_pages[i] == 1 ? "Every page" :
					         "Every %d pages"), set_refresh_pages[i]);
					names[i] = lines[i];
				}
				changed = choose(s_titles[sel], names, SET_REFRESHES, &set.refresh, &key);
				break;
			}
			case S_BATTERY:
				key = battery_box();
				break;
			}
			if (changed)
				settings_save();
			if (key == KPOWER)
				return SCR_POWER;
			if (key == KNONE && usb_online())
				return SCR_USB;
			full = 1;
			break;
		}
	}
}
