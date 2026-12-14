/* Drawing into the 8-bit gray screen buffer. Text goes through MuPDF's
 * built-in base-14 font so no font files are needed on the device. */
#include <stdio.h>
#include <string.h>
#include <time.h>
#include "lectio.h"
#include "clock.h"

static fz_font *font, *bold, *sym;
static fz_font *serif, *serif_bold, *serif_it;   /* the Codex theme: Times */
static fz_pixmap *screen_pm;                   /* the screen buffer as a MuPDF pixmap, made once */

void gfx_init(void)
{
	const unsigned char *data;
	int len;

	screen_pm = fz_new_pixmap_with_data(ctx, fz_device_gray(ctx), SCREEN_W, SCREEN_H, NULL, 0, SCREEN_W, screen);
	font = fz_new_base14_font(ctx, FONT_NAME);
	bold = fz_new_base14_font(ctx, FONT_NAME "-Bold");
	serif = fz_new_base14_font(ctx, "Times-Roman");
	serif_bold = fz_new_base14_font(ctx, "Times-Bold");
	serif_it = fz_new_base14_font(ctx, "Times-Italic");
	if ((data = fz_lookup_noto_symbol2_font(ctx, &len)))   /* chess pieces */
		sym = fz_new_font_from_memory(ctx, "NotoSansSymbols2", data, len, 0, 0);
	else
		logmsg("no symbol font: chess pieces are letters");
}

/* The Codex theme sets every interface text in Times: the sans fonts
 * become their serif twins (the chess symbols stay). */
static fz_font *pick(fz_font *f)
{
	if (!CODEX)
		return f;
	return f == font ? serif : f == bold ? serif_bold : f;
}

static int text_w_as_is(fz_font *f, const char *s, int px)
{
	float w = 0;

	f = pick(f);
	int c;

	while (*s) {
		s += fz_chartorune(&c, s);
		w += fz_advance_glyph(ctx, f, fz_encode_character(ctx, f, c), 0);
	}
	return (int)(w * px + 0.5f);
}

static int text_w(fz_font *f, const char *s, int px)
{
	return text_w_as_is(f, tr(s), px);
}

int gfx_text_w(const char *s, int px)
{
	return text_w(font, s, px);
}

int gfx_text_w_bold(const char *s, int px)
{
	return text_w(bold, s, px);
}

static void draw_text(fz_font *font, int x, int baseline, int px, int gray, const char *s)
{
	float col = gray / 255.0f;
	fz_device *dev = fz_new_draw_device(ctx, fz_identity, screen_pm);
	fz_text *t = fz_new_text(ctx);

	font = pick(font);
	/* glyphs are y-up, the screen is y-down */
	fz_show_string(ctx, t, font, fz_make_matrix(px, 0, 0, -px, x, baseline), s,
	               0, 0, FZ_BIDI_LTR, FZ_LANG_UNSET);
	fz_fill_text(ctx, dev, t, fz_identity, fz_device_gray(ctx), &col, 1, fz_default_color_params);
	fz_close_device(ctx, dev);
	fz_drop_device(ctx, dev);
	fz_drop_text(ctx, t);
}

void gfx_text(int x, int baseline, int px, int gray, const char *s)
{
	draw_text(font, x, baseline, px, gray, tr(s));
}

void gfx_text_bold(int x, int baseline, int px, int gray, const char *s)
{
	draw_text(bold, x, baseline, px, gray, tr(s));
}

/* One symbol-font glyph centred on (cx, cy); -1 if there is no symbol font. */
int gfx_symbol(int cx, int cy, int px, int gray, int rune)
{
	char s[8];
	fz_rect r;

	if (!sym)
		return -1;
	r = fz_bound_glyph(ctx, sym, fz_encode_character(ctx, sym, rune), fz_make_matrix(px, 0, 0, -px, 0, 0));
	s[fz_runetochar(s, rune)] = 0;
	draw_text(sym, cx - (int)((r.x0 + r.x1) / 2), cy - (int)((r.y0 + r.y1) / 2), px, gray, s);
	return 0;
}

/* Draw s as it is (no tr()), cutting it down to "..." if wider than maxw. */
static void text_fit_as_is(fz_font *f, int x, int baseline, int px, int gray, const char *s, int maxw)
{
	char buf[256], src[256];
	size_t n;

	snprintf(src, sizeof src, "%s", s);
	s = src;
	n = strlen(s);
	if (n > sizeof buf - 4)
		n = sizeof buf - 4;
	else if (text_w_as_is(f, s, px) <= maxw) {
		draw_text(f, x, baseline, px, gray, s);
		return;
	}
	{                                          /* the longest start that fits with "...": */
		size_t lo = 0, hi = n;                 /* the width grows with the length, so halve */
		while (lo < hi) {
			size_t mid = (lo + hi + 1) / 2, m = mid;
			while (m > 0 && (s[m] & 0xC0) == 0x80)   /* stay on a UTF-8 boundary */
				m--;
			memcpy(buf, s, m);
			strcpy(buf + m, "...");
			if (text_w_as_is(f, buf, px) <= maxw)
				lo = mid;
			else
				hi = mid - 1;
		}
		n = lo;
		while (n > 0 && (s[n] & 0xC0) == 0x80)
			n--;
	}
	memcpy(buf, s, n);
	strcpy(buf + n, "...");
	draw_text(f, x, baseline, px, gray, buf);
}

/* Draw s, translated, cutting it down to "..." if wider than maxw. */
static void text_fit(fz_font *f, int x, int baseline, int px, int gray, const char *s, int maxw)
{
	text_fit_as_is(f, x, baseline, px, gray, tr(s), maxw);
}

int gfx_text_w_as_is(const char *s, int px, int heavy)
{
	return text_w_as_is(heavy ? bold : font, s, px);
}

void gfx_text_fit_as_is(int x, int baseline, int px, int gray, const char *s, int maxw, int heavy)
{
	text_fit_as_is(heavy ? bold : font, x, baseline, px, gray, s, maxw);
}

void gfx_text_fit(int x, int baseline, int px, int gray, const char *s, int maxw)
{
	text_fit(font, x, baseline, px, gray, s, maxw);
}

void gfx_text_fit_bold(int x, int baseline, int px, int gray, const char *s, int maxw)
{
	text_fit(bold, x, baseline, px, gray, s, maxw);
}

/* ---- capitals with letter spacing (tactical theme) --------------------------- */

static int runes(const char *s)
{
	int n = 0, c;

	while (*s)
		s += fz_chartorune(&c, s), n++;
	return n;
}

/* s as it is, each glyph `track` px further than the last. */
static void draw_tracked(fz_font *f, int x, int baseline, int px, int gray, const char *s, int track)
{
	float col = gray / 255.0f, pen = (float)x;
	fz_device *dev = fz_new_draw_device(ctx, fz_identity, screen_pm);
	fz_text *t = fz_new_text(ctx);
	int c, g;

	f = pick(f);
	while (*s) {
		s += fz_chartorune(&c, s);
		g = fz_encode_character(ctx, f, c);
		fz_show_glyph(ctx, t, f, fz_make_matrix(px, 0, 0, -px, pen, baseline), g, c, 0, 0,
		              FZ_BIDI_LTR, FZ_LANG_UNSET);
		pen += fz_advance_glyph(ctx, f, g, 0) * px + track;
	}
	fz_fill_text(ctx, dev, t, fz_identity, fz_device_gray(ctx), &col, 1, fz_default_color_params);
	fz_close_device(ctx, dev);
	fz_drop_device(ctx, dev);
	fz_drop_text(ctx, t);
}

static int caps_w_as_is(const char *up, int px, int track)
{
	int n = runes(up);

	return text_w_as_is(CODEX ? font : bold, up, px) + (n > 1 ? (n - 1) * track : 0);
}

/* Width of s translated, in bold capitals spaced by track. */
int gfx_caps_w(const char *s, int px, int track)
{
	char up[256];

	lang_upper(tr(s), up, sizeof up);
	return caps_w_as_is(up, px, track);
}

/* s translated, in bold capitals spaced by track (Codex: roman, as small
 * capitals in a book); if it does not fit in maxw the spacing goes, then
 * the end ("..."). Returns the width drawn. */
int gfx_caps(int x, int baseline, int px, int gray, const char *s, int maxw, int track)
{
	char up[256];
	fz_font *f = CODEX ? font : bold;
	int w;

	lang_upper(tr(s), up, sizeof up);
	if ((w = caps_w_as_is(up, px, track)) <= maxw) {
		draw_tracked(f, x, baseline, px, gray, up, track);
		return w;
	}
	text_fit_as_is(f, x, baseline, px, gray, up, maxw);
	w = text_w_as_is(f, up, px);
	return w < maxw ? w : maxw;
}

/* ---- Codex pieces: italic, the ribbon, the fleuron, dotted leaders ---------- */

int gfx_text_w_italic(const char *s, int px)
{
	return text_w_as_is(serif_it, tr(s), px);
}

void gfx_text_fit_italic(int x, int baseline, int px, int gray, const char *s, int maxw)
{
	text_fit_as_is(serif_it, x, baseline, px, gray, tr(s), maxw);
}

/* A bookmark ribbon hanging from y, h long, its foot cut in a V. */
void gfx_ribbon(int x, int y, int h, int gray)
{
	int i, w = 10, v = 6;

	gfx_fill(x, y, w, h - v, gray);
	for (i = 0; i < v; i++) {                  /* the two tails, narrowing to the notch */
		int side = (w / 2) * (v - i) / v;
		gfx_fill(x, y + h - v + i, side, 1, gray);
		gfx_fill(x + w - side, y + h - v + i, side, 1, gray);
	}
}

/* ❦ centred on (cx, cy), or a small lozenge if the symbol font lacks it. */
void gfx_fleuron(int cx, int cy, int px, int gray)
{
	int i;

	if (sym && fz_encode_character(ctx, sym, 0x2766) && !gfx_symbol(cx, cy, px, gray, 0x2766))
		return;
	for (i = 0; i <= px / 4; i++) {
		gfx_fill(cx - i, cy - px / 4 + i, 2 * i + 1, 1, gray);
		gfx_fill(cx - i, cy + px / 4 - i, 2 * i + 1, 1, gray);
	}
}

/* An index's dotted leader from x0 to x1 on baseline y. */
void gfx_leader(int x0, int x1, int y, int gray)
{
	for (x0 += 4; x0 + 2 <= x1 - 4; x0 += 7)
		gfx_fill(x0, y - 2, 2, 2, gray);
}

/* Mark the chosen row of a list or a menu: a black card (classic,
 * tactical) or a ribbon at its left (Codex). Returns the text colour. */
int gfx_select(int x, int y, int w, int h, int r)
{
	if (CODEX) {
		gfx_ribbon(x + 1, y + 2, h - 4, 0);
		return 0;
	}
	gfx_shape(x, y, w, h, r, 0);
	return 255;
}

/* White spaced capitals on a black plate with cut corners, the tactical
 * label (the day on Home, screen titles); x < 0 centres it. Its height. */
int gfx_plate(int x, int y, int px, const char *s, int track)
{
	int h = px + 14, w = gfx_caps_w(s, px, track) + 22;

	if (w > SCREEN_W - 2 * UI_SIDE)
		w = SCREEN_W - 2 * UI_SIDE;
	if (x < 0)
		x = (SCREEN_W - w) / 2;
	gfx_cut(x, y, w, h, 7, 7, 0);
	gfx_caps(x + 11, y + h / 2 + px / 3 + 1, px, 255, s, w - 22, track);
	return h;
}

/* Full-screen one-line notice (USB, errors). */
void gfx_message(const char *s)
{
	int px = HEADER_PX * 2 / 3, x = (SCREEN_W - gfx_text_w(s, px)) / 2;

	gfx_fill(0, 0, SCREEN_W, SCREEN_H, 255);
	if (x < GRID_MARGIN)
		x = GRID_MARGIN;
	gfx_text_fit(x, SCREEN_H / 2, px, 0, s, SCREEN_W - 2 * GRID_MARGIN);
	disp_flush(1);
}

int key_wait(void)
{
	int k;

	while ((k = input_next(POLL_MS)) == KNONE)
		if (usb_online())
			return KNONE;
	return k;
}

/* ---- RoundedRaff-style pieces ------------------------------------------------ */

/* Battery icon and "78%" in fg ending at x_right, vertically centred on cy.
 * Tactical: the charge in four cells, like a gauge. */
/* Returns the left edge of what it drew (x_right with no battery). */
static int battery_draw(int x_right, int cy, int fg)
{
	int pct, mah, ma, bw = 22, bh = 12, x, tw, i;
	char s[8];

	if (battery_read(&pct, &mah, &ma))
		return x_right;
	snprintf(s, sizeof s, "%d%%", pct);
	tw = gfx_text_w_bold(s, UI_SMALL_PX);
	if (TACTICAL) {                           /* tactical: "78%" before the icon */
		x = x_right - bw - 2;
		gfx_text_bold(x - 6 - tw, cy + UI_SMALL_PX / 3, UI_SMALL_PX, fg, s);
	} else {
		gfx_text_bold(x_right - tw, cy + UI_SMALL_PX / 3, UI_SMALL_PX, fg, s);
		x = x_right - tw - 6 - bw - 2;
	}
	gfx_frame(x, cy - bh / 2, bw, bh, CODEX ? 1 : 2, fg);
	gfx_fill(x + bw, cy - bh / 4, 2, bh / 2, fg);
	if (!TACTICAL) {
		gfx_fill(x + 3, cy - bh / 2 + 3, (bw - 6) * pct / 100, bh - 6, fg);
		return x < x_right - tw ? x : x_right - tw;
	}
	for (i = 0; i < (pct + 24) / 25 && i < 4; i++)  /* 1..25% one cell, 76..100% four */
		gfx_fill(x + 3 + i * 4, cy - bh / 2 + 3, 3, bh - 6, fg);
	return x - 6 - tw;
}

void gfx_battery(int x_right, int cy)
{
	battery_draw(x_right, cy, 0);
}

/* The tactical mark: two rank chevrons in gray, centred on (cx, cy), 23 px
 * wide at scale 1. */
static void chevrons(int cx, int cy, int scale, int gray)
{
	int dx, k, a = 11 * scale;

	for (k = 0; k < 2; k++)
		for (dx = -a; dx <= a; dx++)
			gfx_fill(cx + dx, cy - 9 * scale + k * 8 * scale + (dx < 0 ? -dx : dx) * 6 / 10, 1, 4 * scale, gray);
}

/* Screen header: bold title on the left, battery on the right.
 * Tactical: a black band with the mark, a hairline, the title in spaced
 * capitals and the battery in white; under it a rule with a short notch. */
void gfx_header(const char *title)
{
	int band = UI_HEADER_H - 12, cy = band / 2, tx = UI_SIDE + 36;

	if (CODEX) {                               /* centred small capitals between fleurons, */
		int px = UI_TITLE_PX - 4, maxw = SCREEN_W - 2 * UI_SIDE - 200, tw;   /* a double rule under */
		tw = gfx_caps_w(title, px, 3);
		tw = tw < maxw ? tw : maxw;
		gfx_caps((SCREEN_W - tw) / 2, 33, px, 0, title, maxw, 3);
		gfx_fleuron((SCREEN_W - tw) / 2 - 22, 27, 16, 0);
		gfx_fleuron((SCREEN_W + tw) / 2 + 22, 27, 16, 0);
		gfx_fill(UI_SIDE, 44, SCREEN_W - 2 * UI_SIDE, 2, 0);
		gfx_fill(UI_SIDE, 49, SCREEN_W - 2 * UI_SIDE, 1, 0);
		gfx_battery(SCREEN_W - UI_SIDE, 26);
		return;
	}
	if (!TACTICAL) {
		gfx_text_fit_bold(UI_SIDE, UI_HEADER_H / 2 + UI_TITLE_PX / 3 - 2, UI_TITLE_PX, 0, title,
		                  SCREEN_W - 2 * UI_SIDE - 90);
		gfx_battery(SCREEN_W - UI_SIDE, UI_HEADER_H / 2 - 2);
		gfx_round(UI_SIDE, UI_HEADER_H - 6, SCREEN_W - 2 * UI_SIDE, 2, 1, 170);   /* a soft rule */
		return;
	}
	{                                          /* tactical: a light band; the mark, the section's */
		const char *code = gfx_section_code(title);   /* code on a plate, the title; the time and */
		int left = battery_draw(SCREEN_W - UI_SIDE, cy, 0), px = 11;   /* the battery on the right */
		time_t t = time(NULL);
		struct tm *tm = localtime(&t);
		char hm[8];
		if (clock_valid((long long)t) && tm) {
			int hw;
			snprintf(hm, sizeof hm, "%02d:%02d", tm->tm_hour, tm->tm_min);
			hw = gfx_text_w_bold(hm, UI_SMALL_PX);
			left -= 14 + hw;
			gfx_text_bold(left, cy + UI_SMALL_PX / 3, UI_SMALL_PX, 0, hm);
			gfx_fill(left + hw + 6, cy - 8, 1, 16, 0);
		}
		chevrons(UI_SIDE + 11, cy, 1, 0);
		gfx_fill(UI_SIDE + 28, cy - 12, 1, 24, 0);
		if (code) {
			int pw = gfx_caps_w(code, px, 2) + 14, ph = px + 10;
			gfx_cut(tx, cy - ph / 2, pw, ph, 5, 5, 0);
			gfx_caps(tx + 7, cy + px / 3 + 1, px, 255, code, pw, 2);
			tx += pw + 10;
		}
		gfx_caps(tx, cy + UI_TITLE_PX / 3 - 1, UI_TITLE_PX - 5, 0, title, left - 16 - tx, 2);
		gfx_fill(0, band + 3, SCREEN_W, 2, 0);
		gfx_fill(UI_SIDE, band + 3, 64, 5, 0);
	}
}


/* What the keys under the screen do. The Kindle 4 has, left to right:
 * Back, Keyboard, the 5-way, Menu, Home. NULL leaves a key unlabelled. */
void gfx_hints(const char *back, const char *center, const char *menu, const char *home)
{
	const char *label[4] = { back, center, menu, home };
	static const int px[4] = { 14, 222, 334, 472 };     /* left edge of each pill */
	int i, y = SCREEN_H - UI_HINTS_H + 6, h = UI_HINTS_H - 14;

	gfx_fill(0, SCREEN_H - UI_HINTS_H, SCREEN_W, UI_HINTS_H, 255);
	if (CODEX)                                 /* a hairline over the keys' words */
		gfx_fill(UI_SIDE, SCREEN_H - UI_HINTS_H + 2, SCREEN_W - 2 * UI_SIDE, 1, 0);
	for (i = 0; i < 4; i++) {
		int w = i == 1 ? 104 : 114, tw;
		if (!label[i])
			continue;
		if (CODEX) {                           /* italic words, no pills */
			int px_ = UI_SMALL_PX + 3;
			tw = gfx_text_w_italic(label[i], px_);
			gfx_text_fit_italic(px[i] + (w - (tw < w - 8 ? tw : w - 8)) / 2, y + h / 2 + px_ / 3, px_, 0,
			                    label[i], w - 8);
			continue;
		}
		if (TACTICAL) {                       /* black plate, white spaced capitals */
			int px_ = UI_SMALL_PX - 1;
			gfx_cut(px[i], y, w, h, 7, 7, 0);
			tw = gfx_caps_w(label[i], px_, 1);
			gfx_caps(px[i] + (w - (tw < w - 16 ? tw : w - 16)) / 2, y + h / 2 + px_ / 3, px_, 255,
			         label[i], w - 16, 1);
			continue;
		}
		gfx_round(px[i], y - 3, w, h + 4, (h + 4) / 2, i == 1 ? 0 : UI_TILE_GRAY);   /* OK's black */
		tw = gfx_text_w_bold(label[i], UI_SMALL_PX + 1);
		gfx_text_fit_bold(px[i] + (w - (tw < w - 16 ? tw : w - 16)) / 2, y + h / 2 + (UI_SMALL_PX + 1) / 3 - 1,
		                  UI_SMALL_PX + 1, i == 1 ? 255 : 0, label[i], w - 16);
	}
}

/* One list row: bold title, optional small subtitle and right-hand note.
 * The selected row is a black rounded card with white text. */
void gfx_row(int x, int y, int w, int h, const char *title, const char *sub, const char *note, int selected)
{
	int fg = selected ? 255 : 0, nw = note && *note ? gfx_text_w_bold(note, UI_SMALL_PX) + 14 : 0;
	int has_sub = sub && *sub;
	int base = has_sub ? y + h / 2 - 2 : y + h / 2 + UI_ROW_PX / 3;

	if (CODEX) {                               /* an index line: the ribbon marks the choice, */
		int tx = x + 22, tw;                   /* italic; dots lead to the note */
		if (selected)
			gfx_ribbon(x + 2, y + 2, h - 4, 0);
		nw = note && *note ? gfx_text_w_italic(note, UI_SMALL_PX + 3) + 10 : 0;
		if (selected)
			gfx_text_fit_italic(tx, base, UI_ROW_PX + 2, 0, title, w - 32 - nw);
		else
			gfx_text_fit(tx, base, UI_ROW_PX + 2, 0, title, w - 32 - nw);
		if (has_sub)
			gfx_text_fit_italic(tx, y + h / 2 + UI_SMALL_PX + 5, UI_SMALL_PX + 2, 0, sub, w - 32 - nw);
		if (nw) {
			int ta = gfx_text_w(title, UI_ROW_PX + 2), tb = gfx_text_w_italic(title, UI_ROW_PX + 2);
			tw = ta > tb ? ta : tb;                /* the dots stay put when the choice moves */
			if (tx + tw < x + w - nw - 8)
				gfx_leader(tx + tw, x + w - nw - 4, base, 0);
			gfx_text_fit_italic(x + w - nw + 4, base, UI_SMALL_PX + 3, 0, note, nw);
		}
		return;
	}
	if (selected)
		gfx_shape(x, y, w, h, UI_ROW_R, 0);
	else if (TACTICAL)                        /* tactical: a hairline between rows */
		gfx_fill(x + 10, y + h + 2, w - 20, 1, 0);
	if (TACTICAL)                             /* tactical: titles in roman, as on Home */
		gfx_text_fit(x + 16, base, UI_ROW_PX + 1, fg, title, w - 32 - nw);
	else
		gfx_text_fit_bold(x + 16, base, UI_ROW_PX, fg, title, w - 32 - nw);
	if (has_sub)
		gfx_text_fit(x + 16, y + h / 2 + UI_SMALL_PX + 4, UI_SMALL_PX, fg, sub, w - 32 - nw);
	if (nw && TACTICAL) {                      /* tactical: "27%" over a gauge of five cells */
		int pct;
		char c;
		if (sscanf(note, "%d%c", &pct, &c) == 2 && c == '%') {
			int gx = x + w - 16 - 5 * 9 + 1, gy = y + h / 2 + 4;
			gfx_text_bold(x + w - 16 - gfx_text_w_bold(note, UI_SMALL_PX - 1), y + h / 2 - 6,
			              UI_SMALL_PX - 1, fg, note);
			gfx_cells(gx, gy, 5, pct, fg);
			return;
		}
		gfx_caps(x + w - 16 - gfx_caps_w(note, UI_SMALL_PX - 2, 1), y + h / 2 + UI_SMALL_PX / 3,
		         UI_SMALL_PX - 2, fg, note, nw, 1);
		return;
	}
	if (nw && gfx_theme == LOOK_CLASSIC) {     /* classic: "27%" over a rounded bar, */
		int pct, bw = 64;                      /* other notes in a gray pill */
		char c;
		if (sscanf(note, "%d%c", &pct, &c) == 2 && c == '%') {
			int bx = x + w - 16 - bw;
			gfx_text_bold(x + w - 16 - gfx_text_w_bold(note, UI_SMALL_PX), y + h / 2 - 5, UI_SMALL_PX, fg, note);
			gfx_meter(bx, y + h / 2 + 5, bw, 10, pct, fg, 255 - fg);
			return;
		}
		gfx_pill_label(x + w - 12, y + h / 2, note, selected);
		return;
	}
	if (nw)
		gfx_text_bold(x + w - nw - 2, y + h / 2 + UI_SMALL_PX / 3, UI_SMALL_PX, fg, note);
}

/* A value in a pill, right edge at x_right, centred on cy: gray on white,
 * white on a chosen (black) row. Returns its width. */
int gfx_pill_label(int x_right, int cy, const char *s, int on_black)
{
	int px = UI_SMALL_PX, tw = gfx_text_w_bold(s, px), h = px + 13, w = tw + 22;

	if (w > SCREEN_W / 2)
		w = SCREEN_W / 2;
	gfx_round(x_right - w, cy - h / 2, w, h, h / 2, on_black ? 255 : UI_TILE_GRAY);
	gfx_text_fit_bold(x_right - w + 11, cy + px / 3, px, 0, s, w - 22);
	return w;
}

/* ---- popups: rounded frame, bold title, rows with a black selection card -- */

static void popup_frame(int x, int y, int w, int h, const char *title)
{
	if (CODEX) {                               /* a page in a double rule, the title in */
		int tw, maxw = w - 2 * UI_POPUP_PAD - 40;   /* small capitals over a hairline */
		gfx_fill(x, y, w, h, 255);
		gfx_frame(x, y, w, h, 2, 0);
		gfx_frame(x + 5, y + 5, w - 10, h - 10, 1, 0);
		tw = gfx_caps_w(title, MENU_PX - 8, 3);
		tw = tw < maxw ? tw : maxw;
		gfx_caps(x + (w - tw) / 2, y + MENU_ROW / 2 + 8, MENU_PX - 8, 0, title, maxw, 3);
		gfx_fill(x + w / 2 - 40, y + MENU_ROW - 8, 80, 1, 0);
		return;
	}
	if (TACTICAL) {                           /* black title band, cut corners */
		int band = MENU_ROW - 6, t = UI_FRAME + 1, c = 14;
		gfx_cut(x, y, w, h, c, c, 0);
		gfx_cut(x + t, y + band, w - 2 * t, h - band - t, 0, c - 2, 255);
		gfx_caps(x + UI_POPUP_PAD, y + band / 2 + (MENU_PX - 6) / 3 + 1, MENU_PX - 6, 255, title,
		         w - 2 * UI_POPUP_PAD - 30, 2);
		return;
	}
	gfx_round(x + 7, y + 7, w, h, UI_POPUP_R, 150);   /* a shadow: the box stands over the page */
	gfx_round_box(x, y, w, h, UI_POPUP_R, UI_FRAME, 0, 255);
	gfx_text_fit_bold(x + UI_POPUP_PAD, y + MENU_ROW / 2 + MENU_PX / 3 + 4, MENU_PX, 0, title,
	                  w - 2 * UI_POPUP_PAD - 20);
}

int menu_run_w(const char *title, const char **items, int n, int sel, int *key, int w)
{
	int rows = n < MENU_ROWS_MAX ? n : MENU_ROWS_MAX, top = 0;
	int rh = UI_MENU_ROW, h = MENU_ROW + rows * rh + UI_POPUP_PAD, x = (SCREEN_W - w) / 2,
	    y = (SCREEN_H - h) / 2, i, ry, first = 1;

	if (n <= 0)
		return -1;
	if (sel < 0 || sel >= n)
		sel = 0;
	for (;;) {
		if (sel < top)                     /* keep the selection in the window */
			top = sel;
		if (sel >= top + rows)
			top = sel - rows + 1;
		popup_frame(x, y, w, h, title);
		if (top > 0)                       /* tactical: on the black band */
			gfx_arrow(x + w - 28, y + 14, -1, TACTICAL ? 255 : 0);
		if (top + rows < n)
			gfx_arrow(x + w - 28, y + MENU_ROW - 22 - (TACTICAL ? 8 : 0), 1, TACTICAL ? 255 : 0);
		for (i = top; i < n && i < top + rows; i++) {
			ry = y + MENU_ROW + (i - top) * rh;
			if (CODEX) {                   /* a ribbon and italic for the choice */
				if (i == sel)
					gfx_ribbon(x + 12, ry + 6, rh - 12, 0);
				if (i == sel)
					gfx_text_fit_italic(x + UI_POPUP_PAD + 6, ry + rh / 2 + MENU_PX / 3, MENU_PX,
					                    0, items[i], w - 2 * UI_POPUP_PAD - 6);
				else
					gfx_text_fit(x + UI_POPUP_PAD + 6, ry + rh / 2 + MENU_PX / 3, MENU_PX - 1, 0,
					             items[i], w - 2 * UI_POPUP_PAD - 6);
				continue;
			}
			if (i == sel)
				gfx_shape(x + 10, ry + 3, w - 20, rh - 6, UI_ROW_R, 0);
			if (TACTICAL)                 /* tactical: entries in roman, as in Settings */
				gfx_text_fit(x + UI_POPUP_PAD, ry + rh / 2 + MENU_PX / 3, MENU_PX - 2,
				             i == sel ? 255 : 0, items[i], w - 2 * UI_POPUP_PAD);
			else
				gfx_text_fit_bold(x + UI_POPUP_PAD, ry + rh / 2 + MENU_PX / 3, MENU_PX,
				                  i == sel ? 255 : 0, items[i], w - 2 * UI_POPUP_PAD);
		}
		if (first)                         /* gray covers under the box: the 1-bit fast */
			disp_flush(0), first = 0;      /* waveform would leave them ghosting through */
		else
			disp_area(x, y, w, h);
		switch (*key = key_wait()) {
		case KUP:   sel = (sel + n - 1) % n; break;
		case KDOWN: sel = (sel + 1) % n; break;
		case KNEXT: case KRIGHT: sel = sel + rows < n ? sel + rows : n - 1; break;   /* a page */
		case KPREV: case KLEFT:  sel = sel - rows > 0 ? sel - rows : 0; break;
		case KOK:   return sel;
		default:    return -1;               /* Back, Menu, Home, Power, USB */
		}
	}
}

int menu_run(const char *title, const char **items, int n, int sel, int *key)
{
	return menu_run_w(title, items, n, sel, key, MENU_W);
}

/* A number from min to max: left/right change it by 1, up/down by `big`.
 * fmt formats it ("%d%%"). Returns the number, or -1 with *key set. */
int pick_number(const char *title, const char *fmt, int v, int min, int max, int big, int *key)
{
	int w = MENU_W, h = 3 * MENU_ROW, x = (SCREEN_W - w) / 2, y = (SCREEN_H - h) / 2, first = 1;
	char s[32];

	for (;;) {
		popup_frame(x, y, w, h, title);
		snprintf(s, sizeof s, fmt, v);
		gfx_text_bold(x + (w - gfx_text_w_bold(s, 2 * MENU_PX)) / 2, y + 2 * MENU_ROW - 6,
		              2 * MENU_PX, 0, s);
		gfx_text(x + (w - gfx_text_w("Left/right: 1    Up/down: 10", STATUS_PX)) / 2, y + h - 18,
		         STATUS_PX, 0, "Left/right: 1    Up/down: 10");
		if (first)
			disp_flush(0), first = 0;
		else
			disp_area(x, y, w, h);
		switch (*key = key_wait()) {
		case KLEFT:  case KPREV: v = v > min ? v - 1 : min; break;
		case KRIGHT: case KNEXT: v = v < max ? v + 1 : max; break;
		case KDOWN:  v = v - big > min ? v - big : min; break;
		case KUP:    v = v + big < max ? v + big : max; break;
		case KOK:    return v;
		default:     return -1;
		}
	}
}

/* A box of text lines; any key closes it. Returns the key. */
int gfx_info(const char *title, const char **lines, int n)
{
	int w = MENU_WIDE, h = MENU_ROW + n * (UI_SMALL_PX + 14) + UI_POPUP_PAD, x = (SCREEN_W - w) / 2,
	    y = (SCREEN_H - h) / 2, i;

	popup_frame(x, y, w, h, title);
	for (i = 0; i < n; i++)
		gfx_text_fit(x + UI_POPUP_PAD, y + MENU_ROW + i * (UI_SMALL_PX + 14) + UI_SMALL_PX,
		             UI_SMALL_PX + 2, 0, lines[i], w - 2 * UI_POPUP_PAD);
	disp_flush(0);
	return key_wait();
}

/* ---- status screens: USB, power off, preparing covers -------------------------- */

static void ring(int cx, int cy, int r, int t, int fg, int bg)
{
	gfx_disc(cx, cy, r, fg);
	gfx_disc(cx, cy, r - t, bg);
}

/* A plain icon, about 170 px wide, black on the tile's grey. */
void gfx_icon(int kind, int cx, int cy)
{
	int g = gfx_theme != LOOK_CLASSIC ? 255 : UI_TILE_GRAY;   /* the tile it stands on (gfx_status) */

	switch (kind) {
	case ICON_USB:                             /* a computer, a cable, a Kindle */
		gfx_round_box(cx - 120, cy - 60, 130, 90, 8, 6, 0, g);       /* screen */
		gfx_round(cx - 140, cy + 36, 170, 14, 6, 0);                  /* keyboard base */
		gfx_fill(cx + 30, cy + 10, 50, 5, 0);                          /* cable */
		gfx_fill(cx + 76, cy + 10, 5, 22, 0);
		gfx_round_box(cx + 58, cy - 70, 70, 102, 10, 5, 0, g);        /* the Kindle */
		gfx_fill(cx + 70, cy - 58, 46, 58, 0);                         /* its screen */
		gfx_fill(cx + 74, cy - 54, 38, 50, 255);
		gfx_round(cx + 84, cy + 12, 18, 10, 4, 0);                     /* 5-way */
		break;
	case ICON_BOOKS: {                         /* a pile of three books */
		int i;
		for (i = 0; i < 3; i++) {
			int w = 170 - i * 22, y = cy + 40 - i * 40;
			gfx_round_box(cx - w / 2, y, w, 34, 6, 5, 0, i == 1 ? 255 : g);
			gfx_fill(cx - w / 2 + 16, y + 5, 6, 24, 0);              /* spine band */
		}
		break;
	}
	case ICON_WIFI: {                          /* a dot and three arcs opening upwards */
		static const int band[][2] = { { 0, 18 }, { 40, 58 }, { 76, 94 }, { 112, 130 } };
		int x, y, i, oy = cy + 65;
		for (y = oy - 130; y <= oy; y++)
			for (x = cx - 130; x <= cx + 130; x++) {
				int dx = x - cx, dy = oy - y, d2 = dx * dx + dy * dy;
				if ((dx < 0 ? -dx : dx) > dy || x < 0 || x >= SCREEN_W || y < 0 || y >= SCREEN_H)
					continue;                  /* outside the quarter that opens upwards */
				for (i = 0; i < 4; i++)
					if (d2 >= band[i][0] * band[i][0] && d2 <= band[i][1] * band[i][1])
						screen[y * SCREEN_W + x] = 0;
			}
		break;
	}
	default:                                   /* power: a ring open at the top, a bar */
		ring(cx, cy + 6, 66, 12, 0, g);
		gfx_fill(cx - 26, cy - 70, 52, 50, g);
		gfx_round(cx - 7, cy - 78, 14, 80, 7, 0);
		break;
	}
}

/* Header, a grey tile (with an icon, or left for the caller when icon < 0),
 * a bold title and some lines of text under it. Returns the y below them. */
/* Where gfx_status's icon goes, for a picture in its place (the cover on the
 * power-off screen): the classic card keeps it above its title, lower. */
#define CLASSIC_ART_H 220
void gfx_status_art(int *x, int *y, int *w, int *h)
{
	*x = UI_SIDE + 12;
	*w = SCREEN_W - 2 * UI_SIDE - 24;
	if (gfx_theme == LOOK_CLASSIC)
		*y = UI_HEADER_H + 4 + 16, *h = CLASSIC_ART_H - 40;   /* clear of the title */
	else
		*y = UI_HEADER_H + 12, *h = UI_STATUS_TILE_H - 24;
}

int gfx_status(const char *header, int icon, const char *title, const char **lines, int n)
{
	int y = UI_HEADER_H + UI_STATUS_TILE_H + 34, i;

	gfx_fill(0, 0, SCREEN_W, SCREEN_H, 255);
	gfx_header(header);
	if (gfx_theme == LOOK_CLASSIC) {           /* classic: one gray card, the icon, title and lines in it */
		int top = UI_HEADER_H + 4, ih = CLASSIC_ART_H, h = ih + UI_TITLE_PX + 26 + n * (UI_ROW_PX + 10) + 20;
		gfx_shape(UI_SIDE, top, SCREEN_W - 2 * UI_SIDE, h, UI_TILE_R, UI_TILE_GRAY);
		if (icon >= 0)
			gfx_icon(icon, SCREEN_W / 2, top + ih / 2 + 10);
		y = top + ih + UI_TITLE_PX;
		gfx_text_fit_bold(UI_SIDE + 22, y, UI_TITLE_PX + 2, 0, title, SCREEN_W - 2 * UI_SIDE - 44);
		y += 12;
		for (i = 0; i < n; i++) {
			y += UI_ROW_PX + 10;
			if (lines[i] && *lines[i])
				gfx_text_fit(UI_SIDE + 22, y, UI_ROW_PX - 4, 0, lines[i], SCREEN_W - 2 * UI_SIDE - 44);
		}
		return top + h + 24;
	}
	if (TACTICAL) {                           /* tactical: a white panel in the corners of a sight */
		int x = UI_SIDE, y0 = UI_HEADER_H + 2, w = SCREEN_W - 2 * UI_SIDE, h = UI_STATUS_TILE_H - 2;
		gfx_brackets(x, y0, w, h, 36, 4, 0);  /* the corners of a sight */
	} else if (CODEX)                          /* a white page in a double rule */
		gfx_shape_box(UI_SIDE, UI_HEADER_H + 4, SCREEN_W - 2 * UI_SIDE, UI_STATUS_TILE_H - 4, 0, 3, 0, 255);
	else
		gfx_shape(UI_SIDE, UI_HEADER_H, SCREEN_W - 2 * UI_SIDE, UI_STATUS_TILE_H, UI_TILE_R, UI_TILE_GRAY);
	if (icon >= 0)
		gfx_icon(icon, SCREEN_W / 2, UI_HEADER_H + UI_STATUS_TILE_H / 2);
	if (TACTICAL)                             /* tactical: the title on a plate */
		gfx_plate(UI_SIDE, y - UI_TITLE_PX - 4, UI_TITLE_PX - 4, title, 2);
	else if (CODEX) {                          /* Codex: centred small capitals, a fleuron */
		int tw = gfx_caps_w(title, UI_TITLE_PX - 4, 3);
		gfx_caps((SCREEN_W - tw) / 2, y - 4, UI_TITLE_PX - 4, 0, title, SCREEN_W - 2 * UI_SIDE, 3);
		gfx_fleuron(SCREEN_W / 2, y + 10, 14, 0);
	}
	else
		gfx_text_fit_bold(UI_SIDE + 4, y, UI_TITLE_PX + 2, 0, title, SCREEN_W - 2 * UI_SIDE);
	y += 14;
	for (i = 0; i < n; i++) {
		y += UI_ROW_PX + 10;
		if (lines[i] && *lines[i])
			gfx_text_fit(UI_SIDE + 4, y, UI_ROW_PX - 2, 0, lines[i], SCREEN_W - 2 * UI_SIDE - 8);
	}
	return y + 16;
}


/* The sleep screen without a picture. Tactical: white on black, the mark
 * large, LECTIO and a gauge, like the screen of a field device. */
void gfx_logo_screen(const char *wake, const char *title, int pct)
{
	int cy = SCREEN_H / 2 - 120, bw = 220, bx = (SCREEN_W - bw) / 2, by = SCREEN_H - 170, x, tw0;

	(void)title;
	if (CODEX) {                               /* a title page: a frame of two rules, */
		const char *sub = "A library of your own";   /* LECTIO, a fleuron, a line in italic */
		gfx_fill(0, 0, SCREEN_W, SCREEN_H, 255);
		gfx_frame(30, 30, SCREEN_W - 60, SCREEN_H - 60, 3, 0);
		gfx_frame(40, 40, SCREEN_W - 80, SCREEN_H - 80, 1, 0);
		gfx_caps((SCREEN_W - gfx_caps_w("Lectio", 64, 12)) / 2, SCREEN_H / 2 - 60, 64, 0, "Lectio", SCREEN_W, 12);
		gfx_fleuron(SCREEN_W / 2, SCREEN_H / 2 - 10, 34, 0);
		gfx_text_fit_italic((SCREEN_W - gfx_text_w_italic(sub, 26)) / 2, SCREEN_H / 2 + 50, 26, 0, sub, SCREEN_W);
		gfx_fill(SCREEN_W / 2 - 50, SCREEN_H - 150, 100, 1, 0);
		gfx_text_fit_italic((SCREEN_W - gfx_text_w_italic(wake, 20)) / 2, SCREEN_H - 115, 20, 0, wake, SCREEN_W);
		return;
	}
	if (!TACTICAL) {                           /* classic: a book in a black disc, Lectio, the book */
		int r = 70, ccx = SCREEN_W / 2, ccy = 230, dy, dx;   /* being read in a gray card */
		gfx_fill(0, 0, SCREEN_W, SCREEN_H, 255);
		for (dy = -r; dy <= r; dy++) {
			for (dx = 0; dx * dx + dy * dy <= r * r; dx++)
				;
			gfx_fill(ccx - dx + 1, ccy + dy, 2 * dx - 1, 1, 0);
		}
		gfx_round_box(ccx - 30, ccy - 38, 60, 76, 6, 5, 255, 0);   /* a book: cover and spine */
		gfx_fill(ccx - 18, ccy - 38, 5, 76, 255);
		gfx_text_bold((SCREEN_W - gfx_text_w_bold("Lectio", 64)) / 2, ccy + r + 90, 64, 0, "Lectio");
		if (title && pct >= 0) {
			int x0 = UI_SIDE + 30, w = SCREEN_W - 2 * x0, y0 = ccy + r + 140, tw;
			char line[24];
			gfx_round(x0, y0, w, 120, UI_TILE_R, UI_TILE_GRAY);
			tw = gfx_text_w_bold(title, UI_ROW_PX + 2);
			gfx_text_fit_bold(x0 + (w - (tw < w - 40 ? tw : w - 40)) / 2, y0 + 42, UI_ROW_PX + 2, 0, title, w - 40);
			snprintf(line, sizeof line, tr("%d%% read"), pct);
			gfx_text_bold(x0 + 24, y0 + 84, UI_SMALL_PX + 1, 0, line);
			gfx_meter(x0 + w - 24 - 200, y0 + 74, 200, 12, pct, 0, 255);
		}
		tw0 = gfx_text_w(wake, 22);
		gfx_text((SCREEN_W - tw0) / 2, SCREEN_H - 70, 22, 0, wake);
		return;
	}
	gfx_fill(0, 0, SCREEN_W, SCREEN_H, 0);
	chevrons(SCREEN_W / 2, cy, 5, 255);
	cy += 120;
	gfx_caps((SCREEN_W - gfx_caps_w("Lectio", 40, 8)) / 2, cy, 40, 255, "Lectio", SCREEN_W, 8);
	cy += 40;
	gfx_caps((SCREEN_W - gfx_caps_w("Personal archive", 18, 3)) / 2, cy, 18, 255, "Personal archive",
	         SCREEN_W, 3);
	cy += 26;
	if (!title || pct < 0)                     /* no book: what it is instead */
		gfx_caps((SCREEN_W - gfx_caps_w("Kindle 4", UI_SMALL_PX, 2)) / 2, cy, UI_SMALL_PX, 255, "Kindle 4",
		         SCREEN_W, 2);
	else {                                     /* the book being read: a box, title, how far */
		int w = SCREEN_W - 120, x0 = 60, y0 = by - 140, tw;
		char line[24];
		gfx_brackets(x0, y0, w, 112, 18, 3, 255);
		gfx_caps(x0 + 20, y0 + 30, UI_SMALL_PX - 2, 255, "Now reading", w - 40, 2);
		tw = gfx_text_w(title, UI_ROW_PX + 2);
		gfx_text_fit(x0 + (w - (tw < w - 40 ? tw : w - 40)) / 2, y0 + 64, UI_ROW_PX + 2, 255, title, w - 40);
		snprintf(line, sizeof line, tr("%d%% read"), pct);
		gfx_caps(x0 + 20, y0 + 94, UI_SMALL_PX - 2, 255, line, w / 2, 2);
		gfx_cells(x0 + w - 20 - 10 * 9 + 1, y0 + 84, 10, pct, 255);
	}
	gfx_cut(bx, by, bw, 14, 4, 4, 255);        /* a gauge: the battery */
	gfx_cut(bx + 2, by + 2, bw - 4, 10, 3, 3, 0);
	{
		int bp = 50, mah, ma;
		if (battery_read(&bp, &mah, &ma))
			bp = 50;
		for (x = bx + 6; x + 5 <= bx + 6 + (bw - 12) * bp / 100; x += 8)
			gfx_fill(x, by + 4, 5, 6, 255);
	}
	gfx_caps((SCREEN_W - gfx_caps_w(wake, UI_SMALL_PX, 1)) / 2, by + 44, UI_SMALL_PX, 255, wake, SCREEN_W - 40, 1);
}
