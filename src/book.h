/* Books and the rules about them that need no MuPDF, files or screen:
 * libmeta.c (the library) and bookcalc.c (page numbers, percentages, time
 * left, saved page counts and bookmarks). The unit tests build these alone. */
#ifndef BOOK_H
#define BOOK_H
#include <stddef.h>
#include "../config.h"
#include "settings.h"                          /* SORT_* */

struct book {
	char name[256];                            /* path under USERSTORE_MNT; a folder if is_dir */
	char title[160], author[96];
	long mtime;                                /* file time, for "recently added" */
	int recent;                                /* reading order, higher = later; -1 never opened */
	int percent;                               /* read so far; -1 never opened; folders: books inside */
	int is_dir;
	int finished;                              /* marked as finished */
	int no_cover;                              /* cover still to make: title is the file name */
	int is_file;                               /* Folders: a file that is not a book (author: its size) */
};

const char *tr(const char *s);                 /* lang.c; the tests bring their own */

/* ---- libmeta.c ---------------------------------------------------------------- */
int lib_is_book_file(const char *name);        /* a book by its extension, not hidden */
int lib_skip_dir(const char *name);            /* a drive-root folder that never holds books */
/* Value of attribute name="..." in the tag that starts at tag; 1 if found. */
int lib_tag_attr(const char *tag, const char *name, char *out, size_t n);
void lib_url_decode(char *s);                  /* %20 -> ' ', in place */
int lib_opf_cover(const char *opf, char *href, size_t n);   /* cover image href; 1 if declared */
void lib_cover_name(const char *name, long size, long mtime, int w, int h, char *out, size_t n);
/* Library tab order (SORT_RECENT/TITLE/AUTHOR), optionally reversed. */
int lib_sorted(const struct book *all, int n, int tab, int reverse, struct book *out);
void lib_group(const struct book *b, int tab, char *key, size_t n);   /* first letter or author */
/* The folders and books directly in dir ("" = the drive root). */
int lib_folder(const struct book *all, int n, const char *dir, struct book *out, int max);
/* Reading order, progress and "finished" from the texts of POS_FILE and
 * FINISHED_FILE (either may be NULL), in one pass over each. */
void lib_apply_progress(struct book *b, int n, const char *pos_text, const char *finished_text);
/* LIBRARY_INDEX: one "name<TAB>mtime<TAB>title<TAB>author" line per book. */
int lib_index_format(const struct book *b, int n, char *out, size_t size);   /* -1: too small */
int lib_index_parse(const char *text, struct book *b, int max);   /* books read; progress unset */
int lib_same_books(const struct book *a, int na, const struct book *b, int nb);   /* same scan */
/* The entry of idx for this file (same name and time), trying idx[hint] first; -1 if none. */
int lib_known(const struct book *idx, int n, const char *name, long mtime, int hint);
/* Files: 1 if rel (a path on the drive) must never be deleted: the drive,
 * lectio-flash (the backup and restore images), .lectio. */
int lib_protected(const char *rel);
void lib_size_text(long long bytes, char *out, size_t n);   /* "812 B", "12 KB", "2.3 MB" */
void lib_sort_title(struct book *b, int n);   /* folders first, then by title */

/* ---- bookcalc.c: a book is nch chapters of pages[c] pages ---------------------- */
struct mark { int chapter; float frac; int percent; char label[120]; };

int bk_total(const int *pages, int nch);
int bk_page_index(const int *pages, int nch, int chapter, int page);   /* 0-based, whole book */
int bk_percent(const int *pages, int nch, int chapter, int page);      /* all chapters counted */
/* Before every chapter is counted: chapters count as equal parts of the book. */
int bk_percent_estimate(int nch, int chapter, int page, int chapter_pages);
void bk_at_percent(const int *pages, int nch, int pct, int *chapter, int *page);
int bk_chapter_at_percent(int nch, int pct, float *frac);   /* estimate; frac within it */
void bk_fmt_time(int pages, int speed_ms, char *out, size_t n);   /* "< 1 min", "12 min", "1 h 5 min" */
int bk_speed_add(int speed_ms, int ms);        /* the average after one page read in ms */
/* Saved page counts "layout<TAB>n0 n1 ...": 1 if line holds all nch for this
 * layout (pages filled); else 0 and every entry -1. */
int bk_counts_parse(const char *line, int layout, int *pages, int nch);
int bk_counts_format(int layout, const int *pages, int nch, char *out, size_t n);   /* -1: too long */
int bk_marks_parse(const char *line, struct mark *m, int max);   /* "chapter|frac|percent|label" by tabs */
void bk_marks_format(const struct mark *m, int n, char *out, size_t size);
/* 1 when the reading position should be written now (reader.c). */
int bk_pos_due(int turns, int ms_since_write);

#endif
