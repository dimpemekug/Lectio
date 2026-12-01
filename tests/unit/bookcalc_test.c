/* The reader's arithmetic (src/bookcalc.c): page numbers and percentages,
 * time left, reading speed, saved page counts and bookmarks, and when the
 * reading position is written. */
#include <stdio.h>
#include <string.h>
#include "../../src/book.h"
#include "../support/check.h"

static const int book3[] = { 10, 20, 30 };     /* three chapters, 60 pages */

static void numeri_di_pagina(void)
{
	CHECK_EQ_INT(bk_total(book3, 3), 60);
	CHECK_EQ_INT(bk_page_index(book3, 3, 0, 0), 0);
	CHECK_EQ_INT(bk_page_index(book3, 3, 1, 0), 10);
	CHECK_EQ_INT(bk_page_index(book3, 3, 2, 29), 59);
	CHECK_EQ_INT(bk_page_index(book3, 3, 7, 0), 60);       /* past the end: never reads beyond */
}

static void percentuale_contata(void)
{
	CHECK_EQ_INT(bk_percent(book3, 3, 0, 0), 0);
	CHECK_EQ_INT(bk_percent(book3, 3, 2, 29), 100);        /* the last page is 100% */
	CHECK_EQ_INT(bk_percent(book3, 3, 1, 19), 49);
	{
		static const int one[] = { 1 };
		CHECK_EQ_INT(bk_percent(one, 1, 0, 0), 100);       /* one page: already all read */
	}
}

static void percentuale_stimata(void)
{
	CHECK_EQ_INT(bk_percent_estimate(4, 0, 0, 10), 0);
	CHECK_EQ_INT(bk_percent_estimate(4, 2, 0, 10), 50);
	CHECK_EQ_INT(bk_percent_estimate(4, 1, 5, 10), 37);
	CHECK_EQ_INT(bk_percent_estimate(0, 0, 0, 0), 0);      /* no chapters, no division by zero */
}

static void vai_alla_percentuale(void)
{
	int c, p;

	bk_at_percent(book3, 3, 0, &c, &p);
	CHECK(c == 0 && p == 0);
	bk_at_percent(book3, 3, 100, &c, &p);
	CHECK(c == 2 && p == 29);
	bk_at_percent(book3, 3, 50, &c, &p);
	CHECK(c == 1 && p == 19);
}

static void andata_e_ritorno_della_percentuale(void)
{
	int pct, c, p, ok = 1;

	for (pct = 0; pct <= 100; pct++) {
		bk_at_percent(book3, 3, pct, &c, &p);
		ok &= bk_percent(book3, 3, c, p) <= pct && bk_percent(book3, 3, c, p) >= pct - 2;
	}
	CHECK(ok);
}

static void capitolo_alla_percentuale_stimata(void)
{
	float f;

	CHECK_EQ_INT(bk_chapter_at_percent(4, 0, &f), 0);
	CHECK(f == 0);
	CHECK_EQ_INT(bk_chapter_at_percent(4, 50, &f), 2);
	CHECK(f < 0.001f);
	CHECK_EQ_INT(bk_chapter_at_percent(4, 100, &f), 3);   /* the last chapter, not past it */
	CHECK_EQ_INT(bk_chapter_at_percent(4, 60, &f), 2);
	CHECK(f > 0.39f && f < 0.41f);
}

static void tempo_rimasto(void)
{
	char s[32];

	bk_fmt_time(0, 60000, s, sizeof s);
	CHECK_EQ_STR(s, "< 1 min");
	bk_fmt_time(12, 60000, s, sizeof s);
	CHECK_EQ_STR(s, "12 min");
	bk_fmt_time(65, 60000, s, sizeof s);
	CHECK_EQ_STR(s, "1 h 5 min");
	bk_fmt_time(30, 30000, s, sizeof s);
	CHECK_EQ_STR(s, "15 min");
	bk_fmt_time(100000, 300000, s, sizeof s);              /* very long: no overflow */
	CHECK_EQ_STR(s, "8333 h 20 min");
}

static void velocita_di_lettura(void)
{
	CHECK_EQ_INT(bk_speed_add(60000, 30000), 54000);       /* a fifth of the way to the new page */
	CHECK_EQ_INT(bk_speed_add(60000, SPEED_MIN_MS - 1), 60000);   /* flicking through: ignored */
	CHECK_EQ_INT(bk_speed_add(60000, SPEED_MAX_MS + 1), 60000);   /* a pause: ignored */
}

static void la_velocita_converge(void)
{
	int s = SPEED_DEFAULT_MS, i;

	for (i = 0; i < 60; i++)
		s = bk_speed_add(s, 20000);
	CHECK(s > 19000 && s < 21000);
}

static void conteggi_salvati(void)
{
	int pages[3], back[3];
	char line[128];

	CHECK(bk_counts_format(1099, book3, 3, line, sizeof line) == 0);
	CHECK_EQ_STR(line, "1099\t10 20 30 ");
	CHECK(bk_counts_parse(line, 1099, pages, 3));
	CHECK(!memcmp(pages, book3, sizeof pages));
	CHECK(!bk_counts_parse(line, 1100, back, 3));          /* another layout: count again */
	CHECK(back[0] == -1 && back[1] == -1 && back[2] == -1);
}

static void conteggi_di_un_altra_versione(void)
{
	int pages[4];

	CHECK(!bk_counts_parse("7\t10 20 30 ", 7, pages, 4));  /* the book has more chapters now */
	CHECK(pages[0] == -1 && pages[3] == -1);
	CHECK(!bk_counts_parse(NULL, 7, pages, 4));
	CHECK(!bk_counts_parse("rovinato", 7, pages, 4));
}

static void conteggi_troppo_lunghi(void)
{
	static int many[5000];
	char line[256];
	int i;

	for (i = 0; i < 5000; i++)
		many[i] = 123;
	CHECK(bk_counts_format(1, many, 5000, line, sizeof line) == -1);
}

static void segnalibri(void)
{
	struct mark in[2] = { { 0, 0.1f, 3, "Capitolo uno" }, { 2, 0.5f, 80, "Parte | seconda" } }, out[4];
	char line[512];

	bk_marks_format(in, 2, line, sizeof line);
	CHECK_EQ_INT(bk_marks_parse(line, out, 4), 2);
	CHECK(out[0].chapter == 0 && out[0].percent == 3);
	CHECK_EQ_STR(out[0].label, "Capitolo uno");
	CHECK(out[1].frac > 0.499f && out[1].frac < 0.501f);
	CHECK_EQ_STR(out[1].label, "Parte | seconda");         /* a | in the label survives */
}

static void segnalibri_rovinati(void)
{
	struct mark out[4];

	CHECK_EQ_INT(bk_marks_parse("", out, 4), 0);
	CHECK_EQ_INT(bk_marks_parse("rotto\t1|0.5|50|Buono\tx|y", out, 4), 1);
	CHECK_EQ_STR(out[0].label, "Buono");
	CHECK_EQ_INT(bk_marks_parse("1|0|1|a\t1|0|2|b\t1|0|3|c", out, 2), 2);   /* no more than max */
}

static void quando_salvare_la_posizione(void)
{
	CHECK(!bk_pos_due(1, 0));
	CHECK(!bk_pos_due(POS_SAVE_PAGES - 1, POS_SAVE_MS - 1));
	CHECK(bk_pos_due(POS_SAVE_PAGES, 0));                  /* enough pages */
	CHECK(bk_pos_due(1, POS_SAVE_MS));                     /* or enough time */
	CHECK(bk_pos_due(1, POS_SAVE_MS * 10));                /* the first position, at once */
}

int main(void)
{
	puts("bookcalc_test");
	RUN("Il numero di pagina somma i capitoli precedenti", numeri_di_pagina);
	RUN("Con tutte le pagine contate, la prima è 0% e l'ultima 100%", percentuale_contata);
	RUN("Prima del conteggio, i capitoli valgono parti uguali", percentuale_stimata);
	RUN("«Vai a %» trova capitolo e pagina", vai_alla_percentuale);
	RUN("Andare a una percentuale e rileggerla dà quasi lo stesso numero",
	    andata_e_ritorno_della_percentuale);
	RUN("Prima del conteggio, «Vai a %» trova il capitolo e la frazione", capitolo_alla_percentuale_stimata);
	RUN("Il tempo rimasto si scrive in minuti o ore", tempo_rimasto);
	RUN("La velocità ignora pagine sfogliate e pause", velocita_di_lettura);
	RUN("La velocità si avvicina al ritmo costante di chi legge", la_velocita_converge);
	RUN("I conteggi salvati si rileggono solo per la stessa impaginazione", conteggi_salvati);
	RUN("Conteggi di un'altra versione del libro o rovinati si rifanno", conteggi_di_un_altra_versione);
	RUN("Conteggi che non stanno nella riga non si salvano a metà", conteggi_troppo_lunghi);
	RUN("I segnalibri si rileggono uguali, anche con | nell'etichetta", segnalibri);
	RUN("Un segnalibro rovinato non fa perdere gli altri", segnalibri_rovinati);
	RUN("La posizione si scrive dopo POS_SAVE_PAGES pagine o POS_SAVE_MS", quando_salvare_la_posizione);
	return test_summary("bookcalc_test");
}
