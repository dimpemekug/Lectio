/* Home -> Wi-Fi transfer: Wi-Fi on (wifi.c), the address of a web page that
 * sends books to the books folder (httpd.c), Wi-Fi off when leaving, after
 * WIFI_IDLE_MS without use, or when the USB cable comes. The network is the
 * one in WIFI_TXT: chosen on the Kindle (wifipick.c; Menu, or the first time)
 * or written on a computer. */
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <time.h>
#include <sys/statvfs.h>
#include "lectio.h"
#include "httpd.h"
#include "wifi.h"

void logmsg(const char *fmt, ...);

#define HEADER "Wi-Fi transfer"
#define PICK   (-2)                            /* choose another network (wifipick.c) */

static char ssid[96], url[64], last[320];
static int received, deleted;
static struct httpd srv;                       /* the web server, while the page is up */

static long now_ms(void)
{
	struct timespec t;

	clock_gettime(CLOCK_MONOTONIC, &t);
	return t.tv_sec * 1000L + t.tv_nsec / 1000000;
}

/* the network in WIFI_TXT; without the file, one to fill in on a computer is written */
static int network_name(void)
{
	char *text = file_read(WIFI_TXT), blank[1024];
	int ok;

	if (!text) {
		if (!wifi_txt_make("", "", blank, sizeof blank))
			file_put(WIFI_TXT, blank);
		return 0;
	}
	ok = wifi_txt_ssid(text, ssid, sizeof ssid);
	free(text);
	return ok;
}

/* the closing key of a screen to where it leads */
static int leave(int key)
{
	return key == KPOWER ? SCR_POWER : key == KNONE ? SCR_USB : SCR_HOME;
}

static int failed(const struct wifi_state *st)
{
	char title[160], detail[200] = "";
	const char *lines[4] = { "", detail, "", "Details: .lectio/wifi-log.txt" };
	int key;

	snprintf(title, sizeof title, tr("Could not connect to %s"), ssid);
	if (!strcmp(st->step, "configuration")) {
		lines[0] = "Check .lectio/wifi.txt on the Kindle drive:";
		snprintf(detail, sizeof detail, "%s", st->msg);
	} else if (!strcmp(st->step, "association") || !strcmp(st->step, "timeout")) {
		lines[0] = "The network was not found, or the password is wrong.";
		lines[1] = "The Kindle 4 sees 2.4 GHz networks only.";
	} else if (!strcmp(st->step, "dhcp"))
		lines[0] = "The network gave the Kindle no address.";
	else
		lines[0] = "The Wi-Fi of the Kindle did not start.";
	logmsg("wifi: failed at %s%s%s", st->step, *st->msg ? ": " : "", st->msg);
	gfx_status(HEADER, ICON_WIFI, title, lines, 4);
	gfx_hints("Home", "Networks", NULL, NULL);
	disp_flush(1);
	key = key_wait();
	return key == KOK || key == KMENU ? PICK : leave(key);
}

/* text centred in the tile, as it is (already translated) */
static void centred(int baseline, int px, int heavy, const char *s)
{
	int w = SCREEN_W - 2 * UI_SIDE - 40, tw = gfx_text_w_as_is(s, px, heavy);

	gfx_text_fit_as_is((SCREEN_W - (tw < w ? tw : w)) / 2, baseline, px, 0, s, w, heavy);
}

/* the page's address and the PIN, large in the tile, and what happened so far */
static void draw_ready(int full)
{
	char title[160], counts[96], room[64] = "";
	const char *lines[5] = { last, counts, room, "",
	                         "Wi-Fi goes off after 10 minutes without use" };
	int top = UI_HEADER_H, w = SCREEN_W - 2 * UI_SIDE - 40, px = 40, i;
	struct statvfs v;

	snprintf(title, sizeof title, tr("Connected to %s"), ssid);
	snprintf(counts, sizeof counts, tr("Received: %d  \xc2\xb7  Deleted: %d"), received, deleted);
	if (!statvfs(USERSTORE_MNT, &v))
		snprintf(room, sizeof room, tr("Free space: %ld MB"),
		         (long)((unsigned long long)v.f_bavail * v.f_frsize / 1048576));
	gfx_status(HEADER, -1, title, lines, 5);
	while (px > 24 && gfx_text_w_as_is(url, px, 1) > w)
		px -= 2;
	centred(top + 50, UI_ROW_PX, 0, tr("On a phone or computer on the same Wi-Fi, open"));
	centred(top + 105, px, 1, url);
	if (srv.locked) {                          /* someone kept guessing: no more tries */
		centred(top + 200, UI_TITLE_PX + 2, 1, tr("Too many wrong PINs"));
		centred(top + 245, UI_ROW_PX, 0, tr("Press OK for a new PIN"));
	} else {
		centred(top + 170, UI_ROW_PX, 0, tr("then type this PIN"));
		for (i = 0; srv.pin[i]; i++) {         /* the digits spaced out, easy to read */
			char d[2] = { srv.pin[i], 0 };
			int x = SCREEN_W / 2 + (2 * i - (int)strlen(srv.pin) + 1) * 30 - gfx_text_w_as_is(d, 60, 1) / 2;
			gfx_text_fit_as_is(x, top + 255, 60, 0, d, 60, 1);
		}
	}
	gfx_hints("Stop", "New PIN", "Networks", NULL);
	disp_update(full);
}

static void new_pin(void)
{
	if (httpd_new_pin(&srv, NULL))
		logmsg("wifi: no /dev/urandom; the PIN comes from the clock");
#ifdef HOST
	printf("[wifi pin %s]\n", srv.pin);       /* for tests/e2e: what to type */
	fflush(stdout);
#endif
}

static void on_pin(int event, int wrong)
{
	if (event == HTTPD_PIN_OK) {
		snprintf(last, sizeof last, "%s", tr("A browser typed the PIN"));
		logmsg("wifi: a browser typed the PIN");
	} else {
		snprintf(last, sizeof last, tr("Wrong PIN typed in a browser (%d of %d)"), wrong, HTTPD_PIN_TRIES);
		logmsg("wifi: wrong PIN typed (%d of %d)%s", wrong, HTTPD_PIN_TRIES,
		       event == HTTPD_PIN_LOCKED ? "; no more tries until a new PIN" : "");
	}
	draw_ready(0);
}

static void on_receiving(const char *name)
{
	snprintf(last, sizeof last, tr("Receiving: %s"), name);
	draw_ready(0);
}

static void on_received(const char *name, long long bytes)
{
	received++;
	snprintf(last, sizeof last, tr("Received: %s"), name);
	logmsg("wifi: received %s (%lld bytes)", name, bytes);
	draw_ready(0);
}

static void on_deleting(const char *name)
{
	char rel[300];

	snprintf(rel, sizeof rel, "%s/%s", &BOOKS_DIR[strlen(USERSTORE_MNT) + 1], name);
	lib_forget(rel);                           /* cover, position, bookmarks */
	deleted++;
	snprintf(last, sizeof last, tr("Deleted: %s"), name);
	logmsg("wifi: deleted %s", name);
	draw_ready(0);
}

static void on_clock(long long t, const char *tz)
{
	clock_set(t, tz);
}

/* the page is up until a key, the cable or WIFI_IDLE_MS without use */
static int serve(const char *ip)
{
	static const struct httpd_hooks hooks = { on_receiving, on_received, on_deleting, NULL, on_pin, on_clock };
	struct httpd *h = &srv;
	int port = WIFI_PORT, scr = -1;                 /* -1: still serving */
	long used = now_ms();
#ifdef HOST
	const char *p = getenv("LECTIO_WIFI_PORT");
	if (p)
		port = atoi(p);
#endif
	if (httpd_open(h, port, BOOKS_DIR, &hooks)) {
		const char *lines[] = { "Wi-Fi is on, but the web page could not start." };
		logmsg("wifi: no web server on port %d", port);
		gfx_status(HEADER, ICON_WIFI, "Something went wrong", lines, 1);
		disp_flush(1);
		return leave(key_wait());
	}
	if (h->port == 80)
		snprintf(url, sizeof url, "http://%s", ip);
	else
		snprintf(url, sizeof url, "http://%s:%d", ip, h->port);
	new_pin();
	draw_ready(1);
#ifdef HOST
	printf("[wifi http %d]\n", h->port);      /* for tests/e2e: where to connect */
	fflush(stdout);
#endif
	while (scr == -1) {
		int c, k;
		if (httpd_poll(h, WIFI_POLL_MS) > 0)
			used = now_ms();
		if ((c = input_raw(0)) >= 0) {
			used = now_ms();
			k = key_from_code(c);
			if (k == KBACK || k == KHOME)
				scr = SCR_HOME;
			else if (k == KPOWER)
				scr = SCR_POWER;
			else if (k == KMENU)
				scr = PICK;
			else if (k == KOK) {               /* someone saw it, or too many tries */
				new_pin();
				snprintf(last, sizeof last, "%s", tr("New PIN: every browser types it again"));
				logmsg("wifi: new PIN");
				draw_ready(0);
			}
		}
		if (usb_online())
			scr = SCR_USB;
		else if (now_ms() - used > WIFI_IDLE_MS) {
			logmsg("wifi: off after %d minutes without use", WIFI_IDLE_MS / 60000);
			scr = SCR_HOME;
		}
	}
	httpd_close(h);
	return scr;
}

/* connect to the network in WIFI_TXT and serve the page: the screen to go to, or PICK */
static int connect_serve(void)
{
	static const char *lines[] = { "This takes up to a minute.", "", "Back: cancel  \xc2\xb7  Menu: other network" };
	struct wifi_state st;
	char title[160];
	long t0;
	int scr = -1;                              /* -1: not decided yet; PICK is -2 */

	received = deleted = 0;
	snprintf(last, sizeof last, "%s", tr("Waiting for books..."));
	snprintf(title, sizeof title, tr("Connecting to %s"), ssid);
	gfx_status(HEADER, ICON_WIFI, title, lines, 3);
	gfx_hints("Cancel", NULL, "Networks", NULL);
	disp_flush(1);
	logmsg("wifi: connecting to %s", ssid);
	t0 = now_ms();
	if (wifi_start())
		wifi_parse_state("failed script could not start wifi.sh", &st);
	else
		for (;;) {                             /* wifi.sh writes how far it got */
			int c = input_raw(WIFI_POLL_MS), k = c >= 0 ? key_from_code(c) : KNONE;
			wifi_poll(&st);
			if (st.phase != WIFI_CONNECTING)
				break;
			if (k == KBACK || k == KHOME || k == KPOWER || k == KMENU) {
				scr = k == KPOWER ? SCR_POWER : k == KMENU ? PICK : SCR_HOME;
				logmsg("wifi: cancelled while connecting");
				break;
			}
			if (usb_online()) {
				scr = SCR_USB;
				break;
			}
			if (now_ms() - t0 > WIFI_CONNECT_MS) {
				wifi_parse_state("failed timeout no answer from wifi.sh", &st);
				break;
			}
		}
	if (scr == -1 && st.phase == WIFI_READY) {
		logmsg("wifi: connected in %ld ms, address %s", now_ms() - t0, st.ip);
		scr = serve(st.ip);
	}
	wifi_stop();
	if (scr == -1)
		scr = failed(&st);
	logmsg("wifi: off; %d received, %d deleted", received, deleted);
	if (received || deleted)
		browse_rescan();                       /* new and deleted books, like after USB */
	return scr;
}

int transfer_run(void)
{
	int scr = network_name() ? connect_serve() : PICK;

	while (scr == PICK) {                      /* no network yet, or Menu: choose one */
		if ((scr = wifi_pick()) >= 0)
			return scr;
		scr = network_name() ? connect_serve() : SCR_HOME;
	}
	return scr;
}
