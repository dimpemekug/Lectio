/* Full-screen reader. EPUB, MOBI, FB2 and TXT are reflowed to the screen;
 * PDF pages are cropped, fitted to the width and shown in pieces. Each page
 * is rendered once and kept, and the next page is rendered while the current
 * one is read, so turning forward is only a screen refresh.
 *
 * Menu opens the book menu: contents, go to %, bookmarks, font size,
 * margins, line spacing, status bar. The position is saved on every page
 * turn as chapter + page and as the fraction of the chapter, so it survives
 * a change of font or margins. Page numbers for the whole book need every
 * chapter laid out: that is done one chapter at a time while the reader
 * waits for a key, and kept in PAGES_FILE for the next time. */
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <time.h>
#include <sys/stat.h>
#include "lectio.h"

/* One rendered page: the window x0,y0 (h tall) of pm is shown in n pieces;
 * s is the page's scale in pm (1 for reflowed books). */
struct view { fz_location loc; fz_pixmap *pm; int x0, y0, h, n; float s; };

struct toc_item {
	char title[160];
	char uri[256];
	int depth;
	int chapter;                               /* chapter the entry starts in; -1 unknown */
	fz_location loc;                           /* exact start when the outline knows it */
};

static struct {
	const char *name;                          /* relative to USERSTORE_MNT: the records' key */
	const char *path;                          /* what MuPDF opens */
	fz_document *doc;
	int reflow, nch;
	int *pages;                                /* pages per chapter, -1 = not counted yet */
	int all_counted, layout;
	int margin, view_h;                        /* page area: SCREEN_W - 2 margin x view_h */
	char title[160];
	struct toc_item *toc;
	int ntoc;
	struct mark marks[BOOKMARK_MAX];
	int nmarks;
	struct highlight hls[HIGHLIGHT_MAX];
	int nhls;
	struct trail trail;                        /* where links were followed from: Back goes there */
} R;

static int same(fz_location a, fz_location b)
{
	return a.chapter == b.chapter && a.page == b.page;
}

static void view_drop(struct view *v)
{
	fz_drop_pixmap(ctx, v->pm);
	v->pm = NULL;
	v->loc = fz_make_location(-1, -1);
}

static int ms_now(void)
{
	struct timespec t;

	clock_gettime(CLOCK_MONOTONIC, &t);
	return t.tv_sec * 1000 + t.tv_nsec / 1000000;
}

/* ---- layout and page counts ---------------------------------------------- */

static void set_geometry(void)
{
	int sh = set.status_bar ? STATUS_H : 0;

	R.margin = R.reflow ? set_margin_px[set.margin] : PDF_MARGIN;
	R.view_h = SCREEN_H - 2 * R.margin - sh;
	R.layout = settings_layout_key(&set);
}

/* Typeface, alignment and line spacing are user CSS, read when a document
 * is parsed: set them before opening. !important beats the book's own CSS. */
static void set_text_css(void)
{
	char css[768] = "";
	int pct = set_spacing_pct[set.spacing], n = 0;

	if (pct)
		n += snprintf(css + n, sizeof css - n,
		              "p,div,li,blockquote,span,body{line-height:%d.%02d !important}", pct / 100, pct % 100);
	if (set.face != FACE_BOOK)
		n += snprintf(css + n, sizeof css - n,
		              "body,p,div,span,li,blockquote,a,em,i,b,strong,h1,h2,h3,h4,h5,h6"
		              "{font-family:%s !important}", set.face == FACE_SERIF ? "serif" : "sans-serif");
	if (set.align != ALIGN_BOOK)
		n += snprintf(css + n, sizeof css - n, "p,div,li,blockquote{text-align:%s !important}",
		              set.align == ALIGN_JUSTIFY ? "justify" : "left");
	if (set.margin == 0)                       /* narrow: text as wide as the cover, without */
		snprintf(css + n, sizeof css - n,      /* the book's own page margins on top of ours */
		         "@page{margin-left:0 !important;margin-right:0 !important}"
		         "html,body{margin-left:0 !important;margin-right:0 !important;"
		         "padding-left:0 !important;padding-right:0 !important}");
	fz_set_user_css(ctx, css);
	fz_set_use_document_css(ctx, set.book_style);
}

/* ---- reading speed, for the time left ----------------------------------------- */

int reader_open;
static int speed_ms;                           /* average time on a page */

static void speed_load(void)
{
	FILE *f = fopen(STATS_FILE, "r");

	speed_ms = SPEED_DEFAULT_MS;
	if (f) {
		if (fscanf(f, "speed %d", &speed_ms) != 1 || speed_ms < 1000)
			speed_ms = SPEED_DEFAULT_MS;
		fclose(f);
	}
}

static void speed_save(void)
{
	char s[32];

	snprintf(s, sizeof s, "speed %d\n", speed_ms);
	file_put(STATS_FILE, s);
}

/* One page read in ms: pauses and quick flicks do not count. */
static void speed_add(int ms)
{
	speed_ms = bk_speed_add(speed_ms, ms);
}

static void fmt_time(int pages, char *out, size_t n)
{
	bk_fmt_time(pages, speed_ms, out, n);
}

/* Page counts saved for this book and layout ("layout<TAB>n0 n1 ..."). */
static void counts_load(void)
{
	char *line = malloc(8192);

	R.all_counted = bk_counts_parse(line && rec_get(PAGES_FILE, R.name, line, 8192) ? line : NULL,
	                                R.layout, R.pages, R.nch);
	free(line);
}

static void counts_save(void)
{
	char *line = malloc(8192);

	if (line && !bk_counts_format(R.layout, R.pages, R.nch, line, 8192))
		rec_put(PAGES_FILE, R.name, line);
	free(line);
}

static int chapter_pages(int c)
{
	if (c < 0 || c >= R.nch)
		return 1;
	if (R.pages[c] < 0) {
		fz_try(ctx)
			R.pages[c] = fz_count_chapter_pages(ctx, R.doc, c);
		fz_catch(ctx) {
			logmsg("count %s %d: %s", R.name, c, fz_caught_message(ctx));
			R.pages[c] = 1;
		}
		if (R.pages[c] < 1)
			R.pages[c] = 1;
	}
	return R.pages[c];
}

/* Count one more chapter. 1 if the last one was just counted. */
static int count_step(void)
{
	int c;

	if (R.all_counted)
		return 0;
	for (c = 0; c < R.nch && R.pages[c] >= 0; c++)
		;
	if (c < R.nch)
		chapter_pages(c);
	for (c = 0; c < R.nch && R.pages[c] >= 0; c++)
		;
	if (c < R.nch)
		return 0;
	R.all_counted = 1;
	counts_save();
	return 1;
}

static int total_pages(void)
{
	return bk_total(R.pages, R.nch);
}

/* Page number of loc in the whole book (0-based); only when all are counted. */
static int page_index(fz_location loc)
{
	return bk_page_index(R.pages, R.nch, loc.chapter, loc.page);
}

static int percent_of(fz_location loc)
{
	if (R.all_counted)
		return bk_percent(R.pages, R.nch, loc.chapter, loc.page);
	return bk_percent_estimate(R.nch, loc.chapter, loc.page, chapter_pages(loc.chapter));
}

static fz_location location_at_percent(int pct)
{
	fz_location loc = { 0, 0 };
	float frac;

	if (R.all_counted)
		bk_at_percent(R.pages, R.nch, pct, &loc.chapter, &loc.page);
	else {
		loc.chapter = bk_chapter_at_percent(R.nch, pct, &frac);
		loc.page = pos_frac_page(frac, chapter_pages(loc.chapter));
	}
	return loc;
}

static float frac_of(fz_location loc)
{
	return (float)loc.page / chapter_pages(loc.chapter);
}

static fz_location from_frac(int chapter, float frac)
{
	fz_location loc;

	loc.chapter = chapter >= 0 && chapter < R.nch ? chapter : 0;
	loc.page = pos_frac_page(frac, chapter_pages(loc.chapter));
	return loc;
}

/* ---- contents ------------------------------------------------------------- */

static void toc_add(fz_outline *o, int depth, int *max)
{
	for (; o; o = o->next) {
		if (o->title && *o->title) {
			struct toc_item *t;
			if (R.ntoc == *max) {
				struct toc_item *n = realloc(R.toc, (*max ? *max * 2 : 64) * sizeof *n);
				if (!n)
					return;
				R.toc = n;
				*max = *max ? *max * 2 : 64;
			}
			t = &R.toc[R.ntoc++];
			memset(t, 0, sizeof *t);
			snprintf(t->title, sizeof t->title, "%s", o->title);
			t->title[strcspn(t->title, "\r\n\t")] = 0;
			snprintf(t->uri, sizeof t->uri, "%s", o->uri ? o->uri : "");
			t->depth = depth;
			t->loc = o->page;
			t->chapter = o->page.chapter >= 0 ? o->page.chapter : -1;
		}
		if (o->down)
			toc_add(o->down, depth + 1, max);
	}
}

/* Chapter of each entry without laying anything out: the link without its
 * #fragment names a chapter (EPUB) or is the only one. */
static void toc_chapters(void)
{
	int i;

	for (i = 0; i < R.ntoc; i++) {
		struct toc_item *t = &R.toc[i];
		char uri[256];

		if (t->chapter >= 0 || !t->uri[0])
			continue;
		if (R.nch == 1) {
			t->chapter = 0;
			continue;
		}
		snprintf(uri, sizeof uri, "%s", t->uri);
		uri[strcspn(uri, "#")] = 0;
		fz_try(ctx)
			t->chapter = fz_resolve_link(ctx, R.doc, uri, NULL, NULL).chapter;
		fz_catch(ctx)
			t->chapter = -1;
	}
}

static void toc_load(void)
{
	fz_outline *o = NULL;
	int max = 0;

	free(R.toc);
	R.toc = NULL;
	R.ntoc = 0;
	fz_var(o);
	fz_try(ctx) {
		o = fz_load_outline(ctx, R.doc);
		toc_add(o, 0, &max);
	}
	fz_always(ctx)
		fz_drop_outline(ctx, o);
	fz_catch(ctx)
		logmsg("contents %s: %s", R.name, fz_caught_message(ctx));
	toc_chapters();
}

/* The entry the page loc belongs to: the last one that starts at or before it. */
static int toc_current(fz_location loc)
{
	int i, best = -1;

	for (i = 0; i < R.ntoc; i++) {
		struct toc_item *t = &R.toc[i];
		if (t->chapter < 0 || t->chapter > loc.chapter)
			continue;
		if (t->chapter == loc.chapter && t->loc.chapter == loc.chapter && t->loc.page > loc.page)
			continue;
		best = i;
	}
	return best;
}

/* Where entry i starts; resolving a #fragment may lay out its chapter. */
static fz_location toc_target(int i)
{
	struct toc_item *t = &R.toc[i];
	fz_location loc = t->loc;

	if (loc.chapter < 0 && t->uri[0])
		fz_try(ctx)
			loc = fz_resolve_link(ctx, R.doc, t->uri, NULL, NULL);
		fz_catch(ctx)
			loc = fz_make_location(-1, -1);
	if (loc.chapter < 0 || loc.chapter >= R.nch)
		loc = fz_make_location(t->chapter >= 0 ? t->chapter : 0, 0);
	if (loc.page < 0 || loc.page >= chapter_pages(loc.chapter))
		loc.page = 0;
	return loc;
}

/* ---- bookmarks: "chapter|fraction|percent|label" entries, tab-separated -- */

static void marks_load(void)
{
	char *line = malloc(8192);

	R.nmarks = 0;
	if (line && rec_get(BOOKMARK_FILE, R.name, line, 8192))
		R.nmarks = bk_marks_parse(line, R.marks, BOOKMARK_MAX);
	free(line);
}

static void marks_save(void)
{
	char *line = malloc(8192);

	if (!line)
		return;
	bk_marks_format(R.marks, R.nmarks, line, 8192);
	rec_put(BOOKMARK_FILE, R.name, R.nmarks ? line : NULL);
	free(line);
}

static int mark_at(fz_location loc)
{
	int i;

	for (i = 0; i < R.nmarks; i++)
		if (R.marks[i].chapter == loc.chapter &&
		    pos_frac_page(R.marks[i].frac, chapter_pages(loc.chapter)) == loc.page)
			return i;
	return -1;
}

static int by_place(const void *a, const void *b)
{
	const struct mark *x = a, *y = b;

	if (x->chapter != y->chapter)
		return x->chapter - y->chapter;
	return x->frac < y->frac ? -1 : x->frac > y->frac;
}

/* One clipping added to the clippings file, as the Kindle does for a
 * highlight or a bookmark: My Clippings.txt, or I miei ritagli.txt in
 * Italian (notes.h). */
static void clip_append(enum clip_kind kind, int percent, const char *text)
{
	char clip[HL_TEXT * 2 + 512], date[64], author[96] = "", path[256];
	time_t now = time(NULL);
	FILE *f;
	int it = lang_italian();

	if (fz_lookup_metadata(ctx, R.doc, FZ_META_INFO_AUTHOR, author, sizeof author) <= 0)
		author[0] = 0;
	clip_date(localtime(&now), it, date, sizeof date);
	clip_format(kind, R.title, author, percent, date, text, it, clip, sizeof clip);
	mkdir(CLIPPINGS_DIR, 0755);
	snprintf(path, sizeof path, "%s/%s", CLIPPINGS_DIR, clip_file(it));
	if ((f = fopen(path, "ab"))) {
		fseek(f, 0, SEEK_END);
		if (ftell(f) == 0)
			fputs("\xEF\xBB\xBF", f);          /* a new file starts with a BOM, as the Kindle's */
		fputs(clip, f);
		fclose(f);
	}
}

static void mark_add(fz_location loc)
{
	struct mark *m;
	int t = toc_current(loc);

	if (R.nmarks == BOOKMARK_MAX)
		return;
	m = &R.marks[R.nmarks++];
	m->chapter = loc.chapter;
	m->frac = frac_of(loc);
	m->percent = percent_of(loc);
	snprintf(m->label, sizeof m->label, "%s", t >= 0 ? R.toc[t].title : R.title);
	clip_append(CLIP_BOOKMARK, m->percent, NULL);   /* before the sort moves it */
	qsort(R.marks, R.nmarks, sizeof *R.marks, by_place);
	marks_save();
}

static void mark_remove(int i)
{
	memmove(&R.marks[i], &R.marks[i + 1], (R.nmarks - i - 1) * sizeof *R.marks);
	R.nmarks--;
	marks_save();
}

/* ---- rendering ------------------------------------------------------------- */

/* The part of a PDF page worth showing. Its height covers everything drawn
 * (so figures are never cut); its width only upright text and images, so
 * sideways margin notes such as arXiv stamps do not shrink the page. */
static fz_rect content_box(fz_display_list *dl, fz_rect r)
{
	fz_rect all = fz_empty_rect, text = fz_empty_rect;
	fz_device *dev = NULL;
	fz_stext_page *tp = NULL;

	fz_var(dev);
	fz_var(tp);
	fz_var(text);
	fz_try(ctx) {
		fz_stext_block *b;
		fz_stext_line *l;

		dev = fz_new_bbox_device(ctx, &all);
		fz_run_display_list(ctx, dl, dev, fz_identity, fz_infinite_rect, NULL);
		fz_close_device(ctx, dev);
		tp = fz_new_stext_page_from_display_list(ctx, dl, NULL);
		for (b = tp->first_block; b; b = b->next) {
			if (b->type == FZ_STEXT_BLOCK_IMAGE)
				text = fz_union_rect(text, b->bbox);
			else
				for (l = b->u.t.first_line; l; l = l->next)
					if (l->dir.x > 0.9f)
						text = fz_union_rect(text, l->bbox);
		}
	}
	fz_always(ctx) {
		fz_drop_stext_page(ctx, tp);
		fz_drop_device(ctx, dev);
	}
	fz_catch(ctx)
		all = r;
	all = fz_intersect_rect(all, r);
	if (!fz_is_empty_rect(text)) {
		all.x0 = fz_max(text.x0, r.x0);
		all.x1 = fz_min(text.x1, r.x1);
	}
	if (fz_is_empty_rect(all) || all.x1 - all.x0 < 20 || all.y1 - all.y0 < 20)
		all = r;                               /* blank or odd page: show it whole */
	return all;
}

/* ---- highlights ---------------------------------------------------------- */

static void hls_load(void)
{
	char *line = malloc(65536);

	R.nhls = 0;
	if (line && rec_get(HIGHLIGHT_FILE, R.name, line, 65536))
		R.nhls = hl_parse(line, R.hls, HIGHLIGHT_MAX);
	free(line);
}

static void hls_save(void)
{
	char *line = malloc(65536);

	if (line && !hl_format(R.hls, R.nhls, line, 65536))
		rec_put(HIGHLIGHT_FILE, R.name, R.nhls ? line : NULL);
	free(line);
}

/* A light gray behind the highlighted passages of page loc, found by their
 * text, so they survive a change of font or margins. */
static void mark_highlights(fz_location loc, fz_display_list *dl, struct view *v)
{
	fz_stext_page *tp = NULL;
	int i, any = 0;

	for (i = 0; i < R.nhls; i++)
		any |= R.hls[i].chapter == loc.chapter;
	if (!any || !v->pm)
		return;
	fz_var(tp);
	fz_try(ctx) {
		tp = fz_new_stext_page_from_display_list(ctx, dl, NULL);
		for (i = 0; i < R.nhls; i++) {
			fz_quad q[64];
			int k, n, x, y;
			if (R.hls[i].chapter != loc.chapter)
				continue;
			if (R.pages && R.pages[loc.chapter] > 0 &&      /* a short passage may recur: */
			    abs(pos_frac_page(R.hls[i].frac, R.pages[loc.chapter]) - loc.page) > 1)
				continue;                          /* only near where it was made */
			int mark[64] = { 0 }, hit = -1, want;
			n = fz_search_stext_page(ctx, tp, R.hls[i].text, mark, q, 64);
			want = R.hls[i].layout == R.layout ? R.hls[i].nth : 0;   /* the one chosen, or the first */
			for (k = 0; k < n; k++) {
				hit += mark[k] != 0;               /* each hit starts with a marked quad */
				if (hit != want)
					continue;
				fz_irect r = fz_round_rect(fz_transform_rect(fz_rect_from_quad(q[k]),
				                                             fz_scale(v->s, v->s)));
				for (y = fz_maxi(r.y0 - v->pm->y, 0); y < fz_mini(r.y1 - v->pm->y, v->pm->h); y++)
					for (x = fz_maxi(r.x0 - v->pm->x, 0); x < fz_mini(r.x1 - v->pm->x, v->pm->w); x++) {
						unsigned char *p = v->pm->samples + y * v->pm->stride + x;
						*p = *p * 3 / 4;           /* white turns light gray, black stays */
					}
			}
		}
	}
	fz_always(ctx)
		fz_drop_stext_page(ctx, tp);
	fz_catch(ctx)
		logmsg("highlights %d/%d: %s", loc.chapter, loc.page, fz_caught_message(ctx));
}

/* Where page rectangle r (page coordinates) is on the screen when v is shown
 * at this piece; empty if it is not in the part shown. */
static fz_irect view_box(const struct view *v, int piece, fz_rect r)
{
	int m = R.margin, view = R.view_h, y0 = v->y0, top, bottom;
	fz_irect out, area;
	fz_rect t = fz_transform_rect(r, fz_scale(v->s, v->s));

	if (!v->pm)
		return fz_empty_irect;
	if (v->n > 1)
		y0 += (v->h - view) * piece / (v->n - 1);
	top = v->h < view ? m + (view - v->h) / 2 : m;
	bottom = top + fz_mini(v->h, view);
	out.x0 = (int)(t.x0 - v->pm->x) - v->x0 + m;
	out.x1 = (int)(t.x1 - v->pm->x + 0.99f) - v->x0 + m;
	out.y0 = (int)(t.y0 - v->pm->y) - y0 + top;
	out.y1 = (int)(t.y1 - v->pm->y + 0.99f) - y0 + top;
	area.x0 = m, area.x1 = SCREEN_W - m, area.y0 = top, area.y1 = bottom;
	return fz_intersect_irect(out, area);
}

/* Render page loc into v (pm stays NULL on error). PDF: crop to the
 * content, fit its width, and split tall pages into pieces that overlap by
 * at least PDF_OVERLAP. The page is interpreted once, into a display list. */
static void prepare(fz_location loc, struct view *v)
{
	fz_page *page = NULL;
	fz_display_list *dl = NULL;

	view_drop(v);
#ifdef HOST
	if (getenv("LECTIO_E2E")) {                /* the e2e tests see which pages are rendered when */
		printf("[render %d/%d]\n", loc.chapter, loc.page);
		fflush(stdout);
	}
#endif
	v->loc = loc;
	v->x0 = v->y0 = 0;
	v->n = 1;
	v->s = 1;
	fz_var(page);
	fz_var(dl);
	fz_try(ctx) {
		int view = R.view_h;
		fz_rect bb;
		float s;

		page = fz_load_chapter_page(ctx, R.doc, loc.chapter, loc.page);
		dl = fz_new_display_list_from_page(ctx, page);
		if (R.reflow) {
			v->pm = fz_new_pixmap_from_display_list(ctx, dl, fz_identity, fz_device_gray(ctx), 0);
			v->h = v->pm->h;
		} else {
			bb = content_box(dl, fz_bound_page(ctx, page));
			s = (SCREEN_W - 2 * PDF_MARGIN) / (bb.x1 - bb.x0);
			if ((bb.y1 - bb.y0) * s > view && (bb.y1 - bb.y0) * s <= view * (100 + PDF_SQUEEZE) / 100)
				s = view / (bb.y1 - bb.y0);        /* nearly fits: shrink, don't split */
			v->pm = fz_new_pixmap_from_display_list(ctx, dl, fz_scale(s, s), fz_device_gray(ctx), 0);
			v->s = s;
			v->x0 = fz_clampi((int)(bb.x0 * s), 0, v->pm->w - 1);
			v->y0 = fz_clampi((int)(bb.y0 * s), 0, v->pm->h - 1);
			v->h = fz_mini((int)((bb.y1 - bb.y0) * s), v->pm->h - v->y0);
			if (v->h > view)
				v->n = (v->h - PDF_OVERLAP + view - PDF_OVERLAP - 1) / (view - PDF_OVERLAP);
		}
		mark_highlights(loc, dl, v);
	}
	fz_always(ctx) {
		fz_drop_display_list(ctx, dl);
		fz_drop_page(ctx, page);
	}
	fz_catch(ctx)
		logmsg("render %d/%d: %s", loc.chapter, loc.page, fz_caught_message(ctx));
}

/* Chapter title on the left, page numbers and percentage on the right. */
static void status_bar(fz_location loc)
{
	char right[64], left[24] = "";
	int t = toc_current(loc), y = SCREEN_H - STATUS_H, rw;

	gfx_fill(0, y, SCREEN_W, STATUS_H, 255);
	if (set.time_left) {                       /* time left in this chapter */
		fmt_time(chapter_pages(loc.chapter) - loc.page - 1, left, sizeof left);
		strcat(left, "  \xc2\xb7  ");
	}
	if (R.all_counted)
		snprintf(right, sizeof right, "%s%d / %d   %d%%", left, page_index(loc) + 1, total_pages(),
		         percent_of(loc));
	else
		snprintf(right, sizeof right, "%s%d%%", left, percent_of(loc));
	rw = gfx_text_w(right, STATUS_PX);
	gfx_fill(R.margin, y, SCREEN_W - 2 * R.margin, 1, 0);
	gfx_text(SCREEN_W - R.margin - rw, SCREEN_H - 8, STATUS_PX, 0, right);
	gfx_text_fit(R.margin, SCREEN_H - 8, STATUS_PX, 0, t >= 0 ? R.toc[t].title : R.title,
	             SCREEN_W - 2 * R.margin - rw - 20);
}

/* A folded corner at the top right marks a bookmarked page. */
static void dog_ear(void)
{
	int i;

	for (i = 0; i < 28; i++)                   /* row i: from the diagonal to the edge */
		gfx_fill(SCREEN_W - 28 + i, i, 28 - i, 1, 0);
}

/* Draw piece *piece of v (-1 = the last piece; resolved in place). */
static void show(struct view *v, int *piece)
{
	int m = R.margin, view = R.view_h, y0 = v->y0;

	gfx_fill(0, 0, SCREEN_W, SCREEN_H, 255);
	if (!v->pm)
		gfx_text(m, SCREEN_H / 2, READER_EM, 0, "This page could not be shown.");
	else {
		if (*piece < 0 || *piece >= v->n)
			*piece = *piece < 0 ? v->n - 1 : 0;
		if (v->n > 1)                          /* spread the pieces evenly */
			y0 += (v->h - view) * *piece / (v->n - 1);
		gfx_blit(v->pm->samples + y0 * v->pm->stride + v->x0,
		         fz_mini(v->pm->w - v->x0, SCREEN_W - 2 * m), fz_mini(v->h, view), v->pm->stride,
		         m, v->h < view ? m + (view - v->h) / 2 : m);
	}
	if (set.status_bar)
		status_bar(v->loc);
	if (mark_at(v->loc) >= 0)
		dog_ear();
	if (set.night)
		gfx_night();
}

/* ---- opening and re-laying out -------------------------------------------- */

static void close_doc(void)
{
	fz_drop_document(ctx, R.doc);
	R.doc = NULL;
	free(R.pages);
	R.pages = NULL;
}

/* Open R.name with the current settings. 0 on success. */
static int open_doc(void)
{
	int ok = 0;

	set_text_css();
	fz_var(ok);
	fz_try(ctx) {
		R.doc = fz_open_document(ctx, R.path);
		R.reflow = fz_is_document_reflowable(ctx, R.doc);
		set_geometry();
		if (R.reflow)
			fz_layout_document(ctx, R.doc, SCREEN_W - 2 * R.margin, R.view_h, set_font_px[set.font]);
		R.nch = fz_count_chapters(ctx, R.doc);
		ok = R.nch > 0;
	}
	fz_catch(ctx)
		logmsg("open %s: %s", R.name, fz_caught_message(ctx));
	if (!ok) {
		fz_drop_document(ctx, R.doc);
		R.doc = NULL;
		return -1;
	}
	R.pages = malloc(R.nch * sizeof *R.pages);
	if (!R.pages) {
		close_doc();
		return -1;
	}
	counts_load();
	return 0;
}

/* Settings changed: lay the book out again and find the same place. */
static fz_location relayout(fz_location loc, int reopen)
{
	int chapter = loc.chapter;
	float frac = frac_of(loc);

	if (reopen) {
		close_doc();
		if (open_doc())
			return fz_make_location(-1, -1);
		toc_load();
	} else {
		set_geometry();
		fz_try(ctx)
			if (R.reflow)
				fz_layout_document(ctx, R.doc, SCREEN_W - 2 * R.margin, R.view_h,
				                   set_font_px[set.font]);
		fz_catch(ctx)
			logmsg("layout: %s", fz_caught_message(ctx));
		counts_load();
		toc_chapters();
	}
	return from_frac(chapter, frac);
}

/* The position is kept here and written every POS_SAVE_PAGES turns or
 * POS_SAVE_MS, not on every turn: each write rewrites POS_FILE on the FAT
 * with an fsync. reader_flush() writes it when the book closes and before
 * the screensaver (main.c); a crash loses at most those few pages. */
static struct pos pos_mem;
static int pos_dirty, pos_turns, pos_written;

void reader_flush(void)
{
	if (!pos_dirty || !R.name)
		return;
	if (pos_save(POS_FILE, R.name, &pos_mem))
		logmsg("could not save position for %s", R.name);
	pos_dirty = pos_turns = 0;
	pos_written = ms_now();
}

static void save_position(fz_location loc)
{
	pos_mem.chapter = loc.chapter;
	pos_mem.page = loc.page;
	pos_mem.frac = frac_of(loc);
	pos_mem.percent = percent_of(loc);
	pos_mem.layout = R.layout;
	pos_dirty = 1;
	if (bk_pos_due(++pos_turns, ms_now() - pos_written))
		reader_flush();
}

/* ---- chapters, screenshots --------------------------------------------------- */

static int after(fz_location a, fz_location b)
{
	return a.chapter > b.chapter || (a.chapter == b.chapter && a.page > b.page);
}

/* Start of the next chapter (dir > 0), or of this one / the previous one. */
static fz_location chapter_jump(fz_location loc, int dir)
{
	int t = toc_current(loc), i;
	fz_location l;

	if (R.ntoc > 1) {                          /* by the contents, when they list chapters */
		if (dir > 0) {
			for (i = t + 1; i < R.ntoc; i++)
				if (after(l = toc_target(i), loc))
					return l;
		} else {
			if (t >= 0 && after(loc, l = toc_target(t)))
				return l;
			for (i = t - 1; i >= 0; i--)
				if (after(loc, l = toc_target(i)))
					return l;
		}
	}
	if (dir > 0)                               /* otherwise by the book's own files */
		return loc.chapter + 1 < R.nch ? fz_make_location(loc.chapter + 1, 0) : loc;
	if (loc.page > 0)
		return fz_make_location(loc.chapter, 0);
	return loc.chapter > 0 ? fz_make_location(loc.chapter - 1, 0) : loc;
}

/* Save the screen as a PNG in SCREENSHOT_DIR; the name, or NULL. */
static const char *screenshot(void)
{
	static char path[300];
	fz_pixmap *pm = NULL;
	const char *ok = NULL;

	mkdir(SCREENSHOT_DIR, 0755);
	snprintf(path, sizeof path, "%s/lectio-%ld.png", SCREENSHOT_DIR, (long)time(NULL));
	fz_var(pm);
	fz_var(ok);
	fz_try(ctx) {
		pm = fz_new_pixmap_with_data(ctx, fz_device_gray(ctx), SCREEN_W, SCREEN_H, NULL, 0, SCREEN_W, screen);
		fz_save_pixmap_as_png(ctx, pm, path);
		ok = path + strlen(USERSTORE_MNT) + 1;
	}
	fz_always(ctx)
		fz_drop_pixmap(ctx, pm);
	fz_catch(ctx)
		logmsg("screenshot: %s", fz_caught_message(ctx));
	return ok;
}

/* ---- notes and links, highlights ----------------------------------------------- */

/* A line of instructions over the status bar while choosing on the page. */
static void hint_line(const char *text)
{
	int y = SCREEN_H - STATUS_H;

	gfx_fill(0, y, SCREEN_W, STATUS_H, 255);
	gfx_fill(R.margin, y, SCREEN_W - 2 * R.margin, 1, 0);
	gfx_text_fit(R.margin, SCREEN_H - 8, STATUS_PX, 0, text, SCREEN_W - 2 * R.margin);
}

struct pick { fz_irect r; char uri[512]; };
#define LINKS_MAX 64

/* The links inside the book on the part of the page shown, in reading order. */
static int page_links(struct view *v, int piece, struct pick *out)
{
	fz_page *page = NULL;
	fz_link *links = NULL, *l;
	struct box b[LINKS_MAX];
	struct pick *tmp = malloc(LINKS_MAX * sizeof *tmp);
	int idx[LINKS_MAX], n = 0, i;

	if (!tmp || !v->pm)
		return free(tmp), 0;
	fz_var(page);
	fz_var(links);
	fz_var(n);
	fz_try(ctx) {
		page = fz_load_chapter_page(ctx, R.doc, v->loc.chapter, v->loc.page);
		links = fz_load_links(ctx, page);
		for (l = links; l && n < LINKS_MAX; l = l->next) {
			fz_irect r;
			if (!l->uri || fz_is_external_link(ctx, l->uri))
				continue;                      /* no web here */
			r = view_box(v, piece, l->rect);
			if (fz_is_empty_irect(r) || r.x1 - r.x0 < 6 || r.y1 - r.y0 < 6)
				continue;                      /* not shown, or a sliver (a space before the link) */
			for (i = 0; i < n && strcmp(tmp[i].uri, l->uri); i++)
				;
			if (i < n)
				continue;                      /* the same link again, on the next line: one is enough */
			tmp[n].r = r;
			snprintf(tmp[n].uri, sizeof tmp[n].uri, "%s", l->uri);
			b[n].x0 = r.x0, b[n].y0 = r.y0, b[n].x1 = r.x1, b[n].y1 = r.y1;
			n++;
		}
	}
	fz_always(ctx) {
		fz_drop_link(ctx, links);
		fz_drop_page(ctx, page);
	}
	fz_catch(ctx) {
		logmsg("links %d/%d: %s", v->loc.chapter, v->loc.page, fz_caught_message(ctx));
		n = 0;
	}
	boxes_reading_order(b, n, idx);
	for (i = 0; i < n; i++)
		out[i] = tmp[idx[i]];
	free(tmp);
	return n;
}

/* Choose a link with the 5-way and follow it: the place it leads to, or
 * chapter -1 (closed, or no link). *quit gets Home/Power/USB, else -1. */
static fz_location links_pick(struct view *v, int *piece, int *quit)
{
	struct pick *p = malloc(LINKS_MAX * sizeof *p);
	fz_location to = fz_make_location(-1, -1);
	int n = p ? page_links(v, *piece, p) : 0, sel = 0, k;

	*quit = -1;
	while (n) {
		show(v, piece);
		gfx_invert(p[sel].r.x0 - 3, p[sel].r.y0 - 2, p[sel].r.x1 - p[sel].r.x0 + 6,
		           p[sel].r.y1 - p[sel].r.y0 + 4);
		hint_line("5-way: choose  \xc2\xb7  OK: follow  \xc2\xb7  Back: close");
		disp_update(0);
		k = key_wait();
		if (k == KUP || k == KLEFT || k == KPREV)
			sel = (sel + n - 1) % n;
		else if (k == KDOWN || k == KRIGHT || k == KNEXT)
			sel = (sel + 1) % n;
		else {
			if (k == KOK)
				fz_try(ctx)
					to = fz_resolve_link(ctx, R.doc, p[sel].uri, NULL, NULL);
				fz_catch(ctx)
					logmsg("link %s: %s", p[sel].uri, fz_caught_message(ctx));
			else if (k == KHOME || k == KPOWER || k == KNONE)
				*quit = k;
			break;
		}
	}
	free(p);
	if (to.chapter < 0 || to.chapter >= R.nch)
		return fz_make_location(-1, -1);
	if (to.page < 0 || to.page >= chapter_pages(to.chapter))
		to.page = 0;
	return to;
}

/* Which occurrence of text on the page starts at the word in box (0 = the first). */
static int occurrence(fz_stext_page *tp, const char *text, struct box box)
{
	fz_quad q[64];
	int mark[64] = { 0 }, n = 0, k, hit = -1;
	float cx = (box.x0 + box.x1) / 2, cy = (box.y0 + box.y1) / 2;

	if (!tp)
		return 0;
	fz_try(ctx)
		n = fz_search_stext_page(ctx, tp, text, mark, q, 64);
	fz_catch(ctx)
		n = 0;
	for (k = 0; k < n; k++)
		if (mark[k] && (++hit, fz_is_point_inside_quad(fz_make_point(cx, cy), q[k])))
			return hit;
	return 0;
}

#define GLYPHS_MAX 6000
#define WORDS_MAX 2000

/* The word on the line after (dir 1) or before (-1) word i that is nearest
 * in x; i itself if there is none. */
static int word_on_line(const struct word *w, const fz_irect *wr, const struct glyph *g, int n, int i, int dir)
{
	int j, line = -1, best = i, cx = (wr[i].x0 + wr[i].x1) / 2, bd = 1 << 30;

	for (j = i + dir; j >= 0 && j < n; j += dir)
		if (g[w[j].first].line != g[w[i].first].line) {
			line = g[w[j].first].line;
			break;
		}
	if (line < 0)
		return i;
	for (; j >= 0 && j < n && g[w[j].first].line == line; j += dir) {
		int d = abs((wr[j].x0 + wr[j].x1) / 2 - cx);
		if (d < bd)
			bd = d, best = j;
	}
	return best;
}

/* Choose a passage on the page, word by word: OK on its first word, OK on
 * its last. The passage is kept with the book and added to the clippings
 * file. 1 if one was added; *quit as for links_pick(). */
static int highlight_pick(struct view *v, int *piece, fz_location loc, int *quit)
{
	struct glyph *g = malloc(GLYPHS_MAX * sizeof *g);
	struct word *w = malloc(WORDS_MAX * sizeof *w);
	fz_irect *wr = malloc(WORDS_MAX * sizeof *wr);
	fz_page *page = NULL;
	fz_stext_page *tp = NULL;
	int ng = 0, nw = 0, i, cur = -1, anchor = -1, k, added = 0;

	*quit = -1;
	if (!g || !w || !wr || !v->pm)
		goto out;
	fz_var(page);
	fz_var(tp);
	fz_var(ng);
	fz_try(ctx) {
		fz_stext_block *b;
		fz_stext_line *l;
		fz_stext_char *ch;
		int line = 0;
		page = fz_load_chapter_page(ctx, R.doc, loc.chapter, loc.page);
		tp = fz_new_stext_page_from_page(ctx, page, NULL);
		for (b = tp->first_block; b; b = b->next) {
			if (b->type != FZ_STEXT_BLOCK_TEXT)
				continue;
			for (l = b->u.t.first_line; l; l = l->next, line++)
				for (ch = l->first_char; ch && ng < GLYPHS_MAX; ch = ch->next) {
					fz_rect r = fz_rect_from_quad(ch->quad);
					g[ng].rune = ch->c;
					g[ng].line = line;
					g[ng].box.x0 = r.x0, g[ng].box.y0 = r.y0, g[ng].box.x1 = r.x1, g[ng].box.y1 = r.y1;
					ng++;
				}
		}
	}
	fz_always(ctx)
		fz_drop_page(ctx, page);
	fz_catch(ctx)
		logmsg("highlight %d/%d: %s", loc.chapter, loc.page, fz_caught_message(ctx));
	nw = words_from_glyphs(g, ng, w, WORDS_MAX);
	for (i = k = 0; i < nw; i++) {             /* only the words on the part shown */
		fz_rect r = { w[i].box.x0, w[i].box.y0, w[i].box.x1, w[i].box.y1 };
		fz_irect s = view_box(v, *piece, r);
		if (fz_is_empty_irect(s))
			continue;
		w[k] = w[i], wr[k] = s, k++;
	}
	nw = k;
	if (nw)
		cur = 0;
	while (cur >= 0) {
		int a = anchor < 0 ? cur : anchor < cur ? anchor : cur, z = anchor < 0 ? cur : anchor < cur ? cur : anchor;
		show(v, piece);
		for (i = a; i <= z; i++)
			gfx_invert(wr[i].x0 - 1, wr[i].y0 - 1, wr[i].x1 - wr[i].x0 + 2, wr[i].y1 - wr[i].y0 + 2);
		hint_line(anchor < 0 ? "5-way: first word  \xc2\xb7  OK: start here  \xc2\xb7  Back: close"
		                     : "5-way: last word  \xc2\xb7  OK: highlight  \xc2\xb7  Back: close");
		disp_update(0);
		k = key_wait();
		if (k == KRIGHT || k == KNEXT)
			cur = cur + 1 < nw ? cur + 1 : cur;
		else if (k == KLEFT || k == KPREV)
			cur = cur > 0 ? cur - 1 : 0;
		else if (k == KDOWN || k == KUP)
			cur = word_on_line(w, wr, g, nw, cur, k == KDOWN ? 1 : -1);
		else if (k == KOK && anchor < 0)
			anchor = cur;
		else if (k == KOK) {                   /* the passage, as one line of text */
			char text[HL_TEXT * 2];
			size_t used = 0;
			int gi;
			for (gi = w[a].first; gi <= w[z].last && used + 8 < sizeof text; gi++) {
				if (gi > w[a].first && g[gi].line != g[gi - 1].line)
					text[used++] = ' ';
				used += fz_runetochar(text + used, g[gi].rune);
			}
			text[used] = 0;
			hl_normalize(text);
			if (*text && R.nhls < HIGHLIGHT_MAX) {
				struct highlight *h = &R.hls[R.nhls++];
				h->chapter = loc.chapter;
				h->frac = frac_of(loc);
				h->percent = percent_of(loc);
				h->layout = R.layout;
				h->nth = occurrence(tp, text, w[a].box);
				snprintf(h->text, sizeof h->text, "%s", text);
				hls_save();
				clip_append(CLIP_HIGHLIGHT, h->percent, h->text);
				added = 1;
			}
			break;
		} else {
			if (k == KHOME || k == KPOWER || k == KNONE)
				*quit = k;
			break;
		}
	}
out:
	fz_drop_stext_page(ctx, tp);
	free(g);
	free(w);
	free(wr);
	return added;
}

/* ---- the book menu --------------------------------------------------------- */

enum act { A_TOC, A_GOTO, A_MARK, A_MARKS, A_TIME, A_TEXT, A_NIGHT, A_STATUS, A_LINKS, A_HL, A_HLS, A_SHOT,
           A_CLOSE };

static const char *margin_names[SET_MARGINS] = { "Narrow", "Standard", "Broad" };
static const char *spacing_names[SET_SPACINGS] = { "Original", "Wide", "Extra wide" };
static const char *face_names[FACES] = { "Book's own", "Serif", "Sans serif" };
static const char *align_names[ALIGNS] = { "Book's own", "Justified", "Left" };

/* The page under the menus, drawn again before each second-level menu so
 * that menu does not sit on top of the first one. */
static struct view *menu_page;
static int menu_piece;

static void clear_menu(void)
{
	if (menu_page)
		show(menu_page, &menu_piece);
}

/* Pick one of n named values; -1 if closed. */
static int pick(const char *title, const char **names, int n, int cur, int *key)
{
	clear_menu();
	return menu_run(title, names, n, cur, key);
}

/* Text: size, typeface, alignment, the book's own style, margins, spacing.
 * Returns the place after laying out again; *key gets the closing key. */
static fz_location text_menu(fz_location loc, int *key)
{
	enum { T_FONT, T_FACE, T_ALIGN, T_STYLE, T_MARGIN, T_SPACING };
	char items[6][64], lines[SET_FONTS][16];
	const char *ptr[6], *names[SET_FONTS];
	int r, i, *field = NULL, reopen = 0, v;

	snprintf(items[T_FONT], 64, "%s: %d px", tr("Font size"), set_font_px[set.font]);
	snprintf(items[T_FACE], 64, "%s: %s", tr("Typeface"), tr(face_names[set.face]));
	snprintf(items[T_ALIGN], 64, "%s: %s", tr("Alignment"), tr(align_names[set.align]));
	snprintf(items[T_STYLE], 64, "%s: %s", tr("Book's own style"), tr(set.book_style ? "on" : "off"));
	snprintf(items[T_MARGIN], 64, "%s: %s", tr("Margins"), tr(margin_names[set.margin]));
	snprintf(items[T_SPACING], 64, "%s: %s", tr("Line spacing"), tr(spacing_names[set.spacing]));
	for (i = 0; i < 6; i++)
		ptr[i] = items[i];
	clear_menu();
	if ((r = menu_run_w("Text", ptr, 6, 0, key, MENU_WIDE)) < 0)
		return loc;
	switch (r) {
	case T_FONT:
		for (i = 0; i < SET_FONTS; i++)
			snprintf(lines[i], sizeof lines[i], "%d px", set_font_px[i]), names[i] = lines[i];
		v = pick("Font size", names, SET_FONTS, set.font, key), field = &set.font;
		break;
	case T_FACE:
		v = pick("Typeface", face_names, FACES, set.face, key), field = &set.face, reopen = 1;
		break;
	case T_ALIGN:
		v = pick("Alignment", align_names, ALIGNS, set.align, key), field = &set.align, reopen = 1;
		break;
	case T_STYLE:
		v = !set.book_style, field = &set.book_style, reopen = 1;
		break;
	case T_MARGIN:
		v = pick("Margins", margin_names, SET_MARGINS, set.margin, key), field = &set.margin;
		reopen = v == 0 || set.margin == 0;    /* narrow changes the CSS too; the others only the layout */
		break;
	default:
		v = pick("Line spacing", spacing_names, SET_SPACINGS, set.spacing, key), field = &set.spacing;
		reopen = 1;
		break;
	}
	if (v < 0 || v == *field)
		return loc;
	*field = v;
	settings_save();
	return relayout(loc, reopen);
}

/* Returns the new location, or loc. *quit gets KHOME/KBACK/KPOWER/KNONE to
 * leave the book, -1 to stay; *changed = 1 when the page must be drawn again. */
static fz_location book_menu(fz_location loc, int *quit, int *changed)
{
	char items[16][64];
	const char *ptr[16];
	enum act act[16];
	int n = 0, key, r, i, here = mark_at(loc), nlinks = 0;
	struct pick *links = malloc(LINKS_MAX * sizeof *links);

	*quit = -1;                                /* stay in the book */
	*changed = 1;                              /* the menu was drawn over the page */
#define ADD(a, ...) (snprintf(items[n], sizeof items[n], __VA_ARGS__), act[n] = a, ptr[n] = items[n], n++)
	if (R.ntoc)
		ADD(A_TOC, "%s", "Contents");
	ADD(A_GOTO, "%s", "Go to %");
	ADD(A_MARK, "%s", here >= 0 ? "Remove bookmark" : "Add bookmark");
	if (R.nmarks)
		ADD(A_MARKS, "%s", "Bookmarks");
	ADD(A_TIME, "%s", "Time left");
	if (R.reflow)
		ADD(A_TEXT, "%s", "Text");
	ADD(A_NIGHT, "%s: %s", tr("Night mode"), tr(set.night ? "on" : "off"));
	ADD(A_STATUS, "%s: %s", tr("Status bar"), tr(set.status_bar ? "on" : "off"));
	if (links && menu_page && (nlinks = page_links(menu_page, menu_piece, links)))
		ADD(A_LINKS, "%s", "Notes and links");
	free(links);
	ADD(A_HL, "%s", "Highlight");
	if (R.nhls)
		ADD(A_HLS, "%s", "Highlights");
	ADD(A_SHOT, "%s", "Screenshot");
	ADD(A_CLOSE, "%s", "Back to books");
#undef ADD
	r = menu_run(R.title, ptr, n, 0, &key);
	if (r < 0) {
		if (key == KHOME || key == KPOWER || key == KNONE)
			*quit = key;
		return loc;
	}
	switch (act[r]) {
	case A_TOC: {
		const char **names = malloc(R.ntoc * sizeof *names);
		static char (*buf)[176];
		int cur = toc_current(loc);
		if (!names)
			break;
		buf = realloc(buf, R.ntoc * sizeof *buf);
		if (!buf) {
			free(names);
			break;
		}
		for (i = 0; i < R.ntoc; i++) {
			snprintf(buf[i], sizeof buf[i], "%*s%s", 3 * (R.toc[i].depth < 4 ? R.toc[i].depth : 4), "",
			         R.toc[i].title);
			names[i] = buf[i];
		}
		clear_menu();
		r = menu_run_w(tr("Contents"), names, R.ntoc, cur < 0 ? 0 : cur, &key, MENU_WIDE);
		free(names);
		if (r >= 0)
			loc = toc_target(r);
		break;
	}
	case A_GOTO:
		clear_menu();
		r = pick_number(tr("Go to %"), "%d%%", percent_of(loc), 0, 100, 10, &key);
		if (r >= 0)
			loc = location_at_percent(r);
		break;
	case A_MARK:
		if (here >= 0)
			mark_remove(here);
		else
			mark_add(loc);
		break;
	case A_MARKS: {
		char lines[BOOKMARK_MAX][140];
		const char *names[BOOKMARK_MAX];
		for (i = 0; i < R.nmarks; i++) {
			snprintf(lines[i], sizeof lines[i], "%d%%  %s", R.marks[i].percent, R.marks[i].label);
			names[i] = lines[i];
		}
		clear_menu();
		r = menu_run_w(tr("Bookmarks"), names, R.nmarks, 0, &key, MENU_WIDE);
		if (r >= 0)
			loc = from_frac(R.marks[r].chapter, R.marks[r].frac);
		break;
	}
	case A_TIME: {
		char ch[32], bk[32] = "", l1[64], l2[64], l3[64];
		const char *lines[3] = { l1, l2, l3 };
		fmt_time(chapter_pages(loc.chapter) - loc.page - 1, ch, sizeof ch);
		if (R.all_counted)
			fmt_time(total_pages() - page_index(loc) - 1, bk, sizeof bk);
		snprintf(l1, sizeof l1, "%s: %s", tr("This chapter"), ch);
		snprintf(l2, sizeof l2, "%s: %s", tr("The whole book"), bk[0] ? bk : tr("still counting pages"));
		snprintf(l3, sizeof l3, tr("At %d seconds a page"), speed_ms / 1000);
		clear_menu();
		key = gfx_info("Time left", lines, 3);
		r = 0;
		break;
	}
	case A_TEXT:
		loc = text_menu(loc, &key);
		r = 0;
		break;
	case A_NIGHT:
		set.night = !set.night;
		settings_save();
		break;
	case A_STATUS:
		set.status_bar = !set.status_bar;
		settings_save();
		loc = relayout(loc, 0);
		break;
	case A_LINKS: {
		int q;
		fz_location to;
		clear_menu();
		to = links_pick(menu_page, &menu_piece, &q);
		if (q >= 0)
			*quit = q;
		else if (to.chapter >= 0) {
			trail_push(&R.trail, loc.chapter, loc.page, menu_piece);   /* Back comes here again */
			loc = to;
		}
		return loc;
	}
	case A_HL: {
		int q;
		clear_menu();
		highlight_pick(menu_page, &menu_piece, loc, &q);
		if (q >= 0)
			*quit = q;
		return loc;                            /* changed: the page is drawn again, highlighted */
	}
	case A_HLS: {
		static const char *what[] = { "Go to", "Remove highlight" };
		char lines[HIGHLIGHT_MAX][140];
		const char *names[HIGHLIGHT_MAX];
		for (i = 0; i < R.nhls; i++) {
			snprintf(lines[i], sizeof lines[i], "%d%%  %s", R.hls[i].percent, R.hls[i].text);
			names[i] = lines[i];
		}
		clear_menu();
		r = menu_run_w(tr("Highlights"), names, R.nhls, 0, &key, MENU_WIDE);
		if (r >= 0) {
			int h = r;
			clear_menu();
			r = menu_run(tr("Highlights"), what, 2, 0, &key);
			if (r == 0)
				loc = from_frac(R.hls[h].chapter, R.hls[h].frac);
			else if (r == 1) {
				memmove(&R.hls[h], &R.hls[h + 1], (R.nhls - h - 1) * sizeof *R.hls);
				R.nhls--;
				hls_save();                    /* the clipping file keeps it, like the Kindle */
			}
			r = 0;
		}
		break;
	}
	case A_SHOT: {
		const char *name, *lines[1];
		char l[300];
		clear_menu();                          /* the page without the menu */
		name = screenshot();
		snprintf(l, sizeof l, "%s", name ? name : tr("could not be saved"));
		lines[0] = l;
		key = gfx_info("Screenshot", lines, 1);
		r = 0;
		break;
	}
	case A_CLOSE:
		*quit = KBACK;
		return loc;
	}
	if ((key == KHOME || key == KPOWER || key == KNONE) && (r < 0 || act[r] == A_TIME ||
	    act[r] == A_SHOT || act[r] == A_TEXT))
		*quit = key == KNONE && !usb_online() ? -1 : key;
	return loc;
}

/* ---- the reading loop ------------------------------------------------------- */

/* ---- the pages kept ready: the one shown, the next and the previous ------- */

#define VIEWS 3
static struct view vw[VIEWS];

/* The kept page at loc, or -1. */
static int view_find(fz_location loc)
{
	int i;

	for (i = 0; i < VIEWS; i++)
		if (vw[i].pm && same(vw[i].loc, loc))
			return i;
	return -1;
}

static void views_drop(void)
{
	int i;

	for (i = 0; i < VIEWS; i++)
		view_drop(&vw[i]);
}

/* A slot for a new page: one holding neither keep1 nor keep2 (slots). */
static int view_free(int keep1, int keep2)
{
	int i;

	for (i = 0; i < VIEWS; i++)
		if (i != keep1 && i != keep2)
			return i;
	return 0;
}

/* The slot showing loc: kept if it is ready, else rendered now in a slot
 * other than old (the page being left, which is often the next one back). */
static int view_show(fz_location loc, int old)
{
	int i = view_find(loc);

	if (i >= 0)
		return i;
	i = view_free(old, -1);
	TIMED("prepare", prepare(loc, &vw[i]));
	return i;
}

/* While the page in slot c is read: render the page after it, then the one
 * before, unless they are kept already. Called after the panel refresh has
 * started, so this work overlaps it. */
static void views_ahead(int c)
{
	fz_location loc = vw[c].loc, next = loc, prev = loc;
	int ia, ib;

	fz_try(ctx) {
		next = fz_next_page(ctx, R.doc, loc);
		prev = fz_previous_page(ctx, R.doc, loc);
	}
	fz_catch(ctx)
		logmsg("turn: %s", fz_caught_message(ctx));
	ia = same(next, loc) ? c : view_find(next);
	ib = same(prev, loc) ? c : view_find(prev);
	if (ia < 0)                                /* first the page after: the usual way */
		TIMED("prepare next", prepare(next, &vw[ia = view_free(c, ib)]));
	if (ib < 0)
		TIMED("prepare prev", prepare(prev, &vw[view_free(c, ia)]));
}

/* Which way key turns the page: 1 forward, -1 back, 0 neither. */
static int turn_dir(int key)
{
	if (key == KNEXT || key == KDOWN || key == KOK || (key == KRIGHT && set.lr_keys == LR_PAGE))
		return 1;
	if (key == KPREV || key == KUP || (key == KLEFT && set.lr_keys == LR_PAGE))
		return -1;
	return 0;
}

/* Page turns that arrived while the panel was busy: n more steps in the
 * same direction are taken together, and only the last page is drawn. A
 * key of another kind is kept in *pending for the next round. */
static int queued_turns(int dir, int *pending)
{
	int n = 0, k;

	while ((k = input_next(0)) != KNONE) {
		if (turn_dir(k) == dir) {
			n++;
			continue;
		}
		*pending = k;
		break;
	}
	return n;
}

/* Returns the key that closed the book: KBACK (back where it was opened),
 * KHOME, KPOWER, or KNONE when the USB cable was plugged in. */
int reader_run(const char *name)
{
	char full[512];
	fz_location loc = { 0, 0 }, next;
	struct pos saved;
	int turns = -1, key, redraw = 1, moved = 1, piece = 0, t0 = 0, quit, changed, full_flash = 0, c, i;
	int pending = KNONE;                       /* a key read while gathering page turns */
	int shown_at = ms_now(), idle_from;

	snprintf(full, sizeof full, "%s/%s", USERSTORE_MNT, name);
	memset(&R, 0, sizeof R);
	pos_dirty = pos_turns = 0;
	pos_written = -POS_SAVE_MS;                /* the first position is written at once */
	R.name = name;
	R.path = full;
	if (open_doc()) {
		gfx_message("This book could not be opened.");
		input_next(3000);
		return KBACK;
	}
	speed_load();
	if (fz_lookup_metadata(ctx, R.doc, FZ_META_INFO_TITLE, R.title, sizeof R.title) <= 0) {
		const char *base = strrchr(name, '/');
		char *dot;
		snprintf(R.title, sizeof R.title, "%s", base ? base + 1 : name);
		if ((dot = strrchr(R.title, '.')))
			*dot = 0;
	}
	toc_load();
	marks_load();
	hls_load();
	if (pos_load(POS_FILE, name, &saved) && saved.chapter >= 0 && saved.chapter < R.nch) {
		loc.chapter = saved.chapter;
		if (saved.layout == R.layout || saved.frac < 0)
			loc.page = saved.page;
		else
			loc.page = pos_frac_page(saved.frac, chapter_pages(loc.chapter));   /* other font */
		if (loc.page < 0 || loc.page >= chapter_pages(loc.chapter))
			loc = fz_make_location(0, 0);      /* book changed since last time */
	}
	for (i = 0; i < VIEWS; i++) {
		vw[i].pm = NULL;
		view_drop(&vw[i]);
	}
	c = view_show(loc, -1);
	reader_open = 1;
	mem_log("book open");

	for (;;) {
		if (redraw) {
			int every = set.night ? 1 : set_refresh_pages[set.refresh];   /* night: a clean white */
			show(&vw[c], &piece);
			disp_flush(full_flash || (moved && ++turns % every == 0));   /* flash on open, then every Nth page */
			shown_at = ms_now();
			full_flash = 0;
			if (t0 && ms_now() - t0 > 400)
				logmsg("slow turn %d/%d: %d ms", loc.chapter, loc.page, ms_now() - t0);
			views_ahead(c);                    /* the next and previous pages, while this one is read */
			if (moved)
				TIMED("save_position", save_position(loc));
			moved = 0;
		}
		/* wait for a key; meanwhile count the pages of one chapter at a time.
		 * Counting lays out a whole chapter and holds the next key until it
		 * is done, so it waits until the reader has paused for a moment. */
		idle_from = ms_now();
		for (key = pending, pending = KNONE; key == KNONE;) {
			int left = COUNT_IDLE_MS - (ms_now() - idle_from);
			key = input_next(R.all_counted ? POLL_MS : left > 0 ? left : 0);
			if (key != KNONE || usb_online())
				break;
			if (R.all_counted || left > 0)
				continue;
			int counted;
			TIMED("count_step", counted = count_step());
			if (counted && set.status_bar) {   /* page numbers are known now */
				status_bar(vw[c].loc);
				disp_area(0, SCREEN_H - STATUS_H, SCREEN_W, STATUS_H);
			}
		}
		if (key == KBACK && R.trail.n) {       /* back from a followed link */
			struct trail_stop st;
			trail_pop(&R.trail, &st);
			loc = fz_make_location(st.chapter, st.page);
			piece = st.piece;
			c = view_show(loc, c);
			redraw = moved = 1;
			continue;
		}
		if (key == KNONE || key == KHOME || key == KPOWER || key == KBACK)
			break;
		if (key == KNEXT || key == KDOWN || key == KOK)   /* time spent on the page just read */
			speed_add(ms_now() - shown_at);
		t0 = ms_now();
		next = loc;
		redraw = 0;
		if (key == KMENU) {
			menu_page = &vw[c];
			menu_piece = piece;
			next = book_menu(loc, &quit, &changed);
			menu_page = NULL;
			t0 = ms_now();                     /* "slow turn" times the page, not the reader in the menu */
			if (quit >= 0) {
				key = quit;
				break;
			}
			if (next.chapter < 0) {            /* could not reopen the book */
				key = KBACK;
				break;
			}
			if (changed || !same(next, loc)) {
				views_drop();                  /* the layout may have changed */
				loc = next;
				piece = 0;
				c = view_show(loc, -1);
				redraw = 1;
				moved = 1;
				full_flash = 1;                /* clear the menu cleanly */
			}
			continue;
		}
		if ((key == KLEFT || key == KRIGHT) && set.lr_keys == LR_CHAPTER) {
			next = chapter_jump(loc, key == KRIGHT ? 1 : -1);
			if (!same(next, loc)) {
				loc = next;
				piece = 0;
				c = view_show(loc, c);
				redraw = moved = 1;
			}
			continue;
		}
		if (turn_dir(key)) {
			int dir = turn_dir(key), steps = 1 + queued_turns(dir, &pending), pc = piece, first = 1;
			fz_location at = loc, step;
			for (i = 0; i < steps; i++) {      /* pieces of a PDF page count only on this page */
				if (first && dir > 0 && pc < vw[c].n - 1) {
					pc++;
					continue;
				}
				if (first && dir < 0 && pc > 0) {
					pc--;
					continue;
				}
				step = at;
				fz_try(ctx)
					step = dir > 0 ? fz_next_page(ctx, R.doc, at) : fz_previous_page(ctx, R.doc, at);
				fz_catch(ctx)
					logmsg("turn: %s", fz_caught_message(ctx));
				if (same(step, at))
					break;                     /* the first or last page */
				at = step;
				pc = dir > 0 ? 0 : -1;         /* back: the last piece */
				first = 0;
			}
			if (steps > 1)
				logmsg("%d page turns at once", steps);
			moved = !same(at, loc);
			redraw = moved || pc != piece;
			piece = pc;
			if (moved) {
				loc = at;
				c = view_show(loc, c);         /* usually ready: rendered while reading */
			}
		}
	}
	mem_log("book closed");                    /* the peak covers the whole reading */
	views_drop();
	reader_flush();
	free(R.toc);
	close_doc();
	speed_save();
	reader_open = 0;
	return key;
}
