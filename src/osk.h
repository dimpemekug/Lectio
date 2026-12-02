/* The on-screen keyboard of the Wi-Fi network screens (osk.c): what the keys
 * are and what a press does, without drawing (wifipick.c draws it). The 5-way
 * moves over a grid of OSK_COLS columns: OSK_ROWS rows of characters on three
 * pages (abc, ABC, symbols: all printable ASCII between them), and under them
 * a row of OSK_ACTS wide keys. tests/unit/osk_test.c builds it alone. */
#ifndef OSK_H
#define OSK_H

#define OSK_COLS  10
#define OSK_ROWS  4                            /* rows of characters; row OSK_ROWS is the actions */
#define OSK_MAX   64                           /* bytes of text at most */

enum osk_page { OSK_LOWER, OSK_UPPER, OSK_SYMBOLS, OSK_PAGES };
enum osk_act { OSK_SHIFT, OSK_SYMS, OSK_SPACE, OSK_DELETE, OSK_DONE, OSK_ACTS };
/* what osk_key() did */
enum osk_result { OSK_MOVED, OSK_EDITED, OSK_ENTER, OSK_CANCEL, OSK_OTHER };

struct osk {
	char text[OSK_MAX + 1];
	int max;                                   /* bytes allowed, <= OSK_MAX */
	int page, row, col;                        /* on the action row, col is the action */
	int hidden;                                /* the text shown as dots */
};

void osk_init(struct osk *k, const char *text, int max);
const char *osk_row(int page, int row);       /* the characters of a row */
const char *osk_act_label(const struct osk *k, int act);   /* English, for tr() */
/* A key (enum key): arrows move, OK presses the key under the cursor, page back
 * deletes, page forward shows the next page, Menu hides or shows the text, Back
 * cancels. OSK_OTHER for Home, Power and the rest, left to the caller. */
int osk_key(struct osk *k, int key);

#endif
