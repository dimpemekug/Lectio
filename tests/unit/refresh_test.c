/* Refreshing only what changed (src/refresh.c), with a fake panel that
 * records each refresh and copies what it shows, like the real backends. */
#include <stdio.h>
#include <string.h>
#include "../../src/disp.h"
#include "../../src/draw.h"
#include "../support/check.h"

uint8_t screen[SCREEN_W * SCREEN_H];
static uint8_t panel[SCREEN_W * SCREEN_H];     /* what the fake panel shows */

enum kind { NONE, FULL, PARTIAL, AREA, AREA_GRAY };
static struct { enum kind kind; int x, y, w, h; } last;
static int refreshes;

static void show(int x, int y, int w, int h)
{
	int r;

	for (r = y; r < y + h; r++)
		memcpy(panel + r * SCREEN_W + x, screen + r * SCREEN_W + x, w);
}

int disp_init(void) { return 0; }

void disp_flush(int full)
{
	disp_note(0, 0, SCREEN_W, SCREEN_H);
	show(0, 0, SCREEN_W, SCREEN_H);
	last.kind = full ? FULL : PARTIAL, last.x = last.y = 0, last.w = SCREEN_W, last.h = SCREEN_H;
	refreshes++;
}

static void area(enum kind k, int x, int y, int w, int h)
{
	disp_note(x, y, w, h);
	show(x, y, w, h);
	last.kind = k, last.x = x, last.y = y, last.w = w, last.h = h;
	refreshes++;
}

void disp_area(int x, int y, int w, int h) { area(AREA, x, y, w, h); }
void disp_area_gray(int x, int y, int w, int h) { area(AREA_GRAY, x, y, w, h); }

/* A list screen with row sel selected, as browse.c draws it. */
static void list(int sel)
{
	int i;

	gfx_fill(0, 0, SCREEN_W, SCREEN_H, 255);
	for (i = 0; i < 8; i++) {
		int y = 80 + i * 64;
		if (i == sel)
			gfx_round(12, y, 576, 58, 16, 0);
		gfx_fill(28, y + 20, 200, 14, i == sel ? 255 : 0);   /* the "text" */
	}
}

static void start(void)
{
	list(0);
	disp_update(1);
}

static void prima_volta_tutto(void)
{
	start();
	CHECK_EQ_INT(last.kind, FULL);
}

static void niente_di_cambiato(void)
{
	int before;

	start();
	before = refreshes;
	list(0);
	disp_update(0);
	CHECK_EQ_INT(refreshes, before);                       /* nothing to refresh */
}

static void solo_le_due_righe(void)
{
	start();
	list(1);
	disp_update(0);
	CHECK_EQ_INT(last.kind, AREA);                         /* black and white: the fast waveform */
	CHECK(last.y == 80 && last.h == 2 * 64 - 6);
	CHECK(last.x == 12 && last.w == 576);
	CHECK(!memcmp(panel, screen, sizeof panel));
}

static void le_immagini_in_grigio(void)
{
	start();
	gfx_fill(300, 300, 120, 160, 150);                     /* a cover */
	disp_update(0);
	CHECK_EQ_INT(last.kind, AREA_GRAY);
	CHECK(last.x == 300 && last.y == 300 && last.w == 120 && last.h == 160);
}

static void impostazioni_in_grigio(void)
{
	start();
	list(1);
	disp_update_gray(0);
	CHECK(last.kind == AREA_GRAY);               /* the same box, the gray waveform */
	CHECK(!memcmp(panel, screen, sizeof panel));
}

static void grandi_cambiamenti_tutto_lo_schermo(void)
{
	start();
	gfx_fill(0, 0, SCREEN_W, SCREEN_H * 3 / 4, 0);
	disp_update(0);
	CHECK_EQ_INT(last.kind, PARTIAL);
}

static void dopo_un_menu(void)
{
	start();
	gfx_round_box(100, 300, 400, 200, 18, 2, 0, 255);     /* a popup refreshed on its own */
	disp_area(100, 300, 400, 200);
	list(0);                                               /* the list drawn again over it */
	disp_update(0);
	CHECK_EQ_INT(last.kind, AREA);                         /* the popup's place is refreshed */
	CHECK(last.y <= 300 && last.y + last.h >= 500);
	CHECK(!memcmp(panel, screen, sizeof panel));
}

static void richiesta_completa(void)
{
	start();
	list(3);
	disp_update(1);
	CHECK_EQ_INT(last.kind, FULL);
}

static void il_pannello_segue_lo_schermo(void)
{
	int i, ok = 1;

	start();
	for (i = 0; i < 40; i++) {                             /* up and down the list */
		list((i * 3) % 8);
		disp_update(0);
		ok &= !memcmp(panel, screen, sizeof panel);
	}
	CHECK(ok);
}

int main(void)
{
	puts("refresh_test");
	RUN("La prima volta si aggiorna tutto lo schermo", prima_volta_tutto);
	RUN("Se nulla è cambiato non si aggiorna nulla", niente_di_cambiato);
	RUN("Spostare la selezione aggiorna solo le due righe, con l'onda veloce", solo_le_due_righe);
	RUN("Le immagini si aggiornano con l'onda a grigi", le_immagini_in_grigio);
	RUN("Le Impostazioni spostano la selezione con l'onda a grigi, senza aloni", impostazioni_in_grigio);
	RUN("Un cambiamento grande aggiorna tutto lo schermo", grandi_cambiamenti_tutto_lo_schermo);
	RUN("Dopo un menu a comparsa si aggiorna anche il posto dove stava", dopo_un_menu);
	RUN("Chi chiede un refresh completo lo ottiene", richiesta_completa);
	RUN("Dopo ogni spostamento il pannello mostra esattamente lo schermo", il_pannello_segue_lo_schermo);
	return test_summary("refresh_test");
}
