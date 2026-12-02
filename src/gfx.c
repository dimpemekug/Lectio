/* Drawing into the 8-bit gray screen buffer. Text goes through MuPDF's
 * built-in base-14 font so no font files are needed on the device. */
#include <string.h>
#include "lectio.h"

static fz_font *font, *bold, *sym;
static fz_pixmap *screen_pm;                   /* the screen buffer as a MuPDF pixmap, made once */

void gfx_init(void)
{
	const unsigned char *data;
	int len;

	screen_pm = fz_new_pixmap_with_data(ctx, fz_device_gray(ctx), SCREEN_W, SCREEN_H, NULL, 0, SCREEN_W, screen);
	font = fz_new_base14_font(ctx, FONT_NAME);
	bold = fz_new_base14_font(ctx, FONT_NAME "-Bold");
	if ((data = fz_lookup_noto_symbol2_font(ctx, &len)))   /* chess pieces */
		sym = fz_new_font_from_memory(ctx, "NotoSansSymbols2", data, len, 0, 0);
	else
		logmsg("no symbol font: chess pieces are letters");
}

static int text_w_as_is(fz_font *f, const char *s, int px)
{
	float w = 0;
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

/* Battery icon and "78%" ending at x_right, vertically centred on cy. */
void gfx_battery(int x_right, int cy)
{
	int pct, mah, ma, bw = 22, bh = 12, x, tw;
	char s[8];

	if (battery_read(&pct, &mah, &ma))
		return;
	snprintf(s, sizeof s, "%d%%", pct);
	tw = gfx_text_w_bold(s, UI_SMALL_PX);
	gfx_text_bold(x_right - tw, cy + UI_SMALL_PX / 3, UI_SMALL_PX, 0, s);
	x = x_right - tw - 6 - bw - 2;
	gfx_frame(x, cy - bh / 2, bw, bh, 2, 0);
	gfx_fill(x + bw, cy - bh / 4, 2, bh / 2, 0);
	gfx_fill(x + 3, cy - bh / 2 + 3, (bw - 6) * pct / 100, bh - 6, 0);
}

/* Screen header: bold title on the left, battery on the right. */
void gfx_header(const char *title)
{
	gfx_text_fit_bold(UI_SIDE, UI_HEADER_H / 2 + UI_TITLE_PX / 3, UI_TITLE_PX, 0, title,
	                  SCREEN_W - 2 * UI_SIDE - 90);
	gfx_battery(SCREEN_W - UI_SIDE, UI_HEADER_H / 2);
}

/* What the keys under the screen do. The Kindle 4 has, left to right:
 * Back, Keyboard, the 5-way, Menu, Home. NULL leaves a key unlabelled. */
void gfx_hints(const char *back, const char *center, const char *menu, const char *home)
{
	const char *label[4] = { back, center, menu, home };
	static const int px[4] = { 14, 222, 334, 472 };     /* left edge of each pill */
	int i, y = SCREEN_H - UI_HINTS_H + 6, h = UI_HINTS_H - 14;

	gfx_fill(0, SCREEN_H - UI_HINTS_H, SCREEN_W, UI_HINTS_H, 255);
	for (i = 0; i < 4; i++) {
		int w = i == 1 ? 104 : 114, tw;
		if (!label[i])
			continue;
		gfx_round_box(px[i], y, w, h, h / 2, 2, 0, 255);
		tw = gfx_text_w(label[i], UI_SMALL_PX);
		gfx_text_fit(px[i] + (w - (tw < w - 16 ? tw : w - 16)) / 2, y + h / 2 + UI_SMALL_PX / 3,
		             UI_SMALL_PX, 0, label[i], w - 16);
	}
}

/* One list row: bold title, optional small subtitle and right-hand note.
 * The selected row is a black rounded card with white text. */
void gfx_row(int x, int y, int w, int h, const char *title, const char *sub, const char *note, int selected)
{
	int fg = selected ? 255 : 0, nw = note && *note ? gfx_text_w_bold(note, UI_SMALL_PX) + 14 : 0;
	int has_sub = sub && *sub;
	int base = has_sub ? y + h / 2 - 2 : y + h / 2 + UI_ROW_PX / 3;

	if (selected)
		gfx_round(x, y, w, h, UI_ROW_R, 0);
	gfx_text_fit_bold(x + 16, base, UI_ROW_PX, fg, title, w - 32 - nw);
	if (has_sub)
		gfx_text_fit(x + 16, y + h / 2 + UI_SMALL_PX + 4, UI_SMALL_PX, fg, sub, w - 32 - nw);
	if (nw)
		gfx_text_bold(x + w - nw - 2, y + h / 2 + UI_SMALL_PX / 3, UI_SMALL_PX, fg, note);
}

/* ---- popups: rounded frame, bold title, rows with a black selection card -- */

static void popup_frame(int x, int y, int w, int h, const char *title)
{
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
		if (top > 0)
			gfx_arrow(x + w - 28, y + 14, -1, 0);
		if (top + rows < n)
			gfx_arrow(x + w - 28, y + MENU_ROW - 22, 1, 0);
		for (i = top; i < n && i < top + rows; i++) {
			ry = y + MENU_ROW + (i - top) * rh;
			if (i == sel)
				gfx_round(x + 10, ry + 3, w - 20, rh - 6, UI_ROW_R, 0);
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
	int g = UI_TILE_GRAY;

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
int gfx_status(const char *header, int icon, const char *title, const char **lines, int n)
{
	int y = UI_HEADER_H + UI_STATUS_TILE_H + 34, i;

	gfx_fill(0, 0, SCREEN_W, SCREEN_H, 255);
	gfx_header(header);
	gfx_round(UI_SIDE, UI_HEADER_H, SCREEN_W - 2 * UI_SIDE, UI_STATUS_TILE_H, UI_TILE_R, UI_TILE_GRAY);
	if (icon >= 0)
		gfx_icon(icon, SCREEN_W / 2, UI_HEADER_H + UI_STATUS_TILE_H / 2);
	gfx_text_fit_bold(UI_SIDE + 4, y, UI_TITLE_PX + 2, 0, title, SCREEN_W - 2 * UI_SIDE);
	y += 14;
	for (i = 0; i < n; i++) {
		y += UI_ROW_PX + 10;
		if (lines[i] && *lines[i])
			gfx_text_fit(UI_SIDE + 4, y, UI_ROW_PX - 2, 0, lines[i], SCREEN_W - 2 * UI_SIDE - 8);
	}
	return y + 16;
}

