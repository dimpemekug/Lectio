/* Kindle key codes to Lectio keys, and the auto-repeat filter.
 * tests/unit/keys_test.c builds this file alone. */
#include "keys.h"

int key_from_code(int code)
{
	switch (code) {
	case K_UP:     return KUP;
	case K_DOWN:   return KDOWN;
	case K_LEFT:   return KLEFT;
	case K_RIGHT:  return KRIGHT;
	case K_SELECT: return KOK;
	case K_NEXT:
	case K_NEXT2:  return KNEXT;
	case K_PREV:
	case K_PREV2:  return KPREV;
	case K_HOME:   return KHOME;
	case K_BACK:   return KBACK;
	case K_MENU:   return KMENU;
	case K_POWER:  return KPOWER;
	}
	return KNONE;
}

int key_repeat_ms(int code)
{
	switch (code) {
	case K_UP: case K_DOWN: case K_LEFT: case K_RIGHT:
		return KEY_REPEAT_NAV_MS;
	}
	return KEY_REPEAT_MS;
}

int key_filter(struct key_filter *f, int code, long now_ms)
{
	if (code == f->last_code && now_ms - f->last < key_repeat_ms(code))
		return 0;
	f->last = now_ms;
	f->last_code = code;
	return 1;
}
