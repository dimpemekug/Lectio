/* What the transfer screen reads (src/wifi.c): the state file written by
 * "wifi.sh on" and the network name in .lectio/wifi.txt. */
#include <string.h>
#include "../../src/wifi.h"
#include "../support/check.h"

static void stati_dello_script(void)
{
	struct wifi_state s;

	wifi_parse_state("connecting\n", &s);
	CHECK_EQ_INT(s.phase, WIFI_CONNECTING);
	wifi_parse_state("ready 192.168.3.139\n", &s);
	CHECK_EQ_INT(s.phase, WIFI_READY);
	CHECK_EQ_STR(s.ip, "192.168.3.139");
	wifi_parse_state("failed association\n", &s);
	CHECK_EQ_INT(s.phase, WIFI_FAILED);
	CHECK_EQ_STR(s.step, "association");
	CHECK_EQ_STR(s.msg, "");
	wifi_parse_state("failed configuration the password must be 8 to 63 characters (WPA/WPA2)\n", &s);
	CHECK_EQ_STR(s.step, "configuration");
	CHECK_EQ_STR(s.msg, "the password must be 8 to 63 characters (WPA/WPA2)");
	wifi_parse_state("off\n", &s);
	CHECK_EQ_INT(s.phase, WIFI_OFF);
}

static void stati_vuoti_o_strani(void)
{
	struct wifi_state s;

	wifi_parse_state("", &s);
	CHECK_EQ_INT(s.phase, WIFI_CONNECTING);    /* not written yet */
	wifi_parse_state(NULL, &s);
	CHECK_EQ_INT(s.phase, WIFI_CONNECTING);
	wifi_parse_state("ready\n", &s);           /* no address: not ready */
	CHECK_EQ_INT(s.phase, WIFI_CONNECTING);
	wifi_parse_state("failed\n", &s);
	CHECK_EQ_INT(s.phase, WIFI_FAILED);
	CHECK_EQ_STR(s.step, "");
}

static void nome_della_rete(void)
{
	char ssid[40];

	CHECK(wifi_txt_ssid("# commento\nssid=Linkem_3887E4\npassword=x\n", ssid, sizeof ssid));
	CHECK_EQ_STR(ssid, "Linkem_3887E4");
	CHECK(wifi_txt_ssid("\xef\xbb\xbfssid=Casa Rossi\r\npassword=x\r\n", ssid, sizeof ssid));
	CHECK_EQ_STR(ssid, "Casa Rossi");
	CHECK(!wifi_txt_ssid("ssid=\npassword=\n", ssid, sizeof ssid));   /* the blank file Lectio writes */
	CHECK(!wifi_txt_ssid("password=x", ssid, sizeof ssid));
	CHECK(!wifi_txt_ssid("", ssid, sizeof ssid));
	CHECK(wifi_txt_ssid("ssid=senza a capo", ssid, sizeof ssid));
	CHECK_EQ_STR(ssid, "senza a capo");
}

/* iwlist's answer as the Kindle's wireless_tools 29 writes it */
static const char iwlist[] =
	"wlan0     Scan completed :\n"
	"          Cell 01 - Address: 4C:BA:7D:38:87:E5\n"
	"                    ESSID:\"Linkem_3887E4\"\n"
	"                    Mode:Master\n"
	"                    Frequency:2.422 GHz (Channel 3)\n"
	"                    Quality=40/94  Signal level=-60 dBm  Noise level=-95 dBm\n"
	"                    Encryption key:on\n"
	"                    IE: IEEE 802.11i/WPA2 Version 1\n"
	"                        Group Cipher : CCMP\n"
	"                        Pairwise Ciphers (1) : CCMP\n"
	"                        Authentication Suites (1) : PSK\n"
	"          Cell 02 - Address: 11:22:33:44:55:66\n"
	"                    ESSID:\"Caff\\xC3\\xA8 \\5Cx\"\n"
	"                    Frequency:2.437 GHz (Channel 6)\n"
	"                    Quality=20/94  Signal level=-78 dBm\n"
	"                    Encryption key:off\n"
	"          Cell 03 - Address: 11:22:33:44:55:77\n"
	"                    ESSID:\"Ufficio\"\n"
	"                    Frequency:2.462 GHz (Channel 11)\n"
	"                    Signal level=186/256\n"
	"                    Encryption key:on\n"
	"                    IE: IEEE 802.11i/WPA2 Version 1\n"
	"                        Authentication Suites (1) : 802.1x\n"
	"          Cell 04 - Address: 11:22:33:44:55:88\n"
	"                    ESSID:\"Vecchio\"\n"
	"                    Signal level=-50 dBm\n"
	"                    Encryption key:on\n"
	"          Cell 05 - Address: 11:22:33:44:55:99\n"
	"                    ESSID:\"Casa 5G\"\n"
	"                    Frequency:5.18 GHz (Channel 36)\n"
	"                    Signal level=-40 dBm\n"
	"                    Encryption key:on\n"
	"          Cell 06 - Address: 11:22:33:44:55:aa\n"
	"                    ESSID:\"\"\n"
	"                    Signal level=-45 dBm\n"
	"          Cell 07 - Address: 4C:BA:7D:38:87:E6\n"
	"                    ESSID:\"Linkem_3887E4\"\n"
	"                    Frequency:2.437 GHz (Channel 6)\n"
	"                    Signal level=-80 dBm\n"
	"                    Encryption key:on\n"
	"                    IE: WPA Version 1\n";

static void le_reti_di_iwlist(void)
{
	struct wifi_net n[10];
	int count = wifi_parse_scan(iwlist, n, 10);

	CHECK_EQ_INT(count, 4);                    /* no 5 GHz, no hidden one, Linkem once */
	CHECK_EQ_STR(n[0].ssid, "Vecchio");        /* strongest first */
	CHECK_EQ_INT(n[0].security, WIFI_SEC_WEP);
	CHECK_EQ_STR(n[1].ssid, "Linkem_3887E4");
	CHECK_EQ_INT(n[1].dbm, -60);               /* its stronger access point */
	CHECK_EQ_INT(n[1].mhz, 2422);
	CHECK_EQ_INT(n[1].security, WIFI_SEC_WPA);
	CHECK_EQ_STR(n[2].ssid, "Ufficio");
	CHECK_EQ_INT(n[2].dbm, -70);               /* 186/256: an unsigned byte */
	CHECK_EQ_INT(n[2].security, WIFI_SEC_ENTERPRISE);
	CHECK_EQ_STR(n[3].ssid, "Caff\xc3\xa8 \\x");   /* the bytes of the name, exactly */
	CHECK_EQ_INT(n[3].security, WIFI_SEC_OPEN);
	CHECK_EQ_INT(wifi_parse_scan(iwlist, n, 2), 2);   /* no more than asked for */
	CHECK_EQ_INT(wifi_parse_scan("", n, 10), 0);
	CHECK_EQ_INT(wifi_parse_scan("wlan0     No scan results\n", n, 10), 0);
}

static void le_reti_di_wpa_cli(void)
{
	static const char text[] =
		"bssid / frequency / signal level / flags / ssid\n"
		"4c:ba:7d:38:87:e5\t2422\t186\t[WPA2-PSK-CCMP][WPS]\tLinkem_3887E4\n"
		"11:22:33:44:55:66\t2437\t170\t[ESS]\tBar Sport\n"
		"11:22:33:44:55:77\t2462\t200\t[WPA2-EAP-CCMP]\tUfficio\n"
		"11:22:33:44:55:88\t2412\t160\t[WEP]\tVecchio\n"
		"11:22:33:44:55:99\t5180\t220\t[WPA2-PSK-CCMP]\tCasa 5G\n";
	struct wifi_net n[10];

	CHECK_EQ_INT(wifi_parse_scan(text, n, 10), 4);
	CHECK_EQ_STR(n[0].ssid, "Ufficio");
	CHECK_EQ_INT(n[0].dbm, -56);
	CHECK_EQ_INT(n[0].security, WIFI_SEC_ENTERPRISE);
	CHECK_EQ_STR(n[1].ssid, "Linkem_3887E4");
	CHECK_EQ_INT(n[1].dbm, -70);
	CHECK_EQ_INT(n[1].security, WIFI_SEC_WPA);
	CHECK_EQ_STR(n[2].ssid, "Bar Sport");
	CHECK_EQ_INT(n[2].security, WIFI_SEC_OPEN);
	CHECK_EQ_INT(n[3].security, WIFI_SEC_WEP);
}

static void le_tacche_del_segnale(void)
{
	CHECK_EQ_INT(wifi_bars(-40), 4);
	CHECK_EQ_INT(wifi_bars(-60), 3);
	CHECK_EQ_INT(wifi_bars(-70), 2);
	CHECK_EQ_INT(wifi_bars(-90), 1);
	CHECK_EQ_INT(wifi_bars(-100), 1);
}

static void wifi_txt_scritto_dal_kindle(void)
{
	char text[1024], ssid[40], pass[80];

	CHECK_EQ_INT(wifi_txt_make("Caff\xc3\xa8 Rossi", "pa=ss #1 ", text, sizeof text), 0);
	CHECK(wifi_txt_ssid(text, ssid, sizeof ssid));
	CHECK_EQ_STR(ssid, "Caff\xc3\xa8 Rossi");
	CHECK(wifi_txt_password(text, pass, sizeof pass));
	CHECK_EQ_STR(pass, "pa=ss #1 ");          /* every character kept, spaces too */
	CHECK(strstr(text, "\nssid=Caff\xc3\xa8 Rossi\npassword=pa=ss #1 \n") != NULL);
	CHECK_EQ_INT(wifi_txt_make("", "", text, sizeof text), 0);   /* the blank file */
	CHECK(strstr(text, "\nssid=\npassword=\n") != NULL);
	CHECK(!wifi_txt_ssid(text, ssid, sizeof ssid));
	CHECK_EQ_INT(wifi_txt_make("a\nb", "x", text, sizeof text), -1);
	CHECK_EQ_INT(wifi_txt_make("a", "x\r", text, sizeof text), -1);
	CHECK_EQ_INT(wifi_txt_make("a", "x", text, 20), -1);   /* does not fit */
	CHECK(!wifi_txt_password("ssid=x\n", pass, sizeof pass));
}

static void password_che_wifi_sh_accetta(void)
{
	CHECK_EQ_INT(wifi_password_check("12345678"), 0);
	CHECK_EQ_INT(wifi_password_check("1234567"), -1);
	CHECK_EQ_INT(wifi_password_check(""), -1);
	CHECK_EQ_INT(wifi_password_check("con spazi e {simboli}~"), 0);
	CHECK_EQ_INT(wifi_password_check("123456789012345678901234567890123456789012345678901234567890123"), 0);
	CHECK_EQ_INT(wifi_password_check("1234567890123456789012345678901234567890123456789012345678901234"), 0);   /* 64 hex: a key */
	CHECK_EQ_INT(wifi_password_check("123456789012345678901234567890123456789012345678901234567890123z"), -2);
	CHECK_EQ_INT(wifi_password_check("caff\xc3\xa8" "1234"), -3);
}

int main(void)
{
	RUN("Lo stato scritto da wifi.sh si legge: in corso, pronto, fallito e perché", stati_dello_script);
	RUN("Uno stato vuoto o incompleto vale come «in corso»", stati_vuoti_o_strani);
	RUN("Il nome della rete si legge da wifi.txt, BOM e a capo di Windows compresi", nome_della_rete);
	RUN("Le reti di iwlist: nomi esatti, la più forte per nome, niente 5 GHz né nascoste", le_reti_di_iwlist);
	RUN("Le reti di wpa_cli, quando iwlist non risponde", le_reti_di_wpa_cli);
	RUN("Il segnale in tacche da 1 a 4", le_tacche_del_segnale);
	RUN("wifi.txt scritto dal Kindle si rilegge uguale; vuoto è il modello", wifi_txt_scritto_dal_kindle);
	RUN("La password va bene per wifi.sh: da 8 a 63 caratteri ASCII o 64 cifre esadecimali", password_che_wifi_sh_accetta);
	return test_summary("wifistate");
}
