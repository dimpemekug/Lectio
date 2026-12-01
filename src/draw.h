/* Shapes on the screen buffer (draw.c): no MuPDF, so the tests build them alone. */
#ifndef DRAW_H
#define DRAW_H
#include <stdint.h>
#include "../config.h"

extern uint8_t screen[SCREEN_W * SCREEN_H];   /* 8-bit gray, 0 = black */

void gfx_fill(int x, int y, int w, int h, int gray);         /* clipped to the screen */
void gfx_blit(const uint8_t *src, int w, int h, int stride, int x, int y);
void gfx_frame(int x, int y, int w, int h, int t, int gray); /* t thick, inside the box */
void gfx_disc(int cx, int cy, int r, int gray);
void gfx_dither(int x, int y, int w, int h);  /* light gray from black/white pixels */
void gfx_round(int x, int y, int w, int h, int r, int gray);
void gfx_round_box(int x, int y, int w, int h, int r, int t, int fg, int bg);
void gfx_invert(int x, int y, int w, int h);
void gfx_arrow(int cx, int y, int dir, int gray);            /* dir < 0 points up */
void gfx_progress(int x, int y, int w, int pct);
void gfx_night(void);                          /* the whole screen to night mode */
/* Smallest box (x, y, w, h) where two screens differ; 0 if they are the same. */
int gfx_changed_box(const uint8_t *now, const uint8_t *before, int box[4]);
int gfx_gray_share(const uint8_t *px, const int box[4]);   /* % of mid-gray pixels */

#endif
