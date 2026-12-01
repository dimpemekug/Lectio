/* Kindle key codes and the auto-repeat filter (src/keys.c). */
#include <stdio.h>
#include "../../src/keys.h"
#include "../support/check.h"

static void codici_dei_tasti(void)
{
	CHECK_EQ_INT(key_from_code(K_UP), KUP);
	CHECK_EQ_INT(key_from_code(K_DOWN), KDOWN);
	CHECK_EQ_INT(key_from_code(K_LEFT), KLEFT);
	CHECK_EQ_INT(key_from_code(K_RIGHT), KRIGHT);
	CHECK_EQ_INT(key_from_code(K_SELECT), KOK);
	CHECK_EQ_INT(key_from_code(K_HOME), KHOME);
	CHECK_EQ_INT(key_from_code(K_BACK), KBACK);
	CHECK_EQ_INT(key_from_code(K_MENU), KMENU);
	CHECK_EQ_INT(key_from_code(K_POWER), KPOWER);
}

static void tasti_pagina_sui_due_lati(void)
{
	CHECK_EQ_INT(key_from_code(K_NEXT), KNEXT);
	CHECK_EQ_INT(key_from_code(K_NEXT2), KNEXT);
	CHECK_EQ_INT(key_from_code(K_PREV), KPREV);
	CHECK_EQ_INT(key_from_code(K_PREV2), KPREV);
}

static void tasti_sconosciuti(void)
{
	CHECK_EQ_INT(key_from_code(29), KNONE);                /* the Keyboard key */
	CHECK_EQ_INT(key_from_code(114), KNONE);               /* volume */
	CHECK_EQ_INT(key_from_code(-1), KNONE);
}

static void ripetizioni_troppo_vicine(void)
{
	struct key_filter f = KEY_FILTER_INIT;

	CHECK(key_filter(&f, K_NEXT, 1000));
	CHECK(!key_filter(&f, K_NEXT, 1000 + KEY_REPEAT_MS - 1));
	CHECK(key_filter(&f, K_NEXT, 1000 + KEY_REPEAT_MS));
}

static void frecce_piu_rapide(void)
{
	struct key_filter f = KEY_FILTER_INIT;

	CHECK(KEY_REPEAT_NAV_MS < KEY_REPEAT_MS);
	CHECK_EQ_INT(key_repeat_ms(K_UP), KEY_REPEAT_NAV_MS);
	CHECK_EQ_INT(key_repeat_ms(K_RIGHT), KEY_REPEAT_NAV_MS);
	CHECK_EQ_INT(key_repeat_ms(K_NEXT), KEY_REPEAT_MS);
	CHECK_EQ_INT(key_repeat_ms(K_SELECT), KEY_REPEAT_MS);
	/* holding Down: a repeat after KEY_REPEAT_NAV_MS passes, where a page key would not */
	CHECK(key_filter(&f, K_DOWN, 1000));
	CHECK(!key_filter(&f, K_DOWN, 1000 + KEY_REPEAT_NAV_MS - 1));
	CHECK(key_filter(&f, K_DOWN, 1000 + KEY_REPEAT_NAV_MS));
	CHECK(key_filter(&f, K_NEXT, 5000));
	CHECK(!key_filter(&f, K_NEXT, 5000 + KEY_REPEAT_NAV_MS));
}

static void tasti_diversi_passano_sempre(void)
{
	struct key_filter f = KEY_FILTER_INIT;

	CHECK(key_filter(&f, K_NEXT, 1000));
	CHECK(key_filter(&f, K_PREV, 1001));
	CHECK(key_filter(&f, K_NEXT, 1002));
}

static void il_primo_tasto_passa(void)
{
	struct key_filter f = KEY_FILTER_INIT;

	CHECK(key_filter(&f, K_UP, 0));                        /* even at time 0 */
}

static void tasti_in_coda(void)
{
	struct key_filter f = KEY_FILTER_INIT;

	/* three presses 200 ms apart, all read at once after a refresh: the
	 * filter gets the times they were pressed (input_time_ms), so all pass */
	CHECK(key_filter(&f, K_NEXT, 5000));
	CHECK(key_filter(&f, K_NEXT, 5200));
	CHECK(key_filter(&f, K_NEXT, 5400));
}

int main(void)
{
	puts("keys_test");
	RUN("Ogni tasto del Kindle ha il suo significato", codici_dei_tasti);
	RUN("I tasti pagina dei due lati fanno la stessa cosa", tasti_pagina_sui_due_lati);
	RUN("Tastiera, volume e codici sconosciuti non fanno nulla", tasti_sconosciuti);
	RUN("Le ripetizioni dello stesso tasto più vicine di KEY_REPEAT_MS si scartano",
	    ripetizioni_troppo_vicine);
	RUN("Tenendo premuta una freccia si scorre più rapido che con i tasti pagina", frecce_piu_rapide);
	RUN("Tasti diversi passano anche se vicini", tasti_diversi_passano_sempre);
	RUN("Il primo tasto passa sempre", il_primo_tasto_passa);
	RUN("Tasti in coda con i loro tempi veri non sono scambiati per ripetizioni", tasti_in_coda);
	return test_summary("keys_test");
}
