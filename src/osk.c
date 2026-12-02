/* The on-screen keyboard: see osk.h. */
#include <stdio.h>
#include <string.h>
#include "keys.h"
#include "osk.h"

static const char *const rows[OSK_PAGES][OSK_ROWS] = {
	{ "1234567890", "qwertyuiop", "asdfghjkl@", "zxcvbnm.-_" },
	{ "1234567890", "QWERTYUIOP", "ASDFGHJKL@", "ZXCVBNM.-_" },
	{ "!\"#$%&'()*", "+,-./:;<=>", "?@[\\]^_`{|", "}~" },   /* the 32 ASCII symbols */
};

void osk_init(struct osk *k, const char *text, int max)
{
	memset(k, 0, sizeof *k);
	k->max = max > 0 && max <= OSK_MAX ? max : OSK_MAX;
	snprintf(k->text, (size_t)k->max + 1, "%s", text ? text : "");
	k->row = 1;                                /* on the q: letters first */
}

const char *osk_row(int page, int row)
{
	return page >= 0 && page < OSK_PAGES && row >= 0 && row < OSK_ROWS ? rows[page][row] : "";
}

const char *osk_act_label(const struct osk *k, int act)
{
	switch (act) {
	case OSK_SHIFT:  return k->page == OSK_UPPER ? "abc" : "ABC";
	case OSK_SYMS:   return k->page == OSK_SYMBOLS ? "abc" : "#+=";
	case OSK_SPACE:  return "space";
	case OSK_DELETE: return "Erase";
	default:         return "OK";
	}
}

static int row_len(const struct osk *k, int row)
{
	return row == OSK_ROWS ? OSK_ACTS : (int)strlen(rows[k->page][row]);
}

static void clamp(struct osk *k)
{
	int n = row_len(k, k->row);

	if (k->col >= n)
		k->col = n - 1;
}

static void put(struct osk *k, char c)
{
	size_t len = strlen(k->text);

	if ((int)len < k->max)
		k->text[len] = c, k->text[len + 1] = 0;
}

static void delete_one(struct osk *k)
{
	size_t len = strlen(k->text);

	while (len > 0 && ((unsigned char)k->text[len - 1] & 0xC0) == 0x80)
		len--;                                 /* a whole UTF-8 character (a prefilled name) */
	if (len > 0)
		len--;
	k->text[len] = 0;
}

static void set_page(struct osk *k, int page)
{
	k->page = page;
	if (k->row < OSK_ROWS)
		clamp(k);
}

int osk_key(struct osk *k, int key)
{
	switch (key) {
	case KLEFT:
	case KRIGHT: {
		int n = row_len(k, k->row);
		k->col = (k->col + (key == KLEFT ? n - 1 : 1)) % n;
		return OSK_MOVED;
	}
	case KUP:
		if (k->row == OSK_ROWS) {              /* from an action to the characters over it */
			k->row = OSK_ROWS - 1;
			k->col = k->col * OSK_COLS / OSK_ACTS;
		} else if (k->row == 0) {
			k->row = OSK_ROWS;
			k->col = k->col * OSK_ACTS / OSK_COLS;
			return OSK_MOVED;
		} else
			k->row--;
		clamp(k);
		return OSK_MOVED;
	case KDOWN:
		if (k->row == OSK_ROWS) {
			k->row = 0;
			k->col = k->col * OSK_COLS / OSK_ACTS;
		} else if (k->row == OSK_ROWS - 1) {
			k->row = OSK_ROWS;
			k->col = k->col * OSK_ACTS / OSK_COLS;
			return OSK_MOVED;
		} else
			k->row++;
		clamp(k);
		return OSK_MOVED;
	case KOK:
		if (k->row < OSK_ROWS) {
			put(k, rows[k->page][k->row][k->col]);
			return OSK_EDITED;
		}
		switch (k->col) {
		case OSK_SHIFT:  set_page(k, k->page == OSK_UPPER ? OSK_LOWER : OSK_UPPER); return OSK_MOVED;
		case OSK_SYMS:   set_page(k, k->page == OSK_SYMBOLS ? OSK_LOWER : OSK_SYMBOLS); return OSK_MOVED;
		case OSK_SPACE:  put(k, ' '); return OSK_EDITED;
		case OSK_DELETE: delete_one(k); return OSK_EDITED;
		default:         return OSK_ENTER;
		}
	case KPREV:
		delete_one(k);
		return OSK_EDITED;
	case KNEXT:
		set_page(k, (k->page + 1) % OSK_PAGES);
		return OSK_MOVED;
	case KMENU:
		k->hidden = !k->hidden;
		return OSK_MOVED;
	case KBACK:
		return OSK_CANCEL;
	}
	return OSK_OTHER;
}
