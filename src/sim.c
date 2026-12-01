/* Simulator backend for `make sim`: the same UI as `make host`, shown in an
 * SDL2 window, with the Kindle keys on the PC keyboard.
 *
 *   arrows        5-way            Return/Space  5-way centre
 *   PgDn / .      page forward     PgUp / ,      page back
 *   H / Home      Home             Esc / Bksp    Back
 *   M             Menu             P             Power
 *   U             plug or unplug the USB cable
 *   F12           save the screen as screenshot-N.pgm and .bmp (in the folder lectio runs in)
 *
 * It runs from a folder holding `us/` (the Kindle drive): `make run-sim` makes one
 * in sim/. Power switches lectio off; press P again to start it, like the Kindle.
 *
 * Scripted, for tests/e2e/: LECTIO_SIM_KEYS holds keys in the letters of
 * `make host` (w/a/s/d e n/p h m b q). Each one is given only when lectio waits
 * with nothing else to do; after the last the screen is saved to
 * LECTIO_SIM_SHOT (PGM) and the simulator quits. SDL_VIDEODRIVER=dummy runs it
 * without a window. */
#include <SDL.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <unistd.h>
#ifdef __APPLE__
#include <mach-o/dyld.h>
#endif
#include "lectio.h"

static SDL_Window *win;
static SDL_Renderer *ren;
static SDL_Texture *tex;
static int usb_plugged;
long input_time_ms;
static uint32_t palette[256];

static void set_title(void)
{
	char t[64];

	snprintf(t, sizeof t, "Lectio sim%s", usb_plugged ? "  -  USB connected (U to unplug)" : "");
	SDL_SetWindowTitle(win, t);
}

static void present(void)
{
	static uint32_t px[SCREEN_W * SCREEN_H];
	int i;

	for (i = 0; i < SCREEN_W * SCREEN_H; i++)
		px[i] = palette[screen[i]];
	SDL_UpdateTexture(tex, NULL, px, SCREEN_W * 4);
	SDL_RenderClear(ren);
	SDL_RenderCopy(ren, tex, NULL, NULL);
	SDL_RenderPresent(ren);
}

/* Save the gray screen exactly as lectio drew it (no e-ink tint), as PGM
 * like `make host` and as BMP for any image viewer. */
static void screenshot(void)
{
	static int n;
	char name[64];
	SDL_Surface *s;
	FILE *f;

	n++;
	snprintf(name, sizeof name, "screenshot-%d.pgm", n);
	if ((f = fopen(name, "wb"))) {
		fprintf(f, "P5\n%d %d\n255\n", SCREEN_W, SCREEN_H);
		fwrite(screen, 1, sizeof screen, f);
		fclose(f);
	}
	s = SDL_CreateRGBSurfaceWithFormatFrom(screen, SCREEN_W, SCREEN_H, 8, SCREEN_W,
	                                       SDL_PIXELFORMAT_INDEX8);
	if (s) {
		SDL_Color g[256];
		int i;

		for (i = 0; i < 256; i++)
			g[i].r = g[i].g = g[i].b = i, g[i].a = 255;
		SDL_SetPaletteColors(s->format->palette, g, 0, 256);
		snprintf(name, sizeof name, "screenshot-%d.bmp", n);
		SDL_SaveBMP(s, name);
		SDL_FreeSurface(s);
	}
	printf("[saved screenshot-%d.pgm / .bmp]\n", n);
	fflush(stdout);
}

/* Restart the simulator, as the Power key starts a switched-off Kindle. */
static void restart(void)
{
	char path[1024];
#ifdef __APPLE__
	uint32_t len = sizeof path;

	if (_NSGetExecutablePath(path, &len) != 0)
		return;
#else
	ssize_t len = readlink("/proc/self/exe", path, sizeof path - 1);

	if (len <= 0)
		return;
	path[len] = 0;
#endif
	SDL_Quit();
	execl(path, path, (char *)NULL);
}

/* power_off() calls exit(0) on HOST: keep "Lectio is off" on screen until
 * Power (start again) or the window is closed. */
static void at_exit(void)
{
	SDL_Event e;

	if (!win)
		return;
	present();
	while (SDL_WaitEvent(&e)) {
		if (e.type == SDL_QUIT)
			break;
		if (e.type == SDL_WINDOWEVENT)
			present();
		if (e.type == SDL_KEYDOWN && e.key.keysym.sym == SDLK_p)
			restart();
	}
	SDL_Quit();
}

int disp_init(void)
{
	int i;

	if (SDL_Init(SDL_INIT_VIDEO) != 0) {
		fprintf(stderr, "SDL: %s\n", SDL_GetError());
		exit(1);
	}
	SDL_SetHint(SDL_HINT_RENDER_SCALE_QUALITY, "1");
	win = SDL_CreateWindow("Lectio sim", SDL_WINDOWPOS_CENTERED, SDL_WINDOWPOS_CENTERED,
	                       SCREEN_W, SCREEN_H, SDL_WINDOW_ALLOW_HIGHDPI | SDL_WINDOW_RESIZABLE);
	ren = win ? SDL_CreateRenderer(win, -1, SDL_RENDERER_PRESENTVSYNC) : NULL;
	tex = ren ? SDL_CreateTexture(ren, SDL_PIXELFORMAT_ARGB8888, SDL_TEXTUREACCESS_STREAMING,
	                              SCREEN_W, SCREEN_H) : NULL;
	if (!tex) {
		fprintf(stderr, "SDL: %s\n", SDL_GetError());
		exit(1);
	}
	SDL_RenderSetLogicalSize(ren, SCREEN_W, SCREEN_H);
	SDL_SetRenderDrawColor(ren, 40, 40, 40, 255);
	/* e-ink look: black is a dark gray, white a light warm gray */
	for (i = 0; i < 256; i++) {
		int r = 0x22 + (0xe9 - 0x22) * i / 255, g = 0x22 + (0xe8 - 0x22) * i / 255,
		    b = 0x22 + (0xe2 - 0x22) * i / 255;
		palette[i] = 0xff000000u | r << 16 | g << 8 | b;
	}
	atexit(at_exit);
	printf("lectio sim: arrows = 5-way, Return = centre, PgDn/PgUp = pages, H = Home,\n"
	       "Esc = Back, M = Menu, P = Power, U = USB cable, F12 = screenshot\n");
	fflush(stdout);
	set_title();
	return 0;
}

void disp_flush(int full) { disp_note(0, 0, SCREEN_W, SCREEN_H); present(); }
void disp_area(int x, int y, int w, int h) { disp_note(x, y, w, h); present(); }
void disp_area_gray(int x, int y, int w, int h) { disp_note(x, y, w, h); present(); }

int input_init(void) { return 0; }

static int key_code(SDL_Keycode k)
{
	switch (k) {
	case SDLK_UP:       return K_UP;
	case SDLK_DOWN:     return K_DOWN;
	case SDLK_LEFT:     return K_LEFT;
	case SDLK_RIGHT:    return K_RIGHT;
	case SDLK_RETURN:
	case SDLK_KP_ENTER:
	case SDLK_SPACE:    return K_SELECT;
	case SDLK_PAGEDOWN:
	case SDLK_PERIOD:   return K_NEXT;
	case SDLK_PAGEUP:
	case SDLK_COMMA:    return K_PREV;
	case SDLK_h:
	case SDLK_HOME:     return K_HOME;
	case SDLK_ESCAPE:
	case SDLK_BACKSPACE: return K_BACK;
	case SDLK_m:        return K_MENU;
	case SDLK_p:        return K_POWER;
	}
	return -1;
}

static int script_key(char c)
{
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

/* The next scripted key, when lectio is idle; quits after the last one. */
static int script_next(void)
{
	static const char *keys;
	const char *shot;
	FILE *f;

	if (!keys)
		keys = getenv("LECTIO_SIM_KEYS");
	if (*keys) {
		input_time_ms = SDL_GetTicks();
		return script_key(*keys++);
	}
	if ((shot = getenv("LECTIO_SIM_SHOT")) && (f = fopen(shot, "wb"))) {
		fprintf(f, "P5\n%d %d\n255\n", SCREEN_W, SCREEN_H);
		fwrite(screen, 1, sizeof screen, f);
		fclose(f);
	}
	SDL_DestroyWindow(win);
	win = NULL;                                /* at_exit() must not wait for a key */
	SDL_Quit();
	exit(0);
}

/* Next key code, -1 on timeout (-1 = wait forever). Window events are
 * handled here, so the window stays live while lectio waits for a key. */
int input_raw(int timeout_ms)
{
	Uint32 end = SDL_GetTicks() + (Uint32)(timeout_ms < 0 ? 0 : timeout_ms);
	SDL_Event e;

	if (getenv("LECTIO_SIM_KEYS") && (timeout_ms < 0 || timeout_ms >= POLL_MS)) {
		while (SDL_PollEvent(&e))              /* keep the window alive */
			;
		return script_next();
	}

	for (;;) {
		int left = timeout_ms < 0 ? -1 : (int)(end - SDL_GetTicks());
		int got;

		if (timeout_ms >= 0 && left <= 0)
			got = SDL_PollEvent(&e);
		else
			got = left < 0 ? SDL_WaitEvent(&e) : SDL_WaitEventTimeout(&e, left);
		if (!got)
			return -1;
		switch (e.type) {
		case SDL_QUIT:
			SDL_DestroyWindow(win);
			win = NULL;
			SDL_Quit();
			exit(0);
		case SDL_WINDOWEVENT:
			present();
			break;
		case SDL_KEYDOWN:
			if (e.key.keysym.sym == SDLK_u) {
				usb_plugged = !usb_plugged;
				set_title();
				return -1;             /* callers re-check usb_online() */
			}
			if (e.key.keysym.sym == SDLK_F12) {
				screenshot();
				break;
			}
			{
				int c = key_code(e.key.keysym.sym);
				if (c >= 0) {
					input_time_ms = e.key.timestamp;   /* SDL's time of the press */
					return c;
				}
			}
			break;
		}
	}
}

int usb_online(void) { return usb_plugged; }
void usb_export(void) { puts("[usb export: copy books into us/books, then press U]"); fflush(stdout); }
void usb_unexport(void) { puts("[usb unexport]"); fflush(stdout); }
