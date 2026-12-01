/* Per-book records and reading positions (pos.c). */
#ifndef POS_H
#define POS_H
#include <stddef.h>

struct pos {
	int chapter, page;                         /* exact place in the saved layout */
	float frac;                                /* page / pages of the chapter; -1 unknown */
	int percent;                               /* of the whole book; -1 unknown */
	int layout;                                /* settings_layout_key() it was saved with; -1 unknown */
};

int rec_get(const char *file, const char *book, char *out, size_t n);   /* 1 if found */
int rec_put(const char *file, const char *book, const char *rest);      /* rest NULL: delete */
int rec_books(const char *file, char (*books)[256], int max);           /* in file order */

int pos_load(const char *file, const char *book, struct pos *p);        /* 1 if found */
int pos_save(const char *file, const char *book, const struct pos *p);
int pos_get(const char *file, const char *book, int *chap, int *page);
int pos_put(const char *file, const char *book, int chap, int page);
int pos_frac_page(float f, int pages);
int file_put(const char *file, const char *text);                       /* atomic replace */
char *file_read(const char *file);             /* whole file, malloc'd; NULL if missing */

#endif
