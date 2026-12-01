/* PC backend for `make host`: the screen goes to screen.pgm after every
 * refresh, keys come from stdin, and the file usb_plugged fakes the cable.
 *   w/a/s/d = 5-way   e = select   n/p = page   h = home   m = menu   b = back   q = power
 * End of input exits, so a session can be scripted: printf 'dden' | ...
 *
 * For the end-to-end tests (tests/e2e/):
 *   LECTIO_E2E=1      print "[idle N]" whenever lectio waits for a key with
 *                     nothing else to do (N = bytes of input read so far), so
 *                     the driver knows a key was handled without sleeping
 *   LECTIO_FRAMES=dir save every refresh as dir/frame-NNNN-KIND.pgm, KIND = full,
 *                     partial (whole screen), area (1-bit box), areagray (gray box) */
#include <poll.h>
#include <stdio.h>
#include <stdlib.h>
#include <time.h>
#include <unistd.h>
#include "lectio.h"

static long input_bytes;
long input_time_ms;
static int frame;

int disp_init(void) { return 0; }

static void write_pgm(const char *path)
{
	FILE *f = fopen(path, "wb");

	if (!f)
		return;
	fprintf(f, "P5\n%d %d\n255\n", SCREEN_W, SCREEN_H);
	fwrite(screen, 1, sizeof screen, f);
	fclose(f);
}

static void save_frame(const char *kind)
{
	const char *dir = getenv("LECTIO_FRAMES");
	char path[600];

	if (!dir)
		return;
	snprintf(path, sizeof path, "%s/frame-%04d-%s.pgm", dir, ++frame, kind);
	write_pgm(path);
}

void disp_flush(int full)
{
	disp_note(0, 0, SCREEN_W, SCREEN_H);
	write_pgm("screen.pgm.tmp");
	rename("screen.pgm.tmp", "screen.pgm");
	save_frame(full ? "full" : "partial");
	printf("[refresh %s]\n", full ? "full" : "partial");
	fflush(stdout);
}

static void area(const char *kind, int x, int y, int w, int h)
{
	disp_note(x, y, w, h);
	write_pgm("screen.pgm.tmp");
	rename("screen.pgm.tmp", "screen.pgm");
	save_frame(kind);
	printf("[refresh %s %d %d %d %d]\n", kind, x, y, w, h);
	fflush(stdout);
}

void disp_area(int x, int y, int w, int h) { area("area", x, y, w, h); }
void disp_area_gray(int x, int y, int w, int h) { area("areagray", x, y, w, h); }

int input_init(void) { return 0; }

int input_raw(int timeout_ms)
{
	struct pollfd p = { 0, POLLIN, 0 };
	char c;

	if ((timeout_ms < 0 || timeout_ms >= POLL_MS) && getenv("LECTIO_E2E")) {
		printf("[idle %ld]\n", input_bytes);
		fflush(stdout);
	}
	if (poll(&p, 1, timeout_ms) <= 0)
		return -1;
	if (read(0, &c, 1) != 1)
		exit(0);
	input_bytes++;
	{                                          /* stdin has no press times: when read */
		struct timespec t;
		clock_gettime(CLOCK_MONOTONIC, &t);
		input_time_ms = t.tv_sec * 1000L + t.tv_nsec / 1000000;
	}
	switch (c) {
	case 'w': return K_UP;
	case 's': return K_DOWN;
	case 'a': return K_LEFT;
	case 'd': return K_RIGHT;
	case 'e': return K_SELECT;
	case 'n': return K_NEXT;
	case 'p': return K_PREV;
	case 'h': return K_HOME;
	case 'm': return K_MENU;
	case 'b': return K_BACK;
	case 'q': return K_POWER;
	}
	return -1;
}

int usb_online(void) { return access("usb_plugged", F_OK) == 0; }
void usb_export(void) { puts("[usb export]"); fflush(stdout); }
void usb_unexport(void) { puts("[usb unexport]"); fflush(stdout); }
