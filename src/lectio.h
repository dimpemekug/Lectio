#ifndef LECTIO_H
#define LECTIO_H
#include <stdint.h>
#include <mupdf/fitz.h>
#include "../config.h"
#include "pos.h"
#include "settings.h"
#include "book.h"
#include "draw.h"
#include "disp.h"
#include "keys.h"
#include "lang.h"
#include "notes.h"


extern fz_context *ctx;

/* main.c */
void mem_log(const char *when);                /* a "mem" line: free memory, lectio's use and peak */
void log_close(void);                          /* before unmounting the drive */
/* Profiling: with PROFILE_FILE on the drive (checked at start and after
 * every rescan, so after USB too), TIMED("name", statement) logs
 * "time name: N ms" around the statement; without it, only a test of
 * profile_on. For a value: TIMED("lib_scan", n = lib_scan(b, max)). */
extern int profile_on;
void profile_check(void);
long prof_ms(void);
long cpu_khz(void);                            /* the CPU's clock now, from cpufreq; -1 unknown */
void clock_set(long long t, const char *tz);   /* the time from a browser: system clock, RTC, drive (clock.h) */
#define TIMED(name, stmt) do { \
		long t0_ = profile_on ? prof_ms() : 0; \
		stmt; \
		if (profile_on) \
			logmsg("time %s: %ld ms", name, prof_ms() - t0_); \
	} while (0)
int input_next(int timeout_ms);                /* enum key, KNONE on timeout; runs the screensaver */
extern long saver_ms;                          /* total time spent in the screensaver */

/* backend: eink.c + input.c + usb.c on device, host.c on PC */
int input_init(void);
int input_raw(int timeout_ms);                 /* raw key code, -1 on timeout */
/* When the key input_raw() returned was pressed, in ms on the backend's own
 * clock: keys waiting in the queue keep their real spacing for the repeat
 * filter. Only differences between keys are used. */
extern long input_time_ms;
int usb_online(void);
void usb_export(void);
void usb_unexport(void);

/* main.c */
int battery_box(void);                         /* charge and time left; closing key */
void settings_load(void);
void settings_save(void);

/* lang.c */

/* gfx.c */
void gfx_init(void);
int gfx_text_w(const char *s, int px);
void gfx_text(int x, int baseline, int px, int gray, const char *s);
void gfx_text_fit(int x, int baseline, int px, int gray, const char *s, int maxw);
void gfx_message(const char *s);
void gfx_text_bold(int x, int baseline, int px, int gray, const char *s);
int gfx_symbol(int cx, int cy, int px, int gray, int rune);   /* -1: no symbol font */
/* Text as it is, never through tr(): names of networks, what the user types.
 * heavy: the bold font. */
int gfx_text_w_as_is(const char *s, int px, int heavy);
void gfx_text_fit_as_is(int x, int baseline, int px, int gray, const char *s, int maxw, int heavy);
int key_wait(void);                            /* next key; KNONE = USB cable plugged in */
/* Boxed list over the current screen. Returns the chosen entry, or -1 with
 * *key = KBACK/KMENU (closed), KHOME, KPOWER or KNONE (USB). */
int menu_run(const char *title, const char **items, int n, int sel, int *key);
int gfx_text_w_bold(const char *s, int px);
void gfx_text_fit_bold(int x, int baseline, int px, int gray, const char *s, int maxw);
void gfx_battery(int x_right, int cy);
void gfx_header(const char *title);
/* Bold capitals spaced by track px (tactical theme); gfx_caps returns the width drawn. */
int gfx_caps_w(const char *s, int px, int track);
int gfx_caps(int x, int baseline, int px, int gray, const char *s, int maxw, int track);
void gfx_logo_screen(const char *wake, const char *title, int pct);   /* title, pct: the book being read, or NULL, -1 */
/* Codex pieces: Times Italic, the ribbon that marks a choice, the fleuron, an
 * index's dotted leader. gfx_select marks a chosen row in any theme and
 * returns the colour for its text. */
int gfx_text_w_italic(const char *s, int px);
void gfx_text_fit_italic(int x, int baseline, int px, int gray, const char *s, int maxw);
void gfx_ribbon(int x, int y, int h, int gray);
void gfx_fleuron(int cx, int cy, int px, int gray);
void gfx_leader(int x0, int x1, int y, int gray);
int gfx_select(int x, int y, int w, int h, int r);
int gfx_pill_label(int x_right, int cy, const char *s, int on_black);   /* classic: a value in a pill */
int gfx_plate(int x, int y, int px, const char *s, int track);   /* tactical label; x < 0: centred */        /* the sleep screen without a picture */
void gfx_hints(const char *back, const char *center, const char *menu, const char *home);
void gfx_row(int x, int y, int w, int h, const char *title, const char *sub, const char *note, int selected);
int gfx_info(const char *title, const char **lines, int n);   /* any key closes; returns it */
enum icon { ICON_USB, ICON_BOOKS, ICON_POWER, ICON_WIFI };
void gfx_icon(int kind, int cx, int cy);
/* Header, grey tile with an icon (icon < 0: empty), bold title, lines; y below. */
int gfx_status(const char *header, int icon, const char *title, const char **lines, int n);
void gfx_status_art(int *x, int *y, int *w, int *h);   /* the icon's box, for a picture */
int menu_run_w(const char *title, const char **items, int n, int sel, int *key, int w);
/* Number picker: left/right +-1, up/down +-big. The number, or -1 with *key. */
int pick_number(const char *title, const char *fmt, int v, int min, int max, int big, int *key);


/* games.c */
enum game { SUDOKU, CHECKERS, CHESS };
int games_run(enum game g);                    /* closing key, like reader_run */

/* library.c (the rules without MuPDF are in book.h / libmeta.c) */
int lib_scan(struct book *b, int max);         /* every book on the drive */
void lib_progress(struct book *b, int n);      /* reading order and progress again, no scan */
void lib_draw_grid(struct book *b, int n, int sel);
int lib_grid_per_page(void);
void lib_forget(const char *name);             /* cover, position, bookmarks... of a deleted book */
const char *lib_last_read(void);               /* most recently read book, or NULL */
int lib_cover(const char *name, int x, int y, int w, int h);   /* book's first page fitted in the box */
int lib_cover_top(const char *name, int x, int y, int w, int h);   /* as wide as the box, its top part */
int battery_read(int *pct, int *mah, int *ma); /* -1 if there is no gas gauge */

/* browse.c: the screens around the books */
enum screen { SCR_HOME, SCR_LIBRARY, SCR_FOLDERS, SCR_GAMES, SCR_SETTINGS, SCR_POWER, SCR_USB, SCR_WIFI };
int home_run(void);
int settings_run(void);
int library_run(void);
int folders_run(void);
void browse_rescan(void);                      /* after USB: the books changed */
void browse_start(void);                       /* at start: the last scan's books, checked after Home */
void net_time_start(void);                     /* main.c: the time from the network, if due */
void net_time_stop(void);
int browse_count(void);                        /* books on the drive */
int browse_reading(char *title, size_t n);     /* the book read last: its title, how far (-1: none) */

/* transfer.c: Home -> Wi-Fi transfer; returns SCR_HOME, SCR_POWER or SCR_USB */
int transfer_run(void);
/* wifipick.c: look for networks, choose one, type its password; WIFI_TXT is
 * written. -1 when a network was saved (connect to it now), else the screen
 * to go to (SCR_HOME, SCR_POWER, SCR_USB). */
int wifi_pick(void);

/* reader.c */
int reader_run(const char *name);
void reader_flush(void);                       /* write the open book's position now */
extern int reader_open;                        /* a book is on screen */              /* closing key; KNONE = USB plugged */

#endif
