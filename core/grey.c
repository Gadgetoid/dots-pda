#include "grey.h"

#include <stdlib.h>

static uint8_t *levels;
static int depth;

int grey_init(int bits) {
    if (bits != 1 && bits != 2 && bits != 4 && bits != 8) {
        return 0;
    }
    if (!levels) {
        levels = malloc(65536);
        if (!levels) {
            return 0;
        }
    }
    depth = bits;
    int top = (1 << bits) - 1;
    for (int value = 0; value < 65536; value++) {
        int r = (value >> 11) * 255 / 31;
        int g = ((value >> 5) & 63) * 255 / 63;
        int b = (value & 31) * 255 / 31;
        int luminance = (r * 77 + g * 150 + b * 29) >> 8;
        levels[value] = (uint8_t)((luminance * top + 127) / 255);
    }
    return 1;
}

void grey_free(void) {
    free(levels);
    levels = 0;
}

int grey_level(int index) {
    int top = (1 << depth) - 1;
    return top ? index * 255 / top : 0;
}

void grey_pack(const canvas *source, uint8_t *out, int out_stride) {
    int per_byte = 8 / depth;
    for (int y = 0; y < source->height; y++) {
        const pixel *in = source->pixels + y * source->stride;
        uint8_t *row = out + y * out_stride;
        if (depth == 8) {
            for (int x = 0; x < source->width; x++) {
                row[x] = levels[in[x]];
            }
            continue;
        }
        int x = 0;
        for (int byte = 0; x < source->width; byte++) {
            int packed = 0;
            for (int slot = 0; slot < per_byte; slot++) {
                packed <<= depth;
                if (x < source->width) {
                    packed |= levels[in[x]];
                }
                x++;
            }
            row[byte] = (uint8_t)packed;
        }
    }
}

void grey_preview(canvas *target) {
    for (int y = 0; y < target->height; y++) {
        pixel *row = target->pixels + y * target->stride;
        for (int x = 0; x < target->width; x++) {
            int level = grey_level(levels[row[x]]);
            row[x] = pack_rgb(make_rgb(level, level, level));
        }
    }
}
