/* Hot paths through MuPDF, done the way reader.c and gfx.c do them: open and
 * lay out an EPUB, count a chapter's pages, prepare one page, draw a
 * screen's worth of interface text. The EPUB is made here (MuPDF's zip
 * writer) in a temporary folder: no user books. */
#include <string.h>
#include <mupdf/fitz.h>
#include "../../config.h"
#include "../support/tmpdir.h"
#include "perf.h"

#define CHAPTERS 12
#define PARAGRAPHS 160                         /* per chapter: about 25 pages at 22 px */

static fz_context *ctx;
static struct tmpdir dir;
static char epub[768];
static uint8_t screen[SCREEN_W * SCREEN_H];

static void add(fz_zip_writer *z, const char *name, const char *text)
{
	fz_buffer *b = fz_new_buffer_from_copied_data(ctx, (const unsigned char *)text, strlen(text));

	fz_write_zip_entry(ctx, z, name, b, 0);
	fz_drop_buffer(ctx, b);
}

static void make_epub(void)
{
	static const char *words[] = { "lettura", "pagina", "carta", "inchiostro", "silenzio", "sera",
	                               "finestra", "parola", "capitolo", "lampada", "racconto", "mare" };
	fz_zip_writer *z;
	fz_buffer *opf = fz_new_buffer(ctx, 4096);
	int c, p, w;

	snprintf(epub, sizeof epub, "%s", tmpdir_file(&dir, "prova.epub"));
	z = fz_new_zip_writer(ctx, epub);
	add(z, "mimetype", "application/epub+zip");
	add(z, "META-INF/container.xml",
	    "<?xml version=\"1.0\"?><container version=\"1.0\" xmlns=\"urn:oasis:names:tc:opendocument:xmlns:container\">"
	    "<rootfiles><rootfile full-path=\"OEBPS/content.opf\" media-type=\"application/oebps-package+xml\"/>"
	    "</rootfiles></container>");
	fz_append_string(ctx, opf, "<?xml version=\"1.0\"?><package xmlns=\"http://www.idpf.org/2007/opf\" "
	                 "version=\"2.0\"><metadata xmlns:dc=\"http://purl.org/dc/elements/1.1/\">"
	                 "<dc:title>Prova</dc:title></metadata><manifest>");
	for (c = 0; c < CHAPTERS; c++)
		fz_append_printf(ctx, opf, "<item id=\"c%d\" href=\"c%d.xhtml\" media-type=\"application/xhtml+xml\"/>", c, c);
	fz_append_string(ctx, opf, "</manifest><spine>");
	for (c = 0; c < CHAPTERS; c++)
		fz_append_printf(ctx, opf, "<itemref idref=\"c%d\"/>", c);
	fz_append_string(ctx, opf, "</spine></package>");
	fz_terminate_buffer(ctx, opf);
	add(z, "OEBPS/content.opf", fz_string_from_buffer(ctx, opf));
	for (c = 0; c < CHAPTERS; c++) {
		fz_buffer *x = fz_new_buffer(ctx, 65536);
		char name[32];
		fz_append_printf(ctx, x, "<html xmlns=\"http://www.w3.org/1999/xhtml\"><body><h1>Capitolo %d</h1>", c + 1);
		for (p = 0; p < PARAGRAPHS; p++) {
			fz_append_string(ctx, x, "<p>");
			for (w = 0; w < 60; w++)
				fz_append_printf(ctx, x, "%s ", words[(c * 7 + p * 3 + w) % 12]);
			fz_append_string(ctx, x, "</p>");
		}
		fz_append_string(ctx, x, "</body></html>");
		fz_terminate_buffer(ctx, x);
		snprintf(name, sizeof name, "OEBPS/c%d.xhtml", c);
		add(z, name, fz_string_from_buffer(ctx, x));
		fz_drop_buffer(ctx, x);
	}
	fz_close_zip_writer(ctx, z);
	fz_drop_zip_writer(ctx, z);
	fz_drop_buffer(ctx, opf);
}

static fz_document *open_laid_out(void)
{
	fz_document *doc = fz_open_document(ctx, epub);

	fz_layout_document(ctx, doc, SCREEN_W - 2 * 24, SCREEN_H - 2 * 24 - STATUS_H, 22);
	return doc;
}

static void aprire_e_impaginare(void)
{
	double ms;
	int n = 0;

	MEASURE(ms, 10, {                          /* what reader_run does before the first page */
		fz_document *d = open_laid_out();
		fz_page *page;
		n = fz_count_chapters(ctx, d);
		page = fz_load_chapter_page(ctx, d, 0, 0);
		fz_drop_page(ctx, page);
		fz_drop_document(ctx, d);
	});
	CHECK_EQ_INT(n, CHAPTERS);
	perf_report("aprire un EPUB e caricarne la prima pagina", ms, 500);
}

static void contare_un_capitolo(void)
{
	fz_document *d = open_laid_out();
	double ms;
	int pages = 0, em = 22;

	MEASURE(ms, 6, {                           /* another size each time: really laid out again */
		em = em == 22 ? 23 : 22;
		fz_layout_document(ctx, d, SCREEN_W - 2 * 24, SCREEN_H - 2 * 24 - STATUS_H, em);
		pages = fz_count_chapter_pages(ctx, d, 5);
	});
	printf("    (il capitolo ha %d pagine)\n", pages);
	CHECK(pages > 5);
	perf_report("contare le pagine di un capitolo", ms, 300);
	fz_drop_document(ctx, d);
}

static void preparare_una_pagina(void)
{
	fz_document *d = open_laid_out();
	double ms;
	int pg = 0, w = 0;

	fz_count_chapter_pages(ctx, d, 3);
	MEASURE(ms, 20, {                           /* reader.c prepare(): page, display list, pixmap */
		fz_page *page = fz_load_chapter_page(ctx, d, 3, pg++ % 10);
		fz_display_list *dl = fz_new_display_list_from_page(ctx, page);
		fz_pixmap *pm = fz_new_pixmap_from_display_list(ctx, dl, fz_identity, fz_device_gray(ctx), 0);
		w = pm->w;
		fz_drop_pixmap(ctx, pm);
		fz_drop_display_list(ctx, dl);
		fz_drop_page(ctx, page);
	});
	CHECK(w > 0);
	perf_report("preparare una pagina (rendering in grigio)", ms, 60);
	fz_drop_document(ctx, d);
}

/* One string the way gfx.c draws it: a pixmap and a draw device each time. */
static void text_like_gfx(fz_font *font, int y, const char *s)
{
	float black = 0;
	fz_pixmap *pm = fz_new_pixmap_with_data(ctx, fz_device_gray(ctx), SCREEN_W, SCREEN_H, NULL, 0, SCREEN_W, screen);
	fz_device *dev = fz_new_draw_device(ctx, fz_identity, pm);
	fz_text *t = fz_new_text(ctx);

	fz_show_string(ctx, t, font, fz_make_matrix(20, 0, 0, -20, 20, y), s, 0, 0, FZ_BIDI_LTR, FZ_LANG_UNSET);
	fz_fill_text(ctx, dev, t, fz_identity, fz_device_gray(ctx), &black, 1, fz_default_color_params);
	fz_close_device(ctx, dev);
	fz_drop_device(ctx, dev);
	fz_drop_text(ctx, t);
	fz_drop_pixmap(ctx, pm);
}

static void testo_di_una_schermata(void)
{
	fz_font *font = fz_new_base14_font(ctx, FONT_NAME);
	double ms;
	int i;

	memset(screen, 255, sizeof screen);
	MEASURE(ms, 20, for (i = 0; i < 50; i++)
		text_like_gfx(font, 30 + i * 15, "Il titolo di un libro nella lista"));
	perf_report("50 righe di testo dell'interfaccia", ms, 60);
	fz_drop_font(ctx, font);
}

int main(void)
{
	if (tmpdir_make(&dir, "render") || !(ctx = fz_new_context(NULL, NULL, MUPDF_STORE)))
		return 1;
	fz_register_document_handlers(ctx);
	make_epub();
	puts("render_perf");
	RUN("Aprire e impaginare un libro sta sotto il limite", aprire_e_impaginare);
	RUN("Contare le pagine di un capitolo sta sotto il limite", contare_un_capitolo);
	RUN("Preparare una pagina sta sotto il limite", preparare_una_pagina);
	RUN("Disegnare il testo di una schermata sta sotto il limite", testo_di_una_schermata);
	fz_drop_context(ctx);
	tmpdir_remove(&dir);
	return test_summary("render_perf");
}
