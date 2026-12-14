/* The settings file (src/settings.c). */
#include <stdio.h>
#include <string.h>
#include "../../src/settings.h"
#include "../support/check.h"

static const struct settings def = SET_DEFAULTS;

static void file_vuoto(void)
{
	struct settings s;

	settings_parse(&s, "");
	CHECK(!memcmp(&s, &def, sizeof s));
}

static void valori_e_chiavi_sconosciute(void)
{
	struct settings s;

	settings_parse(&s, "font 5\nmargin 2\nsort 2\nwhatever 3\nspacing 99\nrefresh -1\n");
	CHECK(s.font == 5 && s.margin == 2 && s.sort == SORT_AUTHOR);
	CHECK(s.spacing == def.spacing && s.refresh == def.refresh);
}

static void ordinamenti_vecchi(void)
{
	struct settings s;

	settings_parse(&s, "sort 4\nface 2\nalign 1\nbook_style 0\nnight 1\nlr_keys 1\nview 1\n");
	CHECK(s.sort == def.sort && s.face == FACE_SANS && s.align == ALIGN_JUSTIFY);
	CHECK(s.book_style == 0 && s.night == 1 && s.lr_keys == LR_PAGE && s.view == VIEW_COVERS);
}

static void sospensione_profonda(void)
{
	struct settings s;

	CHECK(def.deep_sleep == 0);
	settings_parse(&s, "deep_sleep 1\n");
	CHECK(s.deep_sleep == SLEEP_MEM);
	settings_parse(&s, "deep_sleep 2\n");                 /* the standby of a test version: off */
	CHECK(s.deep_sleep == SLEEP_OFF);
}

static void tema(void)
{
	struct settings s;

	CHECK(def.theme == THEME_CODEX);
	settings_parse(&s, "theme 0\n");
	CHECK(s.theme == THEME_CLASSIC);
	settings_parse(&s, "theme 1\n");
	CHECK(s.theme == THEME_TACTICAL);
	settings_parse(&s, "theme 2\n");
	CHECK(s.theme == THEME_CODEX);
	settings_parse(&s, "theme 3\n");                      /* a theme this version does not have */
	CHECK(s.theme == THEME_CODEX);
}

static void ora_dalla_rete(void)
{
	struct settings s;

	CHECK(def.net_time == 1);
	settings_parse(&s, "net_time 0\n");
	CHECK(s.net_time == 0);
	settings_parse(&s, "net_time 2\n");                    /* out of range: the default */
	CHECK(s.net_time == 1);
}

static void riga_senza_valore(void)
{
	struct settings s;

	settings_parse(&s, "font\nstatus_bar 0");
	CHECK(s.font == def.font && s.status_bar == 0);
}

static void andata_e_ritorno(void)
{
	struct settings s = def, back;
	char buf[512];

	s.font = 6, s.margin = 0, s.spacing = 2, s.refresh = 4, s.status_bar = 0;
	s.sort = SORT_AUTHOR, s.saver = SAVER_LOGO, s.face = FACE_SERIF, s.align = ALIGN_LEFT;
	s.book_style = 0, s.view = VIEW_COVERS, s.reverse = 1, s.lr_keys = LR_PAGE, s.night = 1;
	s.time_left = 0, s.deep_sleep = 1, s.theme = THEME_TACTICAL;
	CHECK(settings_format(&s, buf, sizeof buf) == 0);
	settings_parse(&back, buf);
	CHECK(!memcmp(&s, &back, sizeof s));
}

static void buffer_troppo_piccolo(void)
{
	char buf[512];

	CHECK(settings_format(&def, buf, 10) == -1);
}

static void chiave_di_impaginazione(void)
{
	struct settings s = def, back;

	back = s;
	back.sort = SORT_TITLE, back.saver = SAVER_LOGO, back.view = VIEW_COVERS, back.reverse = 1;
	back.lr_keys = LR_PAGE, back.night = 1, back.time_left = 0, back.refresh = 0, back.deep_sleep = SLEEP_MEM;
	back.theme = THEME_TACTICAL;
	CHECK(settings_layout_key(&s) == settings_layout_key(&back));
	back = s, back.face = FACE_SANS;
	CHECK(settings_layout_key(&s) != settings_layout_key(&back));
	back = s, back.align = ALIGN_JUSTIFY;
	CHECK(settings_layout_key(&s) != settings_layout_key(&back));
	back = s, back.book_style = 0;
	CHECK(settings_layout_key(&s) != settings_layout_key(&back));
	back = s, back.font = 5;
	CHECK(settings_layout_key(&s) != settings_layout_key(&back));
	back = s, back.margin = 2;
	CHECK(settings_layout_key(&s) != settings_layout_key(&back));
	back = s, back.spacing = 1;
	CHECK(settings_layout_key(&s) != settings_layout_key(&back));
	back = s, back.status_bar = 0;
	CHECK(settings_layout_key(&s) != settings_layout_key(&back));
}

static void chiavi_tutte_diverse(void)
{
	struct settings a = def, b = def;
	int f1, f2, m1, m2, collisions = 0;

	for (f1 = 0; f1 < SET_FONTS; f1++)
		for (m1 = 0; m1 < SET_MARGINS; m1++)
			for (f2 = 0; f2 < SET_FONTS; f2++)
				for (m2 = 0; m2 < SET_MARGINS; m2++) {
					a.font = f1, a.margin = m1, b.font = f2, b.margin = m2;
					if ((f1 != f2 || m1 != m2) && settings_layout_key(&a) == settings_layout_key(&b))
						collisions++;
				}
	CHECK_EQ_INT(collisions, 0);
}

static void tabelle(void)
{
	int i;

	CHECK_EQ_INT(set_font_px[def.font], 22);
	CHECK_EQ_INT(set_refresh_pages[def.refresh], 6);
	for (i = 1; i < SET_FONTS; i++)
		CHECK(set_font_px[i] > set_font_px[i - 1]);
	for (i = 1; i < SET_MARGINS; i++)
		CHECK(set_margin_px[i] > set_margin_px[i - 1]);
}

int main(void)
{
	puts("settings_test");
	RUN("Un file vuoto o mancante dà tutte le impostazioni predefinite", file_vuoto);
	RUN("Le chiavi sconosciute e i valori fuori intervallo si ignorano", valori_e_chiavi_sconosciute);
	RUN("Gli ordinamenti delle versioni vecchie tornano al predefinito", ordinamenti_vecchi);
	RUN("La sospensione profonda resta spenta finché non si sceglie; la leggera di prova torna spenta", sospensione_profonda);
	RUN("Il tema è Codex finché non se ne sceglie un altro; un tema sconosciuto torna Codex", tema);
	RUN("L'ora dalla rete è attiva finché non si spegne", ora_dalla_rete);
	RUN("Una riga senza valore non ferma le altre", riga_senza_valore);
	RUN("Ciò che si scrive si rilegge uguale", andata_e_ritorno);
	RUN("Un buffer troppo piccolo è rifiutato, non tagliato", buffer_troppo_piccolo);
	RUN("Solo le impostazioni del testo cambiano la chiave di impaginazione", chiave_di_impaginazione);
	RUN("Carattere e margini diversi danno sempre chiavi diverse", chiavi_tutte_diverse);
	RUN("Le tabelle hanno i valori attesi e crescono", tabelle);
	return test_summary("settings_test");
}
