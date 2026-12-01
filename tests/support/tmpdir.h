/* A temporary folder per test, removed with everything in it. Tests never
 * touch the user's drive, settings or books. */
#ifndef TMPDIR_H
#define TMPDIR_H

struct tmpdir { char path[512]; };

int tmpdir_make(struct tmpdir *t, const char *prefix);   /* 0 on success */
const char *tmpdir_file(const struct tmpdir *t, const char *name);   /* path inside; rotating buffers */
int tmpdir_write(const struct tmpdir *t, const char *name, const char *text);
int tmpdir_read(const struct tmpdir *t, const char *name, char *out, int n);   /* bytes read, -1 */
void tmpdir_remove(struct tmpdir *t);

#endif
