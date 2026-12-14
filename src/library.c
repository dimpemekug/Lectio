/* "All books": find every book on the USB drive, cache one cover per book
 * (with its title and author), sort, draw the grid. Book names are paths
 * relative to USERSTORE_MNT. MuPDF opens all the formats listed here. */
#include <dirent.h>
#include <glob.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <strings.h>
#include <sys/stat.h>
#include "lectio.h"

#define PER_PAGE (GRID_COLS * GRID_ROWS)
#define CELL_W ((SCREEN_W - 2 * GRID_MARGIN - (GRID_COLS - 1) * GRID_GAP) / GRID_COLS)
#define GRID_TOP (UI_HEADER_H + UI_TAB_H + 8)
#define CELL_H ((SCREEN_H - GRID_TOP - FOOTER_H - UI_HINTS_H - (GRID_ROWS - 1) * GRID_GAP) / GRID_ROWS)

/* Cache name changes when the file changes, so stale covers are never shown. */
static void cover_path(const char *name, char *out, size_t n)
{
	char full[512];
	struct stat st = {0};

	snprintf(full, sizeof full, "%s/%s", USERSTORE_MNT, name);
	stat(full, &st);
	lib_cover_name(name, (long)st.st_size, (long)st.st_mtime, CELL_W, CELL_H, out, n);
}

/* An EPUB's declared cover as a grey pixmap fitted in w x h, or NULL. Many
 * EPUBs keep it out of the reading order, so their first page is a title page. */
static fz_pixmap *epub_cover(const char *path, int w, int h)
{
	fz_archive *arch = NULL;
	fz_buffer *buf = NULL;
	fz_image *img = NULL;
	fz_device *dev = NULL;
	fz_pixmap *out = NULL;
	const char *e = strrchr(path, '.');

	if (!e || strcasecmp(e, ".epub"))
		return NULL;
	fz_var(arch);
	fz_var(buf);
	fz_var(img);
	fz_var(dev);
	fz_var(out);
	fz_try(ctx) {
		char opf_path[256], href[256], full[512];
		const char *slash, *root;
		float s;
		int sw, sh;

		arch = fz_open_archive(ctx, path);
		buf = fz_read_archive_entry(ctx, arch, "META-INF/container.xml");
		for (root = fz_string_from_buffer(ctx, buf); (root = strstr(root, "<rootfile")); root++)
			if (lib_tag_attr(root, "full-path", opf_path, sizeof opf_path))
				break;                         /* skip <rootfiles> */
		if (!root)
			fz_throw(ctx, FZ_ERROR_GENERIC, "no OPF");
		fz_drop_buffer(ctx, buf);
		buf = NULL;
		buf = fz_read_archive_entry(ctx, arch, opf_path);
		if (!lib_opf_cover(fz_string_from_buffer(ctx, buf), href, sizeof href))
			fz_throw(ctx, FZ_ERROR_GENERIC, "no cover declared");
		lib_url_decode(href);
		slash = strrchr(opf_path, '/');            /* href is relative to the OPF */
		snprintf(full, sizeof full, "%.*s%s", slash ? (int)(slash - opf_path + 1) : 0, opf_path, href);
		fz_drop_buffer(ctx, buf);
		buf = NULL;
		buf = fz_read_archive_entry(ctx, arch, full);
		img = fz_new_image_from_buffer(ctx, buf);
		s = fz_min((float)w / img->w, (float)h / img->h);
		sw = (int)(img->w * s), sh = (int)(img->h * s);
		out = fz_new_pixmap(ctx, fz_device_gray(ctx), sw, sh, NULL, 0);
		fz_clear_pixmap_with_value(ctx, out, 255);
		dev = fz_new_draw_device(ctx, fz_identity, out);  /* scales and turns colour to grey */
		fz_fill_image(ctx, dev, img, fz_make_matrix(sw, 0, 0, sh, 0, 0), 1, fz_default_color_params);
		fz_close_device(ctx, dev);
	}
	fz_always(ctx) {
		fz_drop_device(ctx, dev);
		fz_drop_image(ctx, img);
		fz_drop_buffer(ctx, buf);
		fz_drop_archive(ctx, arch);
	}
	fz_catch(ctx) {
		fz_drop_pixmap(ctx, out);
		out = NULL;
	}
	return out;
}

/* Read a cached cover. px == NULL reads only the title and author.
 * Covers cached before authors were stored (no tab) count as missing. */
static int cover_read(const char *name, char *title, size_t tn, char *author, size_t an,
                      int *w, int *h, uint8_t **px)
{
	char path[512], line[320], *tab;
	FILE *f;
	int ok = 0;

	cover_path(name, path, sizeof path);
	if (!(f = fopen(path, "rb")))
		return 0;
	if (fgets(line, sizeof line, f) && !strncmp(line, "P5", 2) &&
	    fgets(line, sizeof line, f) && line[0] == '#' &&
	    fscanf(f, "%d %d 255", w, h) == 2 && fgetc(f) != EOF) {
		line[strcspn(line, "\n")] = 0;
		if (!(tab = strchr(line, '\t'))) {
			fclose(f);
			return 0;
		}
		*tab = 0;
		snprintf(title, tn, "%s", line + 2);
		snprintf(author, an, "%s", tab + 1);
		ok = 1;
		if (px) {
			*px = malloc((size_t)*w * *h);
			ok = *px && fread(*px, 1, (size_t)*w * *h, f) == (size_t)*w * *h;
			if (!ok)
				free(*px);
		}
	}
	fclose(f);
	return ok;
}

/* Render the first page of the book into the cache, with its title. */
static void cover_make(const char *name)
{
	char full[512], path[512], title[160] = "", author[96] = "";
	fz_document *doc = NULL;
	fz_page *page = NULL;
	fz_pixmap *pm = NULL;
	FILE *f = NULL;

	snprintf(full, sizeof full, "%s/%s", USERSTORE_MNT, name);
	cover_path(name, path, sizeof path);
	fz_var(doc);
	fz_var(page);
	fz_var(pm);
	fz_try(ctx) {
		fz_rect r;
		float s;
		int y;

		doc = fz_open_document(ctx, full);
		if (fz_is_document_reflowable(ctx, doc))
			fz_layout_document(ctx, doc, SCREEN_W, SCREEN_H, READER_EM);
		if (fz_lookup_metadata(ctx, doc, FZ_META_INFO_TITLE, title, sizeof title) <= 0)
			title[0] = 0;
		if (fz_lookup_metadata(ctx, doc, FZ_META_INFO_AUTHOR, author, sizeof author) <= 0)
			author[0] = 0;
		if (!(pm = epub_cover(full, CELL_W, CELL_H))) {   /* else the first page */
			page = fz_load_page(ctx, doc, 0);
			r = fz_bound_page(ctx, page);
			s = fz_min(CELL_W / (r.x1 - r.x0), CELL_H / (r.y1 - r.y0));
			pm = fz_new_pixmap_from_page(ctx, page, fz_scale(s, s), fz_device_gray(ctx), 0);
		}
		if (!title[0]) {                       /* fall back to the file name */
			char *dot;
			const char *base = strrchr(name, '/');
			snprintf(title, sizeof title, "%s", base ? base + 1 : name);
			if ((dot = strrchr(title, '.')))
				*dot = 0;
		}
		title[strcspn(title, "\r\n\t")] = 0;
		author[strcspn(author, "\r\n\t")] = 0;
		if ((f = fopen(path, "wb"))) {
			fprintf(f, "P5\n# %s\t%s\n%d %d 255\n", title, author, pm->w, pm->h);
			for (y = 0; y < pm->h; y++)
				fwrite(pm->samples + y * pm->stride, 1, pm->w, f);
			fclose(f);
		}
	}
	fz_always(ctx) {
		fz_drop_pixmap(ctx, pm);
		fz_drop_page(ctx, page);
		fz_drop_document(ctx, doc);
	}
	fz_catch(ctx)
		logmsg("cover failed for %s: %s", name, fz_caught_message(ctx));
}

static int pending[MAX_BOOKS];                 /* books whose cover is still to make */

/* "Preparing covers" with a bar. The first call draws the screen; later
 * ones only refresh the white part under the tile, quickly. */
static void covers_progress(int done, int total, const char *file)
{
	char count[48];
	const char *lines[2] = { count, file };
	int y, top = UI_HEADER_H + UI_STATUS_TILE_H + 4;

	snprintf(count, sizeof count, tr("%d of %d"), done, total);
	y = gfx_status("Library", ICON_BOOKS, "Preparing covers", lines, 2);
	gfx_progress(UI_SIDE, y, SCREEN_W - 2 * UI_SIDE, done * 100 / (total ? total : 1));
	gfx_hints("Later", NULL, NULL, NULL);      /* Back stops; the next scan goes on */
	if (!done)
		disp_flush(1);
	else
		disp_area(0, top, SCREEN_W, y + 20 - top);
}

/* 1 if Back was pressed since the last look (other keys are dropped). Raw
 * input, so the screensaver does not start in the middle of the covers. */
static int back_pressed(void)
{
	int c;

	while ((c = input_raw(0)) >= 0)
		if (key_from_code(c) == KBACK)
			return 1;
	return 0;
}

/* Add the books under dir (relative to USERSTORE_MNT, "" = the root). */
/* The last scan (LIBRARY_INDEX), read by lib_scan(): files whose name and
 * time match keep their title and author without opening their cover. */
static struct book known[MAX_BOOKS];
static int n_known;

static void scan_dir(const char *dir, int depth, struct book *b, int max, int *n, int *told)
{
	char path[512], rel[256];
	DIR *d;
	struct dirent *e;
	struct stat st;
	int w, h;

	snprintf(path, sizeof path, "%s/%s", USERSTORE_MNT, dir);
	if (!(d = opendir(path)))
		return;
	while ((e = readdir(d)) && *n < max) {
		if (e->d_name[0] == '.')
			continue;                          /* hidden, .lectio */
		if (snprintf(rel, sizeof rel, "%s%s%s", dir, *dir ? "/" : "", e->d_name) >= (int)sizeof rel)
			continue;
		snprintf(path, sizeof path, "%s/%s", USERSTORE_MNT, rel);
		if (stat(path, &st))
			continue;
		if (S_ISDIR(st.st_mode)) {
			if (depth < SCAN_DEPTH && !(depth == 0 && lib_skip_dir(e->d_name)))
				scan_dir(rel, depth + 1, b, max, n, told);
			continue;
		}
		if (!lib_is_book_file(e->d_name))
			continue;
		struct book *k = &b[(*n)++];
		memset(k, 0, sizeof *k);
		strcpy(k->name, rel);
		k->mtime = (long)st.st_mtime;
		k->recent = k->percent = -1;
		if ((w = lib_known(known, n_known, k->name, k->mtime, *n - 1)) >= 0 && !known[w].no_cover) {
			memcpy(k->title, known[w].title, sizeof k->title);   /* the cover is made when drawn, if gone */
			memcpy(k->author, known[w].author, sizeof k->author);
		} else if (!cover_read(k->name, k->title, sizeof k->title, k->author, sizeof k->author, &w, &h, NULL)) {
			snprintf(k->title, sizeof k->title, "%s", e->d_name);
			k->no_cover = 1;
			pending[(*told)++] = *n - 1;           /* made below, with a progress bar */
		}
	}
	closedir(d);
}

/* Reading order and progress from POS_FILE (one line per book, the most
 * recently read last). */
void lib_progress(struct book *b, int n)
{
	char *pos = file_read(POS_FILE), *fin = file_read(FINISHED_FILE);

	lib_apply_progress(b, n, pos, fin);
	free(pos);
	free(fin);
}

int lib_scan(struct book *b, int max)
{
	int n = 0, todo = 0, i, w, h;
	char *index = file_read(LIBRARY_INDEX);

	n_known = index ? lib_index_parse(index, known, MAX_BOOKS) : 0;
	free(index);
	scan_dir("", 0, b, max, &n, &todo);
	for (i = 0; i < todo; i++) {
		struct book *k = &b[pending[i]];
		const char *base = strrchr(k->name, '/');
		if (i && back_pressed()) {             /* later: these books keep their file name for now */
			logmsg("covers: %d of %d made, the rest later", i, todo);
			break;
		}
		covers_progress(i, todo, base ? base + 1 : k->name);
		TIMED("cover_make", cover_make(k->name));
		if (cover_read(k->name, k->title, sizeof k->title, k->author, sizeof k->author, &w, &h, NULL))
			k->no_cover = 0;
	}
	if (todo && i == todo)
		covers_progress(todo, todo, "");
	lib_progress(b, n);
	return n;
}

const char *lib_last_read(void)
{
	static char names[MAX_BOOKS][256];
	int m = rec_books(POS_FILE, names, MAX_BOOKS);

	return m ? names[m - 1] : NULL;
}

/* Title in the black band: one line, or two split at a space. */
static void band_title(int x, int y, int w, const char *t)
{
	char l1[160];
	int maxw = w - 2 * BAND_PAD, cut = 0, i;

	if (gfx_text_w(t, BAND_PX) <= maxw) {
		gfx_text(x + BAND_PAD, y + (BAND_H + BAND_PX * 2 / 3) / 2, BAND_PX, 255, t);
		return;
	}
	for (i = 0; t[i] && i < (int)sizeof l1; i++) {
		if (t[i] != ' ')
			continue;
		memcpy(l1, t, i);
		l1[i] = 0;
		if (gfx_text_w(l1, BAND_PX) > maxw)
			break;
		cut = i;
	}
	if (!cut) {
		gfx_text_fit(x + BAND_PAD, y + (BAND_H + BAND_PX * 2 / 3) / 2, BAND_PX, 255, t, maxw);
		return;
	}
	memcpy(l1, t, cut);
	l1[cut] = 0;
	gfx_text(x + BAND_PAD, y + BAND_PAD + BAND_PX, BAND_PX, 255, l1);
	gfx_text_fit(x + BAND_PAD, y + BAND_PAD + 2 * BAND_PX + 2, BAND_PX, 255, t + cut + 1, maxw);
}

static void frame(int x, int y, int w, int h, int t, int gray)
{
	gfx_fill(x, y, w, t, gray);
	gfx_fill(x, y + h - t, w, t, gray);
	gfx_fill(x, y, t, h, gray);
	gfx_fill(x + w - t, y, t, h, gray);
}

/* The gas gauge's sysfs folder: the first match of BATTERY_DIR. */
static const char *battery_dir(void)
{
	static char dir[256];
	static int looked;
	glob_t g;

	if (!looked) {
		looked = 1;
		if (!glob(BATTERY_DIR "/battery_capacity", 0, NULL, &g)) {
			snprintf(dir, sizeof dir, "%.*s", (int)(strrchr(g.gl_pathv[0], '/') - g.gl_pathv[0]),
			         g.gl_pathv[0]);
			globfree(&g);
		}
		logmsg("battery folder: %s", *dir ? dir : "none found");
		if (!*dir)                             /* list what there is, to fix BATTERY_DIR */
			system("find /sys -name '*batt*' >> " STATE_DIR "/log.txt 2>&1");
	}
	return *dir ? dir : NULL;
}

static int read_int(const char *file, int *v)
{
	char path[300];
	FILE *f;
	int ok;

	if (!battery_dir())
		return -1;
	snprintf(path, sizeof path, "%s/%s", battery_dir(), file);
	if (!(f = fopen(path, "r")))
		return -1;
	ok = fscanf(f, "%d", v) == 1;
	fclose(f);
	return ok ? 0 : -1;
}

/* Charge in %, charge left in mAh, average current in mA (< 0 discharging).
 * Only the charge is required; a missing mAh or current reads as 0. */
int battery_read(int *pct, int *mah, int *ma)
{
	if (read_int("battery_capacity", pct) || *pct < 0 || *pct > 100)
		return -1;
	if (read_int("battery_mAH", mah))
		*mah = 0;
	if (read_int("battery_current", ma))
		*ma = 0;
	return 0;
}

/* A folder in the library: a plain folder shape, the name in the band. */
static void folder_tile(int x, int y, int w, int h)
{
	int fw = w * 3 / 5, fh = fw * 3 / 4, fx = x + (w - fw) / 2, fy = y + (h - BAND_H - fh) / 2;

	gfx_fill(x, y, w, h, 255);
	gfx_fill(fx, fy, fw * 2 / 5, fh / 6 + 4, 0);                 /* tab */
	gfx_fill(fx, fy + fh / 6, fw, fh - fh / 6, 0);
	gfx_fill(fx + 4, fy + fh / 6 + 4 + fh / 10, fw - 8, fh - fh / 6 - 8 - fh / 10, 255);
}

/* The cover grid of the library, below its header and tabs. sel < 0: no
 * cover is selected (the tabs are). */
/* The grid's covers kept in memory (about three pages of them), so moving
 * the selection does not read nine files from the drive every time. Keyed
 * by name and file time, like the cache file. */
#define COVER_KEEP (3 * PER_PAGE)
static struct { char name[256]; long mtime; int w, h; uint8_t *px; unsigned used; int failed; } kept[COVER_KEEP];
static unsigned kept_clock;

static const uint8_t *cover_pixels(const struct book *b, int *w, int *h)
{
	char t[160], a[96];
	uint8_t *px;
	int i, old = 0;

	if (b->no_cover)
		return NULL;                           /* left for later: a gray tile with the file name */
	for (i = 0; i < COVER_KEEP; i++)
		if ((kept[i].px || kept[i].failed) && kept[i].mtime == b->mtime && !strcmp(kept[i].name, b->name)) {
			kept[i].used = ++kept_clock;
			*w = kept[i].w, *h = kept[i].h;
			return kept[i].px;                 /* NULL: this book has no cover, don't try again */
		}
	px = NULL;
	if (!cover_read(b->name, t, sizeof t, a, sizeof a, w, h, &px)) {
		TIMED("cover_make", cover_make(b->name));   /* the cache was emptied: make it again, once */
		if (!cover_read(b->name, t, sizeof t, a, sizeof a, w, h, &px))
			px = NULL;
	}
	for (i = 1; i < COVER_KEEP; i++)           /* the one unused the longest */
		if (kept[i].used < kept[old].used)
			old = i;
	free(kept[old].px);
	snprintf(kept[old].name, sizeof kept[old].name, "%s", b->name);
	kept[old].mtime = b->mtime, kept[old].w = *w, kept[old].h = *h;
	kept[old].px = px;
	kept[old].failed = !px;
	kept[old].used = ++kept_clock;
	return px;
}

void lib_draw_grid(struct book *b, int n, int sel)
{
	int first = (sel < 0 ? 0 : sel) / PER_PAGE * PER_PAGE, i;
	char foot[32];

	for (i = first; i < n && i < first + PER_PAGE; i++) {
		int c = (i - first) % GRID_COLS, r = (i - first) / GRID_COLS;
		int cx = GRID_MARGIN + c * (CELL_W + GRID_GAP);
		int cy = GRID_TOP + r * (CELL_H + GRID_GAP);
		int w = CELL_W, h = CELL_H, x, y;
		const uint8_t *px = NULL;

		if (b[i].is_dir) {
			x = cx, y = cy;
		} else if ((px = cover_pixels(&b[i], &w, &h))) {
			x = cx + (CELL_W - w) / 2;
			y = cy + (CELL_H - h) / 2;
		} else {
			w = CELL_W, h = CELL_H, x = cx, y = cy;
		}
		if (i == sel)                          /* black frame around the cover */
			gfx_shape_box(x - 7, y - 7, w + 14, h + 14, 12, 5, 0, 255);
		if (b[i].is_dir)
			folder_tile(x, y, w, h);
		else if (px)
			gfx_blit(px, w, h, w, x, y);
		else
			gfx_fill(x, y, w, h, 200);
		frame(x, y, w, h, 1, 0);
		gfx_fill(x, y + h - BAND_H, w, BAND_H, 0);
		band_title(x, y + h - BAND_H, w, b[i].title);
		if (b[i].percent >= 0 && !b[i].is_dir) {   /* reading progress, just above the band */
			int py = y + h - BAND_H - PROGRESS_H - 1, pct = b[i].finished ? 100 : b[i].percent;
			gfx_fill(x + 1, py - 1, w - 2, PROGRESS_H + 1, 255);
			gfx_fill(x + 1, py, (w - 2) * (pct > 2 ? pct : 2) / 100, PROGRESS_H, 0);
		}
	}
	snprintf(foot, sizeof foot, "%d / %d", first / PER_PAGE + 1, (n + PER_PAGE - 1) / PER_PAGE);
	gfx_text((SCREEN_W - gfx_text_w(foot, FOOTER_PX)) / 2, SCREEN_H - UI_HINTS_H - 8, FOOTER_PX, 0, foot);
}

/* lib_cover() saves what it drew, per box size: the screensaver and the
 * power-off screen then need no MuPDF. */
static void full_cover_path(const char *name, int w, int h, char *out, size_t n)
{
	char full[512], *end;
	struct stat st = {0};

	snprintf(full, sizeof full, "%s/%s", USERSTORE_MNT, name);
	stat(full, &st);
	lib_cover_name(name, (long)st.st_size, (long)st.st_mtime, w, h, out, n);
	if ((end = strstr(out, "-c4.pgm")))
		snprintf(end, n - (end - out), "-full.pgm");
}

/* Where a cover pw x ph goes in the box: centred, or (top, the box being
 * h high but the cover fitted to a 4w-high one) across the top, cut at h. */
static void cover_blit(const uint8_t *px, int pw, int ph, int stride, int x, int y, int w, int h, int top)
{
	if (top)
		gfx_blit(px, pw, ph < h ? ph : h, stride, x + (w - pw) / 2, y);
	else
		gfx_blit(px, pw, ph, stride, x + (w - pw) / 2, y + (h - ph) / 2);
}

static int full_cover_load(const char *path, int x, int y, int w, int h, int top)
{
	FILE *f = fopen(path, "rb");
	int pw, ph, ok = 0;
	uint8_t *px;

	if (!f)
		return 0;
	if (fscanf(f, "P5 %d %d 255", &pw, &ph) == 2 && fgetc(f) != EOF && pw > 0 && ph > 0 &&
	    pw <= w && ph <= (top ? 4 * w : h) && (px = malloc((size_t)pw * ph))) {
		if (fread(px, 1, (size_t)pw * ph, f) == (size_t)pw * ph) {
			cover_blit(px, pw, ph, pw, x, y, w, h, top);
			ok = 1;
		}
		free(px);
	}
	fclose(f);
	return ok;
}

static void full_cover_save(const char *path, const fz_pixmap *pm)
{
	FILE *f = fopen(path, "wb");
	int r;

	if (!f)
		return;
	fprintf(f, "P5\n%d %d\n255\n", pm->w, pm->h);
	for (r = 0; r < pm->h; r++)
		fwrite(pm->samples + r * pm->stride, 1, pm->w, f);
	fclose(f);
}

void lib_forget(const char *name)
{
	static const int sizes[][2] = {            /* the boxes lib_cover() is called with */
		{ SCREEN_W, SCREEN_H },
		{ UI_HOME_COVER_W, UI_HOME_COVER_H },   /* Home, classic and Codex */
		{ SCREEN_W - 2 * UI_SIDE - 24, UI_STATUS_TILE_H - 24 },   /* power off */
		{ SCREEN_W - 2 * UI_SIDE - 24, 220 - 40 },   /* power off, classic (gfx_status_art) */
		{ SCREEN_W, 4 * SCREEN_W },            /* lib_cover_top() across the screen */
	};
	char path[512];
	int i;

	cover_path(name, path, sizeof path);
	remove(path);
	for (i = 0; i < (int)(sizeof sizes / sizeof *sizes); i++) {
		full_cover_path(name, sizes[i][0], sizes[i][1], path, sizeof path);
		remove(path);
	}
	rec_put(POS_FILE, name, NULL);
	rec_put(BOOKMARK_FILE, name, NULL);
	rec_put(HIGHLIGHT_FILE, name, NULL);
	rec_put(PAGES_FILE, name, NULL);
	rec_put(FINISHED_FILE, name, NULL);
}

int lib_grid_per_page(void)
{
	return PER_PAGE;
}

/* The book's first page fitted in the box, cropped to what is drawn on it
 * (an EPUB cover is an image on an otherwise blank page). top: as wide as
 * the box, its top part only (lib_cover_top). */
static int cover_draw(const char *name, int x, int y, int w, int h, int top)
{
	char full[512];
	fz_document *doc = NULL;
	fz_page *page = NULL;
	fz_display_list *dl = NULL;
	fz_device *dev = NULL;
	fz_pixmap *pm = NULL;
	int ok = 0;

	char cached[512];
	int fh = top ? 4 * w : h;                  /* the box the cover is fitted to */

	full_cover_path(name, w, fh, cached, sizeof cached);
	if (full_cover_load(cached, x, y, w, h, top))   /* drawn before: no MuPDF */
		return 1;
	snprintf(full, sizeof full, "%s/%s", USERSTORE_MNT, name);
	if ((pm = epub_cover(full, w, fh))) {      /* the cover the EPUB declares */
		cover_blit(pm->samples, pm->w, pm->h, pm->stride, x, y, w, h, top);
		full_cover_save(cached, pm);
		fz_drop_pixmap(ctx, pm);
		return 1;
	}
	fz_var(doc);
	fz_var(page);
	fz_var(dl);
	fz_var(dev);
	fz_var(pm);
	fz_var(ok);
	fz_try(ctx) {
		fz_rect r, bb = fz_empty_rect;
		fz_irect ir;
		float s;

		doc = fz_open_document(ctx, full);
		if (fz_is_document_reflowable(ctx, doc))
			fz_layout_document(ctx, doc, w, fh, READER_EM);
		page = fz_load_page(ctx, doc, 0);
		r = fz_bound_page(ctx, page);
		dl = fz_new_display_list_from_page(ctx, page);
		dev = fz_new_bbox_device(ctx, &bb);
		fz_run_display_list(ctx, dl, dev, fz_identity, fz_infinite_rect, NULL);
		fz_close_device(ctx, dev);
		bb = fz_intersect_rect(bb, r);
		if (fz_is_empty_rect(bb) || bb.x1 - bb.x0 < 20 || bb.y1 - bb.y0 < 20)
			bb = r;                            /* nothing drawn: the whole page */
		s = fz_min(w / (bb.x1 - bb.x0), fh / (bb.y1 - bb.y0));
		ir = fz_round_rect(fz_transform_rect(bb, fz_scale(s, s)));
		pm = fz_new_pixmap_with_bbox(ctx, fz_device_gray(ctx), ir, NULL, 0);
		fz_clear_pixmap_with_value(ctx, pm, 255);
		fz_drop_device(ctx, dev);
		dev = fz_new_draw_device(ctx, fz_scale(s, s), pm);
		fz_run_display_list(ctx, dl, dev, fz_identity, fz_infinite_rect, NULL);
		fz_close_device(ctx, dev);
		cover_blit(pm->samples, pm->w, pm->h, pm->stride, x, y, w, h, top);
		full_cover_save(cached, pm);
		ok = 1;
	}
	fz_always(ctx) {
		fz_drop_device(ctx, dev);
		fz_drop_pixmap(ctx, pm);
		fz_drop_display_list(ctx, dl);
		fz_drop_page(ctx, page);
		fz_drop_document(ctx, doc);
	}
	fz_catch(ctx)
		logmsg("cover %s: %s", name, fz_caught_message(ctx));
	return ok;
}

int lib_cover(const char *name, int x, int y, int w, int h)
{
	return cover_draw(name, x, y, w, h, 0);
}

int lib_cover_top(const char *name, int x, int y, int w, int h)
{
	return cover_draw(name, x, y, w, h, 1);
}
