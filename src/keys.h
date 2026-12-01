/* Kindle key codes to Lectio keys, and the auto-repeat filter (keys.c).
 * No device or clock here: the caller passes the time. */
#ifndef KEYS_H
#define KEYS_H
#include "../config.h"

enum key { KNONE, KUP, KDOWN, KLEFT, KRIGHT, KOK, KNEXT, KPREV, KHOME, KPOWER, KMENU, KBACK };

int key_from_code(int code);                   /* enum key; KNONE for an unknown code */

/* Repeats of the same key closer than key_repeat_ms() are dropped:
 * KEY_REPEAT_NAV_MS for the 5-way arrows, KEY_REPEAT_MS for the rest. */
int key_repeat_ms(int code);
struct key_filter { long last; int last_code; };
#define KEY_FILTER_INIT { 0, -1 }
int key_filter(struct key_filter *f, int code, long now_ms);   /* 1 = keep the press */

#endif
