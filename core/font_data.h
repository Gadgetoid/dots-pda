#ifndef DOTS_FONT_DATA_H
#define DOTS_FONT_DATA_H

#include <stdint.h>

#define FONT_FIRST 32
#define FONT_LAST 126
#define FONT_GLYPHS (FONT_LAST - FONT_FIRST + 1)
#define FONT_EM 128

extern const uint8_t font_advances[FONT_GLYPHS];
extern const uint16_t font_contour_starts[FONT_GLYPHS + 1];
extern const uint16_t font_contour_lengths[];
extern const int8_t font_points[];

#endif
