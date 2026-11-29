#ifndef DOTS_FONT_H
#define DOTS_FONT_H

#include "gfx.h"

#define ALIGN_LEFT 0
#define ALIGN_CENTRE 1
#define ALIGN_RIGHT 2

int font_init(raster *scan);
void font_forget(void);
void font_release(void);
int font_measure(const char *text, int size);
int font_fitted(const char *text, int size, int room, int floor);
void font_draw(canvas *target, const char *text, int x, int baseline, int size, pixel colour, int alpha256);
void font_text(canvas *target, const char *text, float x, float middle, int size, pixel colour, int align, int alpha256);

#endif
