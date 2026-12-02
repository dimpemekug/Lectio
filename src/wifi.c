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

#ifdef HOST

static struct wifi_state host;

int wifi_start(void)
{
	const char *fail = getenv("LECTIO_WIFI_FAIL");
	char text[200];

	if (fail && *fail)
		snprintf(text, sizeof text, "failed %s pretended by LECTIO_WIFI_FAIL", fail);
	else
		snprintf(text, sizeof text, "ready 127.0.0.1");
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

int wifi_start(void)
{
	pid_t pid;

	unlink(WIFI_STATE_FILE);
	if ((pid = fork()) < 0)
		return -1;
	if (pid == 0) {
		execl("/bin/sh", "sh", WIFI_SCRIPT, "on", (char *)NULL);
		_exit(127);
	}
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
