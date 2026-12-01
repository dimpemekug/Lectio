/* Test data with sensible defaults: books for the library rules, a book's
 * chapters for the reader's arithmetic. */
#ifndef FIXTURES_H
#define FIXTURES_H
#include "../../src/book.h"

/* A book on the drive; recent/percent -1 = never opened. */
struct book fx_book(const char *name, const char *title, const char *author);
struct book fx_opened(const char *name, const char *title, const char *author, int recent, int percent);
struct book fx_folder(const char *name, int books);
/* n made-up books "Libro 000".."Libro n-1", in folders of 10, authors in groups of 7. */
int fx_many_books(struct book *out, int n);

#endif
