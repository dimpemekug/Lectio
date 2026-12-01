#ifndef STUBS_H
#define STUBS_H
const char *tr(const char *s);
void logmsg(const char *fmt, ...);
extern int stub_log_lines;                     /* logmsg() calls so far */
#endif
