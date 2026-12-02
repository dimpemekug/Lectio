/* Hot paths without MuPDF: the library with many books, the records files
 * written on every page turn, the reader's arithmetic, full-screen drawing,
 * the books arriving over Wi-Fi.
 * `make perf` runs this and render_perf. */
#include <string.h>
#include "../../src/book.h"
#include "../../src/draw.h"
#include "../../src/httpd.h"
#include "../../src/pos.h"
#include "../support/fixtures.h"
#include "../support/tmpdir.h"
#include "perf.h"

uint8_t screen[SCREEN_W * SCREEN_H];

static struct book all[MAX_BOOKS], out[MAX_BOOKS];
static struct tmpdir dir;

static void ordinare_la_libreria(void)
{
	double ms;

	fx_many_books(all, MAX_BOOKS);
	MEASURE(ms, 50, lib_sorted(all, MAX_BOOKS, SORT_TITLE, 0, out));
	perf_report("512 libri per titolo", ms, 10);
	MEASURE(ms, 50, lib_sorted(all, MAX_BOOKS, SORT_AUTHOR, 1, out));
	perf_report("512 libri per autore, al contrario", ms, 10);
	MEASURE(ms, 50, lib_sorted(all, MAX_BOOKS, SORT_RECENT, 0, out));
	perf_report("512 libri per recenti", ms, 10);
}

static void cartelle(void)
{
	double ms;

	fx_many_books(all, MAX_BOOKS);
	MEASURE(ms, 50, lib_folder(all, MAX_BOOKS, "books", out, MAX_BOOKS));
	perf_report("cartella con 52 sottocartelle", ms, 10);
}

static void file_delle_posizioni(void)
{
	const char *f = tmpdir_file(&dir, "pos");
	char name[64], rest[64];
	struct pos p = { 3, 12, 0.25f, 40, 1099 };
	double ms;
	int i;

	for (i = 0; i < MAX_BOOKS; i++) {      /* a drive where every book was opened */
		snprintf(name, sizeof name, "books/libro-%03d.epub", i);
		pos_save(f, name, &p);
	}
	MEASURE(ms, 20, pos_save(f, "books/libro-100.epub", &p));
	perf_report("salvare una posizione tra 512 (con fsync)", ms, 50);
	MEASURE(ms, 50, rec_get(f, "books/libro-511.epub", rest, sizeof rest));
	perf_report("leggere una posizione tra 512", ms, 5);
}

static void calcoli_del_lettore(void)
{
	static int pages[2000];
	static char line[16384];
	double ms;
	int i, c, pg, sink = 0;

	for (i = 0; i < 2000; i++)
		pages[i] = 5 + i % 17;
	MEASURE(ms, 200, sink += bk_percent(pages, 2000, 1999, 3));
	perf_report("percentuale in un libro di 2000 capitoli", ms, 0.5);
	MEASURE(ms, 200, bk_at_percent(pages, 2000, 73, &c, &pg));
	perf_report("vai al 73% in 2000 capitoli", ms, 0.5);
	bk_counts_format(1, pages, 1500, line, sizeof line);
	MEASURE(ms, 100, sink += bk_counts_parse(line, 1, pages, 1500));
	perf_report("rileggere i conteggi di 1500 capitoli", ms, 5);
	CHECK(sink != -1);
}

static void disegno_a_schermo_intero(void)
{
	double ms;
	int i;

	for (i = 0; i < SCREEN_W * SCREEN_H; i++)
		screen[i] = (uint8_t)(i % 251);
	MEASURE(ms, 50, gfx_night());
	perf_report("modalità notte, schermo intero", ms, 10);
	MEASURE(ms, 50, gfx_invert(0, 0, SCREEN_W, SCREEN_H));
	perf_report("inversione, schermo intero", ms, 5);
	MEASURE(ms, 50, gfx_fill(0, 0, SCREEN_W, SCREEN_H, 255));
	perf_report("pulire lo schermo", ms, 2);
	MEASURE(ms, 50, for (i = 0; i < 12; i++) gfx_round(20, 60 + i * 60, 560, 54, 16, 0));
	perf_report("12 righe arrotondate (una lista)", ms, 5);
	MEASURE(ms, 50, gfx_dither(0, 0, SCREEN_W, SCREEN_H));
	perf_report("retino, schermo intero", ms, 10);
}

static long long got;
static int count_data(void *ctx, const char *p, size_t n) { (void)ctx; (void)p; got += n; return 0; }

/* An 8 MB book over Wi-Fi, in the 16 KB pieces the server reads: the parser
 * must stay far below what the network brings (~2 MB/s on the Kindle). */
static void caricamento_via_wifi(void)
{
	static struct mp m;
	static char body[8 << 20];
	struct mp_hooks h = { NULL, NULL, count_data, NULL };
	size_t len, i, head, data;
	double ms;

	head = (size_t)sprintf(body, "--b0undary\r\nContent-Disposition: form-data; name=\"book\"; "
	                             "filename=\"grosso.pdf\"\r\n\r\n");
	for (i = head; i < sizeof body - 64; i++)  /* bytes, with lines that start like a boundary */
		body[i] = i % 997 == 0 ? '\r' : i % 997 == 1 ? '\n' : i % 997 < 4 ? '-' : (char)(i * 31);
	data = i - head;
	len = i + (size_t)sprintf(body + i, "\r\n--b0undary--\r\n");
	MEASURE(ms, 5, {
		got = 0;
		mp_init(&m, "b0undary", &h);
		for (i = 0; i < len; i += 16384)
			mp_feed(&m, body + i, len - i < 16384 ? len - i : 16384);
	});
	CHECK_EQ_INT(got, (long long)data);        /* every byte of the book, nothing more */
	perf_report("8 MB caricati via Wi-Fi, a pezzi di 16 KB", ms, 60);
}

int main(void)
{
	if (tmpdir_make(&dir, "perf"))
		return 1;
	puts("perf_test");
	RUN("Ordinare la libreria è veloce anche con 512 libri", ordinare_la_libreria);
	RUN("L'elenco di una cartella è veloce anche con 512 libri", cartelle);
	RUN("Leggere e salvare le posizioni è veloce anche con 512 libri", file_delle_posizioni);
	RUN("I calcoli del lettore restano istantanei nei libri enormi", calcoli_del_lettore);
	RUN("Gli effetti a schermo intero stanno sotto i limiti", disegno_a_schermo_intero);
	RUN("Leggere un libro che arriva via Wi-Fi costa poco", caricamento_via_wifi);
	tmpdir_remove(&dir);
	return test_summary("perf_test");
}
