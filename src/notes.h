/* Notes, links and highlights without MuPDF (notes.c): the order of the
 * links on a page, the way back after following one, words from a page's
 * characters, highlights as kept on the drive, and the clippings file in the
 * Kindle's own format. tests/unit/notes_test.c builds this file alone. */
#ifndef NOTES_H
#define NOTES_H
#include <stddef.h>

struct box { float x0, y0, x1, y1; };

/* Links (or anything boxed) in reading order: lines top to bottom, then
 * left to right; boxes whose tops are within a third of a line count as one
 * line. idx gets the order; returns n. */
int boxes_reading_order(const struct box *b, int n, int *idx);

/* The way back after following links: the places left, newest last. */
#define TRAIL_MAX 16
struct trail_stop { int chapter, page, piece; };
struct trail { struct trail_stop stop[TRAIL_MAX]; int n; };
void trail_push(struct trail *t, int chapter, int page, int piece);   /* full: the oldest goes */
int trail_pop(struct trail *t, struct trail_stop *out);               /* 0 if empty */

/* Words from the characters of a page, in their order: runs of characters
 * that are not spaces, on the same line. */
struct glyph { int rune, line; struct box box; };
struct word { int first, last; struct box box; };   /* glyph indexes, inclusive */
int words_from_glyphs(const struct glyph *g, int n, struct word *w, int max);

/* Highlights of a book: "chapter|frac|percent|layout|nth|text" entries,
 * tab-separated, in one record per book (HIGHLIGHT_FILE). The text finds the
 * passage again after a change of font; nth says which of its occurrences on
 * the page it was, in the layout it was made in. */
#define HL_TEXT 400
struct highlight { int chapter; float frac; int percent, layout, nth; char text[HL_TEXT]; };
void hl_normalize(char *s);                    /* one line, single spaces, fits HL_TEXT */
int hl_parse(const char *line, struct highlight *h, int max);
int hl_format(const struct highlight *h, int n, char *out, size_t size);   /* -1: too long */

/* One clipping as the Kindle writes "My Clippings.txt" (CRLF lines):
 *   Title (Author)
 *   - Your Highlight at 34% | Added on Sunday, 29 November 2026 10:21:33
 *
 *   text
 *   ==========
 * it: as an Italian Kindle writes "I miei ritagli.txt":
 *   - La tua evidenziazione al 34% | Aggiunto il domenica 29 novembre 26 10:21:33
 * A bookmark has no text ("- Your Bookmark at 34%", "- Il tuo segnalibro al
 * 34%"), as the Kindle writes one. */
enum clip_kind { CLIP_HIGHLIGHT, CLIP_BOOKMARK };
void clip_format(enum clip_kind kind, const char *title, const char *author, int percent, const char *date,
                 const char *text, int it, char *out, size_t size);

/* The date of a clipping, in English or (it) in Italian as the Kindle
 * writes it; no locale needed. */
struct tm;
void clip_date(const struct tm *t, int it, char *out, size_t size);

/* The clippings file's name: CLIPPINGS_IT in Italian, else CLIPPINGS_EN. */
const char *clip_file(int it);

#endif
