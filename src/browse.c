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
static uint8_t tile_px[(SCREEN_W - 2 * UI_SIDE - 24) * (UI_HOME_TILE_H - 24)];
static char tile_name[256];

static void home_tile(const struct book *b, int x, int y, int w, int h)
{
	int iw = w - 24, ih = h - 24, r;

	gfx_round(x, y, w, h, UI_TILE_R, UI_TILE_GRAY);
	if (!b) {
		const char *s = "No book started yet";
		gfx_text_bold(x + (w - gfx_text_w_bold(s, UI_ROW_PX)) / 2, y + h / 2, UI_ROW_PX, 0, s);
		return;
	}
	if (strcmp(tile_name, b->name)) {          /* render once, then keep the pixels */
		gfx_fill(x + 12, y + 12, iw, ih, UI_TILE_GRAY);
		lib_cover(b->name, x + 12, y + 12, iw, ih);
		for (r = 0; r < ih; r++)
			memcpy(tile_px + r * iw, screen + (y + 12 + r) * SCREEN_W + x + 12, iw);
		snprintf(tile_name, sizeof tile_name, "%s", b->name);
	} else
		gfx_blit(tile_px, iw, ih, iw, x + 12, y + 12);
}

int home_run(void)
{
	enum { H_CONTINUE, H_LIBRARY, H_FOLDERS, H_WIFI, H_GAMES, H_SETTINGS };
	static const char *labels[] = { "Continue reading", "Library", "Folders", "Wi-Fi transfer", "Games",
	                                "Settings" };
	const struct book *cur;
	int items[6], n, sel = 0, key, full = 1, i, my;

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
		gfx_header(cur ? cur->title : "Lectio");
		home_tile(cur, UI_SIDE, UI_HEADER_H, SCREEN_W - 2 * UI_SIDE, UI_HOME_TILE_H);
		my = UI_HEADER_H + UI_HOME_TILE_H + 14;
		if (cur) {                             /* author and progress under the tile */
			char note[24];
			int pct = cur->finished ? 100 : cur->percent > 0 ? cur->percent : 0;
			progress_note(cur, note, sizeof note);
			gfx_text_fit(UI_SIDE + 4, my + UI_SMALL_PX, UI_SMALL_PX, 0, cur->author,
			             SCREEN_W - 2 * UI_SIDE - 90);
			gfx_text_bold(SCREEN_W - UI_SIDE - gfx_text_w_bold(note, UI_SMALL_PX), my + UI_SMALL_PX,
			              UI_SMALL_PX, 0, note);
			gfx_round_box(UI_SIDE, my + UI_SMALL_PX + 8, SCREEN_W - 2 * UI_SIDE, 14, 7, 2, 0, 255);
			if (pct > 0)
				gfx_round(UI_SIDE, my + UI_SMALL_PX + 8,
				          14 + (SCREEN_W - 2 * UI_SIDE - 14) * pct / 100, 14, 7, 0);
		}
		my += 50;
		for (i = 0; i < n; i++) {              /* the menu: the choice is a black pill */
			const char *s = labels[items[i]];
			int y = my + i * (UI_PILL_H + 6), tw = gfx_text_w_bold(s, UI_ROW_PX + 2);
			if (i == sel)
				gfx_round(UI_SIDE, y, tw + 40, UI_PILL_H, UI_PILL_H / 2, 0);
			gfx_text_bold(UI_SIDE + 20, y + UI_PILL_H / 2 + (UI_ROW_PX + 2) / 3, UI_ROW_PX + 2,
			              i == sel ? 255 : 0, s);
		}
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

static void draw_tabs(int tab, int reverse, int focused)
{
	static const char *names[] = { "Recent", "Title", "Author" };
	int i, w = (SCREEN_W - 2 * UI_SIDE - 2 * 10) / 3, y = UI_HEADER_H, h = UI_TAB_H - 8;

	for (i = 0; i < 3; i++) {
		int x = UI_SIDE + i * (w + 10), tw = gfx_text_w_bold(names[i], UI_SMALL_PX + 2), fg = 0;
		if (i == tab && focused) {
			gfx_round(x, y, w, h, h / 2, 0);
			fg = 255;
		} else if (i == tab)
			gfx_round_box(x, y, w, h, h / 2, 2, 0, 255);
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

enum { S_LANG, S_VIEW, S_FONT, S_FACE, S_ALIGN, S_STYLE, S_MARGIN, S_SPACING, S_REFRESH, S_STATUS,
       S_TIME, S_LR, S_NIGHT, S_SAVER, S_DEEP, S_BATTERY, S_COUNT };

static const char *s_titles[S_COUNT] = {
	"Language", "Library view", "Font size", "Typeface", "Alignment", "Book's own style", "Margins",
	"Line spacing", "Full refresh", "Status bar", "Time left", "5-way left/right", "Night mode",
	"Sleep screen", "Deep sleep", "Battery",
};
static const char *view_names[VIEWS] = { "List", "Covers" };
static const char *face_names[FACES] = { "Book's own", "Serif", "Sans serif" };
static const char *align_names[ALIGNS] = { "Book's own", "Justified", "Left" };
static const char *margin_names[SET_MARGINS] = { "Narrow", "Standard", "Broad" };
static const char *spacing_names[SET_SPACINGS] = { "Original", "Wide", "Extra wide" };
static const char *saver_names[SAVER_MODES] = { "Book cover while reading", "Own picture", "Lectio logo",
                                                "Kindle pictures" };
static const char *lr_names[LR_MODES] = { "Chapter", "Page" };
static const char *onoff[2] = { "off", "on" };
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

static const char *s_title(int i) { return s_titles[i]; }
static const char *s_value(int i) { return s_values[i]; }

static void s_fill(void)
{
	int pct, mah, ma;

	snprintf(s_values[S_LANG], 48, "%s", lang_is_it() ? "Italiano" : "English");
	snprintf(s_values[S_VIEW], 48, "%s", tr(view_names[set.view]));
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
	if (!battery_read(&pct, &mah, &ma))
		snprintf(s_values[S_BATTERY], 48, "%d%%", pct);
	else
		snprintf(s_values[S_BATTERY], 48, "-");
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
	int sel = 0, key, full = 1, per = rows_per_page(0), changed, i;

	list_key[0] = 0;                           /* the language may change the group names */
	for (;;) {
		s_fill();
		gfx_fill(0, 0, SCREEN_W, SCREEN_H, 255);
		gfx_header("Settings");
		draw_rows(0, S_COUNT, sel, s_title, s_value, NULL);
		gfx_hints("Home", "Change", NULL, "Home");
		disp_update(full);                 /* only what changed, unless full */
		full = 0;
		key = key_wait();
		switch (key) {
		case KHOME: case KBACK: return SCR_HOME;
		case KPOWER: return SCR_POWER;
		case KNONE:  return SCR_USB;
		case KUP:    sel = (sel + S_COUNT - 1) % S_COUNT; break;
		case KDOWN:  sel = (sel + 1) % S_COUNT; break;
		case KNEXT: case KRIGHT: sel = sel + per < S_COUNT ? sel + per : S_COUNT - 1; break;
		case KPREV: case KLEFT:  sel = sel > per ? sel - per : 0; break;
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
