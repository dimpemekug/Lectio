/* Suspend diagnostics (src/suspend.c): the mode's word, the marker file's
 * text and the kernel's messages of the last suspend. */
#include <stdio.h>
#include <string.h>
#include "../../src/settings.h"
#include "../../src/suspend.h"
#include "../support/check.h"

static void parola_per_ogni_modo(void)
{
	CHECK(suspend_state(SLEEP_OFF) == NULL);
	CHECK_EQ_STR(suspend_state(SLEEP_MEM), "mem");
	CHECK(suspend_state(2) == NULL);                        /* the standby of a test version */
	CHECK(suspend_state(SLEEP_MODES) == NULL);
	CHECK(suspend_state(-1) == NULL);
}

static void il_segno_si_rilegge_uguale(void)
{
	char text[32], state[16];
	long when = 0;

	CHECK(suspend_mark_format(text, sizeof text, "standby", 1765640000) == 0);
	CHECK_EQ_STR(text, "standby 1765640000\n");
	CHECK(suspend_mark_parse(text, state, sizeof state, &when) == 0);
	CHECK_EQ_STR(state, "standby");
	CHECK(when == 1765640000);
	CHECK(suspend_mark_format(text, 8, "mem", 1765640000) == -1);   /* too small: refused */
}

static void un_segno_rovinato_non_vale(void)
{
	char state[16];
	long when;

	CHECK(suspend_mark_parse("", state, sizeof state, &when) == -1);
	CHECK(suspend_mark_parse(NULL, state, sizeof state, &when) == -1);
	CHECK(suspend_mark_parse("mem\n", state, sizeof state, &when) == -1);
	CHECK(suspend_mark_parse("disk 1765640000\n", state, sizeof state, &when) == -1);
	CHECK(suspend_mark_parse("standby 1765640000", state, 4, &when) == -1);   /* no room */
}

/* As the Kindle's 2.6.31 kernel writes it: two suspends, the last one with
 * the lines up to its resume. */
static const char *klog =
	"<6>usb 1-1: new device\n"
	"<6>PM: Syncing filesystems ... done.\n"
	"<4>Freezing user space processes ... (elapsed 0.01 seconds) done.\n"
	"<4>Restarting tasks ... done.\n"
	"<6>mxc_epdc_fb: blank\n"
	"<6>PM: Syncing filesystems ... done.\n"
	"<4>Freezing user space processes ... (elapsed 0.02 seconds) done.\n"
	"<4>Restarting tasks ... done.\n";

static void dal_log_del_kernel_solo_l_ultima(void)
{
	const char *p = klog_last_suspend(klog, strlen(klog));

	CHECK(p != NULL);
	CHECK(p && !strncmp(p, "<6>PM: Syncing filesystems", 26));        /* from the start of its line */
	CHECK(p && strstr(p, "elapsed 0.02") && !strstr(p, "elapsed 0.01"));
}

static void senza_sospensioni_nel_log(void)
{
	const char *none = "<6>usb 1-1: new device\n<6>yoshibutton: pressed\n";

	CHECK(klog_last_suspend(none, strlen(none)) == NULL);
	CHECK(klog_last_suspend(NULL, 0) == NULL);
	CHECK(klog_last_suspend("PM: Sync", 8) == NULL);                   /* cut short */
	CHECK(klog_last_suspend("PM: Syncing filesystems", 23) != NULL);   /* first line, no newline */
}

int main(void)
{
	puts("suspend_test");
	RUN("Ogni modo di sospensione ha la sua parola per il kernel, spento nessuna", parola_per_ogni_modo);
	RUN("Il segno di sospensione si scrive e si rilegge uguale", il_segno_si_rilegge_uguale);
	RUN("Un segno vuoto o rovinato non conta come sospensione rimasta a metà", un_segno_rovinato_non_vale);
	RUN("Dal log del kernel si prende solo l'ultima sospensione", dal_log_del_kernel_solo_l_ultima);
	RUN("Senza sospensioni nel log del kernel non si prende nulla", senza_sospensioni_nel_log);
	return test_summary("suspend_test");
}
