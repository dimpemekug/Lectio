/* What the rules under test take from the rest of Lectio: tr() in English
 * (lang.c is tested on its own) and a log that only counts lines. */
#include <stdarg.h>
#include "stubs.h"

int stub_log_lines;

const char *tr(const char *s)
{
	return s;
}

void logmsg(const char *fmt, ...)
{
	stub_log_lines++;
}
