/* The Kindle's clock: the rules; see clock.h. */
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include "clock.h"

int clock_valid(long long t)
{
	return t >= CLOCK_MIN && t < CLOCK_MAX;
}

/* POSIX offsets are west of UTC, as getTimezoneOffset(): -60 is "-1" (UTC+1). */
static void offset(int west, char *out, size_t n)
{
	int a = abs(west);

	if (a % 60)
		snprintf(out, n, "%s%d:%02d", west < 0 ? "-" : "", a / 60, a % 60);
	else
		snprintf(out, n, "%s%d", west < 0 ? "-" : "", a / 60);
}

int tz_posix(const char *zone, int jan_west, int jul_west, int now_west, char *out, size_t n)
{
	char std[16], dst[16];
	int k;

	if (abs(jan_west) > 16 * 60 || abs(jul_west) > 16 * 60 || abs(now_west) > 16 * 60)
		return -1;
	if (!zone)
		zone = "";
	offset(jan_west, std, sizeof std);
	offset(jul_west, dst, sizeof dst);
	/* summer time north of the equator: less west in July, whole hours */
	if (jul_west < jan_west && jan_west % 60 == 0 && jul_west % 60 == 0 && !strncmp(zone, "Europe/", 7))
		/* the change is at 01:00 UTC, written in local time before it */
		k = snprintf(out, n, "STD%sDST%s,M3.5.0/%d,M10.5.0/%d", std, dst, 1 - jan_west / 60, 1 - jul_west / 60);
	else if (jul_west < jan_west && !strncmp(zone, "America/", 8))
		k = snprintf(out, n, "STD%sDST%s,M3.2.0/2,M11.1.0/2", std, dst);
	else {
		offset(now_west, std, sizeof std);
		k = snprintf(out, n, "STD%s", std);
	}
	return k < 0 || (size_t)k >= n ? -1 : 0;
}

long long clock_restore_to(long long now, long long saved)
{
	return clock_valid(saved) && now < saved ? saved : 0;
}

int clock_day_label(int wday, int mday, int mon, int italian, char *out, size_t n)
{
	static const char *days[2][7] = {
		{ "SUN", "MON", "TUE", "WED", "THU", "FRI", "SAT" },
		{ "DOM", "LUN", "MAR", "MER", "GIO", "VEN", "SAB" },
	};
	static const char *months[2][12] = {
		{ "JAN", "FEB", "MAR", "APR", "MAY", "JUN", "JUL", "AUG", "SEP", "OCT", "NOV", "DEC" },
		{ "GEN", "FEB", "MAR", "APR", "MAG", "GIU", "LUG", "AGO", "SET", "OTT", "NOV", "DIC" },
	};
	int w;

	italian = !!italian;
	if (wday < 0 || wday > 6 || mon < 0 || mon > 11 || mday < 1 || mday > 31 || !n)
		return -1;
	w = snprintf(out, n, "%s %d %s", days[italian][wday], mday, months[italian][mon]);
	return w < 0 || (size_t)w >= n ? -1 : 0;
}

int clock_sync_due(long long now, long long last, int enabled, int has_network)
{
	if (!enabled || !has_network)
		return 0;
	if (!clock_valid(now) || last <= 0 || now < last)
		return 1;
	return now - last > CLOCK_SYNC_DAYS * 86400LL;
}

const char *clock_default_tz(int italian)
{
	return italian ? "CET-1CEST,M3.5.0,M10.5.0/3" : NULL;
}
