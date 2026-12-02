/* Wi-Fi on and off for the transfer screen (wifi.c). On the Kindle the work is
 * done by /etc/wifi.sh (rootfs/etc/wifi.sh): "on" in the background, which
 * writes its progress to WIFI_STATE_FILE, and "off". On the PC (HOST) Wi-Fi is
 * pretended: ready at once on 127.0.0.1, or failed with LECTIO_WIFI_FAIL=step. */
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

/* the backend */
int wifi_start(void);                          /* 0: started; see wifi_poll */
void wifi_poll(struct wifi_state *s);
void wifi_stop(void);                          /* also while still connecting */

#endif
