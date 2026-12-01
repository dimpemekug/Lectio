/* The library's rules without MuPDF, files or screen: which files are books,
 * the cover an EPUB's OPF declares, cache names, sorting, groups and folders.
 * tests/unit/library_test.c builds this file alone (tr() comes from outside). */
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <strings.h>
#include "book.h"

/* Files on the drive that are not books (CrossPoint hides the same kind). */
static int hidden_file(const char *name)
{
	static const char *hide[] = HIDDEN_FILES;
	int i;

	for (i = 0; i < (int)(sizeof hide / sizeof *hide); i++)
		if (!strcasecmp(name, hide[i]))
			return 1;
	return 0;
}

int lib_is_book_file(const char *name)
{
	const char *e = strrchr(name, '.');
	return name[0] != '.' && e && !hidden_file(name) &&
	       (!strcasecmp(e, ".epub") || !strcasecmp(e, ".pdf") || !strcasecmp(e, ".mobi") ||
	        !strcasecmp(e, ".fb2") || !strcasecmp(e, ".txt"));
}

/* ---- the cover an EPUB declares ------------------------------------------------ */

/* Value of attribute name="..." (or '...') in the tag that starts at tag. */
int lib_tag_attr(const char *tag, const char *name, char *out, size_t n)
{
	const char *end = strchr(tag, '>'), *p = tag;
	size_t nl = strlen(name);

	while ((p = strstr(p, name)) && (!end || p < end)) {
		if ((p == tag || p[-1] == ' ' || p[-1] == '\t' || p[-1] == '\n') && p[nl] == '=' &&
		    (p[nl + 1] == '"' || p[nl + 1] == '\'')) {
			const char *v = p + nl + 2, *q = strchr(v, p[nl + 1]);
			if (!q)
				return 0;
			snprintf(out, n, "%.*s", (int)(q - v), v);
			return 1;
		}
		p += nl;
	}
	return 0;
}

void lib_url_decode(char *s)
{
	char *o = s;

	for (; *s; s++, o++) {
		if (s[0] == '%' && s[1] && s[2]) {
			char hex[3] = { s[1], s[2], 0 };
			*o = (char)strtol(hex, NULL, 16);
			s += 2;
		} else
			*o = *s;
	}
	*o = 0;
}

/* The href of the cover image in an OPF: EPUB 3 properties="cover-image",
 * or EPUB 2 <meta name="cover" content="id">. */
int lib_opf_cover(const char *opf, char *href, size_t n)
{
	const char *p;
	char v[256], id[256] = "";

	for (p = opf; (p = strstr(p, "<item")); p++)
		if (lib_tag_attr(p, "properties", v, sizeof v) && strstr(v, "cover-image"))
			return lib_tag_attr(p, "href", href, n);
	for (p = opf; (p = strstr(p, "<meta")); p++)
		if (lib_tag_attr(p, "name", v, sizeof v) && !strcmp(v, "cover") && lib_tag_attr(p, "content", id, sizeof id))
			break;
	if (!id[0])
		return 0;
	for (p = opf; (p = strstr(p, "<item")); p++)
		if (lib_tag_attr(p, "id", v, sizeof v) && !strcmp(v, id))
			return lib_tag_attr(p, "href", href, n);
	return 0;
}

static int by_title(const void *a, const void *b)
{
	const struct book *x = a, *y = b;

	if (x->is_dir != y->is_dir)                /* folders first */
		return y->is_dir - x->is_dir;
	return strcasecmp(x->title, y->title);
}

static int by_author(const void *a, const void *b)
{
	const struct book *x = a, *y = b;
	int c;

	if (!x->author[0] != !y->author[0])        /* books without an author last */
		return !x->author[0] - !y->author[0];
	c = strcasecmp(x->author, y->author);
	return c ? c : by_title(a, b);
}

/* Recent: the books opened, most recent first, then the rest newest file first. */
static int by_recent(const void *a, const void *b)
{
	const struct book *x = a, *y = b;

	if (x->recent != y->recent)
		return y->recent > x->recent ? 1 : -1;
	if (x->mtime != y->mtime)
		return y->mtime > x->mtime ? 1 : -1;
	return by_title(a, b);
}

/* Folders that never hold books: Amazon's index, lectio and hack files. */
int lib_skip_dir(const char *name)
{
	static const char *skip[] = { "system", "lectio-flash", "minios-flash", "usbnet", "extensions" };
	int i;

	for (i = 0; i < (int)(sizeof skip / sizeof *skip); i++)
		if (!strcasecmp(name, skip[i]))
			return 1;
	return 0;
}

int lib_sorted(const struct book *all, int n, int tab, int reverse, struct book *out)
{
	int i;

	for (i = 0; i < n; i++)
		out[i] = all[i];
	qsort(out, n, sizeof *out, tab == SORT_AUTHOR ? by_author : tab == SORT_TITLE ? by_title : by_recent);
	if (reverse)
		for (i = 0; i < n / 2; i++) {
			struct book k = out[i];
			out[i] = out[n - 1 - i];
			out[n - 1 - i] = k;
		}
	return n;
}

void lib_group(const struct book *b, int tab, char *key, size_t n)
{
	if (tab == SORT_AUTHOR) {
		snprintf(key, n, "%s", b->author[0] ? b->author : tr("No author"));
		return;
	}
	if (((unsigned char)b->title[0] & 0x80) == 0) {   /* ASCII: the letter, or # */
		char c = b->title[0];
		if (c >= 'a' && c <= 'z')
			c -= 32;
		snprintf(key, n, "%c", (c >= 'A' && c <= 'Z') ? c : '#');
	} else {                                   /* the whole first UTF-8 character */
		int len = 1;
		while (len < 4 && ((unsigned char)b->title[len] & 0xC0) == 0x80)
			len++;
		snprintf(key, n, "%.*s", len, b->title);
	}
}

int lib_folder(const struct book *all, int n, const char *dir, struct book *out, int max)
{
	size_t dl = strlen(dir);
	int m = 0, i, j;

	for (i = 0; i < n && m < max; i++) {
		const char *rest = all[i].name, *slash;

		if (dl) {
			if (strncmp(rest, dir, dl) || rest[dl] != '/')
				continue;
			rest += dl + 1;
		}
		if (!(slash = strchr(rest, '/'))) {
			out[m++] = all[i];
			continue;
		}
		for (j = 0; j < m; j++)                /* one entry per subfolder, with a count */
			if (out[j].is_dir && !strncmp(out[j].name, all[i].name, slash - all[i].name) &&
			    out[j].name[slash - all[i].name] == 0)
				break;
		if (j < m) {
			out[j].percent++;
			continue;
		}
		memset(&out[m], 0, sizeof out[m]);
		out[m].is_dir = 1;
		out[m].recent = -1;
		out[m].percent = 1;                    /* books inside */
		snprintf(out[m].name, sizeof out[m].name, "%.*s", (int)(slash - all[i].name), all[i].name);
		snprintf(out[m].title, sizeof out[m].title, "%.*s", (int)(slash - rest), rest);
		m++;
	}
	qsort(out, m, sizeof *out, by_title);
	return m;
}

/* Cover cache file name: changes when the file (size, time) or the cell
 * size changes, so a stale cover is never shown. */
void lib_cover_name(const char *name, long size, long mtime, int w, int h, char *out, size_t n)
{
	unsigned hash = 5381;
	const char *p;

	for (p = name; *p; p++)
		hash = hash * 33 + (unsigned char)*p;
	snprintf(out, n, "%s/%08x-%lx-%lx-%dx%d-c4.pgm", COVER_DIR, hash, size, mtime, w, h);
}                                              /* c4: EPUB covers from the OPF */

/* ---- reading progress -------------------------------------------------------- */

static const struct book *sort_base;

static int by_name_index(const void *a, const void *b)
{
	return strcmp(sort_base[*(const int *)a].name, sort_base[*(const int *)b].name);
}

/* The book called name (len bytes), by binary search over idx; -1 if none. */
static int find_name(const struct book *b, const int *idx, int n, const char *name, size_t len)
{
	int lo = 0, hi = n - 1;

	while (lo <= hi) {
		int mid = (lo + hi) / 2, c = strncmp(b[idx[mid]].name, name, len);
		if (!c && b[idx[mid]].name[len])
			c = 1;                             /* longer than name: after it */
		if (!c)
			return idx[mid];
		if (c < 0)
			lo = mid + 1;
		else
			hi = mid - 1;
	}
	return -1;
}

/* Calls fn(book index, line number, rest of line) for each "name<TAB>rest"
 * line of text naming one of the books. */
static void each_record(struct book *b, const int *idx, int n, const char *text,
                        void (*fn)(struct book *, int, const char *))
{
	const char *p = text, *tab, *end;
	int line = 0, k;

	while (p && *p) {
		end = strchr(p, '\n');
		if (!end)
			end = p + strlen(p);
		tab = memchr(p, '\t', end - p);
		if (tab && tab - p < 256) {
			if ((k = find_name(b, idx, n, p, tab - p)) >= 0) {
				char rest[256];
				snprintf(rest, sizeof rest, "%.*s", (int)(end - tab - 1), tab + 1);
				fn(&b[k], line, rest);
			}
			line++;                            /* the reading order counts every record */
		}
		p = *end ? end + 1 : end;
	}
}

static void got_position(struct book *k, int line, const char *rest)
{
	int chapter, page, percent = -1;
	float frac;

	k->recent = line;                          /* later lines: read more recently */
	if (sscanf(rest, "%d\t%d\t%f\t%d", &chapter, &page, &frac, &percent) < 4 || percent < 0)
		percent = 0;                           /* opened, progress not yet known */
	k->percent = percent;
}

static void got_finished(struct book *k, int line, const char *rest)
{
	k->finished = 1;
}

void lib_apply_progress(struct book *b, int n, const char *pos_text, const char *finished_text)
{
	static int idx[MAX_BOOKS];
	int i;

	if (n > MAX_BOOKS)
		n = MAX_BOOKS;
	for (i = 0; i < n; i++) {
		b[i].recent = b[i].percent = -1;
		b[i].finished = 0;
		idx[i] = i;
	}
	sort_base = b;
	qsort(idx, n, sizeof *idx, by_name_index);
	each_record(b, idx, n, pos_text, got_position);
	each_record(b, idx, n, finished_text, got_finished);
}

/* ---- the library index: Home at start without scanning the drive ------------ */

int lib_index_format(const struct book *b, int n, char *out, size_t size)
{
	size_t used = 0;
	int i, w;

	out[0] = 0;
	for (i = 0; i < n; i++) {
		w = snprintf(out + used, size - used, "%s\t%ld\t%s\t%s\n", b[i].name, b[i].mtime,
		             b[i].no_cover ? "" : b[i].title, b[i].author);   /* "": the next scan makes it */
		if (w < 0 || (size_t)w >= size - used)
			return -1;
		used += w;
	}
	return 0;
}

int lib_index_parse(const char *text, struct book *b, int max)
{
	const char *p = text, *end;
	int n = 0;

	while (p && *p && n < max) {
		const char *f[4];
		int k = 0, len[4];
		end = strchr(p, '\n');
		if (!end)
			end = p + strlen(p);
		f[0] = p;
		for (k = 0; k < 3; k++) {              /* name, time, title: each ends at a tab */
			const char *tab = memchr(f[k], '\t', end - f[k]);
			if (!tab)
				break;
			len[k] = tab - f[k];
			f[k + 1] = tab + 1;
		}
		if (k == 3 && len[0] > 0 && len[0] < (int)sizeof b->name) {
			struct book *x = &b[n];
			len[3] = end - f[3];
			memset(x, 0, sizeof *x);
			snprintf(x->name, sizeof x->name, "%.*s", len[0], f[0]);
			x->mtime = strtol(f[1], NULL, 10);
			snprintf(x->title, sizeof x->title, "%.*s", len[2], f[2]);
			snprintf(x->author, sizeof x->author, "%.*s", len[3], f[3]);
			if (!len[2]) {                     /* no cover yet: the file name, as a scan shows it */
				const char *base = strrchr(x->name, '/');
				x->no_cover = 1;
				snprintf(x->title, sizeof x->title, "%s", base ? base + 1 : x->name);
			}
			x->recent = x->percent = -1;
			n++;
		}
		p = *end ? end + 1 : end;
	}
	return n;
}

int lib_same_books(const struct book *a, int na, const struct book *b, int nb)
{
	int i;

	if (na != nb)
		return 0;
	for (i = 0; i < na; i++)
		if (a[i].mtime != b[i].mtime || a[i].no_cover != b[i].no_cover || strcmp(a[i].name, b[i].name) ||
		    strcmp(a[i].title, b[i].title) || strcmp(a[i].author, b[i].author))
			return 0;
	return 1;
}

int lib_known(const struct book *idx, int n, const char *name, long mtime, int hint)
{
	int i;

	if (hint >= 0 && hint < n && idx[hint].mtime == mtime && !strcmp(idx[hint].name, name))
		return hint;                           /* the drive is read in the same order every time */
	for (i = 0; i < n; i++)
		if (idx[i].mtime == mtime && !strcmp(idx[i].name, name))
			return i;
	return -1;
}

/* ---- files ---------------------------------------------------------------- */

int lib_protected(const char *rel)
{
	static const char *keep[] = { "lectio-flash", ".lectio" };   /* backup and restore images; state */
	int i;
	size_t n;

	if (!rel || !*rel)
		return 1;                              /* the drive itself */
	for (i = 0; i < (int)(sizeof keep / sizeof *keep); i++) {
		n = strlen(keep[i]);
		if (!strncasecmp(rel, keep[i], n) && (rel[n] == 0 || rel[n] == '/'))
			return 1;
	}
	return 0;
}

void lib_size_text(long long bytes, char *out, size_t n)
{
	if (bytes < 1024)
		snprintf(out, n, "%lld B", bytes);
	else if (bytes < 1024 * 1024)
		snprintf(out, n, "%lld KB", (bytes + 1023) / 1024);
	else if (bytes < 100LL * 1024 * 1024)
		snprintf(out, n, "%.1f MB", bytes / 1048576.0);
	else
		snprintf(out, n, "%lld MB", (bytes + 524288) / 1048576);
}

void lib_sort_title(struct book *b, int n)
{
	qsort(b, n, sizeof *b, by_title);
}
