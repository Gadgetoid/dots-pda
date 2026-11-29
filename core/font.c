#include "font.h"

#include <stdlib.h>
#include <string.h>

#include "font_data.h"
#include "maths.h"

#define UNITS_PER_SIZE 119
#define CACHED_SIZES 12
#define MAX_CONTOUR 256
#define MIN_SPACE_ADVANCE 28

typedef struct {
    int ready;
    int left, top, width, height;
    uint8_t *mask;
} glyph;

typedef struct {
    int size;
    unsigned used;
    glyph glyphs[FONT_GLYPHS];
} glyph_set;

static glyph_set *sets;
static unsigned clock_tick;
static raster *scanner;

int font_init(raster *scan) {
    scanner = scan;
    if (!sets) {
        sets = calloc(CACHED_SIZES, sizeof(glyph_set));
    }
    return sets != 0;
}

static void clear_set(glyph_set *set) {
    for (int index = 0; index < FONT_GLYPHS; index++) {
        free(set->glyphs[index].mask);
    }
    memset(set, 0, sizeof(*set));
}

void font_forget(void) {
    if (!sets) {
        return;
    }
    for (int index = 0; index < CACHED_SIZES; index++) {
        clear_set(&sets[index]);
    }
}

void font_release(void) {
    free(sets);
    sets = 0;
}

static glyph_set *set_for(int size) {
    glyph_set *oldest = &sets[0];
    clock_tick++;
    for (int index = 0; index < CACHED_SIZES; index++) {
        if (sets[index].size == size) {
            sets[index].used = clock_tick;
            return &sets[index];
        }
        if (sets[index].used < oldest->used) {
            oldest = &sets[index];
        }
    }
    clear_set(oldest);
    oldest->size = size;
    oldest->used = clock_tick;
    return oldest;
}

static void render(glyph *out, int code, int size) {
    out->ready = 1;
    float scale = (float)size / UNITS_PER_SIZE;
    int first = font_contour_starts[code];
    int last = font_contour_starts[code + 1];
    if (first == last) {
        return;
    }
    int offset = 0;
    for (int contour = 0; contour < first; contour++) {
        offset += font_contour_lengths[contour];
    }
    int start = offset;
    float min_x = 1e9f, min_y = 1e9f, max_x = -1e9f, max_y = -1e9f;
    for (int contour = first; contour < last; contour++) {
        for (int point = 0; point < font_contour_lengths[contour]; point++) {
            float x = font_points[offset * 2] * scale;
            float y = font_points[offset * 2 + 1] * scale;
            min_x = m_min(min_x, x);
            max_x = m_max(max_x, x);
            min_y = m_min(min_y, y);
            max_y = m_max(max_y, y);
            offset++;
        }
    }
    out->left = (int)m_floor(min_x);
    out->top = (int)m_floor(min_y);
    out->width = (int)m_floor(max_x) - out->left + 1;
    out->height = (int)m_floor(max_y) - out->top + 1;
    out->mask = malloc(out->width * out->height);
    if (!out->mask) {
        return;
    }
    raster_begin(scanner, 0, 0, out->width, out->height);
    scanner->even_odd = 1;
    offset = start;
    int32_t fixed[MAX_CONTOUR * 2];
    for (int contour = first; contour < last; contour++) {
        int count = font_contour_lengths[contour];
        int kept = count < MAX_CONTOUR ? count : MAX_CONTOUR;
        for (int point = 0; point < kept; point++) {
            fixed[point * 2] = TO_FIXED(font_points[(offset + point) * 2] * scale - out->left);
            fixed[point * 2 + 1] = TO_FIXED(font_points[(offset + point) * 2 + 1] * scale - out->top);
        }
        raster_polygon(scanner, fixed, kept);
        offset += count;
    }
    raster_alpha(scanner, out->mask, out->width);
    scanner->even_odd = 0;
}

static glyph *glyph_for(glyph_set *set, char character, int size) {
    int code = (unsigned char)character - FONT_FIRST;
    if (code < 0 || code >= FONT_GLYPHS) {
        code = '?' - FONT_FIRST;
    }
    glyph *found = &set->glyphs[code];
    if (!found->ready) {
        render(found, code, size);
    }
    return found;
}

static int32_t advance(char character, int size) {
    int code = (unsigned char)character - FONT_FIRST;
    if (code < 0 || code >= FONT_GLYPHS) {
        code = '?' - FONT_FIRST;
    }
    int units = font_advances[code];
    if (character == ' ' && units < MIN_SPACE_ADVANCE) {
        units = MIN_SPACE_ADVANCE;
    }
    return units * size * FIXED_ONE / UNITS_PER_SIZE;
}

int font_measure(const char *text, int size) {
    int32_t width = 0;
    for (const char *at = text; *at; at++) {
        width += advance(*at, size);
    }
    return (width + FIXED_ONE / 2) / FIXED_ONE;
}

int font_fitted(const char *text, int size, int room, int floor) {
    while (size > floor && font_measure(text, size) > room) {
        size--;
    }
    return size;
}

void font_draw(canvas *target, const char *text, int x, int baseline, int size, pixel colour, int alpha256) {
    if (size < 4) {
        return;
    }
    glyph_set *set = set_for(size);
    int32_t pen = x * FIXED_ONE;
    for (const char *at = text; *at; at++) {
        glyph *shape = glyph_for(set, *at, size);
        if (shape->mask) {
            int left = (pen + FIXED_ONE / 2) / FIXED_ONE + shape->left;
            mask_blit(target, shape->mask, shape->width, shape->height, left, baseline + shape->top, colour, alpha256);
        }
        pen += advance(*at, size);
    }
}

void font_text(canvas *target, const char *text, float x, float middle, int size, pixel colour, int align, int alpha256) {
    if (align == ALIGN_CENTRE) {
        x -= font_measure(text, size) * 0.5f;
    } else if (align == ALIGN_RIGHT) {
        x -= font_measure(text, size);
    }
    int baseline = m_round(middle + size * 0.34f);
    font_draw(target, text, m_round(x), baseline, size, colour, alpha256);
}
