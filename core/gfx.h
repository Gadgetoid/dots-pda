#ifndef DOTS_GFX_H
#define DOTS_GFX_H

#include <stdint.h>

typedef uint16_t pixel;

typedef struct {
    uint8_t r, g, b;
} rgb;

#define FIXED_ONE 256
#define TO_FIXED(value) ((int32_t)((value) * 256.0f + ((value) < 0 ? -0.5f : 0.5f)))

typedef struct {
    int x0, y0, x1, y1;
} box;

typedef struct {
    pixel *pixels;
    int width, height, stride;
    box clip;
} canvas;

typedef struct {
    int width, height;
    pixel *colour;
    uint8_t *alpha;
} sprite;

static inline pixel pack_rgb(rgb colour) {
    return (pixel)(((colour.r & 0xf8) << 8) | ((colour.g & 0xfc) << 3) | (colour.b >> 3));
}

static inline rgb make_rgb(int r, int g, int b) {
    rgb colour = {(uint8_t)r, (uint8_t)g, (uint8_t)b};
    return colour;
}

rgb mix_rgb(rgb a, rgb b, float t);

static inline uint32_t spread(pixel colour) {
    return (colour | ((uint32_t)colour << 16)) & 0x07e0f81fu;
}

static inline pixel blend32(pixel under, uint32_t over_spread, int alpha32) {
    uint32_t below = spread(under);
    uint32_t mixed = ((((over_spread - below) * (uint32_t)alpha32) >> 5) + below) & 0x07e0f81fu;
    return (pixel)(mixed | (mixed >> 16));
}

void canvas_init(canvas *target, pixel *pixels, int width, int height, int stride);
void canvas_clip(canvas *target, int x0, int y0, int x1, int y1);
void canvas_unclip(canvas *target);
void canvas_fill(canvas *target, int x, int y, int width, int height, pixel colour);
void canvas_blend(canvas *target, int x, int y, int width, int height, pixel colour, int alpha256);
void canvas_copy(canvas *target, const canvas *source);

int sprite_alloc(sprite *image, int width, int height);
void sprite_free(sprite *image);
void sprite_blit(canvas *target, const sprite *image, int x, int y, int alpha256);
void sprite_blit_scaled(canvas *target, const sprite *image, int x, int y, int width, int height);
void mask_blit(canvas *target, const uint8_t *mask, int mask_width, int mask_height, int x, int y, pixel colour, int alpha256);

typedef struct {
    int32_t *cells;
    int capacity;
    int x, y, width, height;
    int even_odd;
} raster;

int raster_reserve(raster *scan, int width, int height);
void raster_release(raster *scan);
void raster_begin(raster *scan, int x, int y, int width, int height);
void raster_line(raster *scan, int32_t ax, int32_t ay, int32_t bx, int32_t by);
void raster_polygon(raster *scan, const int32_t *points, int count);
void raster_circle(raster *scan, float cx, float cy, float radius, int reverse);
void raster_quad(raster *scan, float ax, float ay, float bx, float by, float cx, float cy, float dx, float dy);
void raster_rod(raster *scan, float ax, float ay, float bx, float by, float radius);
void raster_ring(raster *scan, float cx, float cy, float inner, float outer);
void raster_rounded_rect(raster *scan, float x, float y, float width, float height, float radius, int reverse);
void raster_fill(raster *scan, canvas *target, pixel colour, int alpha256);
void raster_alpha(raster *scan, uint8_t *out, int stride);

int circle_segments(float radius);

#endif
