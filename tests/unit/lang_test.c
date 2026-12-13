/* Interface language (src/lang.c): the Italian table and how tr() uses it. */
#include <stdio.h>
#include <string.h>
#include "../../src/lang.h"
#include "../support/check.h"

void logmsg(const char *fmt, ...) {}

/* The printf conversions of s, in order ("%d%s%%"). */
static void conversions(const char *s, char *out, size_t n)
{
	size_t k = 0;

	for (; *s && k + 3 < n; s++)
		if (*s == '%') {
			out[k++] = '%';
			s++;
			while (*s && strchr("0123456789.-+ l", *s))
				s++;
			if (!*s)
				break;
			out[k++] = *s;
		}
	out[k] = 0;
}

static void stessi_segnaposto(void)
{
	const char *en, *it;
	char a[32], b[32];
	int i, bad = 0;

	for (i = 0; lang_entry("it", i, &en, &it); i++) {
		conversions(en, a, sizeof a);
		conversions(it, b, sizeof b);
		if (strcmp(a, b)) {
			printf("      «%s» -> «%s»: %s / %s\n", en, it, a, b);
			bad++;
		}
	}
	CHECK(i > 50);                             /* the table is really there */
	CHECK_EQ_INT(bad, 0);
}

static void nessun_doppione(void)
{
	const char *en, *it, *en2, *it2;
	int i, j, dup = 0;

	for (i = 0; lang_entry("it", i, &en, &it); i++)
		for (j = i + 1; lang_entry("it", j, &en2, &it2); j++)
			if (!strcmp(en, en2)) {
				printf("      doppione: «%s»\n", en);
				dup++;
			}
	CHECK_EQ_INT(dup, 0);
}

static void nessuna_traduzione_vuota(void)
{
	const char *en, *it;
	int i, empty = 0, too_long = 0;

	for (i = 0; lang_entry("it", i, &en, &it); i++) {
		empty += !it || !*it;
		too_long += strlen(it) >= 255;             /* split() works in 256-byte buffers */
	}
	CHECK_EQ_INT(empty, 0);
	CHECK_EQ_INT(too_long, 0);
}

static void inglese_senza_tabella(void)
{
	CHECK(!lang_use("en"));
	CHECK_EQ_STR(tr("Library"), "Library");
	CHECK(tr(NULL) == NULL);
	CHECK_EQ_STR(tr(""), "");
}

static void italiano(void)
{
	CHECK(lang_use("it"));
	CHECK_EQ_STR(tr("Games"), "Giochi");
	CHECK_EQ_STR(tr("Una frase che non c'è"), "Una frase che non c'è");
	lang_use("en");
}

/* Texts that tell the reader what to do: an empty library and the sleep screen. */
static void libreria_vuota_e_risveglio(void)
{
	CHECK(lang_use("it"));
	CHECK_EQ_STR(tr("No books yet. Connect to a PC and copy"), "Nessun libro. Collega il Kindle a un computer");
	CHECK_EQ_STR(tr("EPUB, MOBI, FB2, TXT or PDF books onto it."), "e copia libri EPUB, MOBI, FB2, TXT o PDF.");
	CHECK_EQ_STR(tr("Press any key to wake"), "Premi un tasto per riattivarlo");
	CHECK_EQ_STR(tr("Press power to wake"), "Premi accensione per riattivarlo");
	CHECK(lang_italian());                                  /* the clippings go to I miei ritagli.txt */
	lang_use("en");
	CHECK(!lang_italian());
}

static void etichetta_e_valore(void)
{
	lang_use("it");
	CHECK_EQ_STR(tr("Mode: Chess"), "Modalità: Scacchi");     /* both parts known */
	CHECK_EQ_STR(tr("Mode: 12"), "Modalità: 12");             /* only the label */
	CHECK_EQ_STR(tr("Xyz: Abc"), "Xyz: Abc");                 /* neither: as it is */
	lang_use("en");
}

static void lingua_sconosciuta(void)
{
	CHECK(!lang_use("fr"));
	CHECK(!lang_use(NULL));
	CHECK_EQ_STR(tr("Games"), "Games");
}

int main(void)
{
	puts("lang_test");
	RUN("Ogni traduzione ha gli stessi %d e %s dell'inglese, nello stesso ordine", stessi_segnaposto);
	RUN("Nessuna frase inglese compare due volte nella tabella", nessun_doppione);
	RUN("Nessuna traduzione è vuota o troppo lunga", nessuna_traduzione_vuota);
	RUN("Senza lingua scelta i testi restano in inglese", inglese_senza_tabella);
	RUN("In italiano le frasi note si traducono e le altre restano", italiano);
	RUN("«Etichetta: valore» si traduce parte per parte", etichetta_e_valore);
	RUN("Libreria vuota e salvaschermo dicono in italiano cosa fare", libreria_vuota_e_risveglio);
	RUN("Una lingua sconosciuta lascia l'inglese", lingua_sconosciuta);
	return test_summary("lang_test");
}
