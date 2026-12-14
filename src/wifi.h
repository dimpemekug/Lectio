/* Wi-Fi on and off for the transfer screen (wifi.c). On the Kindle the work is
 * done by /etc/wifi.sh (rootfs/etc/wifi.sh): "on" in the background, which
 * writes its progress to WIFI_STATE_FILE, "scan" (the networks in range, in
 * WIFI_SCAN_FILE) and "off". On the PC (HOST) Wi-Fi is pretended: ready at once
 * on 127.0.0.1 (LECTIO_WIFI_IP: another address to show), or failed with
 * LECTIO_WIFI_FAIL=step; the networks in range are the iwlist text in the file
 * LECTIO_WIFI_SCAN names (none without it). */
#ifndef WIFI_H
#define WIFI_H
#include <stddef.h>

enum wifi_phase { WIFI_OFF, WIFI_CONNECTING, WIFI_READY, WIFI_FAILED };

struct wifi_state {
	int phase;
	char ip[48];                               /* WIFI_READY */
	char step[24];                             /* WIFI_FAILED: configuration, driver, association, dhcp... */
	char msg[160];                             /* WIFI_FAILED: the script's sentence (English) */
};

/* the rules, tested on the PC */
/* WIFI_STATE_FILE: "connecting", "ready 192.168.1.5" or "failed STEP sentence". */
void wifi_parse_state(const char *text, struct wifi_state *s);
/* The network name in the text of wifi.txt ("ssid=..." lines); 1 if there is one. */
int wifi_txt_ssid(const char *text, char *out, size_t n);

/* A network in range, from "wifi.sh scan" (iwlist's text, or wpa_cli's
 * scan_results when iwlist finds nothing). */
enum wifi_security { WIFI_SEC_OPEN, WIFI_SEC_WPA, WIFI_SEC_WEP, WIFI_SEC_ENTERPRISE };
struct wifi_net {
	char ssid[33];                             /* the name's bytes; never empty */
	int dbm;                                   /* signal; -100 if unknown */
	int mhz;                                   /* 0 if unknown */
	int security;                              /* enum wifi_security; only OPEN and WPA work */
};
/* The networks in text, each name once (its strongest signal), strongest first;
 * hidden ones (no name) and 5 GHz ones left out. Their number (<= max). */
int wifi_parse_scan(const char *text, struct wifi_net *nets, int max);
int wifi_bars(int dbm);                        /* 1 to 4 */

/* The password in the text of wifi.txt ("password=..."); 1 if there is the line. */
int wifi_txt_password(const char *text, char *out, size_t n);
/* The text of wifi.txt for ssid and password, with a comment on top; "" and ""
 * give the blank file to fill in on a computer. -1 if a line break is in one. */
int wifi_txt_make(const char *ssid, const char *password, char *out, size_t n);
/* A password wifi.sh can use for a WPA network: 8 to 63 printable ASCII
 * characters, or a 64-digit hex key. 0 if fine, -1 if too short, -2 too long,
 * -3 with a character outside ASCII. */
int wifi_password_check(const char *password);

/* the backend */
int wifi_start(void);                          /* 0: started; see wifi_poll */
void wifi_poll(struct wifi_state *s);
void wifi_stop(void);                          /* also while still connecting */
/* "wifi.sh scan" in the background: 0 started. wifi_scan_poll: 0 still
 * running, 1 done with *n networks in nets, -1 failed (the step in s). */
int wifi_scan_start(void);
int wifi_scan_poll(struct wifi_net *nets, int max, int *n, struct wifi_state *s);
void wifi_scan_stop(void);                     /* a scan still running: stopped, Wi-Fi off */
/* "wifi.sh time" in the background, for main.c at start: 0 started.
 * wifi_time_poll: 0 still running, 1 the clock was set from the network,
 * -1 failed or not running. wifi_time_stop: a run stopped, Wi-Fi off;
 * wifi_start and wifi_scan_start call it first. On the PC LECTIO_WIFI_TIME=ok
 * pretends it worked (the clock is left as it is); anything else fails. */
int wifi_time_start(void);
int wifi_time_poll(void);
void wifi_time_stop(void);

#endif
