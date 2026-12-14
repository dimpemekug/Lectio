/* Home -> Wi-Fi transfer -> choosing the network on the Kindle: look for the
 * networks in range ("wifi.sh scan"), list them by signal, type the password
 * on the on-screen keyboard (osk.c), and write WIFI_TXT, the same file a
 * computer can edit. The password goes only to that file, never to the log. */
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <time.h>
#include "lectio.h"
#include "osk.h"
#include "wifi.h"

void logmsg(const char *fmt, ...);

#define HEADER     "Wi-Fi transfer"
#define PICK_SAVED (-1)                        /* a network is in WIFI_TXT: connect */
#define PICK_AGAIN (-2)                        /* look for networks again */
#define PICK_LIST  (-3)                        /* back to the list */

static struct wifi_net nets[WIFI_NETS_MAX];
static int n_nets;
static char saved_ssid[96], saved_pass[OSK_MAX + 1];

static long now_ms(void)
{
	struct timespec t;

	clock_gettime(CLOCK_MONOTONIC, &t);
	return t.tv_sec * 1000L + t.tv_nsec / 1000000;
}

static int leave(int key)
{
	return key == KPOWER ? SCR_POWER : key == KNONE ? SCR_USB : SCR_HOME;
}

static void read_saved(void)
{
	char *text = file_read(WIFI_TXT);

	saved_ssid[0] = saved_pass[0] = 0;
	if (text) {
		wifi_txt_ssid(text, saved_ssid, sizeof saved_ssid);
		wifi_txt_password(text, saved_pass, sizeof saved_pass);
		free(text);
	}
}

/* a network name for the screen: control characters as '?' */
static void shown_name(const char *in, char *out, size_t n)
{
	size_t i;

	for (i = 0; in[i] && i + 1 < n; i++)
		out[i] = (unsigned char)in[i] < 32 || in[i] == 127 ? '?' : in[i];
	out[i] = 0;
}

static int save(const char *ssid, const char *password)
{
	char text[1024], name[96];

	shown_name(ssid, name, sizeof name);
	if (wifi_txt_make(ssid, password, text, sizeof text) || file_put(WIFI_TXT, text)) {
		const char *lines[] = { "The network could not be saved in .lectio/wifi.txt." };
		int key;
		logmsg("wifi: could not write %s", WIFI_TXT);
		key = gfx_info("Something went wrong", lines, 1);
		return key == KPOWER || key == KNONE ? leave(key) : PICK_LIST;
	}
	logmsg("wifi: network chosen on the Kindle: %s (%s)", name, *password ? "with password" : "open");
	return PICK_SAVED;
}

/* ---- looking for networks ------------------------------------------------------- */

static int search(void)
{
	static const char *lines[] = { "This takes a few seconds.", "", "Back: cancel" };
	struct wifi_state st;
	long t0 = now_ms();
	int r = -1, key;

	gfx_status(HEADER, ICON_WIFI, "Looking for networks", lines, 3);
	gfx_hints("Cancel", NULL, NULL, NULL);
	disp_flush(1);
	logmsg("wifi: looking for networks");
	n_nets = 0;
	if (wifi_scan_start())
		wifi_parse_state("failed script could not start wifi.sh", &st);
	else
		for (;;) {
			int c = input_raw(WIFI_POLL_MS), k = c >= 0 ? key_from_code(c) : KNONE;
			if ((r = wifi_scan_poll(nets, WIFI_NETS_MAX, &n_nets, &st)) != 0)
				break;
			if (k == KBACK || k == KHOME || k == KPOWER) {
				wifi_scan_stop();
				logmsg("wifi: search cancelled");
				return k == KPOWER ? SCR_POWER : SCR_HOME;
			}
			if (usb_online()) {
				wifi_scan_stop();
				return SCR_USB;
			}
			if (now_ms() - t0 > WIFI_SCAN_MS) {
				wifi_scan_stop();
				wifi_parse_state("failed timeout no answer from wifi.sh scan", &st);
				r = -1;
				break;
			}
		}
	if (r > 0) {
		logmsg("wifi: %d networks in range in %ld ms", n_nets, now_ms() - t0);
		return PICK_LIST;
	}
	{
		const char *fail[] = { "The Wi-Fi of the Kindle did not start.", "", "Details: .lectio/wifi-scan-log.txt" };
		logmsg("wifi: search failed at %s", st.step);
		gfx_status(HEADER, ICON_WIFI, "Could not look for networks", fail, 3);
		gfx_hints("Home", "Again", NULL, NULL);
		disp_flush(1);
		key = key_wait();
		return key == KOK ? PICK_AGAIN : leave(key);
	}
}

/* ---- the list --------------------------------------------------------------------- */

#define LIST_TOP    (UI_HEADER_H + 4)
#define LIST_ROWS   ((SCREEN_H - UI_HINTS_H - 26 - LIST_TOP) / UI_ROW_H)

static const char *security_name(int sec)
{
	switch (sec) {
	case WIFI_SEC_OPEN: return "Open network";
	case WIFI_SEC_WPA:  return "Password";
	case WIFI_SEC_WEP:  return "WEP: not supported";
	default:            return "Company login: not supported";
	}
}

/* four bars ending at x_right, standing on base */
static void bars(int x_right, int base, int n, int gray)
{
	int i;

	for (i = 0; i < 4; i++) {
		int h = 8 + 6 * i, x = x_right - (4 - i) * 11;
		if (i < n)
			gfx_fill(x, base - h, 7, h, gray);
		else
			gfx_frame(x, base - h, 7, h, 1, gray);
	}
}

static void draw_list(int sel, int full)
{
	int n = n_nets + 2, first = sel / LIST_ROWS * LIST_ROWS, i, y = LIST_TOP;
	int x = UI_SIDE - 8, w = SCREEN_W - 2 * (UI_SIDE - 8), h = UI_ROW_H - 6;
	char sub[128], name[96], foot[32];

	gfx_fill(0, 0, SCREEN_W, SCREEN_H, 255);
	gfx_header("Choose a network");
	for (i = first; i < n && i < first + LIST_ROWS; i++, y += UI_ROW_H) {
		int fg = i == sel ? 255 : 0;
		if (i >= n_nets) {
			gfx_row(x, y, w, h, i == n_nets ? "Other network..." : "Search again",
			        i == n_nets ? "A hidden network: type its name" : NULL, NULL, i == sel);
			continue;
		}
		if (CODEX) {                           /* like gfx_row: a ribbon, roman names */
			fg = 0;
			if (i == sel)
				gfx_ribbon(x + 2, y + 2, h - 4, 0);
		} else if (i == sel)
			gfx_shape(x, y, w, h, UI_ROW_R, 0);
		else if (TACTICAL)                    /* like gfx_row: a hairline */
			gfx_fill(x + 10, y + h + 2, w - 20, 1, 0);
		shown_name(nets[i].ssid, name, sizeof name);
		gfx_text_fit_as_is(x + 16 + 6 * CODEX, y + h / 2 - 2, UI_ROW_PX + TACTICAL + 2 * CODEX, fg, name,
		                   w - 32 - 60, gfx_theme == LOOK_CLASSIC);
		if (!strcmp(nets[i].ssid, saved_ssid))
			snprintf(sub, sizeof sub, "%s  \xc2\xb7  %s", tr(security_name(nets[i].security)), tr("Saved"));
		else
			snprintf(sub, sizeof sub, "%s", tr(security_name(nets[i].security)));
		gfx_text_fit_as_is(x + 16 + 6 * CODEX, y + h / 2 + UI_SMALL_PX + 4, UI_SMALL_PX, fg, sub, w - 32 - 60, 0);
		bars(x + w - 14, y + h / 2 + 13, wifi_bars(nets[i].dbm), fg);
	}
	if (!n_nets) {
		gfx_text(UI_SIDE, y + 30, UI_ROW_PX - 2, 0, "No network found nearby.");
		gfx_text(UI_SIDE, y + 30 + UI_ROW_PX + 10, UI_ROW_PX - 2, 0, "The Kindle 4 sees 2.4 GHz networks only.");
	}
	if (n > LIST_ROWS) {
		snprintf(foot, sizeof foot, "%d / %d", first / LIST_ROWS + 1, (n + LIST_ROWS - 1) / LIST_ROWS);
		gfx_text((SCREEN_W - gfx_text_w(foot, UI_SMALL_PX)) / 2, SCREEN_H - UI_HINTS_H - 8, UI_SMALL_PX, 0, foot);
	}
	gfx_hints("Home", "Choose", "Search", "Home");
	disp_update(full);
}

/* ---- the keyboard ----------------------------------------------------------------- */

#define KB_TOP     392
#define KB_ROW     70                          /* pitch of the rows; keys are 62 high */
#define KB_KEY_H   62
#define KB_PITCH   57                          /* character keys: 52 wide */
#define KB_X       ((SCREEN_W - (OSK_COLS - 1) * KB_PITCH - 52) / 2)
#define KB_ACT_W   105
#define KB_ACT_P   115

static void key_box(int x, int y, int w, const char *label, int as_is, int selected)
{
	int fg = selected ? 255 : 0, px = as_is ? 26 : UI_ROW_PX;
	int tw = as_is ? gfx_text_w_as_is(label, px, 1) : gfx_text_w_bold(label, px);

	if (selected)
		gfx_shape(x, y, w, KB_KEY_H, 12, 0);
	else
		gfx_shape_box(x, y, w, KB_KEY_H, 12, 2, 0, 255);
	if (as_is)
		gfx_text_fit_as_is(x + (w - tw) / 2, y + KB_KEY_H / 2 + px / 3, px, fg, label, w - 6, 1);
	else
		gfx_text_fit_bold(x + (w - (tw < w - 8 ? tw : w - 8)) / 2, y + KB_KEY_H / 2 + px / 3, px, fg, label, w - 8);
}

static void draw_keyboard(const struct osk *k, const char *title, const char *note, int full)
{
	int fx = UI_SIDE, fy = 118, fw = SCREEN_W - 2 * UI_SIDE, fh = 66, px = 28, r, c;
	char shown[OSK_MAX + 1];
	const char *tail;

	gfx_fill(0, 0, SCREEN_W, SCREEN_H, 255);
	gfx_header(HEADER);
	gfx_text_fit_as_is(UI_SIDE + 4, 98, UI_TITLE_PX - 2, 0, title, SCREEN_W - 2 * UI_SIDE - 8, 1);
	gfx_shape_box(fx, fy, fw, fh, 14, 3, 0, 255);
	if (k->hidden) {
		size_t i, len = strlen(k->text);
		for (i = 0; i < len; i++)
			shown[i] = '*';
		shown[len] = 0;
	} else
		snprintf(shown, sizeof shown, "%s", k->text);
	tail = shown;                              /* a long text: its end, where one types */
	while (*tail && gfx_text_w_as_is(tail, px, 0) > fw - 44) {
		tail++;
		while ((*tail & 0xC0) == 0x80)
			tail++;
	}
	gfx_text_fit_as_is(fx + 18, fy + fh / 2 + px / 3, px, 0, tail, fw - 36, 0);
	gfx_fill(fx + 20 + gfx_text_w_as_is(tail, px, 0), fy + 14, 3, fh - 28, 0);   /* the cursor */
	if (note && *note)
		gfx_text_fit(UI_SIDE + 4, fy + fh + 34, UI_ROW_PX - 2, 0, note, SCREEN_W - 2 * UI_SIDE - 8);
	gfx_text_fit(UI_SIDE + 4, fy + fh + 82, UI_SMALL_PX + 1, 0,
	             "Page back: delete  \xc2\xb7  Page forward: other keys", SCREEN_W - 2 * UI_SIDE - 8);
	gfx_text_fit(UI_SIDE + 4, fy + fh + 82 + UI_SMALL_PX + 12, UI_SMALL_PX + 1, 0,
	             "Menu: hide or show what you type", SCREEN_W - 2 * UI_SIDE - 8);
	for (r = 0; r < OSK_ROWS; r++) {
		const char *row = osk_row(k->page, r);
		for (c = 0; row[c]; c++) {
			char ch[2] = { row[c], 0 };
			key_box(KB_X + c * KB_PITCH, KB_TOP + r * KB_ROW, 52, ch, 1, k->row == r && k->col == c);
		}
	}
	for (c = 0; c < OSK_ACTS; c++)
		key_box(KB_X + c * KB_ACT_P, KB_TOP + OSK_ROWS * KB_ROW, KB_ACT_W, osk_act_label(k, c), 0,
		        k->row == OSK_ROWS && k->col == c);
	gfx_hints("Cancel", "Type", k->hidden ? "Show" : "Hide", "Home");
	disp_update(full);
}

/* Type into out (at most max bytes, starting from start). password: checked
 * as wifi.sh wants it, empty allowed if may_be_empty. PICK_SAVED when typed,
 * PICK_LIST for Back, or the screen to go to. */
static int type_text(const char *title, const char *start, int max, int password, int may_be_empty,
                     char *out, size_t n)
{
	struct osk k;
	char err[160] = "";
	const char *note = password ? (may_be_empty ? "No password: leave it empty for an open network"
	                                            : "8 to 63 characters, as written on the router")
	                            : "As it is written, capitals included";
	int full = 1, key;

	osk_init(&k, start, max);
	for (;;) {
		draw_keyboard(&k, title, *err ? err : tr(note), full);
		full = 0;
		key = key_wait();
		switch (osk_key(&k, key)) {
		case OSK_EDITED:
			err[0] = 0;
			break;
		case OSK_CANCEL:
			return PICK_LIST;
		case OSK_OTHER:
			if (key == KHOME || key == KPOWER || key == KNONE)
				return leave(key);
			break;
		case OSK_ENTER:
			if (password && !(may_be_empty && !k.text[0])) {
				int bad = wifi_password_check(k.text);
				if (bad) {
					snprintf(err, sizeof err, "%s", tr(bad == -1 ? "Too short: at least 8 characters" :
					         bad == -2 ? "Too long: at most 63 characters" : "Only letters, digits and symbols"));
					break;
				}
			} else if (!password && !k.text[0]) {
				snprintf(err, sizeof err, "%s", tr("Type the name of the network"));
				break;
			}
			snprintf(out, n, "%s", k.text);
			return PICK_SAVED;
		}
	}
}

/* the password of ssid, then saved; may_be_empty for a hidden network */
static int ask_password(const char *ssid, int may_be_empty)
{
	char pass[OSK_MAX + 1], title[200], name[96];
	int r;

	shown_name(ssid, name, sizeof name);
	snprintf(title, sizeof title, tr("Password for %s"), name);
	r = type_text(title, !strcmp(ssid, saved_ssid) ? saved_pass : "", OSK_MAX, 1, may_be_empty, pass, sizeof pass);
	return r == PICK_SAVED ? save(ssid, pass) : r;
}

static int choose(int i)
{
	if (i == n_nets + 1)
		return PICK_AGAIN;
	if (i == n_nets) {                         /* a hidden network: its name first */
		char ssid[33];
		int r = type_text(tr("Name of the network"), "", 32, 0, 0, ssid, sizeof ssid);
		return r == PICK_SAVED ? ask_password(ssid, 1) : r;
	}
	switch (nets[i].security) {
	case WIFI_SEC_OPEN:
		return save(nets[i].ssid, "");
	case WIFI_SEC_WPA:
		return ask_password(nets[i].ssid, 0);
	default: {
		const char *lines[] = { "Lectio connects to open networks and to",
		                        "networks with a password (WPA or WPA2).",
		                        "WEP and company logins are not supported." };
		int key = gfx_info("Not supported", lines, 3);
		return key == KPOWER || key == KNONE ? leave(key) : PICK_LIST;
	}
	}
}

int wifi_pick(void)
{
	int r = PICK_AGAIN, sel = 0, n, key, full;

	read_saved();
	for (;;) {
		if (r == PICK_AGAIN) {
			if ((r = search()) == PICK_AGAIN)
				continue;
			if (r != PICK_LIST)
				return r;
			sel = 0;
		}
		n = n_nets + 2;
		full = 1;
		for (r = PICK_LIST; r == PICK_LIST;) {
			draw_list(sel, full);
			full = 0;
			switch (key = key_wait()) {
			case KUP:    sel = (sel + n - 1) % n; break;
			case KDOWN:  sel = (sel + 1) % n; break;
			case KNEXT: case KRIGHT: sel = sel + LIST_ROWS < n ? sel + LIST_ROWS : n - 1; break;
			case KPREV: case KLEFT:  sel = sel > LIST_ROWS ? sel - LIST_ROWS : 0; break;
			case KMENU:  r = PICK_AGAIN; break;
			case KOK:
				r = choose(sel);
				full = 1;
				break;
			default:
				return leave(key);                 /* Back, Home, Power, USB */
			}
		}
		if (r != PICK_AGAIN)
			return r;                              /* PICK_SAVED or a screen */
	}
}
