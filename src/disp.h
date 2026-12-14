/* The panel: backends (eink.c on the Kindle, host.c and sim.c on the PC) and
 * refresh.c, which refreshes only what changed. No MuPDF here, so
 * tests/unit/refresh_test.c builds refresh.c with a fake backend. */
#ifndef DISP_H
#define DISP_H

/* backend */
int disp_init(void);
void disp_flush(int full);
void disp_area(int x, int y, int w, int h);    /* fast 1-bit refresh of one rectangle */
void disp_area_gray(int x, int y, int w, int h);   /* gray (non-flashing) refresh of one rectangle */
/* refresh.c: backends call disp_note() for what they put on the panel;
 * disp_update(0) refreshes only what changed since, disp_update(1) all of it. */
void disp_note(int x, int y, int w, int h);
void disp_update(int full);
/* The same, but a box always with the gray waveform: slower than the 1-bit
 * one, and no ghost of anti-aliased text (Settings, where the selection and
 * the description move over many lines). */
void disp_update_gray(int full);

#endif
