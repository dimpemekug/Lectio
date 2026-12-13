/* The web server of the Wi-Fi transfer: see httpd.h. Pages are built from
 * tr(), so they follow the language of the Kindle. */
#define _GNU_SOURCE                            /* memmem, strcasestr */
#include <ctype.h>
#include <dirent.h>
#include <errno.h>
#include <fcntl.h>
#include <poll.h>
#include <stdarg.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <strings.h>
#include <time.h>
#include <unistd.h>
#include <netinet/in.h>
#include <sys/socket.h>
#include <sys/stat.h>
#include <sys/statvfs.h>
#include "httpd.h"
#include "clock.h"
#include "book.h"

#ifndef MSG_NOSIGNAL                           /* macOS: SO_NOSIGPIPE on the socket instead */
#define MSG_NOSIGNAL 0
#endif

/* ---- request head ------------------------------------------------------------------ */

static void copy_trim(char *out, size_t n, const char *p, size_t len)
{
	while (len && (*p == ' ' || *p == '\t'))
		p++, len--;
	while (len && (p[len - 1] == ' ' || p[len - 1] == '\t' || p[len - 1] == '\r'))
		len--;
	if (len >= n)
		len = n - 1;
	memcpy(out, p, len);
	out[len] = 0;
}

/* the value of parameter key in "type; key=value; ..." (quoted or not) */
static int header_param(const char *v, const char *key, char *out, size_t n)
{
	size_t kl = strlen(key);
	const char *p = v;

	while ((p = strchr(p, ';'))) {
		p++;
		while (*p == ' ' || *p == '\t')
			p++;
		if (strncasecmp(p, key, kl) || p[kl] != '=')
			continue;
		p += kl + 1;
		if (*p == '"') {
			size_t i = 0;
			for (p++; *p && *p != '"'; p++) {
				/* only \" is an escape: browsers send \ as it is (C:\fakepath\...) */
				if (*p == '\\' && p[1] == '"')
					p++;
				if (i + 1 < n)
					out[i++] = *p;
			}
			out[i] = 0;
		} else
			copy_trim(out, n, p, strcspn(p, ";"));
		return 1;
	}
	return 0;
}

/* the value of cookie key in p..end ("a=1; key=v"), cut to n - 1 bytes */
static void cookie_value(const char *p, const char *end, const char *key, char *out, size_t n)
{
	size_t k = strlen(key);

	while (p < end) {
		const char *semi = memchr(p, ';', end - p);
		const char *stop = semi ? semi : end;
		while (p < stop && *p == ' ')
			p++;
		if ((size_t)(stop - p) > k && !strncmp(p, key, k) && p[k] == '=') {
			copy_trim(out, n, p + k + 1, stop - p - k - 1);
			return;
		}
		p = stop + 1;
	}
}

int http_parse_head(const char *head, struct http_req *r)
{
	const char *line = head, *eol, *sp, *sp2, *q;
	size_t len;

	memset(r, 0, sizeof *r);
	r->length = -1;
	eol = strstr(line, "\r\n");
	if (!eol || !(sp = memchr(line, ' ', eol - line)) || !(sp2 = memchr(sp + 1, ' ', eol - sp - 1)))
		return -1;
	if ((size_t)(sp - line) >= sizeof r->method || strncmp(sp2 + 1, "HTTP/1.", 7))
		return -1;
	memcpy(r->method, line, sp - line);
	len = sp2 - (sp + 1);
	q = memchr(sp + 1, '?', len);
	if ((q ? (size_t)(q - sp - 1) : len) >= sizeof r->path || sp[1] != '/')
		return -1;
	memcpy(r->path, sp + 1, q ? (size_t)(q - sp - 1) : len);
	if (q)
		copy_trim(r->query, sizeof r->query, q + 1, sp2 - q - 1);

	for (line = eol + 2; (eol = strstr(line, "\r\n")) && eol != line; line = eol + 2) {
		const char *colon = memchr(line, ':', eol - line);
		char name[32], value[256];
		if (!colon)
			return -1;
		copy_trim(name, sizeof name, line, colon - line);
		copy_trim(value, sizeof value, colon + 1, eol - colon - 1);
		if (!strcasecmp(name, "Content-Length")) {
			char *end;
			r->length = strtoll(value, &end, 10);
			if (*end || r->length < 0)
				return -1;
		} else if (!strcasecmp(name, "Content-Type")) {
			if (!strncasecmp(value, "multipart/form-data", 19) &&
			    (!header_param(value, "boundary", r->boundary, sizeof r->boundary) || !*r->boundary))
				return -1;
		} else if (!strcasecmp(name, "Transfer-Encoding"))
			r->chunked = !!strcasestr(value, "chunked");
		else if (!strcasecmp(name, "Expect"))
			r->expect_continue = !strcasecmp(value, "100-continue");
		else if (!strcasecmp(name, "Cookie"))     /* "a=1; lectio=...; b=2", read from the line */
			cookie_value(colon + 1, eol, "lectio", r->cookie, sizeof r->cookie);
	}
	return 0;
}

static int hexval(int c)
{
	return c >= '0' && c <= '9' ? c - '0' : c >= 'a' && c <= 'f' ? c - 'a' + 10 :
	       c >= 'A' && c <= 'F' ? c - 'A' + 10 : -1;
}

void http_url_decode(char *s, int plus)
{
	char *o = s;

	for (; *s; s++)
		if (*s == '%' && hexval(s[1]) >= 0 && hexval(s[2]) >= 0) {
			*o++ = (char)(hexval(s[1]) * 16 + hexval(s[2]));
			s += 2;
		} else
			*o++ = plus && *s == '+' ? ' ' : *s;
	*o = 0;
}

void http_url_encode(const char *s, char *out, size_t n)
{
	static const char hex[] = "0123456789ABCDEF";
	size_t i = 0;

	for (; *s && i + 4 <= n; s++) {
		unsigned char c = (unsigned char)*s;
		if (isalnum(c) || c == '-' || c == '.' || c == '_' || c == '~')
			out[i++] = (char)c;
		else {
			out[i++] = '%';
			out[i++] = hex[c >> 4];
			out[i++] = hex[c & 15];
		}
	}
	out[i] = 0;
}

int http_form_value(const char *text, const char *key, char *out, size_t n)
{
	size_t kl = strlen(key);
	const char *p = text;

	while (p && *p) {
		size_t len = strcspn(p, "&");
		if (len > kl && !strncmp(p, key, kl) && p[kl] == '=') {
			size_t vl = len - kl - 1;
			if (vl >= n)
				vl = n - 1;
			memcpy(out, p + kl + 1, vl);
			out[vl] = 0;
			http_url_decode(out, 1);
			return 1;
		}
		if (len == kl && !strncmp(p, key, kl)) {
			*out = 0;
			return 1;
		}
		p = p[len] ? p + len + 1 : NULL;
	}
	return 0;
}

void http_disposition(const char *value, char *name, size_t nn, char *filename, size_t fn)
{
	char ext[512];

	if (!header_param(value, "name", name, nn))
		*name = 0;
	if (!header_param(value, "filename", filename, fn))
		*filename = 0;
	/* RFC 5987: filename*=UTF-8''percent-encoded */
	if (header_param(value, "filename*", ext, sizeof ext) && !strncasecmp(ext, "UTF-8''", 7)) {
		http_url_decode(ext + 7, 0);
		snprintf(filename, fn, "%s", ext + 7);
	}
}

/* ---- file names ---------------------------------------------------------------------- */

void http_safe_name(const char *in, char *out, size_t n)
{
	char t[1024];
	const char *p = in, *s;
	size_t len = 0, start = 0, end, tail = 0, keep;

	if (!n)
		return;
	for (s = in; *s; s++)
		if (*s == '/' || *s == '\\')
			p = s + 1;                         /* old browsers send the whole path */
	for (; *p && len < sizeof t - 1; p++) {
		unsigned char c = (unsigned char)*p;
		if (c >= 0x20 && c != 0x7f)
			t[len++] = strchr("\\/:*?\"<>|", c) ? '_' : (char)c;
	}
	while (start < len && (t[start] == '.' || t[start] == ' '))
		start++;                               /* never hidden, never ".." */
	for (end = len; end > start && (t[end - 1] == '.' || t[end - 1] == ' '); end--)
		;                                      /* FAT drops these */
	len = end - start;
	memmove(t, t + start, len);
	t[len] = 0;
	if (len > n - 1) {                         /* too long: cut the stem, keep the extension */
		const char *dot = strrchr(t, '.');
		if (dot && strlen(dot) < 16 && strlen(dot) < n - 1)
			tail = strlen(dot);
		keep = n - 1 - tail;
		while (keep > 0 && ((unsigned char)t[keep] & 0xc0) == 0x80)
			keep--;                            /* not inside a UTF-8 character */
		memmove(t + keep, t + len - tail, tail);
		len = keep + tail;
		t[len] = 0;
	}
	memcpy(out, t, len + 1);
}

int http_unique_name(const char *name, int (*taken)(const char *name, void *ctx), void *ctx,
                     char *out, size_t n)
{
	const char *dot = strrchr(name, '.');
	size_t stem = dot && dot != name ? (size_t)(dot - name) : strlen(name);
	int i;

	if (snprintf(out, n, "%s", name) >= (int)n)
		return -1;
	for (i = 2; taken(out, ctx); i++) {
		char num[16];
		size_t room, s = stem;
		if (i > 999)
			return -1;
		snprintf(num, sizeof num, " (%d)", i);
		room = strlen(name) + strlen(num) + 1;
		if (room > n) {                        /* shorten the stem to make room */
			if (strlen(name) - stem + strlen(num) + 1 >= n)
				return -1;
			s = n - 1 - (strlen(name) - stem) - strlen(num);
			while (s > 0 && ((unsigned char)name[s] & 0xc0) == 0x80)
				s--;
		}
		snprintf(out, n, "%.*s%s%s", (int)s, name, num, name + stem);
	}
	return 0;
}

/* ---- multipart/form-data ---------------------------------------------------------------- */

enum { MP_PRE, MP_AFTER, MP_HEAD, MP_DATA, MP_END, MP_ERR };

int mp_init(struct mp *m, const char *boundary, const struct mp_hooks *h)
{
	size_t bl = strlen(boundary);

	if (!bl || bl > 70)
		return -1;
	memcpy(m->delim, "\r\n--", 4);
	memcpy(m->delim + 4, boundary, bl);
	m->dlen = bl + 4;
	memcpy(m->buf, "\r\n", 2);                 /* the body starts with the boundary itself */
	m->len = 2;
	m->state = MP_PRE;
	m->h = *h;
	return 0;
}

static void mp_drop(struct mp *m, size_t k)
{
	memmove(m->buf, m->buf + k, m->len - k);
	m->len -= k;
}

/* the part's headers: buf holds CRLF, the headers, CRLF CRLF at end */
static int mp_part(struct mp *m, const char *end)
{
	char head[MP_HEAD_MAX + 1], name[128], file[1024];
	const char *p, *eol;
	size_t len = end > m->buf + 2 ? (size_t)(end - (m->buf + 2)) : 0;   /* 0: a part without headers */

	memcpy(head, m->buf + 2, len);
	head[len] = 0;
	*name = *file = 0;
	for (p = head; *p; p = *eol ? eol + 2 : eol) {
		if (!(eol = strstr(p, "\r\n")))
			eol = p + strlen(p);
		if (!strncasecmp(p, "Content-Disposition:", 20)) {
			char v[2048];
			copy_trim(v, sizeof v, p + 20, eol - p - 20);
			http_disposition(v, name, sizeof name, file, sizeof file);
		}
		if (!*eol)
			break;
	}
	return m->h.begin ? m->h.begin(m->h.ctx, name, file) : 0;
}

static int mp_run(struct mp *m)
{
	char *q;

	for (;;)
		switch (m->state) {
		case MP_PRE:                           /* anything before the first boundary */
			if (!(q = memmem(m->buf, m->len, m->delim, m->dlen))) {
				if (m->len >= m->dlen)
					mp_drop(m, m->len - (m->dlen - 1));
				return 0;
			}
			mp_drop(m, q - m->buf + m->dlen);
			m->state = MP_AFTER;
			break;
		case MP_AFTER:                         /* "--" ends it all; else CRLF and a part */
			if (m->len >= 1 && (m->buf[0] == ' ' || m->buf[0] == '\t')) {
				mp_drop(m, 1);                 /* transport padding */
				break;
			}
			if (m->len < 2)
				return 0;
			if (m->buf[0] == '-' && m->buf[1] == '-') {
				m->state = MP_END;
				m->len = 0;
				return 1;
			}
			if (m->buf[0] != '\r' || m->buf[1] != '\n')
				return m->state = MP_ERR, -1;
			m->state = MP_HEAD;
			break;
		case MP_HEAD:                          /* CRLF, headers, CRLF CRLF */
			if (!(q = memmem(m->buf, m->len, "\r\n\r\n", 4))) {
				if (m->len > MP_HEAD_MAX)
					return m->state = MP_ERR, -1;
				return 0;
			}
			if (q - m->buf > MP_HEAD_MAX || mp_part(m, q) < 0)
				return m->state = MP_ERR, -1;
			mp_drop(m, q - m->buf + 4);
			m->state = MP_DATA;
			break;
		case MP_DATA:
			if ((q = memmem(m->buf, m->len, m->delim, m->dlen))) {
				if ((q > m->buf && m->h.data && m->h.data(m->h.ctx, m->buf, q - m->buf) < 0) ||
				    (m->h.end && m->h.end(m->h.ctx) < 0))
					return m->state = MP_ERR, -1;
				mp_drop(m, q - m->buf + m->dlen);
				m->state = MP_AFTER;
				break;
			}
			if (m->len >= m->dlen) {           /* all but what may start a boundary */
				size_t k = m->len - (m->dlen - 1);
				if (m->h.data && m->h.data(m->h.ctx, m->buf, k) < 0)
					return m->state = MP_ERR, -1;
				mp_drop(m, k);
			}
			return 0;
		case MP_END:
			m->len = 0;
			return 1;
		default:
			return -1;
		}
}

int mp_feed(struct mp *m, const char *p, size_t n)
{
	int r = 0;

	if (m->state == MP_END)
		return 1;
	if (m->state == MP_ERR)
		return -1;
	while (n > 0) {
		size_t k = sizeof m->buf - m->len;
		if (k > n)
			k = n;
		memcpy(m->buf + m->len, p, k);
		m->len += k;
		p += k;
		n -= k;
		if ((r = mp_run(m)) != 0)
			return r;
		if (m->len == sizeof m->buf)           /* no progress: headers far too long */
			return m->state = MP_ERR, -1;
	}
	return 0;
}

/* ---- socket i/o ------------------------------------------------------------------------- */

static int wait_fd(int fd, int events, int ms)
{
	struct pollfd p = { fd, (short)events, 0 };
	int r;

	while ((r = poll(&p, 1, ms)) < 0 && errno == EINTR)
		;
	return r > 0 ? 0 : -1;
}

/* up to n bytes; 0 at the end, -1 on error or after io_ms without data */
static long rd(int fd, char *p, size_t n, int ms)
{
	long r;

	if (wait_fd(fd, POLLIN, ms))
		return -1;
	while ((r = recv(fd, p, n, 0)) < 0 && errno == EINTR)
		;
	return r;
}

static int send_all(int fd, const char *p, size_t n, int ms)
{
	while (n > 0) {
		long r;
		if (wait_fd(fd, POLLOUT, ms))
			return -1;
		r = send(fd, p, n, MSG_NOSIGNAL);
		if (r < 0 && errno == EINTR)
			continue;
		if (r <= 0)
			return -1;
		p += r;
		n -= r;
	}
	return 0;
}

struct out {
	int fd, ms, err;
	size_t n;
	char buf[8192];
};

static void out_flush(struct out *o)
{
	if (!o->err && o->n && send_all(o->fd, o->buf, o->n, o->ms))
		o->err = 1;
	o->n = 0;
}

static void out_raw(struct out *o, const char *p, size_t n)
{
	while (n > 0) {
		size_t k = sizeof o->buf - o->n;
		if (k > n)
			k = n;
		memcpy(o->buf + o->n, p, k);
		o->n += k;
		p += k;
		n -= k;
		if (o->n == sizeof o->buf)
			out_flush(o);
	}
}

static void out_s(struct out *o, const char *s) { out_raw(o, s, strlen(s)); }

static void out_f(struct out *o, const char *fmt, ...)
{
	char line[1024];
	va_list ap;
	int n;

	va_start(ap, fmt);
	n = vsnprintf(line, sizeof line, fmt, ap);
	va_end(ap);
	if (n > 0)
		out_raw(o, line, (size_t)n < sizeof line ? (size_t)n : sizeof line - 1);
}

static void out_html(struct out *o, const char *s)    /* text and attribute values */
{
	for (; *s; s++)
		switch (*s) {
		case '&': out_s(o, "&amp;"); break;
		case '<': out_s(o, "&lt;"); break;
		case '>': out_s(o, "&gt;"); break;
		case '"': out_s(o, "&quot;"); break;
		case '\'': out_s(o, "&#39;"); break;
		default: out_raw(o, s, 1);
		}
}

static void out_js(struct out *o, const char *s)      /* inside a "..." string in a script */
{
	for (; *s; s++)
		if (*s == '"' || *s == '\\' || *s == '<' || *s == '>' || *s == '&' || (unsigned char)*s < 0x20)
			out_f(o, "\\u%04x", (unsigned char)*s);
		else
			out_raw(o, s, 1);
}

static void reply_head(struct out *o, const char *status, const char *type)
{
	out_f(o, "HTTP/1.1 %s\r\nContent-Type: %s\r\nCache-Control: no-store\r\n"
	         "X-Content-Type-Options: nosniff\r\nConnection: close\r\n\r\n", status, type);
}

static void reply_redirect(struct out *o, const char *to)
{
	out_f(o, "HTTP/1.1 303 See Other\r\nLocation: %s\r\nContent-Length: 0\r\nConnection: close\r\n\r\n", to);
}

static void reply_error(struct out *o, const char *status, const char *text)
{
	reply_head(o, status, "text/plain; charset=utf-8");
	out_s(o, text);
	out_s(o, "\n");
}

/* ---- the books folder ---------------------------------------------------------------------- */

static long long free_bytes(struct httpd *h)
{
	struct statvfs v;

	if (h->hooks.free_bytes)
		return h->hooks.free_bytes(h->dir);
	if (statvfs(h->dir, &v))
		return -1;
	return (long long)v.f_bavail * v.f_frsize;
}

static int is_taken(const char *name, void *ctx)
{
	char path[600];
	struct stat st;

	snprintf(path, sizeof path, "%s/%s", (const char *)ctx, name);
	return !lstat(path, &st);
}

/* name is one existing book file directly in the folder; path filled */
static int book_path(struct httpd *h, const char *name, char *path, size_t n)
{
	char safe[256];
	struct stat st;

	http_safe_name(name, safe, sizeof safe);
	if (!*name || strcmp(safe, name) || !lib_is_book_file(name))
		return -1;
	snprintf(path, n, "%s/%s", h->dir, name);
	return !stat(path, &st) && S_ISREG(st.st_mode) ? 0 : -1;
}

struct entry { char *name; long long size; };

static int by_name(const void *a, const void *b)
{
	return strcasecmp(((const struct entry *)a)->name, ((const struct entry *)b)->name);
}

static int list_books(const char *dir, struct entry **out)
{
	DIR *d = opendir(dir);
	struct dirent *e;
	struct entry *list = NULL;
	int n = 0, cap = 0;

	if (!d)
		return *out = NULL, 0;
	while ((e = readdir(d)) && n < 2000) {
		char path[600];
		struct stat st;
		if (!lib_is_book_file(e->d_name))
			continue;
		snprintf(path, sizeof path, "%s/%s", dir, e->d_name);
		if (stat(path, &st) || !S_ISREG(st.st_mode))
			continue;
		if (n == cap) {
			struct entry *l = realloc(list, sizeof *list * (cap = cap ? cap * 2 : 64));
			if (!l)
				break;
			list = l;
		}
		if (!(list[n].name = strdup(e->d_name)))
			break;
		list[n++].size = st.st_size;
	}
	closedir(d);
	qsort(list, n, sizeof *list, by_name);
	return *out = list, n;
}

/* ---- the page ------------------------------------------------------------------------------ */

static const char style[] =
	"*{box-sizing:border-box}"
	"body{font:17px/1.45 -apple-system,system-ui,'Segoe UI',Roboto,sans-serif;margin:0 auto;"
	"max-width:40em;padding:1.2em;color:#111;background:#fff}"
	"h1{font-size:1.6em;margin:.2em 0}h2{font-size:1.1em;margin:1.6em 0 .4em}"
	".sub{color:#555;margin:0 0 1em}"
	".box{background:#eee;border-radius:16px;padding:1em}"
	".msg{border:2px solid #111;border-radius:12px;padding:.6em .9em;margin:1em 0;font-weight:600}"
	"button{font:inherit;font-weight:600;border-radius:999px;padding:.5em 1.3em;cursor:pointer}"
	".go{background:#111;color:#fff;border:2px solid #111}.go:disabled{opacity:.4}"
	".del{background:#fff;color:#111;border:2px solid #111;padding:.2em .9em;font-size:.85em}"
	"#f{display:block;width:100%;margin:.5em 0 .8em}"
	/* with the script, a large area in place of the browser's small button */
	".js #f{position:absolute;width:1px;height:1px;margin:0;opacity:0}"
	".pick{display:none}.js .pick{display:block;text-align:center;border:3px dashed #111;border-radius:14px;"
	"padding:1.1em .8em;margin:.6em 0;background:#fff;cursor:pointer;font-weight:700;font-size:1.2em}"
	".pick svg{display:block;margin:0 auto .3em}.pick small{display:block;font-weight:400;font-size:.75em;color:#555}"
	".pick:hover,.pick.over{background:#f4f4f4}.pick.over{border-style:solid}"
	"#f:focus+.pick{outline:3px solid #111;outline-offset:3px}"
	"#names{margin:0 0 .9em;color:#333;word-break:break-word}#names:empty{display:none}"
	"#go{width:100%;padding:.75em 1.3em;font-size:1.1em}"
	"ul{list-style:none;padding:0;margin:0}"
	"li{display:flex;align-items:center;gap:.8em;padding:.55em 0;border-bottom:1px solid #ddd}"
	"li a{flex:1;color:#111;word-break:break-word}li .size{color:#666;white-space:nowrap;font-size:.9em}"
	"form.inline{margin:0}#st{display:block;text-align:center;margin-top:.5em;color:#333}"
	".foot{color:#666;font-size:.9em;margin-top:1.5em}";

static void page_message(struct out *o, const char *query)
{
	char v[64], text[200];

	if (http_form_value(query, "added", v, sizeof v) && atoi(v) > 0) {
		int n = atoi(v);
		snprintf(text, sizeof text, n == 1 ? tr("1 book received") : tr("%d books received"), n);
		out_s(o, "<p class=msg>");
		out_html(o, text);
		out_s(o, "</p>");
	}
	if (http_form_value(query, "skipped", v, sizeof v) && atoi(v) > 0) {
		int n = atoi(v);
		snprintf(text, sizeof text, n == 1 ? tr("1 file skipped: Lectio reads EPUB, PDF, MOBI, FB2 and TXT") :
		         tr("%d files skipped: Lectio reads EPUB, PDF, MOBI, FB2 and TXT"), n);
		out_s(o, "<p class=msg>");
		out_html(o, text);
		out_s(o, "</p>");
	}
	if (http_form_value(query, "deleted", v, sizeof v)) {
		out_s(o, "<p class=msg>");
		out_html(o, tr("Book deleted"));
		out_s(o, "</p>");
	}
	if (http_form_value(query, "error", v, sizeof v)) {
		const char *e = !strcmp(v, "space") ? "Not enough space on the Kindle" :
		                !strcmp(v, "missing") ? "That book is not on the Kindle any more" :
		                "The books could not be saved";
		out_s(o, "<p class=msg>");
		out_html(o, tr(e));
		out_s(o, "</p>");
	}
}

static void page(struct httpd *h, struct out *o, const char *query)
{
	struct entry *list;
	int n = list_books(h->dir, &list), i;
	long long room = free_bytes(h);
	char size[32], enc[800];

	reply_head(o, "200 OK", "text/html; charset=utf-8");
	out_s(o, "<!doctype html><html><head><meta charset=utf-8>"
	         "<meta name=viewport content='width=device-width,initial-scale=1'><title>Lectio</title><style>");
	out_s(o, style);
	out_s(o, "</style></head><body><h1>Lectio</h1><p class=sub>");
	out_html(o, tr("Send books to the Kindle over Wi-Fi"));
	out_s(o, "</p>");
	page_message(o, query);

	out_s(o, "<form id=up class=box method=post action=/upload enctype=multipart/form-data><label for=f><b>");
	out_html(o, tr("Choose books (EPUB, PDF, MOBI, FB2, TXT)"));
	out_s(o, "</b></label><input id=f type=file name=book multiple "
	         "accept='.epub,.pdf,.mobi,.fb2,.txt,application/epub+zip,application/pdf,text/plain'>"
	         "<label class=pick id=pick for=f><svg width=34 height=34 viewBox='0 0 24 24' fill=none stroke=#111 "
	         "stroke-width=2 stroke-linecap=round stroke-linejoin=round aria-hidden=true>"
	         "<path d='M12 16V4M7 9l5-5 5 5M4 15v4a1 1 0 0 0 1 1h14a1 1 0 0 0 1-1v-4'/></svg>");
	out_html(o, tr("Choose files"));
	out_s(o, "<small>");
	out_html(o, tr("or drop them here"));
	out_s(o, "</small></label><div id=names></div><button class=go id=go type=submit>");
	out_html(o, tr("Send to the Kindle"));
	out_s(o, "</button><span id=st></span></form>");

	out_s(o, "<h2>");
	out_html(o, tr("In the books folder"));
	out_f(o, " (%d)</h2><ul>", n);
	for (i = 0; i < n; i++) {
		http_url_encode(list[i].name, enc, sizeof enc);
		lib_size_text(list[i].size, size, sizeof size);
		out_f(o, "<li><a href='/b/%s' download>", enc);
		out_html(o, list[i].name);
		out_f(o, "</a><span class=size>%s</span><form class=inline method=post action=/delete "
		         "onsubmit='return confirm(this.dataset.q)' data-q=\"", size);
		out_html(o, tr("Delete this book from the Kindle?"));
		out_s(o, "\"><input type=hidden name=name value=\"");
		out_html(o, list[i].name);
		out_s(o, "\"><button class=del>");
		out_html(o, tr("Delete"));
		out_s(o, "</button></form></li>");
		free(list[i].name);
	}
	free(list);
	if (!n) {
		out_s(o, "<li>");
		out_html(o, tr("No books yet"));
		out_s(o, "</li>");
	}
	out_s(o, "</ul><p class=foot>");
	if (room >= 0) {
		char line[96];
		lib_size_text(room, size, sizeof size);
		snprintf(line, sizeof line, tr("Free space: %s"), size);
		out_html(o, line);
		out_s(o, " &middot; ");
	}
	out_html(o, tr("Press Back on the Kindle to switch Wi-Fi off."));
	out_s(o, "</p><script>"
	         /* the Kindle has no clock of its own: this device's time and time zone (clock.h) */
	         "(function(){try{var d=new Date(),y=d.getFullYear(),z='',x=new XMLHttpRequest();"
	         "try{z=Intl.DateTimeFormat().resolvedOptions().timeZone||''}catch(e){}"
	         "x.open('POST','/time');x.setRequestHeader('Content-Type','application/x-www-form-urlencoded');"
	         "x.send('t='+Math.floor(d.getTime()/1000)+'&jan='+new Date(y,0,1).getTimezoneOffset()+"
	         "'&jul='+new Date(y,6,1).getTimezoneOffset()+'&now='+d.getTimezoneOffset()+'&tz='+encodeURIComponent(z))"
	         "}catch(e){}})();"
	         "(function(){var f=document.getElementById('up'),b=document.getElementById('go'),"
	         "s=document.getElementById('st'),i=document.getElementById('f'),k=document.getElementById('pick'),"
	         "m=document.getElementById('names');if(!window.FormData||!window.XMLHttpRequest)return;"
	         "f.className+=' js';"
	         /* what was chosen, under the area; Send only with something to send */
	         "function show(){var n=i.files.length,a=[],j;for(j=0;j<n;j++)a.push(i.files[j].name);"
	         "m.textContent=n?(n>1?\"");
	out_js(o, tr("%d files chosen"));
	out_s(o, "\".replace('%d',n)+': ':'')+a.join(', '):\"");
	out_js(o, tr("No file chosen"));
	out_s(o, "\";b.disabled=!n}i.onchange=show;show();"
	         /* files dragged from the computer onto the area */
	         "k.ondragover=function(e){e.preventDefault();k.className='pick over'};"
	         "k.ondragleave=function(){k.className='pick'};"
	         "k.ondrop=function(e){e.preventDefault();k.className='pick';"
	         "if(e.dataTransfer&&e.dataTransfer.files.length){try{i.files=e.dataTransfer.files}catch(x){}show()}};"
	         "f.onsubmit=function(e){e.preventDefault();if(!i.files.length)return;"
	         "var x=new XMLHttpRequest();x.open('POST','/upload');"
	         "x.upload.onprogress=function(p){if(p.lengthComputable)s.textContent=\"");
	out_js(o, tr("Sending"));
	out_s(o, " \"+Math.round(p.loaded*100/p.total)+'%'};x.onload=function(){location.href=x.responseURL||'/'};"
	         "x.onerror=function(){s.textContent=\"");
	out_js(o, tr("The connection was lost"));
	out_s(o, "\";b.disabled=false};b.disabled=true;s.textContent=\"");
	out_js(o, tr("Sending"));
	out_s(o, "\";x.send(new FormData(f))}})()</script></body></html>\n");
}

/* The page before the PIN: the PIN field, and why the last try failed. */
static void login_page(struct httpd *h, struct out *o, const char *query)
{
	char v[16], text[200];

	reply_head(o, "200 OK", "text/html; charset=utf-8");
	out_s(o, "<!doctype html><html><head><meta charset=utf-8>"
	         "<meta name=viewport content='width=device-width,initial-scale=1'><title>Lectio</title><style>");
	out_s(o, style);
	out_s(o, "#pin{font:inherit;font-size:2em;letter-spacing:.3em;width:7em;padding:.2em .4em;"
	         "border:2px solid #111;border-radius:12px;margin:.3em .6em .3em 0;text-align:center}"
	         "</style></head><body><h1>Lectio</h1><p class=sub>");
	out_html(o, tr("Send books to the Kindle over Wi-Fi"));
	out_s(o, "</p>");
	if (h->locked || (http_form_value(query, "try", v, sizeof v) && !strcmp(v, "locked"))) {
		out_s(o, "<p class=msg>");
		out_html(o, tr("Too many wrong PINs. Press OK on the Kindle for a new PIN."));
		out_s(o, "</p>");
	} else if (http_form_value(query, "try", v, sizeof v) && !strcmp(v, "wrong")) {
		int left = HTTPD_PIN_TRIES - h->wrong;
		snprintf(text, sizeof text, left == 1 ? tr("Wrong PIN: 1 try left") : tr("Wrong PIN: %d tries left"), left);
		out_s(o, "<p class=msg>");
		out_html(o, text);
		out_s(o, "</p>");
	}
	out_s(o, "<form class=box method=post action=/login><label for=pin><b>");
	out_html(o, tr("Type the PIN shown on the Kindle"));
	out_f(o, "</b></label><br><input id=pin name=pin inputmode=numeric pattern='[0-9]*' maxlength=%d "
	         "autocomplete=off autofocus required><button class=go type=submit>", HTTPD_PIN_LEN);
	out_html(o, tr("Open"));
	out_s(o, "</button></form><p class=foot>");
	out_html(o, tr("The PIN changes each time the Wi-Fi transfer starts."));
	out_s(o, "</p></body></html>\n");
}

/* ---- requests ------------------------------------------------------------------------------- */

struct upload {
	struct httpd *h;
	int fd, added, skipped, failed, nospace;
	long long bytes;
	char name[256], tmp[600];
};

static int up_begin(void *ctx, const char *field, const char *filename)
{
	struct upload *u = ctx;

	(void)field;
	u->fd = -1;
	if (!*filename)
		return 0;                              /* a form field, or no file chosen */
	http_safe_name(filename, u->name, sizeof u->name);
	if (!lib_is_book_file(u->name)) {
		u->skipped++;
		return 0;
	}
	snprintf(u->tmp, sizeof u->tmp, "%s/.lectio-upload.part", u->h->dir);
	if ((u->fd = open(u->tmp, O_WRONLY | O_CREAT | O_TRUNC, 0644)) < 0) {
		u->failed++;
		return 0;
	}
	u->bytes = 0;
	if (u->h->hooks.receiving)
		u->h->hooks.receiving(u->name);
	return 0;
}

static void up_abort(struct upload *u)
{
	if (u->fd >= 0) {
		close(u->fd);
		unlink(u->tmp);
		u->fd = -1;
	}
}

static int up_data(void *ctx, const char *p, size_t n)
{
	struct upload *u = ctx;

	while (u->fd >= 0 && n > 0) {
		long w = write(u->fd, p, n);
		if (w < 0 && errno == EINTR)
			continue;
		if (w <= 0) {
			if (errno == ENOSPC)
				u->nospace = 1;
			else
				u->failed++;
			up_abort(u);
			break;
		}
		p += w;
		n -= w;
		u->bytes += w;
	}
	return 0;
}

static int up_end(void *ctx)
{
	struct upload *u = ctx;
	char final[256], path[600];
	int fd = u->fd;

	if (fd < 0)
		return 0;
	u->fd = -1;
	if (close(fd) || u->bytes == 0 ||
	    http_unique_name(u->name, is_taken, u->h->dir, final, sizeof final)) {
		if (u->bytes == 0)
			u->skipped++;
		else
			u->failed++;
		unlink(u->tmp);
		return 0;
	}
	snprintf(path, sizeof path, "%s/%s", u->h->dir, final);
	if (rename(u->tmp, path)) {
		u->failed++;
		unlink(u->tmp);
		return 0;
	}
	u->added++;
	if (u->h->hooks.received)
		u->h->hooks.received(final, u->bytes);
	return 0;
}

/* read and drop the rest of a body, so the browser sees the answer */
static void drain(int fd, long long left, int ms)
{
	char buf[16384];
	long r;

	while (left > 0 && (r = rd(fd, buf, left < (long long)sizeof buf ? (size_t)left : sizeof buf, ms)) > 0)
		left -= r;
}

static void do_upload(struct httpd *h, int fd, struct out *o, const struct http_req *r,
                      const char *early, size_t nearly)
{
	static struct mp m;                        /* 64 KB: not on the stack */
	struct upload u = { h, -1, 0, 0, 0, 0, 0, "", "" };
	struct mp_hooks hooks = { &u, up_begin, up_data, up_end };
	long long left = r->length - (long long)nearly, room = free_bytes(h);
	char buf[16384], to[96];
	int st = 0;
	long n;

	if (!*r->boundary || r->length < 0 || mp_init(&m, r->boundary, &hooks)) {
		drain(fd, left, h->io_ms);
		reply_error(o, "400 Bad Request", "multipart/form-data with a length, please");
		return;
	}
	if (room >= 0 && r->length > room - HTTPD_SPARE) {
		drain(fd, left, h->io_ms);
		reply_redirect(o, "/?error=space");
		return;
	}
	if (nearly)
		st = mp_feed(&m, early, nearly);
	while (st == 0 && left > 0) {
		if ((n = rd(fd, buf, left < (long long)sizeof buf ? (size_t)left : sizeof buf, h->io_ms)) <= 0)
			break;                             /* the browser went away: nothing half-saved */
		left -= n;
		st = mp_feed(&m, buf, n);
	}
	up_abort(&u);                              /* a file not finished */
	if (st == 1 && left > 0)
		drain(fd, left, h->io_ms);
	if (left > 0 && st != 1)
		return;                                /* no one to answer */
	if (u.nospace || (u.failed && !u.added))
		snprintf(to, sizeof to, "/?error=%s&added=%d", u.nospace ? "space" : "failed", u.added);
	else
		snprintf(to, sizeof to, "/?added=%d&skipped=%d", u.added, u.skipped);
	reply_redirect(o, to);
}

/* a small form body into body (n bytes); -1 after answering 400 */
static int read_form(struct httpd *h, int fd, struct out *o, const struct http_req *r,
                     const char *early, size_t nearly, char *body, size_t n)
{
	size_t len = nearly;
	long k;

	if (r->length < 0 || r->length >= (long long)n) {
		reply_error(o, "400 Bad Request", "bad form");
		return -1;
	}
	memcpy(body, early, nearly);
	while ((long long)len < r->length && (k = rd(fd, body + len, r->length - len, h->io_ms)) > 0)
		len += k;
	body[len] = 0;
	return 0;
}

/* the same, without telling how many first characters were right */
static int same(const char *a, const char *b, size_t n)
{
	unsigned char d = 0;
	size_t i;

	for (i = 0; i < n; i++)
		d |= (unsigned char)a[i] ^ (unsigned char)b[i];
	return d == 0;
}

static int signed_in(const struct httpd *h, const struct http_req *r)
{
	return h->token[0] && strlen(r->cookie) == strlen(h->token) && same(r->cookie, h->token, strlen(h->token));
}

static void do_login(struct httpd *h, int fd, struct out *o, const struct http_req *r,
                     const char *early, size_t nearly)
{
	char body[256], pin[32];

	if (read_form(h, fd, o, r, early, nearly, body, sizeof body))
		return;
	if (h->locked) {
		reply_redirect(o, "/?try=locked");
		return;
	}
	if (http_form_value(body, "pin", pin, sizeof pin) && strlen(pin) == HTTPD_PIN_LEN &&
	    same(pin, h->pin, HTTPD_PIN_LEN)) {
		out_f(o, "HTTP/1.1 303 See Other\r\nLocation: /\r\n"
		         "Set-Cookie: lectio=%s; Path=/; HttpOnly; SameSite=Strict\r\n"
		         "Content-Length: 0\r\nConnection: close\r\n\r\n", h->token);
		if (h->hooks.pin)
			h->hooks.pin(HTTPD_PIN_OK, h->wrong);
		return;
	}
	if (++h->wrong >= HTTPD_PIN_TRIES)
		h->locked = 1;
	if (h->hooks.pin)
		h->hooks.pin(h->locked ? HTTPD_PIN_LOCKED : HTTPD_PIN_WRONG, h->wrong);
	reply_redirect(o, h->locked ? "/?try=locked" : "/?try=wrong");
}

static void do_delete(struct httpd *h, int fd, struct out *o, const struct http_req *r,
                      const char *early, size_t nearly)
{
	char body[2048], name[512], path[600];

	if (read_form(h, fd, o, r, early, nearly, body, sizeof body))
		return;
	if (!http_form_value(body, "name", name, sizeof name) || book_path(h, name, path, sizeof path)) {
		reply_redirect(o, "/?error=missing");
		return;
	}
	if (h->hooks.deleting)                      /* before: Lectio's cover name needs the file */
		h->hooks.deleting(name);
	if (unlink(path)) {
		reply_redirect(o, "/?error=failed");
		return;
	}
	reply_redirect(o, "/?deleted=1");
}

/* The page's script sends the time and time zone of the device that opened
 * it (t: seconds; jan, jul, now: getTimezoneOffset(); tz: the zone's name). */
static void do_time(struct httpd *h, int fd, struct out *o, const struct http_req *r,
                    const char *early, size_t nearly)
{
	char body[512], v[64], zone[64] = "", tz[64];
	long long t = 0;
	int jan = 0, jul = 0, now = 0, ok;

	if (read_form(h, fd, o, r, early, nearly, body, sizeof body))
		return;
	ok = http_form_value(body, "t", v, sizeof v) && sscanf(v, "%lld", &t) == 1 && clock_valid(t);
	ok = ok && http_form_value(body, "jan", v, sizeof v) && sscanf(v, "%d", &jan) == 1;
	ok = ok && http_form_value(body, "jul", v, sizeof v) && sscanf(v, "%d", &jul) == 1;
	ok = ok && http_form_value(body, "now", v, sizeof v) && sscanf(v, "%d", &now) == 1;
	http_form_value(body, "tz", zone, sizeof zone);
	if (!ok || tz_posix(zone, jan, jul, now, tz, sizeof tz)) {
		reply_error(o, "400 Bad Request", "bad time");
		return;
	}
	if (h->hooks.clock)
		h->hooks.clock(t, tz);
	out_s(o, "HTTP/1.1 204 No Content\r\nConnection: close\r\n\r\n");
}

static void do_download(struct httpd *h, struct out *o, const char *enc)
{
	char name[512], path[600], buf[16384], quoted[800];
	struct stat st;
	int fd;
	long n;

	snprintf(name, sizeof name, "%s", enc);
	http_url_decode(name, 0);
	if (book_path(h, name, path, sizeof path) || (fd = open(path, O_RDONLY)) < 0 || fstat(fd, &st)) {
		reply_error(o, "404 Not Found", "no such book");
		return;
	}
	http_url_encode(name, quoted, sizeof quoted);
	out_f(o, "HTTP/1.1 200 OK\r\nContent-Type: application/octet-stream\r\nContent-Length: %lld\r\n"
	         "Content-Disposition: attachment; filename*=UTF-8''%s\r\nConnection: close\r\n\r\n",
	      (long long)st.st_size, quoted);
	while (!o->err && (n = read(fd, buf, sizeof buf)) > 0)
		out_raw(o, buf, n);
	close(fd);
}

void httpd_serve(struct httpd *h, int fd)
{
	char head[8193];
	size_t len = 0;
	char *end = NULL;
	struct http_req r;
	struct out *o = malloc(sizeof *o);
	long n;
	int in, login;

	if (!o)
		return;
	o->fd = fd;
	o->ms = h->io_ms;
	o->err = 0;
	o->n = 0;
	while (!end && len < sizeof head - 1) {
		if ((n = rd(fd, head + len, sizeof head - 1 - len, h->io_ms)) <= 0)
			break;
		len += n;
		head[len] = 0;
		end = strstr(head, "\r\n\r\n");
	}
	if (!end) {
		if (len == sizeof head - 1)
			reply_error(o, "431 Request Header Fields Too Large", "headers too large");
		goto done;
	}
	end += 4;
	if (http_parse_head(head, &r)) {
		reply_error(o, "400 Bad Request", "bad request");
		goto done;
	}
	h->served++;
	if (r.chunked) {
		reply_error(o, "411 Length Required", "send a Content-Length");
		goto done;
	}
	in = signed_in(h, &r);
	login = !strcmp(r.method, "POST") && !strcmp(r.path, "/login");
	if (r.expect_continue && (in || login) && send_all(fd, "HTTP/1.1 100 Continue\r\n\r\n", 25, h->io_ms))
		goto done;
	/* body bytes that came with the head; never more than Content-Length */
	n = (long)(head + len - end);
	if (r.length >= 0 && n > r.length)
		n = (long)r.length;
	if (!strcmp(r.method, "GET") && !strcmp(r.path, "/"))
		in ? page(h, o, r.query) : login_page(h, o, r.query);
	else if (login)
		do_login(h, fd, o, &r, end, n);
	else if (!in && (!strcmp(r.method, "GET") || !strcmp(r.method, "POST"))) {
		if (r.length > 0 && r.length - n <= HTTPD_DRAIN_MAX)
			drain(fd, r.length - n, h->io_ms);    /* so the browser reads the answer */
		reply_redirect(o, "/");                    /* the PIN first */
	} else if (!strcmp(r.method, "GET") && !strncmp(r.path, "/b/", 3))
		do_download(h, o, r.path + 3);
	else if (!strcmp(r.method, "POST") && !strcmp(r.path, "/upload"))
		do_upload(h, fd, o, &r, end, n);
	else if (!strcmp(r.method, "POST") && !strcmp(r.path, "/delete"))
		do_delete(h, fd, o, &r, end, n);
	else if (!strcmp(r.method, "POST") && !strcmp(r.path, "/time"))
		do_time(h, fd, o, &r, end, n);
	else if (strcmp(r.method, "GET") && strcmp(r.method, "POST"))
		reply_error(o, "405 Method Not Allowed", "GET or POST");
	else
		reply_error(o, "404 Not Found", "not found");
done:
	out_flush(o);
	free(o);
}

/* ---- the listening socket ---------------------------------------------------------------- */

/* n random bytes from /dev/urandom; 0, or -1 if the clock had to stand in */
static int random_bytes(unsigned char *p, size_t n)
{
	int fd = open("/dev/urandom", O_RDONLY);
	size_t got = 0;
	long r;

	if (fd >= 0) {
		while (got < n && (r = read(fd, p + got, n - got)) > 0)
			got += r;
		close(fd);
	}
	if (got == n)
		return 0;
	{
		struct timespec t;
		unsigned x;
		clock_gettime(CLOCK_MONOTONIC, &t);
		x = (unsigned)t.tv_nsec ^ (unsigned)t.tv_sec * 2654435761u ^ (unsigned)getpid() << 16;
		for (; got < n; got++) {
			x = x * 1103515245u + 12345u;
			p[got] = (unsigned char)(x >> 16);
		}
	}
	return -1;
}

int httpd_new_pin(struct httpd *h, const char *pin)
{
	unsigned char b[64];
	int i = 0, k = 0, rc = 0;

	h->wrong = h->locked = 0;
	rc = random_bytes(b, 16);                  /* a new cookie: 128 random bits in hex */
	for (i = 0; i < 16; i++)
		snprintf(h->token + 2 * i, 3, "%02x", b[i]);
	i = 0;
	if (pin) {
		snprintf(h->pin, sizeof h->pin, "%s", pin);
		return 0;
	}
	while (k < HTTPD_PIN_LEN) {
		if (i == 0)
			rc |= random_bytes(b, sizeof b);
		if (b[i] < 250)                        /* 250 = 25 * 10: every digit as likely */
			h->pin[k++] = (char)('0' + b[i] % 10);
		i = (i + 1) % (int)sizeof b;
	}
	h->pin[k] = 0;
	return rc;
}

static long now_ms(void)
{
	struct timespec t;

	clock_gettime(CLOCK_MONOTONIC, &t);
	return t.tv_sec * 1000L + t.tv_nsec / 1000000;
}

int httpd_open(struct httpd *h, int port, const char *dir, const struct httpd_hooks *hooks)
{
	struct sockaddr_in a;
	socklen_t al = sizeof a;
	int one = 1, i;

	memset(h, 0, sizeof *h);
	for (i = 0; i < HTTPD_CONNS; i++)
		h->conn[i] = -1;
	snprintf(h->dir, sizeof h->dir, "%s", dir);
	if (hooks)
		h->hooks = *hooks;
	h->io_ms = HTTPD_IO_MS;
	httpd_new_pin(h, NULL);
	if ((h->lfd = socket(AF_INET, SOCK_STREAM, 0)) < 0)
		return -1;
	setsockopt(h->lfd, SOL_SOCKET, SO_REUSEADDR, &one, sizeof one);
	memset(&a, 0, sizeof a);
	a.sin_family = AF_INET;
	a.sin_addr.s_addr = htonl(INADDR_ANY);
	a.sin_port = htons((unsigned short)port);
	if (bind(h->lfd, (struct sockaddr *)&a, sizeof a) || listen(h->lfd, 16) ||
	    getsockname(h->lfd, (struct sockaddr *)&a, &al)) {
		close(h->lfd);
		h->lfd = -1;
		return -1;
	}
	fcntl(h->lfd, F_SETFL, fcntl(h->lfd, F_GETFL) | O_NONBLOCK);
	h->port = ntohs(a.sin_port);
	return 0;
}

int httpd_poll(struct httpd *h, int timeout_ms)
{
	struct pollfd p[HTTPD_CONNS + 1];
	int idx[HTTPD_CONNS + 1], n = 0, i, served = 0;
	long t = now_ms();

	if (h->lfd < 0)
		return 0;
	p[n].fd = h->lfd;
	p[n].events = POLLIN;
	idx[n++] = -1;
	for (i = 0; i < HTTPD_CONNS; i++) {
		if (h->conn[i] < 0)
			continue;
		if (t - h->since[i] > HTTPD_IDLE_MS) { /* opened in advance and never used */
			close(h->conn[i]);
			h->conn[i] = -1;
			continue;
		}
		p[n].fd = h->conn[i];
		p[n].events = POLLIN;
		idx[n++] = i;
	}
	if (poll(p, n, timeout_ms) <= 0)
		return 0;
	for (i = 1; i < n; i++)                    /* requests that arrived */
		if (p[i].revents & (POLLIN | POLLHUP | POLLERR)) {
			int k = idx[i];
			httpd_serve(h, h->conn[k]);
			close(h->conn[k]);
			h->conn[k] = -1;
			served++;
		}
	if (p[0].revents & POLLIN) {               /* new connections join the set */
		int fd;
		while ((fd = accept(h->lfd, NULL, NULL)) >= 0) {
			int one = 1;
			for (i = 0; i < HTTPD_CONNS && h->conn[i] >= 0; i++)
				;
			if (i == HTTPD_CONNS) {            /* full: the oldest goes */
				int old = 0;
				for (i = 1; i < HTTPD_CONNS; i++)
					if (h->since[i] < h->since[old])
						old = i;
				close(h->conn[old]);
				i = old;
			}
			fcntl(fd, F_SETFL, fcntl(fd, F_GETFL) & ~O_NONBLOCK);
#ifdef SO_NOSIGPIPE
			setsockopt(fd, SOL_SOCKET, SO_NOSIGPIPE, &one, sizeof one);
#endif
			(void)one;
			h->conn[i] = fd;
			h->since[i] = now_ms();
		}
	}
	return served;
}

void httpd_close(struct httpd *h)
{
	int i;

	for (i = 0; i < HTTPD_CONNS; i++)
		if (h->conn[i] >= 0) {
			close(h->conn[i]);
			h->conn[i] = -1;
		}
	if (h->lfd >= 0)
		close(h->lfd);
	h->lfd = -1;
}
