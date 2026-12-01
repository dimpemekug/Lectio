/* Per-book records and reading positions (src/pos.c). */
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include "../../src/pos.h"
#include "../support/check.h"
#include "../support/tmpdir.h"

static struct tmpdir dir;
static const char *f;                          /* a fresh records file for each case */

static void fresh(void)
{
	f = tmpdir_file(&dir, "records");
	remove(f);
}

static void vecchia_interfaccia(void)
{
	int c = -1, p = -1;

	fresh();
	CHECK(!pos_get(f, "a.epub", &c, &p));
	CHECK(pos_put(f, "a.epub", 2, 14) == 0);
	CHECK(pos_put(f, "b.pdf", 0, 99) == 0);
	CHECK(pos_put(f, "a.epub", 3, 1) == 0);
	CHECK(pos_get(f, "a.epub", &c, &p) && c == 3 && p == 1);
	CHECK(pos_get(f, "b.pdf", &c, &p) && c == 0 && p == 99);
}

static void un_prefisso_non_basta(void)
{
	int c, p;

	fresh();
	pos_put(f, "a.epub", 1, 1);
	CHECK(!pos_get(f, "a.ep", &c, &p));
	CHECK(!pos_get(f, "a.epub.bak", &c, &p));
}

static void posizione_completa(void)
{
	struct pos in = { 4, 7, 0.25f, 31, 120 }, out;

	fresh();
	CHECK(pos_save(f, "x/y.epub", &in) == 0);
	CHECK(pos_load(f, "x/y.epub", &out));
	CHECK(out.chapter == 4 && out.page == 7 && out.percent == 31 && out.layout == 120);
	CHECK(out.frac > 0.2499f && out.frac < 0.2501f);
}

static void riga_di_una_versione_vecchia(void)
{
	struct pos out;

	fresh();
	tmpdir_write(&dir, "records", "old.epub\t5\t9\n");
	CHECK(pos_load(f, "old.epub", &out));
	CHECK(out.chapter == 5 && out.page == 9 && out.frac < 0 && out.percent == -1 && out.layout == -1);
}

static void libro_mai_aperto(void)
{
	struct pos out;

	fresh();
	CHECK(!pos_load(f, "missing.epub", &out));
	CHECK(out.chapter == 0 && out.page == 0 && out.frac < 0);
}

static void ordine_di_lettura(void)
{
	char books[8][256], rest[64];

	fresh();
	CHECK(rec_put(f, "a", "1") == 0);
	CHECK(rec_put(f, "b", "2") == 0);
	CHECK(rec_put(f, "a", "3") == 0);
	CHECK_EQ_INT(rec_books(f, books, 8), 2);
	CHECK_EQ_STR(books[0], "b");
	CHECK_EQ_STR(books[1], "a");
	CHECK(rec_get(f, "a", rest, sizeof rest) && !strcmp(rest, "3"));
}

static void cancellare_un_record(void)
{
	char books[8][256], rest[64];

	fresh();
	rec_put(f, "a", "1");
	rec_put(f, "b", "2");
	CHECK(rec_put(f, "b", NULL) == 0);
	CHECK_EQ_INT(rec_books(f, books, 8), 1);
	CHECK(!rec_get(f, "b", rest, sizeof rest));
	CHECK(rec_get(f, "a", rest, sizeof rest));
}

static void nomi_con_spazi_e_accenti(void)
{
	struct pos in = { 1, 2, 0.5f, 10, 7 }, out;
	const char *name = "books/George R.R. Martin – Il Trono di Spade.epub";

	fresh();
	CHECK(pos_save(f, name, &in) == 0);
	CHECK(pos_load(f, name, &out) && out.page == 2);
}

static void un_valore_troncato_non_supera_il_buffer(void)
{
	char small[4];

	fresh();
	rec_put(f, "a", "1234567890");
	CHECK(rec_get(f, "a", small, sizeof small));
	CHECK_EQ_STR(small, "123");
}

static void la_scrittura_non_lascia_file_temporanei(void)
{
	char tmp[800];
	FILE *t;

	fresh();
	CHECK(file_put(f, "uno\n") == 0);
	CHECK(file_put(f, "due\n") == 0);
	snprintf(tmp, sizeof tmp, "%s.tmp", f);
	t = fopen(tmp, "r");
	CHECK(t == NULL);
	if (t)
		fclose(t);
	{
		char buf[16];
		tmpdir_read(&dir, "records", buf, sizeof buf);
		CHECK_EQ_STR(buf, "due\n");
	}
}

static void cartella_inesistente(void)
{
	CHECK(rec_put(tmpdir_file(&dir, "non/esiste"), "a", "1") == -1);
	CHECK(file_put(tmpdir_file(&dir, "non/esiste"), "x") == -1);
}

static void leggere_un_file_intero(void)
{
	char *t;

	fresh();
	CHECK(file_read(f) == NULL);                           /* missing */
	tmpdir_write(&dir, "records", "");
	t = file_read(f);
	CHECK(t && !*t);                                       /* empty, but there */
	free(t);
	tmpdir_write(&dir, "records", "a\t1\nb\t2\n");
	t = file_read(f);
	CHECK_EQ_STR(t, "a\t1\nb\t2\n");
	free(t);
	{                                                      /* bigger than the first buffer */
		static char big[20001];
		memset(big, 'x', sizeof big - 1);
		tmpdir_write(&dir, "records", big);
		t = file_read(f);
		CHECK(t && strlen(t) == sizeof big - 1);
		free(t);
	}
}

static void frazione_e_pagina(void)
{
	CHECK_EQ_INT(pos_frac_page(-1, 10), 0);
	CHECK_EQ_INT(pos_frac_page(0, 10), 0);
	CHECK_EQ_INT(pos_frac_page(0.5f, 10), 5);
	CHECK_EQ_INT(pos_frac_page(3.0f / 7, 7), 3);
	CHECK_EQ_INT(pos_frac_page(0.999f, 10), 9);
	CHECK_EQ_INT(pos_frac_page(1.0f, 10), 9);
	CHECK_EQ_INT(pos_frac_page(0.5f, 0), 0);
}

static void ogni_pagina_torna_uguale(void)
{
	int pages, p, ok = 1;

	for (pages = 1; pages <= 400; pages++)
		for (p = 0; p < pages; p++)
			ok &= pos_frac_page((float)p / pages, pages) == p;
	CHECK(ok);
}

int main(void)
{
	if (tmpdir_make(&dir, "pos"))
		return 1;
	puts("pos_test");
	RUN("La vecchia interfaccia capitolo/pagina sovrascrive invece di aggiungere", vecchia_interfaccia);
	RUN("Un prefisso del nome non trova il libro", un_prefisso_non_basta);
	RUN("Una posizione completa si rilegge uguale", posizione_completa);
	RUN("Una riga di una versione vecchia si legge con i campi mancanti sconosciuti",
	    riga_di_una_versione_vecchia);
	RUN("Un libro mai aperto parte dalla prima pagina", libro_mai_aperto);
	RUN("L'ultimo libro scritto diventa il più recente", ordine_di_lettura);
	RUN("Cancellare un record lascia gli altri", cancellare_un_record);
	RUN("I nomi con spazi, trattini lunghi e accenti funzionano", nomi_con_spazi_e_accenti);
	RUN("Un valore troppo lungo viene tagliato al buffer", un_valore_troncato_non_supera_il_buffer);
	RUN("La sostituzione atomica non lascia il file .tmp", la_scrittura_non_lascia_file_temporanei);
	RUN("Scrivere in una cartella che non c'è fallisce senza danni", cartella_inesistente);
	RUN("Un file si legge intero; uno che manca dà NULL", leggere_un_file_intero);
	RUN("La frazione del capitolo dà la pagina giusta e mai oltre l'ultima", frazione_e_pagina);
	RUN("Ogni pagina convertita in frazione torna la stessa pagina", ogni_pagina_torna_uguale);
	tmpdir_remove(&dir);
	return test_summary("pos_test");
}
