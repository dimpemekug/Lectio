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

/* Tactical theme: cut corners instead of round ones. */
static void angoli_tagliati(void)
{
	clear(255);
	gfx_cut(100, 100, 40, 20, 6, 6, 0);
	CHECK(PX(100, 100) == 255 && PX(105, 100) == 255 && PX(106, 100) == 0);   /* top-left cut */
	CHECK(PX(100, 106) == 0 && PX(100, 105) == 255);
	CHECK(PX(139, 100) == 0 && PX(100, 119) == 0);                           /* the other two stay */
	CHECK(PX(139, 119) == 255 && PX(133, 119) == 0 && PX(134, 119) == 255);  /* bottom-right cut */
	CHECK_EQ_INT(count(0), 40 * 20 - 2 * (6 * 7 / 2));
}

static void misura_del_taglio(void)
{
	CHECK_EQ_INT(gfx_cut_size(16, 300, 60), 10);
	CHECK_EQ_INT(gfx_cut_size(2, 300, 60), 4);            /* never too small to see */
	CHECK_EQ_INT(gfx_cut_size(40, 300, 60), 14);          /* nor too big */
	CHECK_EQ_INT(gfx_cut_size(40, 300, 10), 5);           /* at most half the box */
}

static void forma_secondo_il_tema(void)
{
	long round_px, cut_px;

	gfx_theme = 0;
	clear(255);
	gfx_shape(50, 50, 100, 40, 16, 0);
	round_px = count(0);
	CHECK(PX(50, 50) == 255 && PX(149, 50) == 255);       /* round: four corners empty */
	gfx_theme = 1;
	clear(255);
	gfx_shape(50, 50, 100, 40, 16, 0);
	cut_px = count(0);
	CHECK(PX(50, 50) == 255 && PX(149, 50) == 0);         /* cut: only two */
	CHECK(PX(50, 89) == 0 && PX(149, 89) == 255);
	CHECK(round_px != cut_px);
	clear(255);
	gfx_shape_box(50, 50, 100, 40, 16, 3, 0, 255);
	CHECK(PX(100, 51) == 0 && PX(100, 70) == 255);        /* a frame, white inside */
	gfx_theme = 0;
}

static void barra_a_celle(void)
{
	int x, cells = 0;

	gfx_theme = 1;
	clear(255);
	gfx_progress(0, 0, 208, 50);                          /* 200 px inside: 100 px of cells */
	for (x = 4; x < 200; x++)                          /* not the right side of the frame */
		cells += PX(x, 6) == 0 && PX(x - 1, 6) == 255;
	CHECK_EQ_INT(cells, 10);
	CHECK(PX(0, 0) == 0 && PX(207, 13) == 0);             /* square frame */
	clear(255);
	gfx_progress(0, 0, 208, 0);
	CHECK(PX(6, 6) == 255);
	gfx_theme = 0;
}

static void forme_codex(void)
{
	gfx_theme = LOOK_CODEX;
	clear(255);
	gfx_shape(50, 50, 100, 40, 16, 0);
	CHECK(PX(50, 50) == 0 && PX(149, 89) == 0);           /* square: no corner empty */
	CHECK(count(0) == 100 * 40);
	clear(255);
	gfx_shape_box(50, 50, 100, 40, 0, 3, 0, 255);
	CHECK(PX(50, 50) == 0 && PX(52, 52) == 255);          /* a rule, a gap, */
	CHECK(PX(55, 70) == 0 && PX(57, 70) == 255);          /* a hairline inside */
	CHECK(PX(100, 70) == 255);
	gfx_theme = 0;
}

static void barra_codex(void)
{
	gfx_theme = LOOK_CODEX;
	clear(255);
	gfx_progress(0, 0, 200, 50);
	CHECK(PX(150, 6) == 0 && PX(150, 4) == 255);          /* the hairline still to read */
	CHECK(PX(50, 4) == 0 && PX(50, 8) == 0);              /* the part read: a bar */
	CHECK(PX(0, 2) == 0 && PX(199, 2) == 0);              /* ticks at both ends */
	gfx_theme = 0;
}

static void angoli_a_mirino(void)
{
	clear(255);
	gfx_brackets(100, 100, 200, 100, 30, 3, 0);
	CHECK(PX(100, 100) == 0 && PX(129, 100) == 0 && PX(130, 100) == 255);
	CHECK(PX(299, 199) == 0 && PX(299, 170) == 0 && PX(299, 169) == 255);
	CHECK(PX(200, 100) == 255 && PX(100, 150) == 255);    /* the sides stay open */
	CHECK(count(0) == 4 * (30 * 3 + 3 * 30 - 3 * 3));
}

static void celle(void)
{
	clear(255);
	gfx_cells(10, 10, 5, 50, 0);                          /* 2.5 cells: 3 */
	CHECK(PX(10 + 2 * 9, 15) == 0 && PX(10 + 3 * 9, 15) == 255);
	clear(255);
	gfx_cells(10, 10, 5, 1, 0);                           /* begun: one */
	CHECK(PX(12, 15) == 0 && PX(21, 15) == 255);
	clear(255);
	gfx_cells(10, 10, 5, 0, 0);                           /* not begun: only the frame */
	CHECK(PX(12, 15) == 255 && PX(8, 15) == 0);
	clear(255);
	gfx_cells(10, 10, 5, 140, 0);                         /* past 100: all five */
	CHECK(PX(10 + 4 * 9 + 4, 15) == 0);
}

static void sigle_di_sezione(void)
{
	CHECK_EQ_STR(gfx_section_code("Library"), "LIB");
	CHECK_EQ_STR(gfx_section_code("Settings"), "SYS");
	CHECK_EQ_STR(gfx_section_code("Choose a network"), "NET");
	CHECK(gfx_section_code("Lectio") == NULL);
	CHECK(gfx_section_code("Pride and Prejudice") == NULL);
	CHECK(gfx_section_code(NULL) == NULL);
}

static void barra_arrotondata(void)
{
	clear(255);
	gfx_meter(10, 10, 110, 10, 50, 0, 255);
	CHECK(PX(10, 10) == 255);                             /* rounded: the corner is empty */
	CHECK(PX(60, 15) == 0 && PX(100, 15) == 255);         /* half of it read */
	CHECK(PX(110, 10) == 0);                              /* the frame goes on */
	clear(255);
	gfx_meter(10, 10, 110, 10, 0, 0, 255);
	CHECK(PX(20, 15) == 255 && PX(20, 10) == 0);          /* nothing read: only the frame */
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
	RUN("Il taglio a 45 gradi svuota solo gli angoli in alto a sinistra e in basso a destra", angoli_tagliati);
	RUN("Il taglio che sostituisce un raggio resta tra 4 e 14 pixel e entro metà del riquadro", misura_del_taglio);
	RUN("Le forme sono arrotondate nel tema classico e tagliate in quello tattico", forma_secondo_il_tema);
	RUN("Nel tema tattico la barra si riempie a celle in una cornice quadrata", barra_a_celle);
	RUN("Nel tema Codex le forme sono squadrate e le cornici doppie", forme_codex);
	RUN("Gli angoli a mirino disegnano solo i quattro angoli", angoli_a_mirino);
	RUN("La barra a celle arrotonda alla cella più vicina e un libro iniziato ne mostra una", celle);
	RUN("Le sezioni hanno la loro sigla, le altre schermate nessuna", sigle_di_sezione);
	RUN("La barra arrotondata del classico si riempie fin dove si è letto", barra_arrotondata);
	RUN("Nel tema Codex la barra è un filetto con la parte letta più spessa", barra_codex);
	return test_summary("draw_test");
}
