/* Shapes on the 8-bit gray screen buffer, without MuPDF: rectangles, frames,
 * discs, rounded boxes, dithering, inversion, the night-mode filter.
 * Text is in gfx.c. tests/unit/draw_test.c builds this file alone. */
#include <string.h>
#include "draw.h"

int gfx_theme;

void gfx_fill(int x, int y, int w, int h, int gray)
{
	if (x < 0) w += x, x = 0;
	if (y < 0) h += y, y = 0;
	if (x + w > SCREEN_W) w = SCREEN_W - x;
	if (y + h > SCREEN_H) h = SCREEN_H - y;
	for (; h > 0; h--, y++)
		if (w > 0)
			memset(screen + y * SCREEN_W + x, gray, w);
}

/* Copy a gray image to (x, y), clipped to the screen. */
void gfx_blit(const uint8_t *src, int w, int h, int stride, int x, int y)
{
	int r, x0 = x < 0 ? -x : 0, x1 = x + w > SCREEN_W ? SCREEN_W - x : w;

	if (x1 <= x0)
		return;
	for (r = 0; r < h; r++)
		if (y + r >= 0 && y + r < SCREEN_H)
			memcpy(screen + (y + r) * SCREEN_W + x + x0, src + r * stride + x0, x1 - x0);
}

/* Rectangle outline of thickness t, drawn inside (x, y, w, h). */
void gfx_frame(int x, int y, int w, int h, int t, int gray)
{
	gfx_fill(x, y, w, t, gray);
	gfx_fill(x, y + h - t, w, t, gray);
	gfx_fill(x, y, t, h, gray);
	gfx_fill(x + w - t, y, t, h, gray);
}

void gfx_disc(int cx, int cy, int r, int gray)
{
	int dy, dx;

	for (dy = -r; dy <= r; dy++) {
		for (dx = 0; dx * dx + dy * dy <= r * r; dx++)
			;
		gfx_fill(cx - dx + 1, cy + dy, 2 * dx - 1, 1, gray);
	}
}

/* One black pixel in each 2x2 block: reads as light gray, yet stays
 * exact under the 1-bit fast refresh. */
void gfx_dither(int x, int y, int w, int h)
{
	int i, j;

	gfx_fill(x, y, w, h, 255);
	for (j = y & ~1; j < y + h; j += 2)
		for (i = x & ~1; i < x + w; i += 2)
			if (j >= y && i >= x && i < SCREEN_W && j < SCREEN_H)
				screen[j * SCREEN_W + i] = 0;
}

/* Filled rectangle with corners of radius r. */
void gfx_round(int x, int y, int w, int h, int r, int gray)
{
	int i;

	if (r * 2 > h)
		r = h / 2;
	if (r * 2 > w)
		r = w / 2;
	for (i = 0; i < h; i++) {
		int dy = i < r ? r - i : i >= h - r ? i - (h - r - 1) : 0, dx = 0;
		if (dy) {                              /* inset of the corner arc on this row */
			while (dx < r && (r - dx) * (r - dx) + dy * dy > r * r)
				dx++;
			dx = dx > 0 ? dx : 0;
		}
		gfx_fill(x + dx, y + i, w - 2 * dx, 1, gray);
	}
}

/* Rounded box: a t-pixel frame in fg around a bg inside. */
void gfx_round_box(int x, int y, int w, int h, int r, int t, int fg, int bg)
{
	gfx_round(x, y, w, h, r, fg);
	gfx_round(x + t, y + t, w - 2 * t, h - 2 * t, r > t ? r - t : 0, bg);
}

void gfx_invert(int x, int y, int w, int h)
{
	int i, j;

	if (x < 0) w += x, x = 0;
	if (y < 0) h += y, y = 0;
	if (x + w > SCREEN_W) w = SCREEN_W - x;
	if (y + h > SCREEN_H) h = SCREEN_H - y;
	for (j = y; j < y + h; j++)
		for (i = x; i < x + w; i++)
			screen[j * SCREEN_W + i] = 255 - screen[j * SCREEN_W + i];
}

/* Small black triangle pointing up (dir < 0) or down, centred on cx. */
void gfx_arrow(int cx, int y, int dir, int gray)
{
	int i;

	for (i = 0; i < 7; i++)
		gfx_fill(cx - i, dir < 0 ? y + i : y + 6 - i, 2 * i + 1, 1, gray);
}

/* Progress bar like the one on Home: rounded, or (tactical) a square frame
 * filled with 8-px cells, like a gauge. */
void gfx_progress(int x, int y, int w, int pct)
{
	int cx, end;

	if (pct > 100)
		pct = 100;
	if (CODEX) {                               /* a hairline, the part read a bar on it, */
		end = x + w * (pct > 0 ? pct : 0) / 100;   /* ticks at the ends */
		gfx_fill(x, y, w, 14, 255);
		gfx_fill(x, y + 6, w, 1, 0);
		gfx_fill(x, y + 2, 1, 10, 0);
		gfx_fill(x + w - 1, y + 2, 1, 10, 0);
		if (end > x)
			gfx_fill(x, y + 4, end - x, 5, 0);
		return;
	}
	if (!TACTICAL) {
		gfx_round_box(x, y, w, 14, 7, 2, 0, 255);
		if (pct > 0)
			gfx_round(x, y, 14 + (w - 14) * pct / 100, 14, 7, 0);
		return;
	}
	gfx_fill(x, y, w, 14, 255);
	gfx_frame(x, y, w, 14, 2, 0);
	end = x + 4 + (w - 8) * (pct > 0 ? pct : 0) / 100;
	for (cx = x + 4; cx < end; cx += 10)
		gfx_fill(cx, y + 4, cx + 8 < end ? 8 : end - cx, 6, 0);
}

/* Each row of the box is inset on the left while it is in the top-left cut
 * and on the right while it is in the bottom-right one. */
void gfx_cut(int x, int y, int w, int h, int tl, int br, int gray)
{
	int i;

	if (tl > h - 1) tl = h - 1;
	if (br > h - 1) br = h - 1;
	if (tl < 0) tl = 0;
	if (br < 0) br = 0;
	for (i = 0; i < h; i++) {
		int l = i < tl ? tl - i : 0, r = i > h - 1 - br ? i - (h - 1 - br) : 0;
		if (w - l - r > 0)
			gfx_fill(x + l, y + i, w - l - r, 1, gray);
	}
}

/* A radius made for round corners, as a cut: a little smaller (a 45-degree
 * cut takes more of the corner than an arc), 4..14 px, at most half the box. */
int gfx_cut_size(int r, int w, int h)
{
	int c = r * 2 / 3, m = (w < h ? w : h) / 2;

	c = c < 4 ? 4 : c > 14 ? 14 : c;
	return c < m ? c : m;
}

void gfx_shape(int x, int y, int w, int h, int r, int gray)
{
	int c;

	if (CODEX) {                               /* square, as a printed page */
		gfx_fill(x, y, w, h, gray);
		return;
	}
	if (!TACTICAL) {
		gfx_round(x, y, w, h, r, gray);
		return;
	}
	c = gfx_cut_size(r, w, h);
	gfx_cut(x, y, w, h, c, c, gray);
}

/* The inner cut of a frame t thick: the 45-degree edge moves in by t, and
 * along the side that is t * (sqrt 2 - 1), about t * 2 / 5. */
void gfx_shape_box(int x, int y, int w, int h, int r, int t, int fg, int bg)
{
	int c, ci;

	if (CODEX) {                               /* a rule, and a hairline inside a thick one */
		gfx_fill(x, y, w, h, bg);
		gfx_frame(x, y, w, h, t > 2 ? 2 : 1, fg);
		if (t >= 3)
			gfx_frame(x + 5, y + 5, w - 10, h - 10, 1, fg);
		return;
	}
	if (!TACTICAL) {
		gfx_round_box(x, y, w, h, r, t, fg, bg);
		return;
	}
	c = gfx_cut_size(r, w, h);
	ci = c - t * 3 / 5 > 0 ? c - t * 3 / 5 : 0;
	gfx_cut(x, y, w, h, c, c, fg);
	gfx_cut(x + t, y + t, w - 2 * t, h - 2 * t, ci, ci, bg);
}

/* Night mode: white on black. Thin light strokes on a black e-ink panel
 * look grey and thin, so the text is made 1 px wider (each pixel takes the
 * lighter of itself and its left neighbour) and its edges brighter. */
void gfx_night(void)
{
	static uint8_t lut[256];
	int x, y;

	if (!lut[255])
		for (x = 0; x < 256; x++) {        /* brighten mid tones, keep black black */
			int v = x < NIGHT_BLACK ? 0 : (x - NIGHT_BLACK) * 255 / (NIGHT_WHITE - NIGHT_BLACK);
			lut[x] = v > 255 ? 255 : v;
		}
	for (y = 0; y < SCREEN_H; y++) {           /* invert, widen and brighten in one pass: */
		uint8_t *r = screen + y * SCREEN_W;    /* inverted, the lighter of two is the darker before */
		for (x = SCREEN_W - 1; x > 0; x--)     /* right to left: r[x - 1] is still unchanged */
			r[x] = lut[255 - (r[x] < r[x - 1] ? r[x] : r[x - 1])];
		r[0] = lut[255 - r[0]];
	}
}

/* The smallest box holding every pixel where now and before differ.
 * 0 if they are the same; box = x, y, w, h. */
int gfx_changed_box(const uint8_t *now, const uint8_t *before, int box[4])
{
	int y, x, x0 = SCREEN_W, x1 = -1, y0 = -1, y1 = -1;

	for (y = 0; y < SCREEN_H; y++) {
		const uint8_t *a = now + y * SCREEN_W, *b = before + y * SCREEN_W;
		if (!memcmp(a, b, SCREEN_W))
			continue;
		if (y0 < 0)
			y0 = y;
		y1 = y;
		for (x = 0; x < x0 && a[x] == b[x]; x++)
			;
		x0 = x < x0 ? x : x0;
		for (x = SCREEN_W - 1; x > x1 && a[x] == b[x]; x--)
			;
		x1 = x > x1 ? x : x1;
	}
	if (y0 < 0)
		return 0;
	box[0] = x0, box[1] = y0, box[2] = x1 - x0 + 1, box[3] = y1 - y0 + 1;
	return 1;
}

/* Per cent of the box that is mid gray (not near black or white): pictures
 * have a lot, text and the black selection cards only their soft edges. */
int gfx_gray_share(const uint8_t *px, const int box[4])
{
	long gray = 0, all = (long)box[2] * box[3];
	int x, y;

	for (y = box[1]; y < box[1] + box[3]; y++)
		for (x = box[0]; x < box[0] + box[2]; x++) {
			uint8_t v = px[y * SCREEN_W + x];
			gray += v > 40 && v < 215;
		}
	return all ? (int)(gray * 100 / all) : 0;
}

void gfx_brackets(int x, int y, int w, int h, int len, int t, int gray)
{
	if (len > w / 2)
		len = w / 2;
	if (len > h / 2)
		len = h / 2;
	gfx_fill(x, y, len, t, gray);                       /* top left */
	gfx_fill(x, y, t, len, gray);
	gfx_fill(x + w - len, y, len, t, gray);             /* top right */
	gfx_fill(x + w - t, y, t, len, gray);
	gfx_fill(x, y + h - t, len, t, gray);               /* bottom left */
	gfx_fill(x, y + h - len, t, len, gray);
	gfx_fill(x + w - len, y + h - t, len, t, gray);     /* bottom right */
	gfx_fill(x + w - t, y + h - len, t, len, gray);
}

void gfx_cells(int x, int y, int n, int pct, int gray)
{
	int i, full;

	if (pct < 0)
		pct = 0;
	if (pct > 100)
		pct = 100;
	full = (pct * n + 50) / 100;                        /* to the nearest cell */
	if (pct > 0 && full == 0)
		full = 1;                                       /* begun shows one */
	gfx_frame(x - 2, y - 2, n * 9 + 3, 14, 1, gray);
	for (i = 0; i < full && i < n; i++)
		gfx_fill(x + i * 9, y, 8, 10, gray);
}

/* The tactical header's code for a screen, or NULL: three letters on a plate. */
const char *gfx_section_code(const char *title)
{
	static const struct { const char *title, *code; } codes[] = {
		{ "Library", "LIB" }, { "Folders", "DIR" }, { "Settings", "SYS" },
		{ "Wi-Fi transfer", "NET" }, { "Choose a network", "NET" }, { "USB", "I/O" },
	};
	size_t i;

	for (i = 0; title && i < sizeof codes / sizeof *codes; i++)
		if (!strcmp(title, codes[i].title))
			return codes[i].code;
	return NULL;
}

void gfx_meter(int x, int y, int w, int h, int pct, int fg, int bg)
{
	if (pct < 0)
		pct = 0;
	if (pct > 100)
		pct = 100;
	gfx_round_box(x, y, w, h, h / 2, 2, fg, bg);
	if (pct > 0)                                        /* at least a round end */
		gfx_round(x, y, h + (w - h) * pct / 100, h, h / 2, fg);
}
