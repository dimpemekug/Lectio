/* The on-screen keyboard of the Wi-Fi screens (src/osk.c): the keys, moving
 * over them with the 5-way and what a press writes. */
#include <string.h>
#include "../../src/keys.h"
#include "../../src/osk.h"
#include "../support/check.h"

static void ogni_carattere_ascii_ha_un_tasto(void)
{
	int c, p, r, found;

	for (c = 33; c < 127; c++) {               /* the space has its own key */
		found = 0;
		for (p = 0; p < OSK_PAGES; p++)
			for (r = 0; r < OSK_ROWS; r++)
				found |= strchr(osk_row(p, r), c) != NULL;
		if (!found)
			CHECK_EQ_INT(c, 0);                /* the missing character, in the report */
	}
	for (p = 0; p < OSK_PAGES; p++)
		for (r = 0; r < OSK_ROWS; r++)
			CHECK((int)strlen(osk_row(p, r)) <= OSK_COLS);
}

static void si_comincia_dalla_q_e_si_scrive(void)
{
	struct osk k;

	osk_init(&k, "", 63);
	CHECK_EQ_INT(osk_key(&k, KOK), OSK_EDITED);
	CHECK_EQ_STR(k.text, "q");
	osk_key(&k, KDOWN);                        /* down: the a */
	osk_key(&k, KOK);
	CHECK_EQ_STR(k.text, "qa");
	osk_key(&k, KLEFT);                        /* left of the a: round to the @ */
	osk_key(&k, KOK);
	CHECK_EQ_STR(k.text, "qa@");
	osk_key(&k, KPREV);                        /* page back deletes */
	CHECK_EQ_STR(k.text, "qa");
}

static void maiuscole_simboli_spazio_e_ok(void)
{
	struct osk k;
	int r;

	osk_init(&k, "", 63);
	osk_key(&k, KUP);                          /* from the q up to the digits */
	osk_key(&k, KUP);                          /* and round to the actions, under the 1 */
	CHECK_EQ_INT(k.row, OSK_ROWS);
	CHECK_EQ_INT(k.col, OSK_SHIFT);
	CHECK_EQ_STR(osk_act_label(&k, OSK_SHIFT), "ABC");
	osk_key(&k, KOK);                          /* ABC */
	CHECK_EQ_INT(k.page, OSK_UPPER);
	CHECK_EQ_STR(osk_act_label(&k, OSK_SHIFT), "abc");
	osk_key(&k, KDOWN);                        /* down from the actions: the digits */
	osk_key(&k, KDOWN);
	osk_key(&k, KOK);
	CHECK_EQ_STR(k.text, "Q");
	osk_key(&k, KNEXT);                        /* page forward: the symbols */
	CHECK_EQ_INT(k.page, OSK_SYMBOLS);
	osk_key(&k, KOK);
	CHECK_EQ_STR(k.text, "Q+");
	osk_key(&k, KDOWN), osk_key(&k, KDOWN);    /* the short last row: }~ */
	CHECK_EQ_INT(k.row, 3);
	CHECK_EQ_INT(k.col, 0);
	osk_key(&k, KDOWN);                        /* the actions: under the } */
	osk_key(&k, KRIGHT), osk_key(&k, KRIGHT);  /* space */
	osk_key(&k, KOK);
	CHECK_EQ_STR(k.text, "Q+ ");
	osk_key(&k, KRIGHT);                       /* erase */
	CHECK_EQ_STR(osk_act_label(&k, k.col), "Erase");
	osk_key(&k, KOK);
	CHECK_EQ_STR(k.text, "Q+");
	osk_key(&k, KRIGHT);
	r = osk_key(&k, KOK);
	CHECK_EQ_INT(r, OSK_ENTER);
	osk_key(&k, KRIGHT);                       /* round the actions */
	CHECK_EQ_INT(k.col, OSK_SHIFT);
}

static void la_colonna_resta_passando_tra_le_righe(void)
{
	struct osk k;

	osk_init(&k, "", 63);
	k.row = 1, k.col = 9;                      /* the p */
	osk_key(&k, KDOWN);
	osk_key(&k, KDOWN);                        /* the _ */
	CHECK_EQ_INT(k.col, 9);
	osk_key(&k, KDOWN);                        /* the actions: OK */
	CHECK_EQ_INT(k.col, OSK_DONE);
	osk_key(&k, KUP);                          /* back over it: the . of the last row */
	CHECK_EQ_INT(k.row, 3);
	CHECK_EQ_INT(k.col, 8);
	osk_key(&k, KNEXT), osk_key(&k, KNEXT);    /* symbols: that row has 2 keys */
	CHECK_EQ_INT(k.col, 1);
}

static void il_testo_ha_un_limite_e_si_cancella_intero(void)
{
	struct osk k;
	int i;

	osk_init(&k, "1234567", 8);
	osk_key(&k, KOK), osk_key(&k, KOK);
	CHECK_EQ_STR(k.text, "1234567q");          /* the 9th byte does not fit */
	osk_init(&k, "Caff\xc3\xa8", 32);          /* a prefilled name with an è */
	osk_key(&k, KPREV);
	CHECK_EQ_STR(k.text, "Caff");
	for (i = 0; i < 10; i++)
		osk_key(&k, KPREV);
	CHECK_EQ_STR(k.text, "");
	osk_init(&k, "troppo lungo per il limite", 6);
	CHECK_EQ_STR(k.text, "troppo");
}

static void menu_nasconde_indietro_annulla_home_e_del_chiamante(void)
{
	struct osk k;

	osk_init(&k, "", 63);
	CHECK(!k.hidden);
	osk_key(&k, KMENU);
	CHECK(k.hidden);
	osk_key(&k, KMENU);
	CHECK(!k.hidden);
	CHECK_EQ_INT(osk_key(&k, KBACK), OSK_CANCEL);
	CHECK_EQ_INT(osk_key(&k, KHOME), OSK_OTHER);
	CHECK_EQ_INT(osk_key(&k, KPOWER), OSK_OTHER);
	CHECK_EQ_INT(osk_key(&k, KNONE), OSK_OTHER);
}

int main(void)
{
	RUN("Ogni carattere ASCII stampabile ha un tasto, al massimo 10 per riga", ogni_carattere_ascii_ha_un_tasto);
	RUN("Si parte dalla q; OK scrive il tasto, pagina indietro cancella", si_comincia_dalla_q_e_si_scrive);
	RUN("Maiuscole, simboli, spazio, cancella e OK dalla riga dei comandi", maiuscole_simboli_spazio_e_ok);
	RUN("Passando tra righe e pagine la colonna resta, o va all'ultimo tasto", la_colonna_resta_passando_tra_le_righe);
	RUN("Il testo ha un limite di byte e si cancella un carattere intero", il_testo_ha_un_limite_e_si_cancella_intero);
	RUN("Menu nasconde il testo, Indietro annulla, Home e Accensione al chiamante", menu_nasconde_indietro_annulla_home_e_del_chiamante);
	return test_summary("osk");
}
