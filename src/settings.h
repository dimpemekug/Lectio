/* User settings (settings.c). Each setting is an index into a table of
 * choices in config.h, so a saved file stays valid when values are tuned. */
#ifndef SETTINGS_H
#define SETTINGS_H
#include <stddef.h>
#include "../config.h"

enum sort_mode { SORT_RECENT, SORT_TITLE, SORT_AUTHOR, SORT_ADDED, SORT_FOLDERS, SORT_MODES };
/* SAVER_COVER: the book's cover while reading, Amazon's pictures elsewhere */
enum saver_mode { SAVER_COVER, SAVER_IMAGE, SAVER_LOGO, SAVER_KINDLE, SAVER_MODES };

enum face { FACE_BOOK, FACE_SERIF, FACE_SANS, FACES };
enum align { ALIGN_BOOK, ALIGN_JUSTIFY, ALIGN_LEFT, ALIGNS };
enum lib_view { VIEW_LIST, VIEW_COVERS, VIEWS };
enum lr_keys { LR_CHAPTER, LR_PAGE, LR_MODES };
/* behind the sleep screen: the CPU idles, or suspend to RAM ("mem"). The
 * lighter "standby" (2) was tried and removed: the watchdog keeps counting
 * in it and resets the Kindle after ~2 min (NOTES.md, Suspend); a saved 2
 * reads as off. */
enum sleep_mode { SLEEP_OFF, SLEEP_MEM, SLEEP_MODES };
/* how the screens around the books look: rounded and calm; a black header
 * band, cut corners and capitals; or a book's own (serif, an index, a
 * ribbon). Same numbers as enum gfx_look in draw.h. Codex is the default. */
enum ui_theme { THEME_CLASSIC, THEME_TACTICAL, THEME_CODEX, THEMES };

struct settings {
	int font, margin, spacing, refresh;        /* indexes into the tables below */
	int status_bar;                            /* 0/1 */
	int sort;                                  /* library tab: SORT_RECENT, SORT_TITLE, SORT_AUTHOR */
	int saver;                                 /* enum saver_mode */
	int face, align;                           /* enum face, enum align */
	int book_style;                            /* 1: the book's own CSS */
	int view;                                  /* enum lib_view */
	int reverse;                               /* library sort direction */
	int lr_keys;                               /* 5-way left/right in a book: enum lr_keys */
	int night;                                 /* white text on black */
	int time_left;                             /* minutes left in the status bar */
	int deep_sleep;                            /* enum sleep_mode */
	int theme;                                 /* enum ui_theme */
	int net_time;                              /* 1: the time from the network at start (clock.h) */
};

#define SET_DEFAULTS { SET_FONT_DEFAULT, 1, 0, SET_REFRESH_DEFAULT, 1, SORT_RECENT, SAVER_COVER, \
                       FACE_BOOK, ALIGN_BOOK, 1, VIEW_LIST, 0, LR_CHAPTER, 0, 1, 0, THEME_CODEX, 1 }

extern struct settings set;
extern const int set_font_px[SET_FONTS];
extern const int set_margin_px[SET_MARGINS];
extern const int set_spacing_pct[SET_SPACINGS];
extern const int set_refresh_pages[SET_REFRESHES];

void settings_parse(struct settings *s, const char *text);   /* defaults + what text sets */
int settings_format(const struct settings *s, char *buf, size_t n);   /* -1 if n is too small */
int settings_layout_key(const struct settings *s);

#endif
