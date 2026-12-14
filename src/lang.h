/* Interface language (lang.c). No MuPDF: tests/unit/lang_test.c builds it alone. */
#ifndef LANG_H
#define LANG_H
#include <stddef.h>
#include "../config.h"

void lang_init(void);                          /* reads LANG_FILE */
int lang_use(const char *code);                /* "it", or anything else for English; 1 if known */
const char *tr(const char *s);                 /* s in the interface language */
int lang_italian(void);                        /* 1 while the interface is in Italian */
/* Entry i of the table for code: 1 and en/tr set, 0 past the end. */
int lang_entry(const char *code, int i, const char **en, const char **tr_out);
/* s in capitals (ASCII and the accented Latin-1 letters), at most n - 1 bytes. */
void lang_upper(const char *s, char *out, size_t n);
void logmsg(const char *fmt, ...);             /* main.c; the tests bring their own */

#endif
