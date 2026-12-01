/* The library's rules (src/libmeta.c): which files are books, the cover an
 * EPUB declares, cover cache names, sorting, groups and folders. */
#include <stdio.h>
#include <string.h>
#include "../../src/book.h"
#include "../support/check.h"
#include "../support/fixtures.h"

static void formati_dei_libri(void)
{
	CHECK(lib_is_book_file("Libro.epub"));
	CHECK(lib_is_book_file("LIBRO.EPUB"));
	CHECK(lib_is_book_file("a.pdf") && lib_is_book_file("a.Mobi") && lib_is_book_file("a.fb2"));
	CHECK(lib_is_book_file("appunti.txt"));
	CHECK(!lib_is_book_file("foto.jpg"));
	CHECK(!lib_is_book_file("documento.docx"));
	CHECK(!lib_is_book_file("senza_estensione"));
	CHECK(!lib_is_book_file("epub"));
}

static void file_nascosti(void)
{
	CHECK(!lib_is_book_file(".nascosto.epub"));
	CHECK(!lib_is_book_file("My Clippings.txt"));
	CHECK(!lib_is_book_file("my clippings.TXT"));
	CHECK(!lib_is_book_file("I miei ritagli.txt"));
	CHECK(!lib_is_book_file("You are Jailbroken.txt"));
	CHECK(lib_is_book_file("My Clippings 2.txt"));
}

static void cartelle_di_sistema(void)
{
	CHECK(lib_skip_dir("system") && lib_skip_dir("SYSTEM"));
	CHECK(lib_skip_dir("lectio-flash") && lib_skip_dir("minios-flash"));
	CHECK(lib_skip_dir("usbnet") && lib_skip_dir("extensions"));
	CHECK(!lib_skip_dir("books") && !lib_skip_dir("documents"));
}

static void attributi_dei_tag(void)
{
	char v[64];

	CHECK(lib_tag_attr("<item id=\"c\" href=\"img/c.jpg\"/>", "href", v, sizeof v));
	CHECK_EQ_STR(v, "img/c.jpg");
	CHECK(lib_tag_attr("<item href='a b.png'>", "href", v, sizeof v));
	CHECK_EQ_STR(v, "a b.png");
	CHECK(lib_tag_attr("<item\n\thref=\"x\"/>", "href", v, sizeof v));
	CHECK_EQ_STR(v, "x");
}

static void attributi_che_non_vanno_presi(void)
{
	char v[64];

	CHECK(!lib_tag_attr("<item data-href=\"no\"/>", "href", v, sizeof v));
	CHECK(!lib_tag_attr("<item id=\"a\"/><other href=\"no\"/>", "href", v, sizeof v));
	CHECK(!lib_tag_attr("<item href=no/>", "href", v, sizeof v));
	CHECK(!lib_tag_attr("<item href=\"aperto", "href", v, sizeof v));
}

static void decodifica_url(void)
{
	char a[] = "Cover%20Image.jpg", b[] = "caff%C3%A8.png", c[] = "100%", d[] = "nulla";

	lib_url_decode(a), lib_url_decode(b), lib_url_decode(c), lib_url_decode(d);
	CHECK_EQ_STR(a, "Cover Image.jpg");
	CHECK_EQ_STR(b, "caffè.png");
	CHECK_EQ_STR(c, "100%");
	CHECK_EQ_STR(d, "nulla");
}

static void copertina_epub3(void)
{
	char href[128];
	const char *opf =
		"<package><manifest>"
		"<item id=\"t\" href=\"text/1.xhtml\" media-type=\"application/xhtml+xml\"/>"
		"<item id=\"img\" properties=\"nav cover-image\" href=\"images/copertina.jpg\"/>"
		"</manifest></package>";

	CHECK(lib_opf_cover(opf, href, sizeof href));
	CHECK_EQ_STR(href, "images/copertina.jpg");
}

static void copertina_epub2(void)
{
	char href[128];
	const char *opf =
		"<package><metadata><meta content=\"cov\" name=\"cover\"/></metadata><manifest>"
		"<item id=\"other\" href=\"a.jpg\"/>"
		"<item href=\"Images/Cover.png\" id=\"cov\"/>"
		"</manifest></package>";

	CHECK(lib_opf_cover(opf, href, sizeof href));
	CHECK_EQ_STR(href, "Images/Cover.png");
}

static void nessuna_copertina(void)
{
	char href[128];

	CHECK(!lib_opf_cover("<package><manifest><item id=\"a\" href=\"a.xhtml\"/></manifest></package>",
	                     href, sizeof href));
	CHECK(!lib_opf_cover("<meta name=\"cover\" content=\"manca\"/><item id=\"x\" href=\"x\"/>", href,
	                     sizeof href));
	CHECK(!lib_opf_cover("", href, sizeof href));
}

static void nome_della_copertina_in_cache(void)
{
	char a[256], b[256], c[256], d[256], e[256];

	lib_cover_name("books/a.epub", 100, 5000, 176, 200, a, sizeof a);
	lib_cover_name("books/a.epub", 100, 5000, 176, 200, b, sizeof b);
	lib_cover_name("books/a.epub", 101, 5000, 176, 200, c, sizeof c);
	lib_cover_name("books/a.epub", 100, 5001, 176, 200, d, sizeof d);
	lib_cover_name("books/a.epub", 100, 5000, 180, 200, e, sizeof e);
	CHECK_EQ_STR(a, b);
	CHECK(strcmp(a, c) && strcmp(a, d) && strcmp(a, e));
	CHECK(!strncmp(a, COVER_DIR "/", strlen(COVER_DIR) + 1));
	CHECK(strstr(a, ".pgm") != NULL);
	lib_cover_name("books/b.epub", 100, 5000, 176, 200, b, sizeof b);
	CHECK(strcmp(a, b));
}

static int index_of(const struct book *b, int n, const char *name)
{
	int i;

	for (i = 0; i < n; i++)
		if (!strcmp(b[i].name, name))
			return i;
	return -1;
}

static void ordine_per_titolo(void)
{
	struct book all[4], out[4];

	all[0] = fx_book("b/zeta.epub", "zeta", "A");
	all[1] = fx_book("b/Alfa.epub", "Alfa", "B");
	all[2] = fx_folder("b/cartella", 3);
	all[3] = fx_book("b/beta.epub", "beta", "C");
	CHECK_EQ_INT(lib_sorted(all, 4, SORT_TITLE, 0, out), 4);
	CHECK(out[0].is_dir);                      /* folders first */
	CHECK_EQ_STR(out[1].title, "Alfa");        /* then without regard to case */
	CHECK_EQ_STR(out[2].title, "beta");
	CHECK_EQ_STR(out[3].title, "zeta");
	CHECK_EQ_STR(all[0].title, "zeta");        /* the input stays as it was */
}

static void ordine_per_autore(void)
{
	struct book all[4], out[4];

	all[0] = fx_book("1", "Due", "Rossi");
	all[1] = fx_book("2", "Senza", "");
	all[2] = fx_book("3", "Uno", "Rossi");
	all[3] = fx_book("4", "Tre", "Bianchi");
	lib_sorted(all, 4, SORT_AUTHOR, 0, out);
	CHECK_EQ_STR(out[0].author, "Bianchi");
	CHECK_EQ_STR(out[1].title, "Due");         /* same author: by title */
	CHECK_EQ_STR(out[2].title, "Uno");
	CHECK_EQ_STR(out[3].title, "Senza");       /* no author: last */
}

static void ordine_recenti(void)
{
	struct book all[4], out[4];

	all[0] = fx_book("vecchio", "Vecchio", "");
	all[0].mtime = 10;
	all[1] = fx_opened("letto-prima", "Letto prima", "", 0, 50);
	all[2] = fx_book("nuovo", "Nuovo", "");
	all[2].mtime = 99;
	all[3] = fx_opened("letto-ora", "Letto ora", "", 1, 5);
	lib_sorted(all, 4, SORT_RECENT, 0, out);
	CHECK_EQ_STR(out[0].name, "letto-ora");
	CHECK_EQ_STR(out[1].name, "letto-prima");
	CHECK_EQ_STR(out[2].name, "nuovo");        /* then the newest file */
	CHECK_EQ_STR(out[3].name, "vecchio");
}

static void ordine_inverso(void)
{
	struct book all[3], out[3];

	all[0] = fx_book("a", "A", ""), all[1] = fx_book("b", "B", ""), all[2] = fx_book("c", "C", "");
	lib_sorted(all, 3, SORT_TITLE, 1, out);
	CHECK_EQ_STR(out[0].title, "C");
	CHECK_EQ_STR(out[2].title, "A");
}

static void gruppi_per_lettera(void)
{
	struct book b;
	char k[16];

	b = fx_book("x", "il nome", "");
	lib_group(&b, SORT_TITLE, k, sizeof k);
	CHECK_EQ_STR(k, "I");
	b = fx_book("x", "1984", "");
	lib_group(&b, SORT_TITLE, k, sizeof k);
	CHECK_EQ_STR(k, "#");
	b = fx_book("x", "Èsodo", "");
	lib_group(&b, SORT_TITLE, k, sizeof k);
	CHECK_EQ_STR(k, "È");
	b = fx_book("x", "", "");
	lib_group(&b, SORT_TITLE, k, sizeof k);
	CHECK_EQ_STR(k, "#");
}

static void gruppi_per_autore(void)
{
	struct book b;
	char k[96];

	b = fx_book("x", "T", "Calvino");
	lib_group(&b, SORT_AUTHOR, k, sizeof k);
	CHECK_EQ_STR(k, "Calvino");
	b = fx_book("x", "T", "");
	lib_group(&b, SORT_AUTHOR, k, sizeof k);
	CHECK_EQ_STR(k, "No author");
}

static void cartelle_dalla_radice(void)
{
	struct book all[5], out[8];
	int n;

	all[0] = fx_book("books/a.epub", "A", "");
	all[1] = fx_book("books/fantasy/b.epub", "B", "");
	all[2] = fx_book("books/fantasy/c.epub", "C", "");
	all[3] = fx_book("radice.pdf", "Radice", "");
	all[4] = fx_book("books2/d.epub", "D", "");
	n = lib_folder(all, 5, "", out, 8);
	CHECK_EQ_INT(n, 3);                        /* books/, books2/, radice.pdf */
	CHECK(out[0].is_dir && out[1].is_dir && !out[2].is_dir);
	CHECK_EQ_INT(out[index_of(out, n, "books")].percent, 3);   /* books inside, all levels */
	CHECK_EQ_INT(out[index_of(out, n, "books2")].percent, 1);
}

static void dentro_una_cartella(void)
{
	struct book all[4], out[8];
	int n;

	all[0] = fx_book("books/a.epub", "A", "");
	all[1] = fx_book("books/fantasy/b.epub", "B", "");
	all[2] = fx_book("books/fantasy/c.epub", "C", "");
	all[3] = fx_book("books2/d.epub", "D", "");
	n = lib_folder(all, 4, "books", out, 8);
	CHECK_EQ_INT(n, 2);                        /* books2/ is not inside books/ */
	CHECK(out[0].is_dir);
	CHECK_EQ_STR(out[0].name, "books/fantasy");
	CHECK_EQ_STR(out[0].title, "fantasy");
	CHECK_EQ_INT(out[0].percent, 2);
	CHECK_EQ_STR(out[1].name, "books/a.epub");
	CHECK_EQ_INT(lib_folder(all, 4, "books/fantasy", out, 8), 2);
	CHECK_EQ_INT(lib_folder(all, 4, "vuota", out, 8), 0);
}

static void cartelle_con_limite(void)
{
	static struct book all[60], out[10];

	fx_many_books(all, 60);
	CHECK(lib_folder(all, 60, "books", out, 10) <= 10);
}

static void progressi_e_ordine(void)
{
	struct book b[4];
	const char *pos =
		"books/a.epub\t1\t2\t0.5\t40\t99\n"
		"altrove/sparito.epub\t0\t0\t0\t10\t99\n"    /* no longer on the drive */
		"books/c.pdf\t0\t3\n"                          /* an older version's line */
		"books/b.epub\t2\t0\t0.0\t75\t99\n";

	b[0] = fx_book("books/a.epub", "A", "");
	b[1] = fx_book("books/b.epub", "B", "");
	b[2] = fx_book("books/c.pdf", "C", "");
	b[3] = fx_book("books/d.epub", "D", "");
	lib_apply_progress(b, 4, pos, NULL);
	CHECK(b[0].recent == 0 && b[0].percent == 40);
	CHECK(b[2].recent == 2 && b[2].percent == 0);         /* opened, progress unknown */
	CHECK(b[1].recent == 3 && b[1].percent == 75);        /* the last line: the most recent */
	CHECK(b[3].recent == -1 && b[3].percent == -1);       /* never opened */
}

static void libri_finiti(void)
{
	struct book b[3];

	b[0] = fx_book("books/a.epub", "A", "");
	b[1] = fx_book("books/a.epub.bak", "A2", "");
	b[2] = fx_book("books/b.epub", "B", "");
	lib_apply_progress(b, 3, NULL, "books/a.epub\t1\n");
	CHECK(b[0].finished && !b[1].finished && !b[2].finished);
}

static void progressi_rifatti_da_capo(void)
{
	struct book b[1];

	b[0] = fx_opened("books/a.epub", "A", "", 5, 30);
	b[0].finished = 1;
	lib_apply_progress(b, 1, "", "");                     /* removed from recents, not finished */
	CHECK(b[0].recent == -1 && b[0].percent == -1 && !b[0].finished);
}

static void progressi_con_molti_libri(void)
{
	static struct book b[MAX_BOOKS];
	static char pos[MAX_BOOKS * 64];
	int i, n = 0, ok = 1;

	fx_many_books(b, MAX_BOOKS);
	for (i = MAX_BOOKS - 1; i >= 0; i -= 2)                /* every other book, last first */
		n += snprintf(pos + n, sizeof pos - n, "%s\t0\t0\t0\t%d\t1\n", b[i].name, i % 100);
	lib_apply_progress(b, MAX_BOOKS, pos, NULL);
	for (i = 0; i < MAX_BOOKS; i++)
		ok &= i % 2 ? b[i].recent == (MAX_BOOKS - 1 - i) / 2 && b[i].percent == i % 100
		            : b[i].recent == -1;
	CHECK(ok);
}

static void indice_andata_e_ritorno(void)
{
	struct book in[3], out[4];
	char text[2048];

	in[0] = fx_book("books/a.epub", "Il giardino", "Anna Verdi");
	in[1] = fx_book("books/Racconti/b.txt", "Una storia", "");
	in[2] = fx_book("radice.pdf", "Appunti: è così", "Autore – lungo");
	in[1].mtime = 1700000400;
	CHECK(lib_index_format(in, 3, text, sizeof text) == 0);
	CHECK_EQ_INT(lib_index_parse(text, out, 4), 3);
	CHECK(lib_same_books(in, 3, out, 3));
	CHECK(out[0].recent == -1 && out[0].percent == -1);  /* progress comes from POS_FILE */
	CHECK_EQ_STR(out[1].author, "");
}

static void indice_rovinato(void)
{
	struct book out[4];

	CHECK_EQ_INT(lib_index_parse("", out, 4), 0);
	CHECK_EQ_INT(lib_index_parse("senza tab\n\tnome vuoto\t1\tT\tA\nbooks/x.epub\t5\tX\tY", out, 4), 1);
	CHECK_EQ_STR(out[0].name, "books/x.epub");
	CHECK_EQ_INT(out[0].mtime, 5);
	CHECK_EQ_INT(lib_index_parse("a\t1\tA\t\nb\t2\tB\t\nc\t3\tC\t\n", out, 2), 2);   /* max */
}

static void indice_troppo_grande(void)
{
	struct book in[2];
	char small[20];

	in[0] = fx_book("books/a.epub", "Titolo", "Autore");
	in[1] = fx_book("books/b.epub", "Titolo", "Autore");
	CHECK(lib_index_format(in, 2, small, sizeof small) == -1);
}

static void stessi_libri(void)
{
	struct book a[2], b[2];

	a[0] = fx_book("x", "X", ""), a[1] = fx_book("y", "Y", "");
	memcpy(b, a, sizeof a);
	CHECK(lib_same_books(a, 2, b, 2));
	b[1].mtime++;                                          /* the file was replaced */
	CHECK(!lib_same_books(a, 2, b, 2));
	CHECK(!lib_same_books(a, 2, b, 1));                    /* a book less */
	memcpy(b, a, sizeof a);
	b[0].percent = 50;                                     /* progress is not the scan */
	CHECK(lib_same_books(a, 2, b, 2));
}

static void indice_con_copertine_da_fare(void)
{
	struct book in[2], out[2];
	char text[1024];

	in[0] = fx_book("books/fatto.epub", "Fatto", "Autore");
	in[1] = fx_book("books/Racconti/da fare.epub", "da fare.epub", "");
	in[1].no_cover = 1;                                    /* left for later */
	CHECK(lib_index_format(in, 2, text, sizeof text) == 0);
	CHECK(strstr(text, "books/Racconti/da fare.epub\t1000\t\t") != NULL);   /* no title saved */
	CHECK_EQ_INT(lib_index_parse(text, out, 2), 2);
	CHECK(!out[0].no_cover && out[1].no_cover);
	CHECK_EQ_STR(out[1].title, "da fare.epub");            /* the file name, as a scan shows it */
	CHECK(lib_same_books(in, 2, out, 2));
	out[1].no_cover = 0;                                   /* its cover was made since */
	CHECK(!lib_same_books(in, 2, out, 2));
}

static void libro_gia_noto(void)
{
	struct book idx[3];

	idx[0] = fx_book("a.epub", "A", ""), idx[1] = fx_book("b.epub", "B", ""), idx[2] = fx_book("c.epub", "C", "");
	CHECK_EQ_INT(lib_known(idx, 3, "b.epub", 1000, 1), 1);    /* where it was last time */
	CHECK_EQ_INT(lib_known(idx, 3, "c.epub", 1000, 0), 2);    /* elsewhere */
	CHECK_EQ_INT(lib_known(idx, 3, "c.epub", 1001, 2), -1);   /* the file changed */
	CHECK_EQ_INT(lib_known(idx, 3, "d.epub", 1000, 9), -1);
	CHECK_EQ_INT(lib_known(idx, 0, "a.epub", 1000, 0), -1);
}

static void file_protetti(void)
{
	CHECK(lib_protected(""));                              /* the drive itself */
	CHECK(lib_protected("lectio-flash") && lib_protected("lectio-flash/backup/p1.img"));
	CHECK(lib_protected("LECTIO-FLASH/rootfs.img"));       /* FAT ignores case */
	CHECK(lib_protected(".lectio/pos"));
	CHECK(!lib_protected("lectio-flash-vecchio") && !lib_protected("books/lectio-flash"));
	CHECK(!lib_protected("books/a.epub") && !lib_protected("system"));
}

static void dimensioni(void)
{
	char s[24];

	lib_size_text(812, s, sizeof s);
	CHECK_EQ_STR(s, "812 B");
	lib_size_text(12 * 1024, s, sizeof s);
	CHECK_EQ_STR(s, "12 KB");
	lib_size_text(1025, s, sizeof s);
	CHECK_EQ_STR(s, "2 KB");                               /* up, never "0 KB" */
	lib_size_text(2411724, s, sizeof s);
	CHECK_EQ_STR(s, "2.3 MB");
	lib_size_text(367001600LL, s, sizeof s);
	CHECK_EQ_STR(s, "350 MB");
}

static void cartelle_poi_file(void)
{
	struct book b[3];

	b[0] = fx_book("z.jpg", "z.jpg", "");
	b[0].is_file = 1;
	b[1] = fx_folder("Altro", 0);
	b[2] = fx_book("a.epub", "a", "");
	lib_sort_title(b, 3);
	CHECK(b[0].is_dir);
	CHECK_EQ_STR(b[1].name, "a.epub");
	CHECK_EQ_STR(b[2].name, "z.jpg");
}

int main(void)
{
	puts("library_test");
	RUN("Riconosce i formati dei libri senza badare alle maiuscole", formati_dei_libri);
	RUN("I file nascosti e i ritagli del Kindle non sono libri", file_nascosti);
	RUN("Le cartelle di sistema sulla radice si saltano", cartelle_di_sistema);
	RUN("Legge gli attributi tra virgolette doppie o semplici", attributi_dei_tag);
	RUN("Non prende attributi simili, di altri tag o senza virgolette", attributi_che_non_vanno_presi);
	RUN("Decodifica i %XX nei percorsi delle immagini", decodifica_url);
	RUN("Trova la copertina EPUB 3 dichiarata con cover-image", copertina_epub3);
	RUN("Trova la copertina EPUB 2 dichiarata con meta name=cover", copertina_epub2);
	RUN("Senza copertina dichiarata non inventa nulla", nessuna_copertina);
	RUN("Il nome in cache cambia con il file e con la cella", nome_della_copertina_in_cache);
	RUN("Per titolo: prima le cartelle, poi senza badare alle maiuscole", ordine_per_titolo);
	RUN("Per autore: a parità d'autore per titolo, senza autore in fondo", ordine_per_autore);
	RUN("Recenti: prima i libri aperti, il più recente in cima, poi i file più nuovi", ordine_recenti);
	RUN("L'ordine si può invertire", ordine_inverso);
	RUN("I gruppi per titolo sono l'iniziale maiuscola, # per numeri e simboli", gruppi_per_lettera);
	RUN("I gruppi per autore sono l'autore, o «No author»", gruppi_per_autore);
	RUN("Dalla radice si vedono le cartelle con il numero di libri", cartelle_dalla_radice);
	RUN("Dentro una cartella si vedono sottocartelle e libri, non le cartelle vicine",
	    dentro_una_cartella);
	RUN("L'elenco di una cartella non supera il massimo", cartelle_con_limite);
	RUN("Ordine di lettura e percentuali vengono dal file delle posizioni", progressi_e_ordine);
	RUN("I libri finiti si riconoscono per nome intero", libri_finiti);
	RUN("I progressi si rifanno da capo: tolto dai recenti vuol dire mai aperto", progressi_rifatti_da_capo);
	RUN("Con 512 libri ogni progresso finisce al libro giusto", progressi_con_molti_libri);
	RUN("L'indice della libreria si rilegge uguale, accenti e trattini compresi", indice_andata_e_ritorno);
	RUN("Le righe rovinate dell'indice si saltano", indice_rovinato);
	RUN("Un indice che non sta nel buffer è rifiutato, non tagliato", indice_troppo_grande);
	RUN("Due scansioni sono uguali se nomi, date, titoli e autori lo sono", stessi_libri);
	RUN("Un file già noto si riconosce da nome e data, non da un nome solo", libro_gia_noto);
	RUN("L'indice ricorda i libri con la copertina ancora da fare", indice_con_copertine_da_fare);
	RUN("lectio-flash e .lectio non si possono cancellare, cartelle simili sì", file_protetti);
	RUN("Le dimensioni dei file si scrivono in B, KB o MB", dimensioni);
	RUN("Nell'esplora file vengono prima le cartelle, poi libri e file per nome", cartelle_poi_file);
	return test_summary("library_test");
}
