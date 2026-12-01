/* Shapes on the screen buffer (src/draw.c). */
#include <stdio.h>
#include <string.h>
#include "../../src/draw.h"
#include "../support/check.h"

uint8_t screen[SCREEN_W * SCREEN_H];

#define PX(x, y) screen[(y) * SCREEN_W + (x)]

static void clear(int gray)
{
	memset(screen, gray, sizeof screen);
}

static long count(int gray)
{
	long n = 0, i;

	for (i = 0; i < SCREEN_W * SCREEN_H; i++)
		n += screen[i] == gray;
	return n;
}

static void riempimento(void)
{
	clear(255);
	gfx_fill(10, 20, 30, 40, 0);
	CHECK_EQ_INT(count(0), 30 * 40);
	CHECK(PX(10, 20) == 0 && PX(39, 59) == 0);
	CHECK(PX(9, 20) == 255 && PX(40, 20) == 255 && PX(10, 60) == 255);
}

static void riempimento_ritagliato(void)
{
	clear(255);
	gfx_fill(-10, -10, 20, 20, 0);
	CHECK_EQ_INT(count(0), 100);
	gfx_fill(SCREEN_W - 5, SCREEN_H - 5, 50, 50, 0);
	CHECK_EQ_INT(count(0), 125);
	gfx_fill(SCREEN_W + 5, 0, 10, 10, 0);                  /* wholly outside: nothing */
	gfx_fill(0, 0, -5, 10, 0);
	CHECK_EQ_INT(count(0), 125);
}

static void copia_ritagliata(void)
{
	uint8_t img[4 * 3];

	memset(img, 7, sizeof img);
	clear(255);
	gfx_blit(img, 4, 3, 4, SCREEN_W - 2, SCREEN_H - 1);
	CHECK_EQ_INT(count(7), 2);
	clear(255);
	gfx_blit(img, 4, 3, 4, -3, -2);
	CHECK_EQ_INT(count(7), 1);
}

static void cornice(void)
{
	clear(255);
	gfx_frame(0, 0, 10, 10, 2, 0);
	CHECK_EQ_INT(count(0), 100 - 36);
	CHECK(PX(5, 5) == 255 && PX(0, 0) == 0 && PX(9, 9) == 0);
}

static void cerchio_simmetrico(void)
{
	int dx, dy, ok = 1;

	clear(255);
	gfx_disc(100, 100, 20, 0);
	for (dy = -25; dy <= 25; dy++)
		for (dx = -25; dx <= 25; dx++)
			ok &= PX(100 + dx, 100 + dy) == PX(100 - dx, 100 + dy) &&
			      PX(100 + dx, 100 + dy) == PX(100 + dx, 100 - dy);
	CHECK(ok);
	CHECK(PX(100, 100) == 0 && PX(100, 120) == 0 && PX(100, 122) == 255);
}

static void angoli_arrotondati(void)
{
	clear(255);
	gfx_round(50, 50, 100, 60, 16, 0);
	CHECK(PX(50, 50) == 255 && PX(149, 50) == 255 && PX(50, 109) == 255 && PX(149, 109) == 255);
	CHECK(PX(100, 50) == 0 && PX(50, 80) == 0 && PX(100, 80) == 0);
	{
		int y, ok = 1;
		for (y = 50; y < 110; y++) {           /* mirror image left and right */
			int x;
			for (x = 0; x < 50; x++)
				ok &= PX(50 + x, y) == PX(149 - x, y);
		}
		CHECK(ok);
	}
}

static void raggio_troppo_grande(void)
{
	clear(255);
	gfx_round(0, 0, 20, 10, 99, 0);                       /* a pill, not garbage */
	CHECK(PX(10, 5) == 0 && PX(0, 0) == 255);
	CHECK(count(0) > 100 && count(0) < 200);
}

static void retino(void)
{
	clear(0);
	gfx_dither(10, 10, 8, 8);
	CHECK_EQ_INT(count(0), SCREEN_W * SCREEN_H - 64 + 16);   /* one black in each 2x2 */
	CHECK(PX(10, 10) == 0 && PX(11, 10) == 255 && PX(11, 11) == 255);
}

static void inversione(void)
{
	static uint8_t before[SCREEN_W * SCREEN_H];
	int i;

	for (i = 0; i < SCREEN_W * SCREEN_H; i++)
		screen[i] = (uint8_t)(i * 31);
	memcpy(before, screen, sizeof before);
	gfx_invert(0, 0, SCREEN_W, SCREEN_H);
	CHECK(screen[1] == 255 - before[1]);
	gfx_invert(-10, -10, SCREEN_W + 20, SCREEN_H + 20);   /* clipped, and back again */
	CHECK(!memcmp(before, screen, sizeof before));
}

static void barra_di_avanzamento(void)
{
	long empty, half, full;

	clear(255);
	gfx_progress(20, 20, 200, 0);
	empty = count(0);
	clear(255);
	gfx_progress(20, 20, 200, 50);
	half = count(0);
	clear(255);
	gfx_progress(20, 20, 200, 150);                       /* over 100: a full bar */
	full = count(0);
	CHECK(empty < half && half < full);
	clear(255);
	gfx_progress(20, 20, 200, 100);
	CHECK_EQ_INT(count(0), full);
}

static void freccia(void)
{
	clear(255);
	gfx_arrow(50, 50, -1, 0);                             /* up: narrow at the top */
	CHECK(PX(50, 50) == 0 && PX(49, 50) == 255 && PX(44, 56) == 0);
	clear(255);
	gfx_arrow(50, 50, 1, 0);
	CHECK(PX(50, 56) == 0 && PX(49, 56) == 255 && PX(44, 50) == 0);
}

static void modalita_notte(void)
{
	clear(255);
	gfx_fill(100, 100, 1, 20, 0);                          /* a 1-px black stroke on white */
	gfx_night();
	CHECK(PX(0, 0) == 0);                                  /* the page turns black */
	CHECK(PX(100, 110) == 255 && PX(101, 110) == 255);     /* the stroke white and 2 px wide */
	CHECK(PX(102, 110) == 0);
	clear(128);
	gfx_night();
	CHECK(PX(5, 5) > 128);                                 /* mid grays are brightened */
}

/* Night mode as it was done in two passes: invert, then widen and brighten. */
static void night_reference(uint8_t *px)
{
	uint8_t lut[256];
	int x, y;

	for (x = 0; x < 256; x++) {
		int v = x < NIGHT_BLACK ? 0 : (x - NIGHT_BLACK) * 255 / (NIGHT_WHITE - NIGHT_BLACK);
		lut[x] = v > 255 ? 255 : v;
	}
	for (x = 0; x < SCREEN_W * SCREEN_H; x++)
		px[x] = 255 - px[x];
	for (y = 0; y < SCREEN_H; y++) {
		uint8_t *r = px + y * SCREEN_W;
		for (x = SCREEN_W - 1; x > 0; x--)
			r[x] = lut[r[x] > r[x - 1] ? r[x] : r[x - 1]];
		r[0] = lut[r[0]];
	}
}

static void notte_in_un_passaggio(void)
{
	static uint8_t want[SCREEN_W * SCREEN_H];
	unsigned v = 12345;
	int i;

	for (i = 0; i < SCREEN_W * SCREEN_H; i++) {
		v = v * 1103515245 + 12345;
		screen[i] = (uint8_t)(v >> 16);
	}
	memcpy(want, screen, sizeof want);
	night_reference(want);
	gfx_night();
	CHECK(!memcmp(want, screen, sizeof want));
}

static void zona_cambiata(void)
{
	static uint8_t before[SCREEN_W * SCREEN_H];
	int b[4];

	clear(255);
	memcpy(before, screen, sizeof before);
	CHECK(!gfx_changed_box(screen, before, b));            /* nothing changed */
	gfx_fill(100, 200, 30, 10, 0);
	gfx_fill(50, 220, 5, 5, 0);
	CHECK(gfx_changed_box(screen, before, b));
	CHECK(b[0] == 50 && b[1] == 200 && b[2] == 80 && b[3] == 25);
	clear(255);
	screen[0] = 0, screen[SCREEN_W * SCREEN_H - 1] = 0;     /* the two far corners */
	CHECK(gfx_changed_box(screen, before, b));
	CHECK(b[0] == 0 && b[1] == 0 && b[2] == SCREEN_W && b[3] == SCREEN_H);
}

static void quota_di_grigio(void)
{
	int box[4] = { 0, 0, 100, 100 };

	clear(255);
	gfx_fill(0, 0, 100, 50, 0);                             /* black and white: no gray */
	CHECK_EQ_INT(gfx_gray_share(screen, box), 0);
	gfx_fill(0, 0, 100, 25, 128);                           /* a quarter mid gray */
	CHECK_EQ_INT(gfx_gray_share(screen, box), 25);
	gfx_fill(0, 0, 100, 100, 222);                          /* the tile gray counts too */
	CHECK_EQ_INT(gfx_gray_share(screen, box), 0);
	gfx_fill(0, 0, 100, 100, 200);
	CHECK_EQ_INT(gfx_gray_share(screen, box), 100);
}

int main(void)
{
	puts("draw_test");
	RUN("Un rettangolo riempie esattamente la sua area", riempimento);
	RUN("Un rettangolo fuori dallo schermo è ritagliato", riempimento_ritagliato);
	RUN("Un'immagine fuori dallo schermo è ritagliata", copia_ritagliata);
	RUN("La cornice ha lo spessore chiesto e lascia vuoto l'interno", cornice);
	RUN("Il cerchio è simmetrico e del raggio giusto", cerchio_simmetrico);
	RUN("Il rettangolo arrotondato lascia vuoti gli angoli ed è simmetrico", angoli_arrotondati);
	RUN("Un raggio più grande del rettangolo dà una pillola", raggio_troppo_grande);
	RUN("Il retino mette un pixel nero ogni 2x2", retino);
	RUN("Invertire due volte riporta lo schermo com'era", inversione);
	RUN("La barra cresce con la percentuale e si ferma al 100%", barra_di_avanzamento);
	RUN("Le frecce puntano in alto o in basso", freccia);
	RUN("La modalità notte fa bianco su nero e ingrossa i tratti sottili", modalita_notte);
	RUN("La modalità notte in un passaggio dà gli stessi pixel dei due passaggi di prima",
	    notte_in_un_passaggio);
	RUN("La zona cambiata è il rettangolo più piccolo che contiene ogni differenza", zona_cambiata);
	RUN("La quota di grigio conta solo i grigi medi, non bianco, nero e grigio chiaro", quota_di_grigio);
	return test_summary("draw_test");
}
