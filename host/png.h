#ifndef DOTS_PNG_H
#define DOTS_PNG_H

#include <stdint.h>

int png_write(const char *path, const uint16_t *pixels, int width, int height, int stride);

#endif
