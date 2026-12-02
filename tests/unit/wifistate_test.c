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

int main(void)
{
	RUN("Lo stato scritto da wifi.sh si legge: in corso, pronto, fallito e perché", stati_dello_script);
	RUN("Uno stato vuoto o incompleto vale come «in corso»", stati_vuoti_o_strani);
	RUN("Il nome della rete si legge da wifi.txt, BOM e a capo di Windows compresi", nome_della_rete);
	return test_summary("wifistate");
}
