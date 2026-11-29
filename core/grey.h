#ifndef DOTS_GREY_H
#define DOTS_GREY_H

#include "gfx.h"

int grey_init(int bits);
void grey_free(void);
int grey_level(int index);
void grey_pack(const canvas *source, uint8_t *out, int out_stride);
void grey_preview(canvas *target);

#endif
