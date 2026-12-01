/* See fixtures.h. */
#include <stdio.h>
#include <string.h>
#include "fixtures.h"

struct book fx_book(const char *name, const char *title, const char *author)
{
	struct book b;

	memset(&b, 0, sizeof b);
	snprintf(b.name, sizeof b.name, "%s", name);
	snprintf(b.title, sizeof b.title, "%s", title);
	snprintf(b.author, sizeof b.author, "%s", author ? author : "");
	b.mtime = 1000;
	b.recent = b.percent = -1;
	return b;
}

struct book fx_opened(const char *name, const char *title, const char *author, int recent, int percent)
{
	struct book b = fx_book(name, title, author);

	b.recent = recent;
	b.percent = percent;
	return b;
}

struct book fx_folder(const char *name, int books)
{
	struct book b = fx_book(name, name, NULL);

	b.is_dir = 1;
	b.percent = books;
	return b;
}

int fx_many_books(struct book *out, int n)
{
	int i;

	for (i = 0; i < n; i++) {
		char name[64], title[32], author[32];
		snprintf(name, sizeof name, "books/scaffale-%02d/libro-%03d.epub", i / 10, i);
		snprintf(title, sizeof title, "Libro %03d", (i * 37) % n);   /* not in file order */
		snprintf(author, sizeof author, "Autore %02d", i % 7);
		out[i] = fx_book(name, title, author);
		out[i].mtime = 1000 + (i * 13) % n;
		if (i % 5 == 0)
			out[i].recent = i, out[i].percent = i % 100;
	}
	return n;
}
