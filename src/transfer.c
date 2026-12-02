/* Home -> Wi-Fi transfer: Wi-Fi on (wifi.c), the address of a web page that
 * sends books to the books folder (httpd.c), Wi-Fi off when leaving, after
 * WIFI_IDLE_MS without use, or when the USB cable comes. The network is the
 * one written in WIFI_TXT on a computer. */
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

static char ssid[96], url[64], last[320];
static int received, deleted;

static long now_ms(void)
{
	struct timespec t;

	clock_gettime(CLOCK_MONOTONIC, &t);
	return t.tv_sec * 1000L + t.tv_nsec / 1000000;
}

/* the network in WIFI_TXT; without the file, one to fill in is written */
static int network_name(void)
{
	static const char blank[] =
		"# Lectio: the Wi-Fi network for sending books (Home > Wi-Fi transfer).\n"
		"# Write the network name after ssid= and its password after password=,\n"
		"# with nothing around the = sign. No password: an open network.\n"
		"# The Kindle 4 sees 2.4 GHz networks only.\n"
		"ssid=\n"
		"password=\n";
	char *text = file_read(WIFI_TXT);
	int ok;

	if (!text) {
		FILE *f = fopen(WIFI_TXT, "w");
		if (f) {
			fputs(blank, f);
			fclose(f);
		}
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

static int no_network(void)
{
	const char *lines[] = {
		"Connect the Kindle to a computer and open .lectio/wifi.txt",
		"on its drive: write the network name after ssid=",
		"and its password after password=, then come back here.",
		"The Kindle 4 sees 2.4 GHz networks only.",
	};

	gfx_status(HEADER, ICON_WIFI, "No Wi-Fi network yet", lines, 4);
	gfx_hints("Home", NULL, NULL, NULL);
	disp_flush(1);
	return leave(key_wait());
}

static int failed(const struct wifi_state *st)
{
	char title[160], detail[200] = "";
	const char *lines[4] = { "", detail, "", "Details: .lectio/wifi-log.txt" };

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
	gfx_hints("Home", NULL, NULL, NULL);
	disp_flush(1);
	return leave(key_wait());
}

/* the page's address, large in the tile, and what happened so far */
static void draw_ready(int full)
{
	char title[160], counts[96], room[64] = "";
	const char *lines[5] = { last, counts, room, "",
	                         "Wi-Fi goes off after 10 minutes without use" };
	int ty = UI_HEADER_H, mid = ty + UI_STATUS_TILE_H / 2, w = SCREEN_W - 2 * UI_SIDE - 40, px = 40;
	const char *open = tr("Open this address in a browser"), *same = tr("on a phone or computer on the same Wi-Fi");
	struct statvfs v;

	snprintf(title, sizeof title, tr("Connected to %s"), ssid);
	snprintf(counts, sizeof counts, tr("Received: %d  \xc2\xb7  Deleted: %d"), received, deleted);
	if (!statvfs(USERSTORE_MNT, &v))
		snprintf(room, sizeof room, tr("Free space: %ld MB"),
		         (long)((unsigned long long)v.f_bavail * v.f_frsize / 1048576));
	gfx_status(HEADER, -1, title, lines, 5);
	while (px > 24 && gfx_text_w_bold(url, px) > w)
		px -= 2;
	gfx_text_fit(UI_SIDE + (SCREEN_W - 2 * UI_SIDE - gfx_text_w(open, UI_ROW_PX)) / 2, mid - 46,
	             UI_ROW_PX, 0, open, w);
	gfx_text_bold((SCREEN_W - gfx_text_w_bold(url, px)) / 2, mid + px / 3, px, 0, url);
	gfx_text_fit(UI_SIDE + (SCREEN_W - 2 * UI_SIDE - gfx_text_w(same, UI_ROW_PX)) / 2, mid + 58,
	             UI_ROW_PX, 0, same, w);
	gfx_hints("Stop", NULL, NULL, NULL);
	disp_update(full);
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

/* the page is up until a key, the cable or WIFI_IDLE_MS without use */
static int serve(const char *ip)
{
	static const struct httpd_hooks hooks = { on_receiving, on_received, on_deleting, NULL };
	struct httpd h;
	int port = WIFI_PORT, scr = -1;
	long used = now_ms();
#ifdef HOST
	const char *p = getenv("LECTIO_WIFI_PORT");
	if (p)
		port = atoi(p);
#endif
	if (httpd_open(&h, port, BOOKS_DIR, &hooks)) {
		const char *lines[] = { "Wi-Fi is on, but the web page could not start." };
		logmsg("wifi: no web server on port %d", port);
		gfx_status(HEADER, ICON_WIFI, "Something went wrong", lines, 1);
		disp_flush(1);
		return leave(key_wait());
	}
	if (h.port == 80)
		snprintf(url, sizeof url, "http://%s", ip);
	else
		snprintf(url, sizeof url, "http://%s:%d", ip, h.port);
	draw_ready(1);
#ifdef HOST
	printf("[wifi http %d]\n", h.port);       /* for tests/e2e: where to connect */
	fflush(stdout);
#endif
	while (scr < 0) {
		int c, k;
		if (httpd_poll(&h, WIFI_POLL_MS) > 0)
			used = now_ms();
		if ((c = input_raw(0)) >= 0) {
			used = now_ms();
			k = key_from_code(c);
			if (k == KBACK || k == KHOME)
				scr = SCR_HOME;
			else if (k == KPOWER)
				scr = SCR_POWER;
		}
		if (usb_online())
			scr = SCR_USB;
		else if (now_ms() - used > WIFI_IDLE_MS) {
			logmsg("wifi: off after %d minutes without use", WIFI_IDLE_MS / 60000);
			scr = SCR_HOME;
		}
	}
	httpd_close(&h);
	return scr;
}

int transfer_run(void)
{
	static const char *lines[] = { "This takes up to a minute.", "", "Back: cancel" };
	struct wifi_state st;
	char title[160];
	long t0;
	int scr = -1;

	if (!network_name())
		return no_network();
	received = deleted = 0;
	snprintf(last, sizeof last, "%s", tr("Waiting for books..."));
	snprintf(title, sizeof title, tr("Connecting to %s"), ssid);
	gfx_status(HEADER, ICON_WIFI, title, lines, 3);
	gfx_hints("Cancel", NULL, NULL, NULL);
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
			if (k == KBACK || k == KHOME || k == KPOWER) {
				scr = k == KPOWER ? SCR_POWER : SCR_HOME;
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
	if (scr < 0 && st.phase == WIFI_READY) {
		logmsg("wifi: connected in %ld ms, address %s", now_ms() - t0, st.ip);
		scr = serve(st.ip);
	}
	wifi_stop();
	if (scr < 0)
		scr = failed(&st);
	logmsg("wifi: off; %d received, %d deleted", received, deleted);
	if (received || deleted)
		browse_rescan();                       /* new and deleted books, like after USB */
	return scr;
}
