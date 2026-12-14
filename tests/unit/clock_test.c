/* The Kindle's clock (src/clock.c): which times are real, the time zone a
 * browser's figures give, and the time kept on the drive. The time zone
 * strings are also checked by the C library itself on the PC. */
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <time.h>
#include "../../src/clock.h"
#include "../support/check.h"

static void ore_vere(void)
{
	CHECK(!clock_valid(0));                                 /* the Kindle's own, January 1970 */
	CHECK(!clock_valid(1205143));
	CHECK(clock_valid(1765640000));                         /* December 2025 */
	CHECK(!clock_valid(5000000000LL));
}

/* The local hour of t under tz, as the C library reads tz. */
static int local_hour(const char *tz, time_t t)
{
	struct tm tm;

	setenv("TZ", tz, 1);
	tzset();
	localtime_r(&t, &tm);
	return tm.tm_hour;
}

static void fuso_italiano(void)
{
	char tz[64];

	CHECK(tz_posix("Europe/Rome", -60, -120, -60, tz, sizeof tz) == 0);
	CHECK_EQ_STR(tz, "STD-1DST-2,M3.5.0/2,M10.5.0/3");
	CHECK_EQ_INT(local_hour(tz, 1765630800), 14);           /* 13 Dec 2025 13:00 UTC: winter, +1 */
	CHECK_EQ_INT(local_hour(tz, 1752408000), 14);           /* 13 Jul 2025 12:00 UTC: summer, +2 */
	CHECK_EQ_INT(local_hour(tz, 1743296400), 3);            /* 30 Mar 2025 01:00 UTC: just changed */
	CHECK_EQ_INT(local_hour(tz, 1743296399), 1);            /* one second before: 01:59 */
}

static void altri_fusi(void)
{
	char tz[64];

	CHECK(tz_posix("Europe/London", 0, -60, -60, tz, sizeof tz) == 0);
	CHECK_EQ_STR(tz, "STD0DST-1,M3.5.0/1,M10.5.0/2");
	CHECK(tz_posix("America/New_York", 300, 240, 300, tz, sizeof tz) == 0);
	CHECK_EQ_STR(tz, "STD5DST4,M3.2.0/2,M11.1.0/2");
	CHECK_EQ_INT(local_hour(tz, 1752408000), 8);            /* July, -4 */
	CHECK(tz_posix("Asia/Kolkata", -330, -330, -330, tz, sizeof tz) == 0);
	CHECK_EQ_STR(tz, "STD-5:30");
	CHECK_EQ_INT(local_hour(tz, 1765630800), 18);           /* 13:00 UTC is 18:30 */
	CHECK(tz_posix("Australia/Sydney", -660, -600, -660, tz, sizeof tz) == 0);   /* south: as it is now */
	CHECK_EQ_STR(tz, "STD-11");
	CHECK(tz_posix("", -60, -120, -120, tz, sizeof tz) == 0);   /* no name: the offset of now */
	CHECK_EQ_STR(tz, "STD-2");
	CHECK(tz_posix(NULL, 0, 0, 0, tz, sizeof tz) == 0);
	CHECK_EQ_STR(tz, "STD0");
}

static void fusi_impossibili(void)
{
	char tz[64];

	CHECK(tz_posix("Europe/Rome", -60, -120, 5000, tz, sizeof tz) == -1);
	CHECK(tz_posix("Europe/Rome", -60, -120, -60, tz, 8) == -1);   /* too small: refused */
}

static void ora_salvata(void)
{
	CHECK(clock_restore_to(1205143, 1765640000) == 1765640000);   /* the RTC lost it: back to the last known */
	CHECK(clock_restore_to(1765650000, 1765640000) == 0);        /* already later: left alone */
	CHECK(clock_restore_to(1205143, 0) == 0);                    /* nothing saved */
	CHECK(clock_restore_to(1205143, 1205000) == 0);              /* a 1970 time is no help */
}

static void giorno_della_home(void)
{
	char out[32];

	CHECK(clock_day_label(0, 13, 11, 0, out, sizeof out) == 0);
	CHECK_EQ_STR(out, "SUN 13 DEC");
	CHECK(clock_day_label(0, 13, 11, 1, out, sizeof out) == 0);
	CHECK_EQ_STR(out, "DOM 13 DIC");
	CHECK(clock_day_label(4, 1, 0, 1, out, sizeof out) == 0);
	CHECK_EQ_STR(out, "GIO 1 GEN");
}

static void giorno_impossibile(void)
{
	char out[32];

	CHECK(clock_day_label(7, 1, 0, 0, out, sizeof out) == -1);
	CHECK(clock_day_label(0, 1, 12, 0, out, sizeof out) == -1);
	CHECK(clock_day_label(0, 0, 0, 0, out, sizeof out) == -1);
	CHECK(clock_day_label(0, 13, 11, 0, out, 6) == -1);   /* "SUN 13 DEC" does not fit */
}

static void ora_dalla_rete(void)
{
	long long now = 1765700000LL, day = 86400;            /* December 2025 */

	CHECK(!clock_sync_due(now, 0, 0, 1));                 /* switched off */
	CHECK(!clock_sync_due(now, 0, 1, 0));                 /* no network saved */
	CHECK(clock_sync_due(now, 0, 1, 1));                  /* never asked */
	CHECK(clock_sync_due(0, now, 1, 1));                  /* the clock is in 1970 */
	CHECK(!clock_sync_due(now, now - 6 * day, 1, 1));     /* a week not passed yet */
	CHECK(clock_sync_due(now, now - 8 * day, 1, 1));
	CHECK(clock_sync_due(now, now + day, 1, 1));          /* the clock went back */
}

static void fuso_predefinito(void)
{
	const char *tz = clock_default_tz(1);

	CHECK(tz && !strcmp(tz, "CET-1CEST,M3.5.0,M10.5.0/3"));
	CHECK(clock_default_tz(0) == NULL);
	setenv("TZ", tz, 1);                                  /* the C library takes it: */
	tzset();                                              /* 1 July 12:00 UTC is 14:00 */
	{
		time_t t = 1751371200;                            /* 2025-07-01 12:00 UTC */
		struct tm tm;
		localtime_r(&t, &tm);
		CHECK(tm.tm_hour == 14);
		t = 1735732800;                                   /* 2025-01-01 12:00 UTC: 13:00 */
		localtime_r(&t, &tm);
		CHECK(tm.tm_hour == 13);
	}
	unsetenv("TZ");
	tzset();
}

int main(void)
{
	puts("clock_test");
	RUN("Solo un'ora dopo il 2025 conta come vera, non quella del 1970 del Kindle", ore_vere);
	RUN("Il fuso italiano dà l'ora giusta d'inverno, d'estate e al cambio", fuso_italiano);
	RUN("Londra, New York, l'India e l'emisfero sud hanno il loro fuso", altri_fusi);
	RUN("Scostamenti impossibili o spazio troppo piccolo sono rifiutati", fusi_impossibili);
	RUN("All'avvio si torna all'ultima ora salvata solo se l'orologio è indietro", ora_salvata);
	RUN("Il giorno della Home è in maiuscolo, in inglese o in italiano", giorno_della_home);
	RUN("Un giorno fuori intervallo o un buffer piccolo sono rifiutati", giorno_impossibile);
	RUN("L'ora si chiede alla rete solo se serve: mai chiesta, vecchia, indietro o non vera", ora_dalla_rete);
	RUN("Senza fuso dal browser l'italiano prende quello di Roma, l'inglese UTC", fuso_predefinito);
	return test_summary("clock_test");
}
