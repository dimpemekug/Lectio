/* Wi-Fi on and off: see wifi.h. */
#include <signal.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <unistd.h>
#include <sys/wait.h>
#include "../config.h"
#include "wifi.h"

void logmsg(const char *fmt, ...);

void wifi_parse_state(const char *text, struct wifi_state *s)
{
	char word[16] = "";
	int n = 0;

	memset(s, 0, sizeof *s);
	s->phase = WIFI_CONNECTING;               /* nothing written yet */
	if (!text || sscanf(text, "%15s%n", word, &n) != 1)
		return;
	text += n;
	while (*text == ' ')
		text++;
	if (!strcmp(word, "ready") && sscanf(text, "%47s", s->ip) == 1)
		s->phase = WIFI_READY;
	else if (!strcmp(word, "failed")) {
		s->phase = WIFI_FAILED;
		if (sscanf(text, "%23s%n", s->step, &n) == 1) {
			text += n;
			while (*text == ' ')
				text++;
			snprintf(s->msg, sizeof s->msg, "%.*s", (int)strcspn(text, "\r\n"), text);
		}
	} else if (!strcmp(word, "off"))
		s->phase = WIFI_OFF;
}

int wifi_txt_ssid(const char *text, char *out, size_t n)
{
	const char *p = text;

	*out = 0;
	if (!strncmp(p, "\xef\xbb\xbf", 3))        /* a BOM from Notepad or TextEdit */
		p += 3;
	while (p && *p) {
		size_t len = strcspn(p, "\r\n");
		if (!strncmp(p, "ssid=", 5) && len > 5) {
			snprintf(out, n, "%.*s", (int)(len - 5), p + 5);
			return 1;
		}
		p += len;
		while (*p == '\r' || *p == '\n')
			p++;
	}
	return 0;
}

/* ---- the networks in range ------------------------------------------------- */

static int hexval(int c)
{
	return c >= '0' && c <= '9' ? c - '0' : c >= 'a' && c <= 'f' ? c - 'a' + 10 :
	       c >= 'A' && c <= 'F' ? c - 'A' + 10 : -1;
}

/* iwlist's ESSID:"..." to bytes: \xHH is a byte, \5C a backslash before an x
 * (iw_essid_escape() of wireless_tools 29); the name ends at the line's last ". */
static void essid_decode(const char *p, const char *end, char *out, size_t n)
{
	size_t len = 0;

	while (p < end && len + 1 < n) {
		if (*p == '\\' && end - p >= 4 && p[1] == 'x' && hexval(p[2]) >= 0 && hexval(p[3]) >= 0) {
			out[len++] = (char)(hexval(p[2]) * 16 + hexval(p[3]));
			p += 4;
		} else if (*p == '\\' && end - p >= 3 && p[1] == '5' && (p[2] == 'C' || p[2] == 'c')) {
			out[len++] = '\\';
			p += 3;
		} else
			out[len++] = *p++;
	}
	out[len] = 0;
	if (strlen(out) != len)
		out[0] = 0;                            /* a NUL byte inside: not usable */
}

/* "Signal level=-60 dBm", "=186/256" (an unsigned byte), "=70/100" (percent) */
static int level_dbm(const char *p)
{
	int v, of;

	p += strcspn(p, "=:");
	if (!*p || sscanf(p + 1, "%d", &v) != 1)
		return -100;
	if (strstr(p, "dBm"))
		return v > 0 ? v - 256 : v;
	if (sscanf(p + 1, "%*d/%d", &of) == 1 && of == 100)
		return v / 2 - 100;
	return v > 127 ? v - 256 : v > 0 ? v / 2 - 100 : v;
}

static void add_net(struct wifi_net *nets, int *n, int max, const struct wifi_net *w)
{
	int i;

	if (!w->ssid[0] || w->mhz > 3000)          /* hidden, or 5 GHz: not for this chip */
		return;
	for (i = 0; i < *n; i++)
		if (!strcmp(nets[i].ssid, w->ssid)) {  /* one name, several access points */
			if (w->dbm > nets[i].dbm)
				nets[i] = *w;
			return;
		}
	if (*n < max)
		nets[(*n)++] = *w;
}

static int by_signal(const void *a, const void *b)
{
	const struct wifi_net *x = a, *y = b;

	return x->dbm != y->dbm ? y->dbm - x->dbm : strcmp(x->ssid, y->ssid);
}

int wifi_parse_scan(const char *text, struct wifi_net *nets, int max)
{
	struct wifi_net w;
	int n = 0, cell = 0, enc = 0, wpa = 0, psk = 0, eap = 0;
	const char *p = text;

	memset(&w, 0, sizeof w);
	while (p && *p) {
		size_t len = strcspn(p, "\n");
		char line[256];
		const char *q;
		snprintf(line, sizeof line, "%.*s", (int)(len < sizeof line ? len : sizeof line - 1), p);
		p += len + (p[len] == '\n');
		for (q = line; *q == ' ' || *q == '\t'; q++)
			;
		if (!strncmp(q, "Cell ", 5)) {          /* iwlist: a new access point */
			if (cell) {
				w.security = !enc ? WIFI_SEC_OPEN : !wpa ? WIFI_SEC_WEP :
				             eap && !psk ? WIFI_SEC_ENTERPRISE : WIFI_SEC_WPA;
				add_net(nets, &n, max, &w);
			}
			memset(&w, 0, sizeof w);
			w.dbm = -100;
			cell = 1, enc = wpa = psk = eap = 0;
		} else if (cell && !strncmp(q, "ESSID:\"", 7)) {
			const char *end = strrchr(q + 7, '"');
			if (end)
				essid_decode(q + 7, end, w.ssid, sizeof w.ssid);
		} else if (cell && !strncmp(q, "Frequency:", 10)) {
			double ghz = atof(q + 10);
			w.mhz = (int)(ghz * 1000 + 0.5);
		} else if (cell && strstr(q, "Signal level")) {
			w.dbm = level_dbm(strstr(q, "Signal level") + 12);
		} else if (cell && !strncmp(q, "Encryption key:", 15)) {
			enc = !strncmp(q + 15, "on", 2);
		} else if (cell && !strncmp(q, "IE:", 3) && (strstr(q, "WPA") || strstr(q, "802.11i"))) {
			wpa = 1;
		} else if (cell && !strncmp(q, "Authentication Suites", 21)) {
			psk |= strstr(q, "PSK") != NULL;
			eap |= strstr(q, "802.1x") != NULL;
		} else if (!cell && strlen(q) > 17 && q[2] == ':' && q[5] == ':' && q[17] == '\t') {
			/* wpa_cli scan_results: bssid, frequency, level, flags, ssid (tabs) */
			char *f[5], *t = line;
			int i;
			for (i = 0; i < 5; i++) {
				f[i] = t;
				t = i < 4 ? strchr(t, '\t') : NULL;
				if (i < 4 && !t)
					break;
				if (t)
					*t++ = 0;
			}
			if (i < 5)
				continue;
			memset(&w, 0, sizeof w);
			w.mhz = atoi(f[1]);
			w.dbm = atoi(f[2]);                /* wext: an unsigned byte, 186 = -70 dBm */
			if (w.dbm > 127)
				w.dbm -= 256;
			w.security = strstr(f[3], "WPA") ? (strstr(f[3], "PSK") ? WIFI_SEC_WPA : WIFI_SEC_ENTERPRISE) :
			             strstr(f[3], "WEP") ? WIFI_SEC_WEP : WIFI_SEC_OPEN;
			snprintf(w.ssid, sizeof w.ssid, "%s", f[4]);
			add_net(nets, &n, max, &w);
		}
	}
	if (cell) {
		w.security = !enc ? WIFI_SEC_OPEN : !wpa ? WIFI_SEC_WEP : eap && !psk ? WIFI_SEC_ENTERPRISE : WIFI_SEC_WPA;
		add_net(nets, &n, max, &w);
	}
	qsort(nets, n, sizeof *nets, by_signal);
	return n;
}

int wifi_bars(int dbm)
{
	return dbm >= -55 ? 4 : dbm >= -65 ? 3 : dbm >= -75 ? 2 : 1;
}

/* ---- wifi.txt ------------------------------------------------------------------ */

int wifi_txt_password(const char *text, char *out, size_t n)
{
	const char *p = text;

	*out = 0;
	if (!strncmp(p, "\xef\xbb\xbf", 3))
		p += 3;
	while (p && *p) {
		size_t len = strcspn(p, "\r\n");
		if (!strncmp(p, "password=", 9)) {
			snprintf(out, n, "%.*s", (int)(len - 9), p + 9);
			return 1;
		}
		p += len;
		while (*p == '\r' || *p == '\n')
			p++;
	}
	return 0;
}

int wifi_txt_make(const char *ssid, const char *password, char *out, size_t n)
{
	int len;

	if (strpbrk(ssid, "\r\n") || strpbrk(password, "\r\n"))
		return -1;
	len = snprintf(out, n,
		"# Lectio: the Wi-Fi network for sending books (Home > Wi-Fi transfer).\n"
		"# Choose it on the Kindle (Menu on that screen), or write the network name\n"
		"# after ssid= and its password after password=, with nothing around the =\n"
		"# sign. No password: an open network. The Kindle 4 sees 2.4 GHz networks only.\n"
		"ssid=%s\n"
		"password=%s\n", ssid, password);
	return len < 0 || (size_t)len >= n ? -1 : 0;
}

int wifi_password_check(const char *password)
{
	size_t len = strlen(password), i, hex = 0;

	for (i = 0; i < len; i++) {
		unsigned char c = (unsigned char)password[i];
		if (c < 32 || c > 126)
			return -3;
		hex += hexval(c) >= 0;
	}
	if (len == 64 && hex == 64)
		return 0;
	return len < 8 ? -1 : len > 63 ? -2 : 0;
}

/* the whole of a small file, or NULL */
static char *slurp(const char *path)
{
	FILE *f = fopen(path, "r");
	char *buf;
	size_t len;

	if (!f)
		return NULL;
	buf = malloc(65536);
	len = buf ? fread(buf, 1, 65535, f) : 0;
	fclose(f);
	if (buf)
		buf[len] = 0;
	return buf;
}

#ifdef HOST

static struct wifi_state host;
static int host_time;                          /* "wifi.sh time" pretended to run */

int wifi_time_start(void)
{
	host_time = 1;
	printf("[wifi time]\n");
	fflush(stdout);
	return 0;
}

int wifi_time_poll(void)
{
	const char *ok = getenv("LECTIO_WIFI_TIME");

	if (!host_time)
		return -1;
	host_time = 0;
	return ok && !strcmp(ok, "ok") ? 1 : -1;
}

void wifi_time_stop(void)
{
	if (!host_time)
		return;
	host_time = 0;
	printf("[wifi time stopped]\n");
	fflush(stdout);
}

int wifi_scan_start(void)
{
	wifi_time_stop();
	printf("[wifi scan]\n");
	fflush(stdout);
	return 0;
}

int wifi_scan_poll(struct wifi_net *nets, int max, int *n, struct wifi_state *s)
{
	const char *path = getenv("LECTIO_WIFI_SCAN"), *fail = getenv("LECTIO_WIFI_FAIL");
	char *text;

	*n = 0;
	if (fail && !strcmp(fail, "scan")) {
		wifi_parse_state("failed driver pretended by LECTIO_WIFI_FAIL", s);
		return -1;
	}
	if (path && (text = slurp(path))) {
		*n = wifi_parse_scan(text, nets, max);
		free(text);
	}
	return 1;
}

void wifi_scan_stop(void) { }

int wifi_start(void)
{
	const char *fail = getenv("LECTIO_WIFI_FAIL"), *ip = getenv("LECTIO_WIFI_IP");
	char text[200];

	wifi_time_stop();
	if (fail && *fail)
		snprintf(text, sizeof text, "failed %s pretended by LECTIO_WIFI_FAIL", fail);
	else                                       /* LECTIO_WIFI_IP: the address shown (screenshots) */
		snprintf(text, sizeof text, "ready %s", ip && *ip ? ip : "127.0.0.1");
	wifi_parse_state(text, &host);
	printf("[wifi on]\n");
	fflush(stdout);
	return 0;
}

void wifi_poll(struct wifi_state *s) { *s = host; }

void wifi_stop(void)
{
	host.phase = WIFI_OFF;
	printf("[wifi off]\n");
	fflush(stdout);
}

#else

static pid_t on_pid;                           /* "wifi.sh on", while it runs */
static pid_t scan_pid;                         /* "wifi.sh scan", while it runs */
static pid_t time_pid;                         /* "wifi.sh time", while it runs */

static pid_t script(const char *what)
{
	pid_t pid = fork();

	if (pid == 0) {
		execl("/bin/sh", "sh", WIFI_SCRIPT, what, (char *)NULL);
		_exit(127);
	}
	return pid;
}

int wifi_time_start(void)
{
	unlink(WIFI_STATE_FILE);
	time_pid = script("time");
	return time_pid > 0 ? 0 : -1;
}

int wifi_time_poll(void)
{
	char *text;
	int st, ok;

	if (time_pid <= 0)
		return -1;
	if (waitpid(time_pid, &st, WNOHANG) != time_pid)
		return 0;
	time_pid = 0;                              /* done, and Wi-Fi is off again */
	text = slurp(WIFI_STATE_FILE);
	ok = text && !strncmp(text, "timed", 5);
	free(text);
	return ok ? 1 : -1;
}

void wifi_time_stop(void)
{
	if (time_pid <= 0)
		return;
	kill(time_pid, SIGTERM);
	waitpid(time_pid, NULL, 0);
	time_pid = 0;
	if (system("sh " WIFI_SCRIPT " off"))
		logmsg("wifi: wifi.sh off failed");
}

int wifi_scan_start(void)
{
	wifi_time_stop();
	unlink(WIFI_STATE_FILE);
	unlink(WIFI_SCAN_FILE);
	scan_pid = script("scan");
	return scan_pid > 0 ? 0 : -1;
}

int wifi_scan_poll(struct wifi_net *nets, int max, int *n, struct wifi_state *s)
{
	char *text;
	int st;

	*n = 0;
	if (scan_pid <= 0 || waitpid(scan_pid, &st, WNOHANG) != scan_pid)
		return scan_pid > 0 ? 0 : -1;
	scan_pid = 0;                              /* done, and Wi-Fi is off again */
	text = slurp(WIFI_STATE_FILE);
	if (!text || strncmp(text, "scanned", 7)) {
		wifi_parse_state(text && !strncmp(text, "failed", 6) ? text : "failed script no answer from wifi.sh scan", s);
		free(text);
		return -1;
	}
	free(text);
	if ((text = slurp(WIFI_SCAN_FILE))) {
		*n = wifi_parse_scan(text, nets, max);
		free(text);
	}
	return 1;
}

void wifi_scan_stop(void)
{
	if (scan_pid <= 0)
		return;
	kill(scan_pid, SIGTERM);
	waitpid(scan_pid, NULL, 0);
	scan_pid = 0;
	if (system("sh " WIFI_SCRIPT " off"))
		logmsg("wifi: wifi.sh off failed");
}

int wifi_start(void)
{
	pid_t pid;

	wifi_time_stop();
	unlink(WIFI_STATE_FILE);
	if ((pid = script("on")) < 0)
		return -1;
	on_pid = pid;
	return 0;
}

void wifi_poll(struct wifi_state *s)
{
	char text[256];
	FILE *f = fopen(WIFI_STATE_FILE, "r");
	int st;

	text[0] = 0;
	if (f) {
		if (!fgets(text, sizeof text, f))
			text[0] = 0;
		fclose(f);
	}
	wifi_parse_state(text, s);
	if (on_pid > 0 && waitpid(on_pid, &st, WNOHANG) == on_pid) {
		on_pid = 0;                            /* done: its last word is in the file */
		if (s->phase == WIFI_CONNECTING) {
			wifi_parse_state("failed script wifi.sh stopped without an answer", s);
			logmsg("wifi: wifi.sh on ended with status %d and no state", st);
		}
	}
}

void wifi_stop(void)
{
	if (on_pid > 0) {                          /* still connecting: stop it first */
		kill(on_pid, SIGTERM);
		waitpid(on_pid, NULL, 0);
		on_pid = 0;
	}
	if (system("sh " WIFI_SCRIPT " off"))
		logmsg("wifi: wifi.sh off failed");
}

#endif
