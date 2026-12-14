/* The Kindle's clock (clock.c). Without Amazon's system nobody sets it: it
 * starts in January 1970. The Wi-Fi transfer page sends the time and time
 * zone of the phone or computer that opened it; Lectio sets the system
 * clock and the battery-backed RTC from it (the kernel reads the RTC at
 * boot) and keeps both on the drive (.lectio/clock, .lectio/timezone),
 * so a Kindle whose RTC lost power never goes back before the last time
 * it knew. Rules only here, no clock calls: tests/unit/clock_test.c. */
#ifndef CLOCK_H
#define CLOCK_H
#include <stddef.h>

#define CLOCK_MIN 1735689600LL                 /* 2025-01-01: anything earlier is not a real time */
#define CLOCK_MAX 4102444800LL                 /* 2100-01-01 */

int clock_valid(long long t);                  /* 1 if t can be a real time now */

/* A POSIX TZ string for a browser's time zone: its name ("Europe/Rome", ""
 * if unknown) and getTimezoneOffset() (minutes west of UTC) on 1 January,
 * on 1 July and now. Europe and North America get their summer time rules;
 * elsewhere the offset of now is kept as it is. 0, or -1 if the offsets
 * cannot be real or out is too small. */
int tz_posix(const char *zone, int jan_west, int jul_west, int now_west, char *out, size_t n);

/* At start: the time to set, if the clock is behind the last time saved
 * (saved); 0 to leave it alone. */
long long clock_restore_to(long long now, long long saved);

/* Time from the network ("wifi.sh time", NTP) at start: 1 if it is time to
 * ask. Only when enabled and a network is saved; then if the clock is not
 * real, if it never came from the network (last 0), if that was over
 * CLOCK_SYNC_DAYS ago or if the clock is now before it. */
#define CLOCK_SYNC_DAYS 7
int clock_sync_due(long long now, long long last, int enabled, int has_network);

/* The time zone to take when no browser gave one: Italy's for Italian
 * ("CET-1CEST,M3.5.0,M10.5.0/3"), none (UTC) otherwise. */
const char *clock_default_tz(int italian);

/* The day as the tactical Home shows it: "SUN 13 DEC" ("DOM 13 DIC" when
 * italian), from the fields of a struct tm (wday 0 = Sunday, mon 0 =
 * January). 0, or -1 if a field is out of range or out is too small. */
int clock_day_label(int wday, int mday, int mon, int italian, char *out, size_t n);

#endif
