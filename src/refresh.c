/* Refresh only what changed. The backends note here what they put on the
 * panel (disp_note); disp_update() compares the screen with it and refreshes
 * the smallest box that changed: list rows and the Home menu with the fast
 * 1-bit waveform, covers with the gray one, big changes the whole screen. */
#include <string.h>
#include "disp.h"
#include "draw.h"

static uint8_t shown[SCREEN_W * SCREEN_H];     /* what the panel shows */
static int known;                              /* shown holds a whole screen */

void disp_note(int x, int y, int w, int h)
{
	int r;

	if (x <= 0 && y <= 0 && w >= SCREEN_W && h >= SCREEN_H) {
		memcpy(shown, screen, sizeof shown);
		known = 1;
		return;
	}
	if (x < 0) w += x, x = 0;
	if (y < 0) h += y, y = 0;
	if (x + w > SCREEN_W) w = SCREEN_W - x;
	if (y + h > SCREEN_H) h = SCREEN_H - y;
	for (r = y; w > 0 && r < y + h; r++)
		memcpy(shown + r * SCREEN_W + x, screen + r * SCREEN_W + x, w);
}

static void update(int full, int gray)
{
	int b[4];

	if (full || !known) {
		disp_flush(full);
		return;
	}
	if (!gfx_changed_box(screen, shown, b))
		return;                                /* nothing to do */
	if ((long)b[2] * b[3] * 100 > (long)SCREEN_W * SCREEN_H * UPDATE_AREA_MAX_PCT)
		disp_flush(0);
	else if (gray || gfx_gray_share(screen, b) > UPDATE_GRAY_PCT)
		disp_area_gray(b[0], b[1], b[2], b[3]);
	else
		disp_area(b[0], b[1], b[2], b[3]);
}

void disp_update(int full)      { update(full, 0); }
void disp_update_gray(int full) { update(full, 1); }
