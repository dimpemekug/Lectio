/* The web server of the Wi-Fi transfer (src/httpd.c): the rules on their own,
 * then whole requests over a socket pair, with a child process as the browser. */
#include <errno.h>
#include <fcntl.h>
#include <signal.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <unistd.h>
#include <arpa/inet.h>
#include <netinet/in.h>
#include <sys/socket.h>
#include <sys/stat.h>
#include <sys/wait.h>
#include "../../src/httpd.h"
#include "../support/check.h"
#include "../support/tmpdir.h"

/* ---- request heads ----------------------------------------------------------------- */

static void una_richiesta_get_con_query(void)
{
	struct http_req r;

	CHECK(http_parse_head("GET /?added=2&skipped=1 HTTP/1.1\r\nHost: kindle\r\n\r\n", &r) == 0);
	CHECK_EQ_STR(r.method, "GET");
	CHECK_EQ_STR(r.path, "/");
	CHECK_EQ_STR(r.query, "added=2&skipped=1");
	CHECK_EQ_INT(r.length, -1);
	CHECK_EQ_STR(r.boundary, "");
}

static void un_caricamento_multipart(void)
{
	struct http_req r;

	CHECK(http_parse_head("POST /upload HTTP/1.1\r\ncontent-length: 1234\r\n"
	                      "Content-Type: multipart/form-data; boundary=----WebKitFormBoundaryX7\r\n\r\n", &r) == 0);
	CHECK_EQ_STR(r.method, "POST");
	CHECK_EQ_INT(r.length, 1234);
	CHECK_EQ_STR(r.boundary, "----WebKitFormBoundaryX7");
	CHECK(http_parse_head("POST /upload HTTP/1.1\r\nContent-Length: 5\r\n"
	                      "Content-Type: multipart/form-data; charset=utf-8; boundary=\"a b\"\r\n\r\n", &r) == 0);
	CHECK_EQ_STR(r.boundary, "a b");
}

static void richieste_malformate(void)
{
	struct http_req r;

	CHECK(http_parse_head("GET /\r\n\r\n", &r) < 0);                       /* no version */
	CHECK(http_parse_head("GET index.html HTTP/1.1\r\n\r\n", &r) < 0);     /* not a path */
	CHECK(http_parse_head("GET / HTTP/1.1\r\nContent-Length: -3\r\n\r\n", &r) < 0);
	CHECK(http_parse_head("GET / HTTP/1.1\r\nContent-Length: 12x\r\n\r\n", &r) < 0);
	CHECK(http_parse_head("GET / HTTP/1.1\r\nno colon here\r\n\r\n", &r) < 0);
	CHECK(http_parse_head("POST / HTTP/1.1\r\nContent-Type: multipart/form-data\r\n\r\n", &r) < 0);
	CHECK(http_parse_head("VERYLONGMETHOD / HTTP/1.1\r\n\r\n", &r) < 0);
}

static void chunked_e_expect(void)
{
	struct http_req r;

	CHECK(http_parse_head("POST /upload HTTP/1.1\r\nTransfer-Encoding: chunked\r\n"
	                      "Expect: 100-continue\r\n\r\n", &r) == 0);
	CHECK(r.chunked);
	CHECK(r.expect_continue);
}

/* ---- names and encodings --------------------------------------------------------------- */

static void url_e_moduli(void)
{
	char s[64], out[128];

	strcpy(s, "Il%20giardino+di%C3%A8%2");
	http_url_decode(s, 1);
	CHECK_EQ_STR(s, "Il giardino di\xc3\xa8%2");             /* a cut %2 stays */
	strcpy(s, "a+b");
	http_url_decode(s, 0);
	CHECK_EQ_STR(s, "a+b");                                   /* in a path + is a + */
	http_url_encode("Il giardino è/1.epub", out, sizeof out);
	CHECK_EQ_STR(out, "Il%20giardino%20%C3%A8%2F1.epub");
	CHECK(http_form_value("a=1&name=Il+giardino%21.epub&b=", "name", s, sizeof s));
	CHECK_EQ_STR(s, "Il giardino!.epub");
	CHECK(http_form_value("a=1&b=", "b", s, sizeof s) && !*s);
	CHECK(http_form_value("a=1&flag", "flag", s, sizeof s) && !*s);
	CHECK(!http_form_value("aname=1", "name", s, sizeof s));
	CHECK(!http_form_value("", "name", s, sizeof s));
}

static void content_disposition(void)
{
	char name[64], file[256];

	http_disposition("form-data; name=\"book\"; filename=\"Il \\\"nome\\\".epub\"", name, sizeof name, file,
	                 sizeof file);
	CHECK_EQ_STR(name, "book");
	CHECK_EQ_STR(file, "Il \"nome\".epub");
	http_disposition("form-data; name=book; filename=\"a.pdf\"; filename*=UTF-8''%C3%A8%20b.pdf", name,
	                 sizeof name, file, sizeof file);
	CHECK_EQ_STR(name, "book");
	CHECK_EQ_STR(file, "\xc3\xa8 b.pdf");
	http_disposition("form-data; name=\"comment\"", name, sizeof name, file, sizeof file);
	CHECK_EQ_STR(file, "");
}

static void nomi_sicuri(void)
{
	char out[256], small[16];

	http_safe_name("C:\\Users\\Anna\\Desktop\\Il giardino.epub", out, sizeof out);
	CHECK_EQ_STR(out, "Il giardino.epub");
	http_safe_name("../../etc/passwd", out, sizeof out);
	CHECK_EQ_STR(out, "passwd");
	http_safe_name("..", out, sizeof out);
	CHECK_EQ_STR(out, "");
	http_safe_name(".nascosto.epub", out, sizeof out);
	CHECK_EQ_STR(out, "nascosto.epub");                       /* never hidden */
	http_safe_name("Che? Sì: <forse> \"tutto\"|*.epub. . ", out, sizeof out);
	CHECK_EQ_STR(out, "Che_ Sì_ _forse_ _tutto___.epub");
	http_safe_name("a\x01\nb\x7f.txt", out, sizeof out);
	CHECK_EQ_STR(out, "ab.txt");
	http_safe_name("abcdefghijklmnopqrstuvwxyz.epub", small, sizeof small);
	CHECK_EQ_STR(small, "abcdefghij.epub");                   /* 15 bytes, the extension kept */
	http_safe_name("èèèèèèèèèè.epub", small, sizeof small);   /* è is two bytes */
	CHECK_EQ_STR(small, "èèèèè.epub");
	CHECK(strlen(small) <= 15);
}

static int taken_set(const char *name, void *ctx)
{
	const char **set = ctx;

	for (; *set; set++)
		if (!strcmp(*set, name))
			return 1;
	return 0;
}

static void nomi_gia_presenti(void)
{
	const char *none[] = { NULL }, *some[] = { "Libro.epub", "Libro (2).epub", NULL };
	const char *noext[] = { "LEGGIMI", NULL };
	char out[256], tiny[14];

	CHECK(http_unique_name("Libro.epub", taken_set, none, out, sizeof out) == 0);
	CHECK_EQ_STR(out, "Libro.epub");
	CHECK(http_unique_name("Libro.epub", taken_set, some, out, sizeof out) == 0);
	CHECK_EQ_STR(out, "Libro (3).epub");
	CHECK(http_unique_name("LEGGIMI", taken_set, noext, out, sizeof out) == 0);
	CHECK_EQ_STR(out, "LEGGIMI (2)");
	{
		const char *full[] = { "Libro.epub", NULL };
		CHECK(http_unique_name("Libro.epub", taken_set, full, tiny, sizeof tiny) == 0);
		CHECK_EQ_STR(tiny, "Libr (2).epub");                  /* the stem gives way */
	}
}

/* ---- multipart -------------------------------------------------------------------------- */

struct parts {
	int n, ended;
	char name[4][64], file[4][256];
	char data[4][4096];
	size_t len[4];
};

static int p_begin(void *ctx, const char *name, const char *file)
{
	struct parts *p = ctx;

	if (p->n >= 4)
		return -1;
	snprintf(p->name[p->n], sizeof p->name[0], "%s", name);
	snprintf(p->file[p->n], sizeof p->file[0], "%s", file);
	p->len[p->n] = 0;
	return 0;
}

static int p_data(void *ctx, const char *d, size_t n)
{
	struct parts *p = ctx;

	if (p->len[p->n] + n > sizeof p->data[0])
		return -1;
	memcpy(p->data[p->n] + p->len[p->n], d, n);
	p->len[p->n] += n;
	return 0;
}

static int p_end(void *ctx)
{
	struct parts *p = ctx;

	p->n++;
	p->ended++;
	return 0;
}

static struct mp m;

/* the body fed in pieces of size step; the result of the last feed */
static int feed(const char *body, size_t len, size_t step, struct parts *p)
{
	struct mp_hooks h = { p, p_begin, p_data, p_end };
	size_t i;
	int r = 0;

	memset(p, 0, sizeof *p);
	if (mp_init(&m, "XyZ", &h))
		return -2;
	for (i = 0; i < len && r == 0; i += step)
		r = mp_feed(&m, body + i, len - i < step ? len - i : step);
	return r;
}

/* data that looks almost like a boundary: CR LF - - X y but not Z */
static const char tricky[] = "riga\r\n--XyQ\r\n--Xy\r\n-\r\nfine";

static size_t body_of(char *out)
{
	size_t n = 0;

	n += sprintf(out + n, "preambolo da ignorare\r\n--XyZ\r\n"
	                      "Content-Disposition: form-data; name=\"book\"; filename=\"uno.epub\"\r\n"
	                      "Content-Type: application/epub+zip\r\n\r\n");
	memcpy(out + n, tricky, sizeof tricky - 1);
	n += sizeof tricky - 1;
	n += sprintf(out + n, "\r\n--XyZ\r\nContent-Disposition: form-data; name=\"note\"\r\n\r\nciao"
	                      "\r\n--XyZ\r\nContent-Disposition: form-data; name=\"book\"; filename=\"vuoto.txt\"\r\n\r\n"
	                      "\r\n--XyZ--\r\nepilogo");
	return n;
}

static void multipart_a_pezzi_di_ogni_misura(void)
{
	char body[1024];
	size_t len = body_of(body), step;
	struct parts p;
	int bad = 0;

	for (step = 1; step <= len; step++) {
		int r = feed(body, len, step, &p);
		if (r != 1 || p.n != 3 || p.len[0] != sizeof tricky - 1 || memcmp(p.data[0], tricky, p.len[0]) ||
		    strcmp(p.file[0], "uno.epub") || strcmp(p.name[1], "note") || p.len[1] != 4 ||
		    memcmp(p.data[1], "ciao", 4) || strcmp(p.file[2], "vuoto.txt") || p.len[2] != 0) {
			if (!bad++)
				printf("    pieces of %zu bytes: result %d, %d parts\n", step, r, p.n);
		}
	}
	CHECK_EQ_INT(bad, 0);
}

static void multipart_rotti(void)
{
	struct parts p;
	char big[MP_HEAD_MAX + 200];
	size_t n;

	CHECK_EQ_INT(feed("--XyZ\r\n\r\nsenza fine", 19, 7, &p), 0);   /* never closed: more please */
	CHECK_EQ_INT(feed("--XyZ!!\r\n\r\nx", 12, 12, &p), -1);        /* junk after the boundary */
	n = (size_t)sprintf(big, "--XyZ\r\nContent-Disposition: form-data; name=\"a\"\r\nX-Pad: ");
	memset(big + n, 'a', sizeof big - n);
	CHECK_EQ_INT(feed(big, sizeof big, 512, &p), -1);              /* headers far too long */
	{
		struct mp_hooks h = { &p, p_begin, p_data, p_end };
		char b71[72];
		memset(b71, 'b', 71);
		b71[71] = 0;
		CHECK(mp_init(&m, b71, &h) < 0);
		CHECK(mp_init(&m, "", &h) < 0);
	}
}

/* ---- whole requests --------------------------------------------------------------------- */

static struct tmpdir dir;
static char books[600];
static int receiving, received, deleting, pin_ok, pin_wrong, pin_locked, clocks;
static long long clock_t_got;
static char clock_tz_got[64];
static long long room = -1;
static struct httpd srv;                       /* the server of exchange(), kept between requests */
static int with_cookie;                        /* exchange() adds the cookie of the PIN */

static void h_receiving(const char *name) { (void)name; receiving++; }
static void h_received(const char *name, long long bytes) { (void)name; (void)bytes; received++; }
static void h_deleting(const char *name) { (void)name; deleting++; }
static long long h_free(const char *d) { (void)d; return room; }
static void h_pin(int ev, int wrong)
{
	(void)wrong;
	if (ev == HTTPD_PIN_OK) pin_ok++;
	else if (ev == HTTPD_PIN_WRONG) pin_wrong++;
	else pin_locked++;
}

static void h_clock(long long t, const char *tz)
{
	clocks++;
	clock_t_got = t;
	snprintf(clock_tz_got, sizeof clock_tz_got, "%s", tz);
}

static void setup(void)
{
	static const struct httpd_hooks hooks = { h_receiving, h_received, h_deleting, h_free, h_pin, h_clock };

	tmpdir_make(&dir, "httpd");
	snprintf(books, sizeof books, "%s/books", dir.path);
	mkdir(books, 0755);
	receiving = received = deleting = pin_ok = pin_wrong = pin_locked = clocks = 0;
	clock_t_got = 0, clock_tz_got[0] = 0;
	room = 1LL << 40;
	httpd_open(&srv, 0, books, &hooks);        /* only for its settings */
	httpd_close(&srv);
	srv.io_ms = 2000;
	httpd_new_pin(&srv, "40213");
	with_cookie = 1;                           /* a browser that typed the PIN */
}

static void put(const char *name, const char *text)
{
	char path[800];
	FILE *f;

	snprintf(path, sizeof path, "%s/%s", books, name);
	if ((f = fopen(path, "w"))) {
		fputs(text, f);
		fclose(f);
	}
}

static int exists(const char *name)
{
	char path[800];
	struct stat st;

	snprintf(path, sizeof path, "%s/%s", books, name);
	return !stat(path, &st);
}

/* request sent by a child process ("the browser"), which stops after cut bytes
 * when cut > 0; the answer as text (malloc'd), what it read until the end.
 * With with_cookie, the cookie of the PIN goes in after the request line. */
static char *exchange(const char *req0, size_t len, size_t cut)
{
	int sv[2], st;
	pid_t pid;
	char *ans = malloc(1 << 20), *req = malloc(len + 100);
	const char *eol = memchr(req0, '\n', len);
	size_t n = 0, at = eol ? (size_t)(eol - req0) + 1 : 0;
	long r;

	memcpy(req, req0, len);
	if (with_cookie && at) {
		int c = snprintf(req + at, 100, "Cookie: theme=dark; lectio=%s; x=1\r\n", srv.token);
		memcpy(req + at + c, req0 + at, len - at);
		len += c;
		if (cut)
			cut += c;
	}
	socketpair(AF_UNIX, SOCK_STREAM, 0, sv);
	if ((pid = fork()) == 0) {
		size_t k = cut ? cut : len, off = 0;
		signal(SIGPIPE, SIG_IGN);
		close(sv[0]);
		while (off < k && (r = write(sv[1], req + off, k - off)) > 0)
			off += r;
		if (cut) {
			close(sv[1]);                      /* the browser goes away */
			_exit(0);
		}
		shutdown(sv[1], SHUT_WR);
		while ((r = read(sv[1], ans + n, (1 << 20) - 1 - n)) > 0)
			n += r;
		ans[n] = 0;
		{                                      /* the answer back through a file */
			FILE *f = fopen(tmpdir_file(&dir, "answer"), "w");
			if (f) {
				fwrite(ans, 1, n, f);
				fclose(f);
			}
		}
		_exit(0);
	}
	close(sv[1]);
	httpd_serve(&srv, sv[0]);
	close(sv[0]);
	waitpid(pid, &st, 0);
	free(req);
	n = 0;
	{
		FILE *f = fopen(tmpdir_file(&dir, "answer"), "r");
		if (f) {
			n = fread(ans, 1, (1 << 20) - 1, f);
			fclose(f);
			remove(tmpdir_file(&dir, "answer"));
		}
	}
	ans[n] = 0;
	return ans;
}

static char *get(const char *path)
{
	char req[1024];

	snprintf(req, sizeof req, "GET %s HTTP/1.1\r\nHost: kindle\r\n\r\n", path);
	return exchange(req, strlen(req), 0);
}

static size_t upload_req(char *out, const char *files[][2], int n, long long *length)
{
	char body[200000];
	size_t b = 0, h;
	int i;

	for (i = 0; i < n; i++)
		b += sprintf(body + b, "--B0und\r\nContent-Disposition: form-data; name=\"book\"; filename=\"%s\"\r\n"
		                       "Content-Type: application/octet-stream\r\n\r\n%s\r\n", files[i][0], files[i][1]);
	b += sprintf(body + b, "--B0und--\r\n");
	h = sprintf(out, "POST /upload HTTP/1.1\r\nContent-Type: multipart/form-data; boundary=B0und\r\n"
	                 "Content-Length: %zu\r\n\r\n", b);
	memcpy(out + h, body, b);
	if (length)
		*length = (long long)b;
	return h + b;
}

static void la_pagina_elenca_i_libri(void)
{
	char *a;

	setup();
	put("Il giardino.epub", "x");
	put("Amore & <guerra>.pdf", "yy");
	put(".nascosto.epub", "z");
	put("note.doc", "z");
	a = get("/?added=2");
	CHECK(!strncmp(a, "HTTP/1.1 200 OK\r\n", 17));
	CHECK(strstr(a, "Content-Type: text/html; charset=utf-8"));
	CHECK(strstr(a, ">Il giardino.epub</a>"));
	CHECK(strstr(a, ">Amore &amp; &lt;guerra&gt;.pdf</a>"));         /* escaped */
	CHECK(strstr(a, "href='/b/Amore%20%26%20%3Cguerra%3E.pdf'"));
	CHECK(!strstr(a, "nascosto"));
	CHECK(!strstr(a, "note.doc"));
	CHECK(strstr(a, "(2)</h2>"));
	CHECK(strstr(a, "2 books received"));
	CHECK(strstr(a, "Amore") < strstr(a, "Il giardino"));             /* by name */
	free(a);
	tmpdir_remove(&dir);
}

static void la_scelta_dei_file_e_un_area_grande(void)
{
	char *a;

	setup();
	a = get("/");
	CHECK(strstr(a, "<input id=f type=file name=book multiple"));      /* the form still works without the script */
	CHECK(strstr(a, "<label class=pick id=pick for=f>"));              /* the large area opens the same chooser */
	CHECK(strstr(a, "Choose files<small>or drop them here</small></label>"));
	CHECK(strstr(a, "k.ondrop="));
	CHECK(strstr(a, "\"No file chosen\""));
	CHECK(strstr(a, ".js #f{"));                                       /* hidden only once the script runs */
	free(a);
	tmpdir_remove(&dir);
}

static void caricare_due_libri_e_un_file_estraneo(void)
{
	static const char *files[][2] = {
		{ "Il giardino.epub", "contenuto epub" },
		{ "C:\\fakepath\\Appunti.pdf", "%PDF-1.4 dati" },
		{ "virus.exe", "MZ" },
	};
	char *req = malloc(300000), *a, text[64];
	size_t n = upload_req(req, files, 3, NULL);

	setup();
	put("Il giardino.epub", "già qui");
	a = exchange(req, n, 0);
	CHECK(!strncmp(a, "HTTP/1.1 303 See Other\r\n", 24));
	CHECK(strstr(a, "Location: /?added=2&skipped=1\r\n"));
	CHECK(exists("Il giardino (2).epub"));                     /* the old one is kept */
	CHECK(tmpdir_read(&dir, "books/Il giardino (2).epub", text, sizeof text) == 14);
	CHECK(exists("Appunti.pdf"));
	CHECK(!exists("virus.exe"));
	CHECK(!exists(".lectio-upload.part"));
	CHECK_EQ_INT(receiving, 2);
	CHECK_EQ_INT(received, 2);
	free(a);
	free(req);
	tmpdir_remove(&dir);
}

static void un_caricamento_interrotto_non_lascia_nulla(void)
{
	static const char *files[][2] = { { "Lungo.epub", NULL } };
	char *data = malloc(150000), *req = malloc(300000), *a;
	const char *f[1][2];
	size_t n;

	memset(data, 'x', 149999);
	data[149999] = 0;
	f[0][0] = files[0][0];
	f[0][1] = data;
	n = upload_req(req, f, 1, NULL);
	setup();
	a = exchange(req, n, n / 2);               /* the browser closes half way */
	CHECK(!exists("Lungo.epub"));
	CHECK(!exists(".lectio-upload.part"));
	CHECK_EQ_INT(received, 0);
	free(a);
	free(req);
	free(data);
	tmpdir_remove(&dir);
}

static void senza_spazio_non_si_scrive(void)
{
	static const char *files[][2] = { { "Grosso.pdf", "abcdef" } };
	char req[4096], *a;
	size_t n = upload_req(req, files, 1, NULL);

	setup();
	room = HTTPD_SPARE;                        /* only the reserve is left */
	a = exchange(req, n, 0);
	CHECK(strstr(a, "Location: /?error=space\r\n"));
	CHECK(!exists("Grosso.pdf"));
	free(a);
	tmpdir_remove(&dir);
}

static void expect_continue_riceve_100(void)
{
	static const char *files[][2] = { { "a.txt", "testo" } };
	char req[4096], with[4200], *a;
	size_t n = upload_req(req, files, 1, NULL), h = strstr(req, "\r\n") - req + 2;

	setup();
	memcpy(with, req, h);                      /* the header after the request line */
	memcpy(with + h, "Expect: 100-continue\r\n", 22);
	memcpy(with + h + 22, req + h, n - h);
	a = exchange(with, n + 22, 0);
	CHECK(!strncmp(a, "HTTP/1.1 100 Continue\r\n\r\nHTTP/1.1 303", 37));
	CHECK(exists("a.txt"));
	free(a);
	tmpdir_remove(&dir);
}

static void eliminare_un_libro(void)
{
	char req[512], *a;
	const char *body = "name=Il+giardino.epub";

	setup();
	put("Il giardino.epub", "x");
	snprintf(req, sizeof req, "POST /delete HTTP/1.1\r\nContent-Type: application/x-www-form-urlencoded\r\n"
	                          "Content-Length: %zu\r\n\r\n%s", strlen(body), body);
	a = exchange(req, strlen(req), 0);
	CHECK(strstr(a, "Location: /?deleted=1\r\n"));
	CHECK(!exists("Il giardino.epub"));
	CHECK_EQ_INT(deleting, 1);
	free(a);
	tmpdir_remove(&dir);
}

static void fuori_dalla_cartella_non_si_tocca(void)
{
	char req[512], *a;
	static const char *bodies[] = { "name=..%2Fsegreto.epub", "name=.nascosto.epub", "name=note.doc",
	                                "name=", "altro=1" };
	struct stat st;
	int i;

	setup();
	tmpdir_write(&dir, "segreto.epub", "fuori");
	put(".nascosto.epub", "x");
	put("note.doc", "x");
	for (i = 0; i < 5; i++) {
		snprintf(req, sizeof req, "POST /delete HTTP/1.1\r\nContent-Length: %zu\r\n\r\n%s",
		         strlen(bodies[i]), bodies[i]);
		a = exchange(req, strlen(req), 0);
		CHECK(strstr(a, "Location: /?error=missing\r\n"));
		free(a);
	}
	CHECK(!stat(tmpdir_file(&dir, "segreto.epub"), &st));
	CHECK(exists(".nascosto.epub") && exists("note.doc"));
	CHECK_EQ_INT(deleting, 0);
	a = get("/b/..%2Fsegreto.epub");
	CHECK(!strncmp(a, "HTTP/1.1 404", 12));
	free(a);
	tmpdir_remove(&dir);
}

static void scaricare_un_libro(void)
{
	char *a;

	setup();
	put("Il giardino.epub", "il contenuto");
	a = get("/b/Il%20giardino.epub");
	CHECK(!strncmp(a, "HTTP/1.1 200 OK\r\n", 17));
	CHECK(strstr(a, "Content-Length: 12\r\n"));
	CHECK(strstr(a, "filename*=UTF-8''Il%20giardino.epub"));
	CHECK(strstr(a, "\r\n\r\nil contenuto"));
	free(a);
	tmpdir_remove(&dir);
}

static void richieste_sbagliate_hanno_risposta(void)
{
	char *a;

	setup();
	a = get("/favicon.ico");
	CHECK(!strncmp(a, "HTTP/1.1 404", 12));
	free(a);
	a = exchange("BREW / HTTP/1.1\r\n\r\n", 19, 0);
	CHECK(!strncmp(a, "HTTP/1.1 405", 12));
	free(a);
	a = exchange("rubbish\r\n\r\n", 11, 0);
	CHECK(!strncmp(a, "HTTP/1.1 400", 12));
	free(a);
	a = exchange("POST /upload HTTP/1.1\r\nTransfer-Encoding: chunked\r\n\r\n", 53, 0);
	CHECK(!strncmp(a, "HTTP/1.1 411", 12));
	free(a);
	tmpdir_remove(&dir);
}

/* a browser opens a connection in advance and sends nothing on it: the next
 * request must not wait for it */
static void una_connessione_muta_non_blocca_le_altre(void)
{
	struct httpd h;
	struct sockaddr_in a;
	int idle, real, i, got = 0;
	char buf[256];
	long t0;

	setup();
	CHECK(httpd_open(&h, 0, books, NULL) == 0);
	memset(&a, 0, sizeof a);
	a.sin_family = AF_INET;
	a.sin_addr.s_addr = htonl(INADDR_LOOPBACK);
	a.sin_port = htons((unsigned short)h.port);
	idle = socket(AF_INET, SOCK_STREAM, 0);
	real = socket(AF_INET, SOCK_STREAM, 0);
	CHECK(connect(idle, (struct sockaddr *)&a, sizeof a) == 0);
	CHECK(connect(real, (struct sockaddr *)&a, sizeof a) == 0);
	CHECK(write(real, "GET /x HTTP/1.1\r\n\r\n", 19) == 19);
	t0 = test_now_ms();
	for (i = 0; i < 20 && !got; i++)
		got = httpd_poll(&h, 50);
	CHECK_EQ_INT(got, 1);
	CHECK(test_now_ms() - t0 < 1000);
	CHECK(read(real, buf, sizeof buf) > 12 && !strncmp(buf, "HTTP/1.1 303", 12));   /* the PIN first */
	close(idle);
	close(real);
	httpd_close(&h);
	tmpdir_remove(&dir);
}

static char *post_form(const char *path, const char *body)
{
	char req[1024];

	snprintf(req, sizeof req, "POST %s HTTP/1.1\r\nContent-Type: application/x-www-form-urlencoded\r\n"
	                          "Content-Length: %zu\r\n\r\n%s", path, strlen(body), body);
	return exchange(req, strlen(req), 0);
}

static void il_cookie_si_legge_tra_gli_altri(void)
{
	struct http_req r;

	CHECK(http_parse_head("GET / HTTP/1.1\r\nCookie: a=1; lectio=abc123;b=2\r\n\r\n", &r) == 0);
	CHECK_EQ_STR(r.cookie, "abc123");
	CHECK(http_parse_head("GET / HTTP/1.1\r\nCookie: notlectio=x; lectiox=y\r\n\r\n", &r) == 0);
	CHECK_EQ_STR(r.cookie, "");
	CHECK(http_parse_head("GET / HTTP/1.1\r\ncookie: lectio=z\r\n\r\n", &r) == 0);
	CHECK_EQ_STR(r.cookie, "z");
}

static void senza_pin_si_vede_solo_la_richiesta_del_pin(void)
{
	static const char *files[][2] = { { "Intruso.epub", "x" } };
	char req[4096], *a;
	size_t n;

	setup();
	with_cookie = 0;
	put("Il giardino.epub", "segreto");
	a = get("/");
	CHECK(!strncmp(a, "HTTP/1.1 200 OK\r\n", 17));
	CHECK(strstr(a, "action=/login"));
	CHECK(strstr(a, "Type the PIN shown on the Kindle"));
	CHECK(!strstr(a, "Il giardino"));                    /* no list of books */
	free(a);
	n = upload_req(req, files, 1, NULL);
	a = exchange(req, n, 0);
	CHECK(strstr(a, "303 See Other") && strstr(a, "Location: /\r\n"));
	CHECK(!exists("Intruso.epub"));
	CHECK_EQ_INT(receiving, 0);
	free(a);
	a = post_form("/delete", "name=Il+giardino.epub");
	CHECK(strstr(a, "Location: /\r\n"));
	CHECK(exists("Il giardino.epub"));
	CHECK_EQ_INT(deleting, 0);
	free(a);
	a = get("/b/Il%20giardino.epub");
	CHECK(strstr(a, "Location: /\r\n"));
	CHECK(!strstr(a, "segreto"));
	free(a);
	a = post_form("/time", "t=1765640000&jan=-60&jul=-120&now=-60&tz=Europe%2FRome");
	CHECK(strstr(a, "Location: /\r\n"));
	CHECK_EQ_INT(clocks, 0);                              /* nobody changes the clock without the PIN */
	free(a);
	tmpdir_remove(&dir);
}

static void la_pagina_regola_l_orologio(void)
{
	char *a;

	setup();
	a = get("/");
	CHECK(strstr(a, "x.open('POST','/time')"));          /* the page's script sends it */
	free(a);
	a = post_form("/time", "t=1765640000&jan=-60&jul=-120&now=-60&tz=Europe%2FRome");
	CHECK(strstr(a, "204 No Content"));
	CHECK_EQ_INT(clocks, 1);
	CHECK(clock_t_got == 1765640000);
	CHECK_EQ_STR(clock_tz_got, "STD-1DST-2,M3.5.0/2,M10.5.0/3");
	free(a);
	a = post_form("/time", "t=1205143&jan=-60&jul=-120&now=-60&tz=Europe%2FRome");   /* a device stuck in 1970 */
	CHECK(strstr(a, "400 Bad Request"));
	free(a);
	a = post_form("/time", "t=1765640000&jan=-60");       /* half the figures */
	CHECK(strstr(a, "400 Bad Request"));
	free(a);
	CHECK_EQ_INT(clocks, 1);
	tmpdir_remove(&dir);
}

static void il_pin_giusto_apre_la_pagina(void)
{
	char *a, cookie[80];

	setup();
	with_cookie = 0;
	a = post_form("/login", "pin=40213");
	CHECK(strstr(a, "303 See Other") && strstr(a, "Location: /\r\n"));
	snprintf(cookie, sizeof cookie, "Set-Cookie: lectio=%s; Path=/; HttpOnly; SameSite=Strict\r\n", srv.token);
	CHECK(strstr(a, cookie));
	CHECK_EQ_INT(pin_ok, 1);
	free(a);
	with_cookie = 1;                           /* the browser sends it back */
	a = get("/");
	CHECK(strstr(a, "Choose books"));
	free(a);
	tmpdir_remove(&dir);
}

static void troppi_pin_sbagliati_bloccano(void)
{
	char *a, old[40];
	int i;

	setup();
	with_cookie = 0;
	for (i = 1; i < HTTPD_PIN_TRIES; i++) {
		a = post_form("/login", i == 2 ? "pin=4021" : "pin=00000");   /* a short one counts too */
		CHECK(strstr(a, "Location: /?try=wrong\r\n"));
		CHECK(!strstr(a, "Set-Cookie"));
		free(a);
	}
	a = get("/?try=wrong");
	CHECK(strstr(a, "Wrong PIN: 1 try left"));
	free(a);
	a = post_form("/login", "pin=11111");
	CHECK(strstr(a, "Location: /?try=locked\r\n"));
	free(a);
	CHECK_EQ_INT(pin_wrong, HTTPD_PIN_TRIES - 1);
	CHECK_EQ_INT(pin_locked, 1);
	a = post_form("/login", "pin=40213");      /* even the right one, now */
	CHECK(!strstr(a, "Set-Cookie"));
	free(a);
	a = get("/");
	CHECK(strstr(a, "Press OK on the Kindle for a new PIN"));
	free(a);
	snprintf(old, sizeof old, "%s", srv.token);
	httpd_new_pin(&srv, "77777");              /* OK on the Kindle */
	CHECK(strcmp(old, srv.token));             /* those already in type it again */
	a = post_form("/login", "pin=77777");
	CHECK(strstr(a, "Set-Cookie: lectio="));
	free(a);
	tmpdir_remove(&dir);
}

static void il_pin_e_casuale(void)
{
	struct httpd h;
	char first[8];
	int i, j, differ = 0;

	memset(&h, 0, sizeof h);
	httpd_new_pin(&h, NULL);
	snprintf(first, sizeof first, "%s", h.pin);
	for (i = 0; i < 20; i++) {
		CHECK(httpd_new_pin(&h, NULL) == 0);   /* from /dev/urandom */
		CHECK_EQ_INT(strlen(h.pin), HTTPD_PIN_LEN);
		CHECK_EQ_INT(strlen(h.token), 32);
		for (j = 0; h.pin[j]; j++)
			CHECK(h.pin[j] >= '0' && h.pin[j] <= '9');
		differ |= strcmp(first, h.pin) != 0;
	}
	CHECK(differ);
}

int main(void)
{
	signal(SIGPIPE, SIG_IGN);
	RUN("Una GET con query si legge in metodo, percorso e query", una_richiesta_get_con_query);
	RUN("Un caricamento dà lunghezza e boundary, anche tra virgolette", un_caricamento_multipart);
	RUN("Le richieste malformate si rifiutano", richieste_malformate);
	RUN("Chunked ed Expect: 100-continue si riconoscono", chunked_e_expect);
	RUN("URL e campi dei moduli si decodificano e codificano", url_e_moduli);
	RUN("Content-Disposition dà nome e file, filename* compreso", content_disposition);
	RUN("I nomi dei file diventano sicuri per una cartella FAT", nomi_sicuri);
	RUN("Un nome già presente diventa «nome (2)»", nomi_gia_presenti);
	RUN("Il multipart diviso in pezzi di ogni misura dà sempre le stesse parti", multipart_a_pezzi_di_ogni_misura);
	RUN("Un multipart rotto si ferma con un errore", multipart_rotti);
	RUN("La pagina elenca i libri della cartella, con i nomi protetti", la_pagina_elenca_i_libri);
	RUN("Il pulsante per scegliere i file è un'area grande, che accetta anche i file trascinati",
	    la_scelta_dei_file_e_un_area_grande);
	RUN("Due libri si salvano, un .exe si salta, un nome uguale non sovrascrive",
	    caricare_due_libri_e_un_file_estraneo);
	RUN("Un caricamento interrotto non lascia file a metà", un_caricamento_interrotto_non_lascia_nulla);
	RUN("Senza spazio sul disco non si scrive nulla", senza_spazio_non_si_scrive);
	RUN("Expect: 100-continue riceve il 100 prima della risposta", expect_continue_riceve_100);
	RUN("Eliminare un libro lo toglie dalla cartella", eliminare_un_libro);
	RUN("Nulla fuori dalla cartella dei libri si elimina o si scarica", fuori_dalla_cartella_non_si_tocca);
	RUN("Scaricare un libro dà il file intero col suo nome", scaricare_un_libro);
	RUN("Le richieste sbagliate hanno sempre una risposta", richieste_sbagliate_hanno_risposta);
	RUN("Una connessione aperta e muta non blocca le richieste", una_connessione_muta_non_blocca_le_altre);
	RUN("Il cookie lectio= si legge tra gli altri", il_cookie_si_legge_tra_gli_altri);
	RUN("Senza PIN si vede solo la richiesta del PIN: niente elenco, caricamenti, eliminazioni",
	    senza_pin_si_vede_solo_la_richiesta_del_pin);
	RUN("Il PIN giusto dà il cookie che apre la pagina", il_pin_giusto_apre_la_pagina);
	RUN("La pagina manda ora e fuso del telefono; un'ora del 1970 o incompleta è rifiutata", la_pagina_regola_l_orologio);
	RUN("Cinque PIN sbagliati bloccano finché il Kindle non ne dà uno nuovo", troppi_pin_sbagliati_bloccano);
	RUN("Il PIN è di 5 cifre casuali e il cookie di 128 bit", il_pin_e_casuale);
	return test_summary("httpd");
}
