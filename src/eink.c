/* E-ink output: copy the screen buffer into /dev/fb0 and ask Lab126's
 * eink_fb shim (which owns fb0 on top of mxc_epdc_fb) to refresh the panel.
 * pwrite, not mmap: an mmap'd fb0 uses deferred I/O, which redraws the
 * panel again 250 ms after every write (a second, wasted refresh). */
#include <errno.h>
#include <fcntl.h>
#include <stdlib.h>
#include <string.h>
#include <sys/ioctl.h>
#include <unistd.h>
#include <linux/fb.h>
#include "lectio.h"

static int fd = -1;
static uint8_t *buf;
static int stride, xres, yres;
static off_t offset;

int disp_init(void)
{
	struct fb_var_screeninfo v;
	struct fb_fix_screeninfo f;

	if ((fd = open("/dev/fb0", O_RDWR)) < 0 ||
	    ioctl(fd, FBIOGET_VSCREENINFO, &v) || ioctl(fd, FBIOGET_FSCREENINFO, &f)) {
		logmsg("fb0: %s", strerror(errno));
		return -1;
	}
	logmsg("fb0: %ux%u virt %ux%u bpp %u line %u gray %u rotate %u",
	       v.xres, v.yres, v.xres_virtual, v.yres_virtual, v.bits_per_pixel,
	       f.line_length, v.grayscale, v.rotate);
	if (v.bits_per_pixel != 8) {
		logmsg("fb0: only 8bpp is supported");
		return -1;
	}
	xres = v.xres < SCREEN_W ? v.xres : SCREEN_W;
	yres = v.yres < SCREEN_H ? v.yres : SCREEN_H;
	stride = f.line_length;
	offset = (off_t)v.yoffset * stride;
	if (!(buf = calloc(yres, stride)))
		return -1;
	return 0;
}

/* Copy screen rows [y0, y1) to fb0. buf mirrors what fb0 holds, so only
 * the rows that changed are written (after the first full write); a page of
 * text changes most rows, menus and lists only a few. */
static int fb_known;                           /* buf matches fb0 (one full write done) */
static int rows_written;                       /* by put_rows, for the profile line */

static void write_rows(int y0, int y1)
{
	rows_written += y1 > y0 ? y1 - y0 : 0;
	if (y1 > y0 && pwrite(fd, buf + y0 * stride, (size_t)(y1 - y0) * stride,
	                      offset + (off_t)y0 * stride) != (ssize_t)(y1 - y0) * stride)
		logmsg("fb0 write: %s", strerror(errno));
}

static void put_rows(int y0, int y1)
{
	uint8_t row[SCREEN_W];
	int y, x, run = -1;                        /* first row of the run of changed rows, or -1 */

	for (y = y0; y < y1; y++) {
		const uint8_t *s = screen + y * SCREEN_W;
		uint8_t *d = buf + y * stride;
		if (FB_INVERT) {
			uint32_t w;
			for (x = 0; x + 4 <= xres; x += 4) {   /* four pixels at a time (memcpy: no alignment needs) */
				memcpy(&w, s + x, 4);
				w = ~w;
				memcpy(row + x, &w, 4);
			}
			for (; x < xres; x++)
				row[x] = 255 - s[x];
		} else
			memcpy(row, s, xres);
		if (fb_known && !memcmp(d, row, xres)) {   /* fb0 has this row already */
			if (run >= 0)
				write_rows(run, y), run = -1;
			continue;
		}
		memcpy(d, row, xres);
		if (run < 0)
			run = y;
	}
	if (run >= 0)
		write_rows(run, y1);
	if (y0 == 0 && y1 == yres)
		fb_known = 1;
}

/* With profile_on, one line per refresh with its two halves: the copy to
 * fb0 (and how many rows it wrote), the ioctl, and the time since the last
 * ioctl returned, and the CPU clock before and after (cpu_khz). An ioctl that waits for the panel to finish the previous
 * update shows as a long ioctl after a short "after". The panel's own
 * refresh goes on after the ioctl returns and is not in these times. */
static long ioctl_done;                        /* prof_ms() when the last ioctl returned */

static void put_rows_ioctl(const char *what, int y0, int y1, unsigned long req, void *arg)
{
	long k0 = profile_on ? cpu_khz() : -1;      /* the clock as the work starts */
	long t0 = profile_on ? prof_ms() : 0, t1, t2;

	rows_written = 0;
	put_rows(y0, y1);
	t1 = profile_on ? prof_ms() : 0;
	if (ioctl(fd, req, arg))
		logmsg("eink: %s failed: %s", what, strerror(errno));
	if (!profile_on)
		return;
	t2 = prof_ms();
	logmsg("time eink %s: copy %ld ms (%d rows), ioctl %ld ms, after %ld ms, cpu %ld/%ld kHz",
	       what, t1 - t0, rows_written, t2 - t1, ioctl_done ? t0 - ioctl_done : -1, k0, cpu_khz());
	ioctl_done = t2;
}

void disp_flush(int full)
{
	disp_note(0, 0, SCREEN_W, SCREEN_H);
	if (fd < 0)
		return;
	put_rows_ioctl(full ? "full" : "page", 0, yres, FBIO_EINK_UPDATE_DISPLAY,
	               (void *)(long)(full ? FX_UPDATE_FULL : FX_UPDATE_PARTIAL));
}

/* update_area_t from Lab126's linux/einkfb.h; x2/y2 are exclusive. */
struct update_area { int x1, y1, x2, y2, which_fx; unsigned char *buffer; };

/* Refresh one rectangle with waveform fx (FX_UPDATE_FAST or _PARTIAL). */
static void area(int x, int y, int w, int h, int fx)
{
	struct update_area a;

	disp_note(x, y, w, h);
	if (fd < 0)
		return;
	a.x1 = x < 0 ? 0 : x;
	a.y1 = y < 0 ? 0 : y;
	a.x2 = x + w > xres ? xres : x + w;
	a.y2 = y + h > yres ? yres : y + h;
	if (a.x2 <= a.x1 || a.y2 <= a.y1)
		return;
	a.which_fx = fx;
	a.buffer = NULL;                       /* take the pixels from fb0 */
	put_rows_ioctl(fx == FX_UPDATE_FAST ? "area fast" : "area gray", a.y1, a.y2,
	               FBIO_EINK_UPDATE_DISPLAY_AREA, &a);
}

void disp_area(int x, int y, int w, int h)
{
	area(x, y, w, h, FX_UPDATE_FAST);
}

void disp_area_gray(int x, int y, int w, int h)
{
	area(x, y, w, h, FX_UPDATE_PARTIAL);
}
