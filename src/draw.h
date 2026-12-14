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
void gfx_arrow(int cx, int y, int dir, int gray);
/* Tactical pieces: the four corners of a sight (L shapes len long, t thick)
 * around a box; a gauge of n cells, 8x10 each with a 1 px gap, in a frame. */
void gfx_brackets(int x, int y, int w, int h, int len, int t, int gray);
void gfx_cells(int x, int y, int n, int pct, int gray);
/* Classic: a rounded bar h high, a fg frame filled in fg as far as pct, bg inside. */
void gfx_meter(int x, int y, int w, int h, int pct, int fg, int bg);
const char *gfx_section_code(const char *title);   /* "LIB" for "Library"..., or NULL */            /* dir < 0 points up */
void gfx_progress(int x, int y, int w, int pct);

/* The look of the screens around the books: set.theme (enum ui_theme in
 * settings.h, same numbers), copied here so the shapes need no settings. */
enum gfx_look { LOOK_CLASSIC, LOOK_TACTICAL, LOOK_CODEX };
extern int gfx_theme;
#define TACTICAL (gfx_theme == LOOK_TACTICAL)
#define CODEX    (gfx_theme == LOOK_CODEX)
/* Box with the top-left and bottom-right corners cut at 45 degrees. */
void gfx_cut(int x, int y, int w, int h, int tl, int br, int gray);
int gfx_cut_size(int r, int w, int h);        /* the cut that stands for radius r */
/* The theme's card: rounded (classic) or with cut corners (tactical). */
void gfx_shape(int x, int y, int w, int h, int r, int gray);
void gfx_shape_box(int x, int y, int w, int h, int r, int t, int fg, int bg);
void gfx_night(void);                          /* the whole screen to night mode */
/* Smallest box (x, y, w, h) where two screens differ; 0 if they are the same. */
int gfx_changed_box(const uint8_t *now, const uint8_t *before, int box[4]);
int gfx_gray_share(const uint8_t *px, const int box[4]);   /* % of mid-gray pixels */

#endif
