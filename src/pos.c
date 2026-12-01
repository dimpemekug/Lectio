/* Per-book records: one "book<TAB>rest" line per book, the most recently
 * written last (so the file order is the reading order). Rewritten through a
 * temp file + rename so a power cut never leaves a half-written file.
 *
 * Reading positions (POS_FILE) are "book<TAB>chapter<TAB>page<TAB>fraction
 * <TAB>percent<TAB>layout". Lines from older versions have only chapter and
 * page; the other fields then read as unknown. No MuPDF here: tests/pos_test.c
 * builds this file alone. */
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <unistd.h>
#include "pos.h"

#define LINE_MAX_LEN 65536                  /* a book's highlights fit in one record */

static int is_book(const char *line, const char *book, size_t n)
{
	return !strncmp(line, book, n) && line[n] == '\t';
}

int rec_get(const char *file, const char *book, char *out, size_t n)
{
	char *line = malloc(LINE_MAX_LEN);
	size_t bn = strlen(book);
	int found = 0;
	FILE *f = fopen(file, "r");

	if (!f || !line) {
		if (f)
			fclose(f);
		free(line);
		return 0;
	}
	while (fgets(line, LINE_MAX_LEN, f))
		if (is_book(line, book, bn)) {
			line[strcspn(line, "\n")] = 0;
			snprintf(out, n, "%s", line + bn + 1);
			found = 1;
		}
	fclose(f);
	free(line);
	return found;
}

int rec_put(const char *file, const char *book, const char *rest)
{
	char tmp[512], *line = malloc(LINE_MAX_LEN);
	size_t n = strlen(book);
	FILE *in, *out;

	if (!line)
		return -1;
	snprintf(tmp, sizeof tmp, "%s.tmp", file);
	if (!(out = fopen(tmp, "w"))) {
		free(line);
		return -1;
	}
	if ((in = fopen(file, "r"))) {
		while (fgets(line, LINE_MAX_LEN, in))
			if (!is_book(line, book, n))
				fputs(line, out);
		fclose(in);
	}
	free(line);
	if (rest)
		fprintf(out, "%s\t%s\n", book, rest);
	fflush(out);
	fsync(fileno(out));
	if (fclose(out))
		return -1;
	return rename(tmp, file);
}

int rec_books(const char *file, char (*books)[256], int max)
{
	char *line = malloc(LINE_MAX_LEN);
	int n = 0;
	FILE *f = fopen(file, "r");

	if (f && line)
		while (n < max && fgets(line, LINE_MAX_LEN, f)) {
			char *tab = strchr(line, '\t');
			if (!tab || tab - line >= 256)
				continue;
			memcpy(books[n], line, tab - line);
			books[n][tab - line] = 0;
			n++;
		}
	if (f)
		fclose(f);
	free(line);
	return n;
}

int pos_load(const char *file, const char *book, struct pos *p)
{
	char rest[256];
	int got;

	p->chapter = p->page = 0;
	p->frac = -1;
	p->percent = -1;
	p->layout = -1;
	if (!rec_get(file, book, rest, sizeof rest))
		return 0;
	got = sscanf(rest, "%d\t%d\t%f\t%d\t%d", &p->chapter, &p->page, &p->frac, &p->percent, &p->layout);
	if (got < 2) {
		p->chapter = p->page = 0;
		return 0;
	}
	return 1;
}

int pos_save(const char *file, const char *book, const struct pos *p)
{
	char rest[128];

	snprintf(rest, sizeof rest, "%d\t%d\t%.5f\t%d\t%d", p->chapter, p->page, p->frac, p->percent,
	         p->layout);
	return rec_put(file, book, rest);
}

/* Older two-field interface, kept for callers that only need the page. */
int pos_get(const char *file, const char *book, int *chap, int *page)
{
	struct pos p;

	if (!pos_load(file, book, &p))
		return 0;
	*chap = p.chapter;
	*page = p.page;
	return 1;
}

int pos_put(const char *file, const char *book, int chap, int page)
{
	struct pos p = { chap, page, -1, -1, -1 };

	return pos_save(file, book, &p);
}

/* Replace file with text the same way: temp file, fsync, rename. */
int file_put(const char *file, const char *text)
{
	char tmp[512];
	FILE *out;

	snprintf(tmp, sizeof tmp, "%s.tmp", file);
	if (!(out = fopen(tmp, "w")))
		return -1;
	fputs(text, out);
	fflush(out);
	fsync(fileno(out));
	if (fclose(out))
		return -1;
	return rename(tmp, file);
}

/* A whole file, NUL-terminated, in a malloc'd buffer; NULL if it cannot be
 * read. Read to the end, not by the size: /proc files say they are empty. */
char *file_read(const char *file)
{
	FILE *f = fopen(file, "rb");
	size_t n = 0, cap = 4096, got;
	char *buf, *more;

	if (!f)
		return NULL;
	if (!(buf = malloc(cap))) {
		fclose(f);
		return NULL;
	}
	while ((got = fread(buf + n, 1, cap - 1 - n, f)) > 0) {
		n += got;
		if (n == cap - 1) {
			if (!(more = realloc(buf, cap * 2))) {
				free(buf);
				fclose(f);
				return NULL;
			}
			buf = more;
			cap *= 2;
		}
	}
	buf[n] = 0;
	fclose(f);
	return buf;
}

/* Page of a chapter with `pages` pages at fraction f of it (f < 0: page 0). */
int pos_frac_page(float f, int pages)
{
	int p;

	if (f < 0 || pages <= 0)
		return 0;
	p = (int)(f * pages + 0.0001f);
	return p >= pages ? pages - 1 : p;
}
