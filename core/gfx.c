#include "gfx.h"

#include <stdlib.h>
#include <string.h>

#include "maths.h"

#define MAX_POLYGON 256
#define UNIT_CIRCLES 8

rgb mix_rgb(rgb a, rgb b, float t) {
    return make_rgb(m_round(a.r + (b.r - a.r) * t), m_round(a.g + (b.g - a.g) * t), m_round(a.b + (b.b - a.b) * t));
}

void canvas_init(canvas *target, pixel *pixels, int width, int height, int stride) {
    target->pixels = pixels;
    target->width = width;
    target->height = height;
    target->stride = stride;
    canvas_unclip(target);
}

void canvas_clip(canvas *target, int x0, int y0, int x1, int y1) {
    target->clip.x0 = x0 < 0 ? 0 : x0;
    target->clip.y0 = y0 < 0 ? 0 : y0;
    target->clip.x1 = x1 > target->width ? target->width : x1;
    target->clip.y1 = y1 > target->height ? target->height : y1;
}

void canvas_unclip(canvas *target) {
    target->clip.x0 = 0;
    target->clip.y0 = 0;
    target->clip.x1 = target->width;
    target->clip.y1 = target->height;
}

static int clip_box(const canvas *target, int *x, int *y, int *width, int *height, int *skip_x, int *skip_y) {
    *skip_x = 0;
    *skip_y = 0;
    if (*x < target->clip.x0) {
        *skip_x = target->clip.x0 - *x;
        *width -= *skip_x;
        *x = target->clip.x0;
    }
    if (*y < target->clip.y0) {
        *skip_y = target->clip.y0 - *y;
        *height -= *skip_y;
        *y = target->clip.y0;
    }
    if (*x + *width > target->clip.x1) {
        *width = target->clip.x1 - *x;
    }
    if (*y + *height > target->clip.y1) {
        *height = target->clip.y1 - *y;
    }
    return *width > 0 && *height > 0;
}

void canvas_fill(canvas *target, int x, int y, int width, int height, pixel colour) {
    int skip_x, skip_y;
    if (!clip_box(target, &x, &y, &width, &height, &skip_x, &skip_y)) {
        return;
    }
    uint32_t pair = colour | ((uint32_t)colour << 16);
    for (int row = 0; row < height; row++) {
        pixel *out = target->pixels + (y + row) * target->stride + x;
        int count = width;
        if (((uintptr_t)out & 2) && count) {
            *out++ = colour;
            count--;
        }
        uint32_t *words = (uint32_t *)out;
        for (int index = 0; index < count / 2; index++) {
            words[index] = pair;
        }
        if (count & 1) {
            out[count - 1] = colour;
        }
    }
}

void canvas_blend(canvas *target, int x, int y, int width, int height, pixel colour, int alpha256) {
    int alpha32 = (alpha256 * 32 + 128) >> 8;
    if (alpha32 <= 0) {
        return;
    }
    if (alpha32 >= 32) {
        canvas_fill(target, x, y, width, height, colour);
        return;
    }
    int skip_x, skip_y;
    if (!clip_box(target, &x, &y, &width, &height, &skip_x, &skip_y)) {
        return;
    }
    uint32_t over = spread(colour);
    for (int row = 0; row < height; row++) {
        pixel *out = target->pixels + (y + row) * target->stride + x;
        for (int column = 0; column < width; column++) {
            out[column] = blend32(out[column], over, alpha32);
        }
    }
}

void canvas_copy(canvas *target, const canvas *source) {
    int width = target->width < source->width ? target->width : source->width;
    int height = target->height < source->height ? target->height : source->height;
    for (int row = 0; row < height; row++) {
        memcpy(target->pixels + row * target->stride, source->pixels + row * source->stride, width * sizeof(pixel));
    }
}

int sprite_alloc(sprite *image, int width, int height) {
    image->width = width;
    image->height = height;
    image->colour = malloc(width * height * sizeof(pixel));
    image->alpha = malloc(width * height);
    if (!image->colour || !image->alpha) {
        sprite_free(image);
        return 0;
    }
    memset(image->colour, 0, width * height * sizeof(pixel));
    memset(image->alpha, 0, width * height);
    return 1;
}

void sprite_free(sprite *image) {
    free(image->colour);
    free(image->alpha);
    image->colour = 0;
    image->alpha = 0;
    image->width = 0;
    image->height = 0;
}

void sprite_blit(canvas *target, const sprite *image, int x, int y, int alpha256) {
    if (!image->colour || alpha256 <= 0) {
        return;
    }
    int width = image->width;
    int height = image->height;
    int skip_x, skip_y;
    if (!clip_box(target, &x, &y, &width, &height, &skip_x, &skip_y)) {
        return;
    }
    int scale = alpha256 >= 256 ? 256 : alpha256;
    for (int row = 0; row < height; row++) {
        const pixel *colour = image->colour + (skip_y + row) * image->width + skip_x;
        const uint8_t *alpha = image->alpha + (skip_y + row) * image->width + skip_x;
        pixel *out = target->pixels + (y + row) * target->stride + x;
        for (int column = 0; column < width; column++) {
            int a = alpha[column];
            if (!a) {
                continue;
            }
            if (scale < 256) {
                a = (a * scale) >> 8;
            }
            if (a >= 32) {
                out[column] = colour[column];
            } else if (a > 0) {
                out[column] = blend32(out[column], spread(colour[column]), a);
            }
        }
    }
}

void sprite_blit_scaled(canvas *target, const sprite *image, int x, int y, int width, int height) {
    if (!image->colour || width <= 0 || height <= 0) {
        return;
    }
    int step_x = (image->width << 16) / width;
    int step_y = (image->height << 16) / height;
    int skip_x, skip_y;
    if (!clip_box(target, &x, &y, &width, &height, &skip_x, &skip_y)) {
        return;
    }
    for (int row = 0; row < height; row++) {
        int source_y = ((skip_y + row) * step_y + step_y / 2) >> 16;
        const pixel *colour = image->colour + source_y * image->width;
        const uint8_t *alpha = image->alpha + source_y * image->width;
        pixel *out = target->pixels + (y + row) * target->stride + x;
        for (int column = 0; column < width; column++) {
            int source_x = ((skip_x + column) * step_x + step_x / 2) >> 16;
            int a = alpha[source_x];
            if (a >= 32) {
                out[column] = colour[source_x];
            } else if (a > 0) {
                out[column] = blend32(out[column], spread(colour[source_x]), a);
            }
        }
    }
}

void mask_blit(canvas *target, const uint8_t *mask, int mask_width, int mask_height, int x, int y, pixel colour, int alpha256) {
    if (alpha256 <= 0) {
        return;
    }
    int width = mask_width;
    int height = mask_height;
    int skip_x, skip_y;
    if (!clip_box(target, &x, &y, &width, &height, &skip_x, &skip_y)) {
        return;
    }
    int scale = alpha256 >= 256 ? 256 : alpha256;
    uint32_t over = spread(colour);
    for (int row = 0; row < height; row++) {
        const uint8_t *alpha = mask + (skip_y + row) * mask_width + skip_x;
        pixel *out = target->pixels + (y + row) * target->stride + x;
        for (int column = 0; column < width; column++) {
            int a = alpha[column];
            if (!a) {
                continue;
            }
            a = (a * scale) >> 8;
            if (a >= 32) {
                out[column] = colour;
            } else if (a > 0) {
                out[column] = blend32(out[column], over, a);
            }
        }
    }
}

int raster_reserve(raster *scan, int width, int height) {
    int needed = (width + 2) * height;
    if (needed <= scan->capacity) {
        return 1;
    }
    free(scan->cells);
    scan->cells = malloc(needed * sizeof(int32_t));
    scan->capacity = scan->cells ? needed : 0;
    return scan->cells != 0;
}

void raster_release(raster *scan) {
    free(scan->cells);
    scan->cells = 0;
    scan->capacity = 0;
}

void raster_begin(raster *scan, int x, int y, int width, int height) {
    if (width < 0) {
        width = 0;
    }
    if (height < 0) {
        height = 0;
    }
    if (!raster_reserve(scan, width, height)) {
        width = 0;
        height = 0;
    }
    scan->x = x;
    scan->y = y;
    scan->width = width;
    scan->height = height;
    memset(scan->cells, 0, (width + 2) * height * sizeof(int32_t));
}

static int32_t ramp(int32_t offset) {
    if (offset <= 0) {
        return offset * 256;
    }
    if (offset < 256) {
        int32_t rest = 256 - offset;
        return (65536 - rest * rest) / 2;
    }
    return 32768;
}

void raster_line(raster *scan, int32_t ax, int32_t ay, int32_t bx, int32_t by) {
    if (!scan->width || !scan->height) {
        return;
    }
    ax -= scan->x * FIXED_ONE;
    bx -= scan->x * FIXED_ONE;
    ay -= scan->y * FIXED_ONE;
    by -= scan->y * FIXED_ONE;
    if (ay == by) {
        return;
    }
    int direction = 1;
    if (ay > by) {
        int32_t swap = ax;
        ax = bx;
        bx = swap;
        swap = ay;
        ay = by;
        by = swap;
        direction = -1;
    }
    int32_t limit_y = scan->height * FIXED_ONE;
    int32_t limit_x = scan->width * FIXED_ONE;
    int32_t top = ay < 0 ? 0 : ay;
    int32_t bottom = by > limit_y ? limit_y : by;
    if (top >= bottom) {
        return;
    }
    int64_t run = bx - ax;
    int64_t rise = by - ay;
    int stride = scan->width + 2;
    for (int row = top >> 8; row * FIXED_ONE < bottom; row++) {
        int32_t from_y = row * FIXED_ONE > top ? row * FIXED_ONE : top;
        int32_t to_y = (row + 1) * FIXED_ONE < bottom ? (row + 1) * FIXED_ONE : bottom;
        if (to_y <= from_y) {
            continue;
        }
        int32_t from_x = ax + (int32_t)(run * (from_y - ay) / rise);
        int32_t to_x = ax + (int32_t)(run * (to_y - ay) / rise);
        if (from_x < 0) {
            from_x = 0;
        } else if (from_x > limit_x) {
            from_x = limit_x;
        }
        if (to_x < 0) {
            to_x = 0;
        } else if (to_x > limit_x) {
            to_x = limit_x;
        }
        int32_t amount = (to_y - from_y) * direction;
        int32_t left = from_x < to_x ? from_x : to_x;
        int32_t right = from_x < to_x ? to_x : from_x;
        int first = left >> 8;
        int last = right >> 8;
        int32_t *line = scan->cells + row * stride;
        if (first == last) {
            int32_t middle = ((left + right) >> 1) - first * FIXED_ONE;
            line[first] += amount * (FIXED_ONE - middle);
            line[first + 1] += amount * middle;
        } else {
            int32_t width = right - left;
            int32_t previous = 0;
            for (int cell = first; cell <= last; cell++) {
                int32_t covered = (ramp(right - cell * FIXED_ONE) - ramp(left - cell * FIXED_ONE)) / width;
                line[cell] += amount * (covered - previous);
                previous = covered;
            }
            line[last + 1] += amount * (FIXED_ONE - previous);
        }
    }
}

void raster_polygon(raster *scan, const int32_t *points, int count) {
    for (int index = 0; index < count; index++) {
        int next = index + 1 == count ? 0 : index + 1;
        raster_line(scan, points[index * 2], points[index * 2 + 1], points[next * 2], points[next * 2 + 1]);
    }
}

static void raster_float_polygon(raster *scan, const float *points, int count, int positive) {
    float area = 0.0f;
    for (int index = 0; index < count; index++) {
        int next = index + 1 == count ? 0 : index + 1;
        area += points[index * 2] * points[next * 2 + 1] - points[next * 2] * points[index * 2 + 1];
    }
    int flip = (area > 0.0f) != (positive != 0);
    int32_t fixed[MAX_POLYGON * 2];
    if (count > MAX_POLYGON) {
        count = MAX_POLYGON;
    }
    for (int index = 0; index < count; index++) {
        int source = flip ? count - 1 - index : index;
        fixed[index * 2] = TO_FIXED(points[source * 2]);
        fixed[index * 2 + 1] = TO_FIXED(points[source * 2 + 1]);
    }
    raster_polygon(scan, fixed, count);
}

int circle_segments(float radius) {
    int segments = (int)(6.0f * m_sqrt(radius > 1.0f ? radius : 1.0f)) + 4;
    segments = (segments + 3) & ~3;
    if (segments < 12) {
        segments = 12;
    }
    if (segments > 128) {
        segments = 128;
    }
    return segments;
}

typedef struct {
    int segments;
    float points[128 * 2];
} unit_circle;

static const float *unit_circle_for(int segments) {
    static unit_circle *cache;
    static int next;
    if (!cache) {
        cache = calloc(UNIT_CIRCLES, sizeof(unit_circle));
        if (!cache) {
            static unit_circle fallback;
            unit_circle *made = &fallback;
            made->segments = segments;
            for (int index = 0; index < segments; index++) {
                float angle = TAU_F * index / segments;
                made->points[index * 2] = m_cos(angle);
                made->points[index * 2 + 1] = m_sin(angle);
            }
            return made->points;
        }
    }
    for (int index = 0; index < UNIT_CIRCLES; index++) {
        if (cache[index].segments == segments) {
            return cache[index].points;
        }
    }
    unit_circle *made = &cache[next];
    next = (next + 1) % UNIT_CIRCLES;
    made->segments = segments;
    for (int index = 0; index < segments; index++) {
        float angle = TAU_F * index / segments;
        made->points[index * 2] = m_cos(angle);
        made->points[index * 2 + 1] = m_sin(angle);
    }
    return made->points;
}

void raster_circle(raster *scan, float cx, float cy, float radius, int reverse) {
    float points[128 * 2];
    int segments = circle_segments(radius);
    const float *unit = unit_circle_for(segments);
    for (int index = 0; index < segments; index++) {
        points[index * 2] = cx + unit[index * 2] * radius;
        points[index * 2 + 1] = cy + unit[index * 2 + 1] * radius;
    }
    raster_float_polygon(scan, points, segments, !reverse);
}

void raster_quad(raster *scan, float ax, float ay, float bx, float by, float cx, float cy, float dx, float dy) {
    float points[8] = {ax, ay, bx, by, cx, cy, dx, dy};
    raster_float_polygon(scan, points, 4, 1);
}

void raster_rod(raster *scan, float ax, float ay, float bx, float by, float radius) {
    float dx = bx - ax;
    float dy = by - ay;
    float length = m_sqrt(dx * dx + dy * dy);
    if (length < 0.01f) {
        return;
    }
    float nx = -dy / length * radius;
    float ny = dx / length * radius;
    raster_quad(scan, ax - nx, ay - ny, bx - nx, by - ny, bx + nx, by + ny, ax + nx, ay + ny);
}

void raster_ring(raster *scan, float cx, float cy, float inner, float outer) {
    raster_circle(scan, cx, cy, outer, 0);
    if (inner > 0.0f) {
        raster_circle(scan, cx, cy, inner, 1);
    }
}

void raster_rounded_rect(raster *scan, float x, float y, float width, float height, float radius, int reverse) {
    float half = (width < height ? width : height) * 0.5f;
    if (radius > half) {
        radius = half;
    }
    if (radius < 0.0f) {
        radius = 0.0f;
    }
    int quarter = circle_segments(radius) / 4;
    if (quarter < 2) {
        quarter = 2;
    }
    float points[(32 + 1) * 4 * 2];
    if (quarter > 32) {
        quarter = 32;
    }
    float centres[4][2] = {
        {x + width - radius, y + height - radius},
        {x + radius, y + height - radius},
        {x + radius, y + radius},
        {x + width - radius, y + radius},
    };
    const float *unit = unit_circle_for(quarter * 4);
    int count = 0;
    for (int corner = 0; corner < 4; corner++) {
        for (int step = 0; step <= quarter; step++) {
            int at = (corner * quarter + step) % (quarter * 4);
            points[count * 2] = centres[corner][0] + unit[at * 2] * radius;
            points[count * 2 + 1] = centres[corner][1] + unit[at * 2 + 1] * radius;
            count++;
        }
    }
    raster_float_polygon(scan, points, count, !reverse);
}

static int32_t fold(int32_t sum, int even_odd) {
    int32_t coverage = sum < 0 ? -sum : sum;
    if (even_odd) {
        coverage &= 131071;
        if (coverage > 65536) {
            coverage = 131072 - coverage;
        }
    }
    return coverage;
}

void raster_fill(raster *scan, canvas *target, pixel colour, int alpha256) {
    if (!scan->width || !scan->height || alpha256 <= 0) {
        return;
    }
    int x0 = scan->x > target->clip.x0 ? scan->x : target->clip.x0;
    int y0 = scan->y > target->clip.y0 ? scan->y : target->clip.y0;
    int x1 = scan->x + scan->width < target->clip.x1 ? scan->x + scan->width : target->clip.x1;
    int y1 = scan->y + scan->height < target->clip.y1 ? scan->y + scan->height : target->clip.y1;
    if (x0 >= x1 || y0 >= y1) {
        return;
    }
    int scale = alpha256 >= 256 ? 256 : alpha256;
    uint32_t over = spread(colour);
    int stride = scan->width + 2;
    for (int y = y0; y < y1; y++) {
        const int32_t *line = scan->cells + (y - scan->y) * stride;
        pixel *out = target->pixels + y * target->stride;
        int32_t sum = 0;
        int start = x0 - scan->x;
        for (int column = 0; column < start; column++) {
            sum += line[column];
        }
        for (int x = x0; x < x1; x++) {
            sum += line[x - scan->x];
            int32_t coverage = fold(sum, scan->even_odd);
            if (coverage < 1024) {
                continue;
            }
            if (coverage > 65536) {
                coverage = 65536;
            }
            int a = (int)((coverage >> 8) * scale) >> 11;
            if (a >= 32) {
                out[x] = colour;
            } else if (a > 0) {
                out[x] = blend32(out[x], over, a);
            }
        }
    }
}

void raster_alpha(raster *scan, uint8_t *out, int stride) {
    int cells = scan->width + 2;
    for (int y = 0; y < scan->height; y++) {
        const int32_t *line = scan->cells + y * cells;
        int32_t sum = 0;
        for (int x = 0; x < scan->width; x++) {
            sum += line[x];
            int32_t coverage = fold(sum, scan->even_odd);
            if (coverage > 65536) {
                coverage = 65536;
            }
            out[y * stride + x] = (uint8_t)((coverage * 32 + 32768) >> 16);
        }
    }
}
