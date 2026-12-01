/* Shapes on the 8-bit gray screen buffer, without MuPDF: rectangles, frames,
 * discs, rounded boxes, dithering, inversion, the night-mode filter.
 * Text is in gfx.c. tests/unit/draw_test.c builds this file alone. */
#include <string.h>
#include "draw.h"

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

/* Rounded progress bar like the one on Home. */
void gfx_progress(int x, int y, int w, int pct)
{
	gfx_round_box(x, y, w, 14, 7, 2, 0, 255);
	if (pct > 0)
		gfx_round(x, y, 14 + (w - 14) * (pct > 100 ? 100 : pct) / 100, 14, 7, 0);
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
