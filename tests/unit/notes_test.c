/* Notes, links and highlights (src/notes.c). */
#include <stdio.h>
#include <string.h>
#include "../../src/notes.h"
#include "../support/check.h"

static struct box bx(float x0, float y0, float x1, float y1)
{
	struct box b = { x0, y0, x1, y1 };
	return b;
}

static void ordine_di_lettura(void)
{
	struct box b[4];
	int idx[4];

	b[0] = bx(300, 100, 320, 120);             /* first line, right */
	b[1] = bx(50, 300, 80, 320);               /* third line */
	b[2] = bx(40, 103, 60, 121);               /* first line, left: a little lower, same line */
	b[3] = bx(200, 200, 230, 220);             /* second line */
	boxes_reading_order(b, 4, idx);
	CHECK(idx[0] == 2 && idx[1] == 0 && idx[2] == 3 && idx[3] == 1);
}

static void la_strada_del_ritorno(void)
{
	struct trail t = { .n = 0 };
	struct trail_stop s;

	CHECK(!trail_pop(&t, &s));
	trail_push(&t, 1, 2, 0);
	trail_push(&t, 5, 7, 1);
	CHECK(trail_pop(&t, &s) && s.chapter == 5 && s.page == 7 && s.piece == 1);
	CHECK(trail_pop(&t, &s) && s.chapter == 1 && s.page == 2);
	CHECK(!trail_pop(&t, &s));
}

static void strada_troppo_lunga(void)
{
	struct trail t = { .n = 0 };
	struct trail_stop s;
	int i;

	for (i = 0; i < TRAIL_MAX + 5; i++)
		trail_push(&t, i, 0, 0);
	CHECK_EQ_INT(t.n, TRAIL_MAX);
	CHECK(trail_pop(&t, &s) && s.chapter == TRAIL_MAX + 4);  /* the newest stays */
	while (t.n > 1)
		trail_pop(&t, &s);
	CHECK(trail_pop(&t, &s) && s.chapter == 5);              /* the oldest went */
}

static void parole_dai_caratteri(void)
{
	/* "Il  mare," on line 0, "blu" on line 1 */
	const char *text = "Il  mare,blu";
	int line[] = { 0, 0, 0, 0, 0, 0, 0, 0, 0, 1, 1, 1 };
	struct glyph g[12];
	struct word w[8];
	int i, n;

	for (i = 0; i < 12; i++) {
		g[i].rune = text[i];
		g[i].line = line[i];
		g[i].box = bx(i * 10, line[i] * 30, i * 10 + 9, line[i] * 30 + 20);
	}
	n = words_from_glyphs(g, 12, w, 8);
	CHECK_EQ_INT(n, 3);
	CHECK(w[0].first == 0 && w[0].last == 1);              /* Il */
	CHECK(w[1].first == 4 && w[1].last == 8);              /* mare, (punctuation stays) */
	CHECK(w[2].first == 9 && w[2].last == 11);             /* blu: a new line is a new word */
	CHECK(w[1].box.x0 == 40 && w[1].box.x1 == 89);
	CHECK_EQ_INT(words_from_glyphs(g, 12, w, 2), 2);       /* no more than max */
}

static void testo_su_una_riga(void)
{
	char s[HL_TEXT * 2];

	strcpy(s, "  Una\tfrase\r\n su   due righe ");
	hl_normalize(s);
	CHECK_EQ_STR(s, "Una frase su due righe");
	memset(s, 'a', sizeof s - 1);
	s[sizeof s - 1] = 0;
	memcpy(s + HL_TEXT - 2, "\xc3\xa8", 2);                /* an è across the cut */
	hl_normalize(s);
	CHECK(strlen(s) < HL_TEXT);
	CHECK(((unsigned char)s[strlen(s) - 1] & 0xC0) != 0xC0); /* no half a character at the end */
}

static void evidenziazioni_andata_e_ritorno(void)
{
	struct highlight in[2] = { { 3, 0.25f, 40, 1099, 1, "Una frase | con la barra" },
	                           { 7, 0.5f, 80, 1099, 0, "Altra" } }, out[4];
	char line[2048];

	CHECK(hl_format(in, 2, line, sizeof line) == 0);
	CHECK_EQ_INT(hl_parse(line, out, 4), 2);
	CHECK(out[0].chapter == 3 && out[0].percent == 40 && out[0].layout == 1099 && out[0].nth == 1);
	CHECK_EQ_STR(out[0].text, "Una frase | con la barra");
	CHECK_EQ_STR(out[1].text, "Altra");
	CHECK(hl_format(in, 2, line, 20) == -1);               /* too small: refused, not cut */
}

static void evidenziazioni_rovinate(void)
{
	struct highlight out[4];

	CHECK_EQ_INT(hl_parse("", out, 4), 0);
	CHECK_EQ_INT(hl_parse("rotta\t1|0.5|5|7|0|Buona\t2|0.1|1|7|0|", out, 4), 1);   /* empty text: skipped */
	CHECK_EQ_STR(out[0].text, "Buona");
}

static void ritaglio_come_il_kindle(void)
{
	char out[512];

	clip_format("Il giardino", "Anna Verdi", 34, "Sunday, 29 November 2026 10:21:33", "Una frase.", out, sizeof out);
	CHECK_EQ_STR(out, "Il giardino (Anna Verdi)\r\n- Your Highlight at 34% | Added on Sunday, 29 November 2026 "
	                  "10:21:33\r\n\r\nUna frase.\r\n==========\r\n");
	clip_format("Senza autore", "", 0, "D", "T", out, sizeof out);
	CHECK(!strncmp(out, "Senza autore\r\n- Your Highlight", 30));
}

int main(void)
{
	puts("notes_test");
	RUN("I link si scelgono in ordine di lettura, anche se un po' fuori riga", ordine_di_lettura);
	RUN("Indietro ripercorre i link seguiti, dall'ultimo", la_strada_del_ritorno);
	RUN("Una strada troppo lunga dimentica i passi più vecchi", strada_troppo_lunga);
	RUN("Le parole sono i caratteri tra gli spazi, una riga nuova ne comincia una", parole_dai_caratteri);
	RUN("Il testo evidenziato diventa una riga sola e sta nel limite", testo_su_una_riga);
	RUN("Le evidenziazioni si rileggono uguali, anche con | nel testo", evidenziazioni_andata_e_ritorno);
	RUN("Un'evidenziazione rovinata non fa perdere le altre", evidenziazioni_rovinate);
	RUN("Il ritaglio ha il formato di My Clippings.txt del Kindle", ritaglio_come_il_kindle);
	return test_summary("notes_test");
}
