/* The small web server of the Wi-Fi transfer (httpd.c): one page to send books
 * to the books folder, download them and delete them, open only to a browser
 * that typed the PIN the Kindle shows (then a cookie lets it in). No MuPDF and nothing of
 * the Kindle, so tests/unit/httpd_test.c builds it alone and talks to it over
 * sockets on the PC. One request per connection, served to the end before the
 * next; idle connections (browsers open some in advance) wait in a small set. */
#ifndef HTTPD_H
#define HTTPD_H
#include <stddef.h>

/* ---- the rules, without sockets ----------------------------------------------- */

struct http_req {
	char method[8];
	char path[512];                            /* as sent, without the query */
	char query[256];
	long long length;                          /* Content-Length; -1 if none */
	char boundary[72];                         /* multipart/form-data; "" otherwise */
	int chunked;                               /* Transfer-Encoding: chunked (refused) */
	int expect_continue;                       /* Expect: 100-continue (curl) */
	char cookie[40];                           /* the value of the lectio= cookie; "" if none */
};

/* The request line and headers, up to the empty line. 0, or -1 if malformed. */
int http_parse_head(const char *head, struct http_req *r);
void http_url_decode(char *s, int plus);       /* %XX in place; plus: '+' is a space */
void http_url_encode(const char *s, char *out, size_t n);   /* all but A-Z a-z 0-9 - . _ ~ */
/* Value of key in "a=1&b=2" (a query or a form body), decoded; 1 if present. */
int http_form_value(const char *text, const char *key, char *out, size_t n);
/* Content-Disposition of a form part: name and filename (filename* wins). */
void http_disposition(const char *value, char *name, size_t nn, char *filename, size_t fn);
/* A file name a browser sent, made safe for one folder on a FAT drive: the last
 * path part, without control characters and with \ / : * ? " < > | as _, no
 * leading or trailing dots and spaces (so never hidden), shortened to n - 1 bytes
 * at most without losing the extension or splitting a UTF-8 character. "" if
 * nothing is left. */
void http_safe_name(const char *in, char *out, size_t n);
/* "name.epub", "name (2).epub"...: the first that taken() says is free; 0, or -1. */
int http_unique_name(const char *name, int (*taken)(const char *name, void *ctx), void *ctx,
                     char *out, size_t n);

/* multipart/form-data, fed in pieces of any size (a boundary may be cut anywhere) */
#define MP_BUF       65536
#define MP_HEAD_MAX  8192                      /* the headers of one part */
struct mp_hooks {
	void *ctx;
	int (*begin)(void *ctx, const char *name, const char *filename);   /* < 0: stop */
	int (*data)(void *ctx, const char *p, size_t n);
	int (*end)(void *ctx);
};
struct mp {
	char delim[80];                            /* CRLF "--" boundary */
	size_t dlen, len;
	int state;
	struct mp_hooks h;
	char buf[MP_BUF];
};
int mp_init(struct mp *m, const char *boundary, const struct mp_hooks *h);
/* 0: more please · 1: the closing boundary came · -1: malformed, or a hook said stop */
int mp_feed(struct mp *m, const char *p, size_t n);

/* ---- the server ----------------------------------------------------------------- */

#define HTTPD_CONNS      8                     /* connections waiting for their request */
#define HTTPD_IDLE_MS    15000                 /* a waiting connection is closed after this */
#define HTTPD_IO_MS      20000                 /* a request stalled this long is given up */
#define HTTPD_SPARE      (2LL << 20)           /* kept free on the drive by uploads */
#define HTTPD_PIN_LEN    5                     /* digits */
#define HTTPD_PIN_TRIES  5                     /* wrong PINs, then no more tries until a new PIN */
#define HTTPD_DRAIN_MAX  (1LL << 20)           /* a body sent without the PIN is read up to this */

enum httpd_pin_event { HTTPD_PIN_OK, HTTPD_PIN_WRONG, HTTPD_PIN_LOCKED };

struct httpd_hooks {
	void (*receiving)(const char *name);       /* an upload starts */
	void (*received)(const char *name, long long bytes);   /* saved in the folder */
	void (*deleting)(const char *name);        /* a book is about to be deleted */
	long long (*free_bytes)(const char *dir);  /* NULL: statvfs */
	void (*pin)(int event, int wrong);         /* a browser typed the PIN: right, wrong, too often */
	/* the page sent its device's time (seconds since 1970, UTC) and time
	 * zone (a POSIX TZ string, clock.h); NULL: ignored */
	void (*clock)(long long t, const char *tz);
};
struct httpd {
	int lfd, port;
	int conn[HTTPD_CONNS];
	long since[HTTPD_CONNS];
	char dir[256];                             /* the books folder */
	struct httpd_hooks hooks;
	int io_ms;
	long served;                               /* requests answered */
	char pin[HTTPD_PIN_LEN + 1];               /* shown on the Kindle, typed in the browser */
	char token[33];                            /* the cookie of the browsers that typed it */
	int wrong, locked;                         /* wrong PINs since the last new one; locked: no more */
};

/* Listen on port (0: any free one, then in h->port) for the folder dir, with a
 * random PIN and cookie. 0, or -1. */
int httpd_open(struct httpd *h, int port, const char *dir, const struct httpd_hooks *hooks);
/* A new PIN (pin, or random digits when NULL) and a new cookie: the wrong
 * tries start again, and every browser, those already in too, types the new PIN.
 * 0, or -1 if /dev/urandom could not be read (the clock stood in for it). */
int httpd_new_pin(struct httpd *h, const char *pin);
/* Accept and answer what arrives within timeout_ms. Requests answered. */
int httpd_poll(struct httpd *h, int timeout_ms);
void httpd_serve(struct httpd *h, int fd);     /* one request on fd, which is left open */
void httpd_close(struct httpd *h);

#endif
