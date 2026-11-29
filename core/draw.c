#include "draw.h"

#include <stdlib.h>
#include <string.h>

#include "font.h"
#include "maths.h"
#include "ui.h"

#define PHASES 4
#define GLOW_RUNGS 6
#define GLOW_PICKS 160
#define REFERENCE_RADIUS 12.0f
#define FROST 4
#define PREVIEW_PIPS 24

static const float glow_sizes[GLOW_RUNGS] = {4.0f, 7.0f, 11.0f, 16.0f, 24.0f, 34.0f};

static raster scan;
static canvas background;
static canvas backdrop;
static pixel *background_pixels;
static pixel *backdrop_pixels;
static uint16_t *frost_pixels;

static sprite beads[DOT_COLOURS][PHASES];
static int bead_d;
static sprite glows[DOT_COLOURS][GLOW_RUNGS];
static int glow_half[GLOW_RUNGS];
static unsigned char glow_pick[GLOW_PICKS];
static int glow_pick_max;
static sprite halos[DOT_COLOURS];
static int halo_d;
static sprite cell_pip;

typedef struct {
    int colour, size;
    sprite image;
} preview_pip;

static preview_pip previews[PREVIEW_PIPS];
static int preview_count;

static int bead_x[MAX_COLS];
static int bead_y[MAX_ROWS];
static int bead_phase[MAX_ROWS];
static float bead_top;
static int pip_x[MAX_COLS];
static int pip_y[MAX_ROWS];
static int well_x0, well_y0, well_x1, well_y1;

static char hud_key[96];
static int has_backdrop;
static uint32_t menu_signature;
static int menu_signed;

int draw_init(int width, int height) {
    if (!font_init(&scan)) {
        return 0;
    }
    background_pixels = malloc(width * height * sizeof(pixel));
    backdrop_pixels = malloc(width * height * sizeof(pixel));
    frost_pixels = malloc((width / FROST + 1) * (height / FROST + 1) * 3 * sizeof(uint16_t));
    if (!background_pixels || !backdrop_pixels || !frost_pixels || !raster_reserve(&scan, width, height)) {
        return 0;
    }
    canvas_init(&background, background_pixels, width, height, width);
    canvas_init(&backdrop, backdrop_pixels, width, height, width);
    return 1;
}

static void free_sprites(void) {
    for (int colour = 0; colour < DOT_COLOURS; colour++) {
        for (int phase = 0; phase < PHASES; phase++) {
            sprite_free(&beads[colour][phase]);
        }
        for (int rung = 0; rung < GLOW_RUNGS; rung++) {
            sprite_free(&glows[colour][rung]);
        }
        sprite_free(&halos[colour]);
    }
    sprite_free(&cell_pip);
    for (int index = 0; index < preview_count; index++) {
        sprite_free(&previews[index].image);
    }
    preview_count = 0;
}

void draw_shutdown(void) {
    free_sprites();
    font_forget();
    font_release();
    raster_release(&scan);
    free(background_pixels);
    free(backdrop_pixels);
    free(frost_pixels);
}

static void dot_outline(float cx, float cy, float r, int colour, int shapes_on, float strength, int exact) {
    int sides = dot_shape_sides[colour % DOT_COLOURS];
    if (!shapes_on || sides < 3) {
        raster_circle(&scan, cx, cy, r, 0);
        return;
    }
    float points[64 * 2];
    int segments = 64;
    float wedge = TAU_F / sides;
    float inradius = m_cos(PI_F / sides);
    float span = 1.0f - inradius;
    float offset = dot_shape_corner[colour % DOT_COLOURS] * (PI_F / 180.0f);
    for (int index = 0; index < segments; index++) {
        float theta = TAU_F * index / segments;
        float off = theta - offset;
        off -= m_floor(off / wedge) * wedge;
        off -= wedge * 0.5f;
        float edge = inradius / m_cos(off);
        float rr = r * (1.0f - strength * (1.0f - edge) / (exact ? 1.0f : span));
        points[index * 2] = cx + m_cos(theta) * rr;
        points[index * 2 + 1] = cy + m_sin(theta) * rr;
    }
    int32_t fixed[64 * 2];
    for (int index = 0; index < segments * 2; index++) {
        fixed[index] = TO_FIXED(points[index]);
    }
    raster_polygon(&scan, fixed, segments);
}

static rgb gradient3(rgb first, rgb middle, rgb last, float split, float t) {
    if (t <= split) {
        return mix_rgb(first, middle, t / split);
    }
    return mix_rgb(middle, last, (t - split) / (1.0f - split));
}

static void bake_bead(sprite *out, const theme *colours, int colour, int d, int phase, int shapes_on) {
    if (!sprite_alloc(out, d, d)) {
        return;
    }
    float r = d * 0.5f;
    float cy = r + (float)phase / PHASES;
    const theme_spec *spec = colours->spec;
    raster_begin(&scan, 0, 0, d, d);
    if (spec->cross[colour]) {
        float arm = (r - 1.0f) * 0.92f;
        float half = (r - 1.0f) * 0.34f;
        float points[24] = {
            r - half, cy - arm, r + half, cy - arm, r + half, cy - half, r + arm, cy - half,
            r + arm, cy + half, r + half, cy + half, r + half, cy + arm, r - half, cy + arm,
            r - half, cy + half, r - arm, cy + half, r - arm, cy - half, r - half, cy - half,
        };
        int32_t fixed[24];
        for (int index = 0; index < 24; index++) {
            fixed[index] = TO_FIXED(points[index]);
        }
        raster_polygon(&scan, fixed, 12);
    } else {
        dot_outline(r, cy, r - 1.0f, colour, shapes_on, spec->shape_strength, spec->mono);
    }
    if (spec->hollow[colour]) {
        raster_circle(&scan, r, cy, (r - 1.0f) * 0.52f, 1);
    }
    raster_alpha(&scan, out->alpha, d);
    if (spec->mono) {
        pixel flat = pack_rgb(spec->dots[colour][0]);
        for (int index = 0; index < d * d; index++) {
            out->colour[index] = flat;
        }
        return;
    }
    float gx = r - r * 0.34f;
    float gy = cy - r * 0.40f;
    float reach = r * 0.86f;
    rgb base = colours->spec->dots[colour][0];
    for (int y = 0; y < d; y++) {
        for (int x = 0; x < d; x++) {
            float dx = x + 0.5f - gx;
            float dy = y + 0.5f - gy;
            float t = m_min(1.0f, m_sqrt(dx * dx + dy * dy) / reach);
            out->colour[y * d + x] = pack_rgb(gradient3(colours->sheen_rgb[colour], base, colours->shade_rgb[colour], 0.42f, t));
        }
    }
}

static float glow_falloff(float t) {
    static const float stops[4] = {0.0f, 0.30f, 0.62f, 1.0f};
    static const float values[4] = {255.0f, 200.0f, 90.0f, 0.0f};
    if (t >= 1.0f) {
        return 0.0f;
    }
    for (int index = 1; index < 4; index++) {
        if (t <= stops[index]) {
            float local = (t - stops[index - 1]) / (stops[index] - stops[index - 1]);
            return values[index - 1] + (values[index] - values[index - 1]) * local;
        }
    }
    return 0.0f;
}

static void bake_glow(sprite *out, rgb colour, int d) {
    if (d < 1) {
        d = 1;
    }
    if (!sprite_alloc(out, d, d)) {
        return;
    }
    float r = d * 0.5f;
    pixel packed = pack_rgb(colour);
    for (int y = 0; y < d; y++) {
        for (int x = 0; x < d; x++) {
            float dx = x + 0.5f - r;
            float dy = y + 0.5f - r;
            float t = m_sqrt(dx * dx + dy * dy) / r;
            out->colour[y * d + x] = packed;
            out->alpha[y * d + x] = (uint8_t)((int)(glow_falloff(t) * 32.0f / 255.0f + 0.5f));
        }
    }
}

static void bake_pip(sprite *out, rgb colour, int d) {
    if (!sprite_alloc(out, d, d)) {
        return;
    }
    float r = d * 0.5f;
    raster_begin(&scan, 0, 0, d, d);
    raster_circle(&scan, r, r, r - 0.4f, 0);
    raster_alpha(&scan, out->alpha, d);
    pixel packed = pack_rgb(colour);
    for (int index = 0; index < d * d; index++) {
        out->colour[index] = packed;
    }
}

static const sprite *preview_pip_for(const theme *colours, int colour, int size) {
    for (int index = 0; index < preview_count; index++) {
        if (previews[index].colour == colour && previews[index].size == size) {
            return &previews[index].image;
        }
    }
    if (preview_count == PREVIEW_PIPS) {
        for (int index = 0; index < preview_count; index++) {
            sprite_free(&previews[index].image);
        }
        preview_count = 0;
    }
    preview_pip *made = &previews[preview_count++];
    made->colour = colour;
    made->size = size;
    bake_pip(&made->image, colours->spec->dots[colour][0], size);
    return &made->image;
}

static void fill_rounded(canvas *target, float x, float y, float w, float h, float radius, pixel colour, int alpha) {
    raster_begin(&scan, (int)m_floor(x) - 1, (int)m_floor(y) - 1, (int)w + 3, (int)h + 3);
    raster_rounded_rect(&scan, x, y, w, h, radius, 0);
    raster_fill(&scan, target, colour, alpha);
}

static void fill_ring(canvas *target, float cx, float cy, float inner, float outer, pixel colour, int alpha) {
    int left = (int)m_floor(cx - outer) - 1;
    int top = (int)m_floor(cy - outer) - 1;
    int size = (int)(outer * 2.0f) + 3;
    raster_begin(&scan, left, top, size, size);
    raster_ring(&scan, cx, cy, inner, outer);
    raster_fill(&scan, target, colour, alpha);
}

static void star_points(float x, float y, float r, float *points) {
    for (int index = 0; index < 10; index++) {
        float angle = -PI_F * 0.5f + index * PI_F / 5.0f;
        float reach = index & 1 ? r * 0.45f : r;
        points[index * 2] = x + m_cos(angle) * reach;
        points[index * 2 + 1] = y + m_sin(angle) * reach;
    }
}

static void stroke_polyline(const float *points, int count, int closed, float width) {
    float half = width * 0.5f;
    int edges = closed ? count : count - 1;
    for (int index = 0; index < edges; index++) {
        int next = (index + 1) % count;
        raster_rod(&scan, points[index * 2], points[index * 2 + 1], points[next * 2], points[next * 2 + 1], half);
    }
    for (int index = 0; index < count; index++) {
        raster_circle(&scan, points[index * 2], points[index * 2 + 1], half, 0);
    }
}

static void draw_star(canvas *target, float x, float y, float r, pixel colour, int filled, float unit) {
    float points[20];
    star_points(x, y, r, points);
    int extent = (int)(r * 2.0f + 6.0f * unit) + 2;
    raster_begin(&scan, (int)(x - extent / 2), (int)(y - extent / 2), extent, extent);
    if (filled) {
        int32_t fixed[20];
        for (int index = 0; index < 20; index++) {
            fixed[index] = TO_FIXED(points[index]);
        }
        raster_polygon(&scan, fixed, 10);
    } else {
        stroke_polyline(points, 10, 1, 1.2f * unit);
    }
    raster_fill(&scan, target, colour, 256);
}

static void draw_lock(canvas *target, float x, float y, float r, pixel colour) {
    int extent = (int)(r * 3.0f) + 4;
    raster_begin(&scan, (int)(x - extent / 2), (int)(y - extent / 2), extent, extent);
    raster_rounded_rect(&scan, x - r, y - r * 0.1f, r * 2.0f, r * 1.25f, r * 0.3f, 0);
    float points[17 * 2];
    float cy = y - r * 0.1f;
    for (int index = 0; index <= 16; index++) {
        float angle = PI_F + PI_F * index / 16.0f;
        points[index * 2] = x + m_cos(angle) * r * 0.65f;
        points[index * 2 + 1] = cy + m_sin(angle) * r * 0.65f;
    }
    stroke_polyline(points, 17, 0, r * 0.3f);
    raster_fill(&scan, target, colour, 256);
}

static void draw_menu_icon(canvas *target, const rect *area, pixel colour, float unit) {
    float cx = area->x + area->w * 0.5f;
    float cy = area->y + area->h * 0.5f;
    float half = 8.0f * unit;
    float bar = 2.2f * unit;
    raster_begin(&scan, (int)(cx - half) - 2, (int)(cy - half) - 2, (int)(half * 2) + 4, (int)(half * 2) + 4);
    for (int index = -1; index <= 1; index++) {
        float y = cy + index * 5.5f * unit - bar * 0.5f;
        raster_rounded_rect(&scan, cx - half, y, half * 2.0f, bar, bar * 0.5f, 0);
    }
    raster_fill(&scan, target, colour, 256);
}

static float glow_scale(const game *g) {
    return g->layout.radius / REFERENCE_RADIUS;
}

static void prepare(game *g) {
    free_sprites();
    font_forget();
    const theme *colours = &g->colours;
    const board_layout *layout = &g->layout;
    int shapes_on = game_shapes_on(g);
    bead_d = (int)(layout->radius * 2.0f + 0.5f) + 2;
    for (int colour = 0; colour < DOT_COLOURS; colour++) {
        for (int phase = 0; phase < PHASES; phase++) {
            bake_bead(&beads[colour][phase], colours, colour, bead_d, phase, shapes_on);
        }
    }
    float scale = glow_scale(g);
    for (int rung = 0; rung < GLOW_RUNGS; rung++) {
        int size = m_round(glow_sizes[rung] * scale);
        if (size < 2) {
            size = 2;
        }
        glow_half[rung] = size / 2;
        for (int colour = 0; colour < DOT_COLOURS; colour++) {
            bake_glow(&glows[colour][rung], colours->hot_rgb[colour], size);
        }
    }
    glow_pick_max = m_round(glow_sizes[GLOW_RUNGS - 1] * scale);
    if (glow_pick_max >= GLOW_PICKS) {
        glow_pick_max = GLOW_PICKS - 1;
    }
    for (int d = 0; d <= glow_pick_max; d++) {
        int best = 0;
        for (int rung = 1; rung < GLOW_RUNGS; rung++) {
            if (m_abs(glows[0][rung].width - (float)d) < m_abs(glows[0][best].width - (float)d)) {
                best = rung;
            }
        }
        glow_pick[d] = (unsigned char)best;
    }
    halo_d = (int)(layout->radius * 3.1f);
    for (int colour = 0; colour < DOT_COLOURS; colour++) {
        bake_glow(&halos[colour], colours->hot_rgb[colour], halo_d);
    }
    float half = bead_d * 0.5f;
    bead_top = layout->y + 0.5f * layout->cell - half;
    for (int col = 0; col < layout->cols; col++) {
        bead_x[col] = (int)(board_centre_x(layout, (float)col) - half);
    }
    for (int row = 0; row < layout->rows; row++) {
        float top = bead_top + row * layout->cell;
        bead_y[row] = (int)top;
        int phase = (int)((top - (int)top) * PHASES);
        bead_phase[row] = phase < PHASES ? phase : PHASES - 1;
    }
    int pip = (int)(layout->radius * 0.42f);
    if (pip < 3) {
        pip = 3;
    }
    bake_pip(&cell_pip, colours->spec->cell, pip);
    for (int col = 0; col < layout->cols; col++) {
        pip_x[col] = (int)(board_centre_x(layout, (float)col) - pip * 0.5f);
    }
    for (int row = 0; row < layout->rows; row++) {
        pip_y[row] = (int)(board_centre_y(layout, (float)row) - pip * 0.5f);
    }
    well_x0 = (int)layout->well.x;
    well_y0 = (int)layout->well.y;
    well_x1 = (int)(layout->well.x + layout->well.w + 0.999f);
    well_y1 = (int)(layout->well.y + layout->well.h + 0.999f);
    hud_key[0] = 0;
    has_backdrop = 0;
}

static void make_hud_key(const game *g, char *key, int capacity) {
    char lines[2][40];
    int count = game_board_lines(g, lines);
    key[0] = 0;
    append_int(key, capacity, g->mode);
    append_text(key, capacity, "/");
    append_int(key, capacity, g->colours.index);
    for (int index = 0; index < count; index++) {
        append_text(key, capacity, "/");
        append_text(key, capacity, lines[index]);
    }
}

static void bake_background(game *g) {
    const theme *colours = &g->colours;
    const screen_layout *screen = &g->screen;
    float unit = screen->unit;
    canvas_unclip(&background);
    canvas_fill(&background, 0, 0, background.width, background.height, colours->bg);
    fill_rounded(&background, (float)well_x0, (float)well_y0, (float)(well_x1 - well_x0), (float)(well_y1 - well_y0), g->layout.cell * 0.5f, colours->well, 256);
    const rect *hud = &screen->hud;
    fill_rounded(&background, hud->x, hud->y, hud->w, hud->h, 6.0f * unit, colours->panel, 256);
    draw_menu_icon(&background, &screen->menu_button, colours->dim, unit);

    char name[24];
    const char *source = modes[g->mode].name;
    int length = 0;
    while (source[length] && length < 23) {
        char character = source[length];
        name[length++] = character >= 'a' && character <= 'z' ? (char)(character - 32) : character;
    }
    name[length] = 0;
    char lines[2][40];
    int count = game_board_lines(g, lines);
    if (screen->portrait) {
        float right = screen->menu_button.x - 4.0f * unit;
        float room = right - (hud->x + hud->w * 0.45f);
        font_text(&background, name, right, hud->y + 10.0f * unit, scaled(screen, 9), colours->dim, ALIGN_RIGHT, 256);
        for (int index = 0; index < count; index++) {
            int size = font_fitted(lines[index], scaled(screen, 10), (int)room, scaled(screen, 8));
            font_text(&background, lines[index], right, hud->y + (21.0f + index * 11.0f) * unit, size, colours->normal, ALIGN_RIGHT, 256);
        }
    } else {
        float mid = hud->x + hud->w * 0.5f;
        float inner = hud->w - 10.0f * unit;
        font_text(&background, name, mid, hud->y + 17.0f * unit, scaled(screen, 9), colours->dim, ALIGN_CENTRE, 256);
        for (int index = 0; index < count; index++) {
            int size = font_fitted(lines[index], scaled(screen, 11), (int)inner, scaled(screen, 8));
            font_text(&background, lines[index], mid, hud->y + (127.0f + index * 15.0f) * unit, size, colours->normal, ALIGN_CENTRE, 256);
        }
    }
}

static void draw_hud(game *g, canvas *target) {
    const theme *colours = &g->colours;
    const screen_layout *screen = &g->screen;
    const rect *hud = &screen->hud;
    float unit = screen->unit;
    char score[16];
    format_int(score, g->score);
    char line[40];
    line[0] = 0;
    pixel line_colour = colours->faint;
    const level *current = game_level(g);
    if (current && current->par) {
        int scored = game_level_score(g);
        append_int(line, sizeof(line), scored);
        append_text(line, sizeof(line), " of ");
        append_int(line, sizeof(line), current->par);
        line_colour = scored >= current->par ? colours->accent : colours->faint;
    } else {
        int best = game_best_score(g);
        if (best > 0) {
            append_text(line, sizeof(line), "best ");
            append_int(line, sizeof(line), best > g->score ? best : g->score);
        }
    }
    char chip[8] = "";
    if (g->multiplier > 1) {
        append_text(chip, sizeof(chip), "x");
        append_int(chip, sizeof(chip), g->multiplier);
    }
    char turns[16] = "";
    int turns_low = 0;
    if (modes[g->mode].turn_limit) {
        int left = game_turns_left(g);
        append_int(turns, sizeof(turns), left);
        append_text(turns, sizeof(turns), " left");
        turns_low = left <= 5;
    }

    if (screen->portrait) {
        float left = hud->x + 9.0f * unit;
        int size = font_fitted(score, scaled(screen, 21), (int)(hud->w * 0.42f), scaled(screen, 12));
        font_text(target, score, left, hud->y + 15.0f * unit, size, colours->bright, ALIGN_LEFT, 256);
        if (line[0]) {
            font_text(target, line, left, hud->y + 31.0f * unit, scaled(screen, 10), line_colour, ALIGN_LEFT, 256);
        }
        float chip_x = left + font_measure(score, size) + 7.0f * unit;
        if (chip[0]) {
            int chip_size = scaled(screen, 11);
            float cw = font_measure(chip, chip_size) + 11.0f * unit;
            float ch = 15.0f * unit;
            fill_rounded(target, chip_x, hud->y + 15.0f * unit - ch * 0.5f, cw, ch, ch * 0.5f, colours->accent, 256);
            font_text(target, chip, chip_x + cw * 0.5f, hud->y + 15.0f * unit, chip_size, colours->bg, ALIGN_CENTRE, 256);
        }
        if (turns[0]) {
            float right = screen->menu_button.x - 4.0f * unit;
            font_text(target, turns, right, hud->y + 32.0f * unit, scaled(screen, 10), turns_low ? colours->warn : colours->faint, ALIGN_RIGHT, 256);
        }
    } else {
        float mid = hud->x + hud->w * 0.5f;
        float inner = hud->w - 10.0f * unit;
        int size = font_fitted(score, scaled(screen, 25), (int)inner, scaled(screen, 12));
        font_text(target, score, mid, hud->y + 53.0f * unit, size, colours->bright, ALIGN_CENTRE, 256);
        if (line[0]) {
            int line_size = font_fitted(line, scaled(screen, 10), (int)inner, scaled(screen, 8));
            font_text(target, line, mid, hud->y + 72.0f * unit, line_size, line_colour, ALIGN_CENTRE, 256);
        }
        if (chip[0]) {
            int chip_size = scaled(screen, 12);
            float cw = font_measure(chip, chip_size) + 12.0f * unit;
            float ch = 17.0f * unit;
            fill_rounded(target, mid - cw * 0.5f, hud->y + 85.0f * unit, cw, ch, 8.0f * unit, colours->accent, 256);
            font_text(target, chip, mid, hud->y + 94.0f * unit, chip_size, colours->bg, ALIGN_CENTRE, 256);
        }
        if (turns[0]) {
            font_text(target, turns, mid, hud->y + 111.0f * unit, scaled(screen, 11), turns_low ? colours->warn : colours->faint, ALIGN_CENTRE, 256);
        }
    }
}

static void draw_pips(game *g, canvas *target) {
    const board *field = &g->field;
    for (int row = 0; row < field->rows; row++) {
        for (int col = 0; col < field->cols; col++) {
            if (!field->grid[row * field->cols + col]) {
                sprite_blit(target, &cell_pip, pip_x[col], pip_y[row], 256);
            }
        }
    }
}

static void draw_chain(game *g, canvas *target) {
    if (!g->chain_length) {
        return;
    }
    const board_layout *layout = &g->layout;
    int colour = g->chain[0]->colour;
    float swell = 0.0f;
    for (int index = 0; index < g->chain_length; index++) {
        swell = m_max(swell, g->chain[index]->swell);
    }
    float r = layout->radius * (1.0f + swell);
    float theme_glow = g->colours.spec->glow;
    if (g->glow > 0.01f && theme_glow > 0.05f) {
        int alpha = (int)(256.0f * m_min(1.0f, 0.35f + g->glow * 1.4f) * theme_glow);
        float half = halo_d * 0.5f;
        for (int index = 0; index < g->chain_length; index++) {
            const dot *item = g->chain[index];
            sprite_blit(target, &halos[colour], (int)(board_centre_x(layout, (float)item->col) - half), (int)(board_centre_y(layout, item->y) - half), alpha);
        }
    }
    float min_x = 1e9f, min_y = 1e9f, max_x = -1e9f, max_y = -1e9f;
    for (int index = 0; index < g->chain_length; index++) {
        float x = board_centre_x(layout, (float)g->chain[index]->col);
        float y = board_centre_y(layout, g->chain[index]->y);
        min_x = m_min(min_x, x);
        max_x = m_max(max_x, x);
        min_y = m_min(min_y, y);
        max_y = m_max(max_y, y);
    }
    int left = (int)(min_x - r) - 2;
    int top = (int)(min_y - r) - 2;
    raster_begin(&scan, left, top, (int)(max_x + r) + 3 - left, (int)(max_y + r) + 3 - top);
    float previous_x = 0.0f, previous_y = 0.0f;
    for (int index = 0; index < g->chain_length; index++) {
        const dot *item = g->chain[index];
        float x = board_centre_x(layout, (float)item->col);
        float y = board_centre_y(layout, item->y);
        raster_circle(&scan, x, y, r, 0);
        if (index) {
            float bx = previous_x + (x - previous_x) * item->grow;
            float by = previous_y + (y - previous_y) * item->grow;
            raster_rod(&scan, previous_x, previous_y, bx, by, r);
            if (item->grow < 0.97f) {
                raster_circle(&scan, bx, by, r, 0);
            }
        }
        previous_x = x;
        previous_y = y;
    }
    raster_fill(&scan, target, g->colours.lit[colour], 256);
}

static void draw_dots(game *g, canvas *target) {
    const board_layout *layout = &g->layout;
    int reduced = game_reduced_motion(g);
    for (int index = 0; index < g->field.count; index++) {
        const dot *item = g->field.dots[index];
        if (item->linked) {
            continue;
        }
        if (item->wobble != 0.0f && !reduced) {
            float wobble = dot_wobble_amount(item);
            int w = m_round(bead_d * (1.0f + wobble));
            int h = m_round(bead_d * (1.0f - wobble));
            float top = bead_top + item->y * layout->cell;
            sprite_blit_scaled(target, &beads[item->colour][0], bead_x[item->col] - (w - bead_d) / 2, m_round(top - (h - bead_d) * 0.5f), w, h);
            continue;
        }
        int y;
        int phase;
        if (item->y == (float)item->row) {
            y = bead_y[item->row];
            phase = bead_phase[item->row];
        } else {
            float top = bead_top + item->y * layout->cell;
            y = (int)m_floor(top);
            phase = (int)((top - y) * PHASES);
            if (phase >= PHASES) {
                phase = PHASES - 1;
            }
        }
        sprite_blit(target, &beads[item->colour][phase], bead_x[item->col], y, 256);
    }
}

static void blit_glow(canvas *target, int colour, float x, float y, int d, int alpha) {
    if (d > glow_pick_max) {
        d = glow_pick_max;
    } else if (d < 0) {
        d = 0;
    }
    int rung = glow_pick[d];
    int half = glow_half[rung];
    sprite_blit(target, &glows[colour][rung], (int)x - half, (int)y - half, alpha);
}

static void draw_popping(game *g, canvas *target) {
    for (int index = 0; index < g->popping_count; index++) {
        const popping_dot *going = &g->popping[index];
        if (going->burst) {
            continue;
        }
        float fade = m_clamp(going->at / POP_STAGGER / 2.0f, 0.0f, 1.0f);
        if (g->mono) {
            int size = m_round(bead_d * (0.55f + 0.45f * fade));
            sprite_blit_scaled(target, &beads[going->colour][0], m_round(going->x - size * 0.5f), m_round(going->y - size * 0.5f), size, size);
            continue;
        }
        blit_glow(target, going->colour, going->x, going->y, (int)(bead_d * (0.75f + 0.35f * fade)), (int)(180 + 75 * fade));
    }
}

static void glow_particles(canvas *target, const particle *items, int count, float floor, float spread, float alpha, float lift) {
    for (int index = 0; index < count; index++) {
        const particle *item = &items[index];
        float fade = 1.0f - item->age / item->life;
        blit_glow(target, item->colour, item->x, item->y, (int)(item->size * (floor + spread * fade)), (int)(lift + alpha * fade));
    }
}

static void draw_particles(game *g, canvas *target) {
    const particles *fx = &g->fx;
    glow_particles(target, fx->dust, fx->dust_count, 0.7f, 0.6f, 110.0f, 0.0f);
    for (int index = 0; index < fx->flash_count; index++) {
        const flash *item = &fx->flashes[index];
        float fade = 1.0f - item->age / item->life;
        blit_glow(target, item->colour, item->x, item->y, (int)(item->size * (0.45f + 0.55f * fade)), (int)(235 * fade));
    }
    glow_particles(target, fx->sparks, fx->spark_count, 0.4f, 0.6f, 165.0f, 90.0f);
    for (int index = 0; index < fx->ring_count; index++) {
        const ring *item = &fx->rings[index];
        float t = item->age / item->life;
        float radius = fx_ring_radius(item);
        float width = m_max(0.7f, item->width * (1.0f - t));
        fill_ring(target, item->x, item->y, radius - width, radius, g->colours.hot[item->colour], (int)(190 * (1.0f - t)));
    }
}

static void draw_hint_rings(game *g, canvas *target) {
    if (!g->hint_active || !game_reduced_motion(g)) {
        return;
    }
    float fade = 1.0f - g->hint_age / HINT_RING_LIFE;
    float radius = g->layout.radius * 1.3f;
    float width = 2.0f * g->screen.unit;
    for (int index = 0; index < g->hint_count; index++) {
        const dot *item = g->hint_dots[index];
        fill_ring(target, board_centre_x(&g->layout, (float)item->col), board_centre_y(&g->layout, item->y), radius - width, radius, g->colours.cursor_live, (int)(200 * fade));
    }
}

static void draw_cursor(game *g, canvas *target) {
    if (g->phase != PHASE_PLAYING || !g->cursor_visible) {
        return;
    }
    int live = g->chain_length > 0;
    float pulse = 1.0f + m_sin(g->time * 3.4f) * (live ? 0.05f : 0.03f);
    float radius = g->layout.radius * 1.34f * pulse;
    float width = (live ? 3.0f : 2.2f) * g->screen.unit;
    fill_ring(target, board_centre_x(&g->layout, (float)g->cursor_col), board_centre_y(&g->layout, (float)g->cursor_row), radius - width, radius, live ? g->colours.cursor_live : g->colours.cursor, live ? 240 : 195);
}

static void draw_floaters(game *g, canvas *target) {
    for (int index = 0; index < g->fx.floater_count; index++) {
        const floater *item = &g->fx.floaters[index];
        float t = item->age / item->life;
        int size = scaled(&g->screen, item->scale < 1.5f ? 13.0f : 16.0f);
        font_text(target, item->text, item->x, item->y, size, g->colours.hot[item->colour], ALIGN_CENTRE, (int)(256 * (1.0f - t * t)));
    }
}

static void draw_banner(game *g, canvas *target) {
    if (!g->banner_active) {
        return;
    }
    float unit = g->screen.unit;
    float fade = m_min(1.0f, g->banner_age / 0.18f);
    if (g->banner_age > g->banner_life - 0.4f) {
        fade = m_max(0.0f, (g->banner_life - g->banner_age) / 0.4f);
    }
    const board_layout *layout = &g->layout;
    float h = 46.0f * unit;
    float y = layout->y + layout->height * 0.5f - h * 0.5f;
    fill_rounded(target, layout->x, y, layout->width, h, 8.0f * unit, g->colours.panel, (int)(238 * fade));
    int alpha = (int)(256 * fade);
    float mid = layout->x + layout->width * 0.5f;
    font_text(target, g->banner_text, mid, y + 16.0f * unit, scaled(&g->screen, 14), g->colours.bright, ALIGN_CENTRE, alpha);
    if (g->banner_sub[0]) {
        int size = scaled(&g->screen, 11);
        pixel tint = g->banner_star ? g->colours.accent : g->colours.dim;
        float shift = g->banner_star ? 7.0f * unit : 0.0f;
        font_text(target, g->banner_sub, mid + shift, y + 33.0f * unit, size, tint, ALIGN_CENTRE, alpha);
        if (g->banner_star && fade > 0.5f) {
            draw_star(target, mid + shift - font_measure(g->banner_sub, size) * 0.5f - 8.0f * unit, y + 33.0f * unit, 5.0f * unit, g->colours.accent, 1, unit);
        }
    }
}

static void play_frame(game *g, canvas *target) {
    char key[96];
    make_hud_key(g, key, sizeof(key));
    if (strcmp(key, hud_key) != 0) {
        bake_background(g);
        strcpy(hud_key, key);
    }
    canvas_unclip(target);
    canvas_copy(target, &background);
    canvas_clip(target, well_x0, well_y0, well_x1, well_y1);
    draw_pips(g, target);
    draw_chain(g, target);
    draw_dots(g, target);
    draw_popping(g, target);
    draw_particles(g, target);
    draw_hint_rings(g, target);
    draw_cursor(g, target);
    const rect *field = &g->screen.field;
    canvas_clip(target, (int)field->x, (int)field->y, (int)(field->x + field->w), (int)(field->y + field->h));
    draw_floaters(g, target);
    draw_banner(g, target);
    canvas_unclip(target);
    draw_hud(g, target);
}

static void capture_backdrop(game *g, canvas *target) {
    if (g->mono) {
        canvas_unclip(&backdrop);
        canvas_fill(&backdrop, 0, 0, backdrop.width, backdrop.height, g->colours.bg);
        return;
    }
    int width = target->width / FROST;
    int height = target->height / FROST;
    for (int y = 0; y < height; y++) {
        for (int x = 0; x < width; x++) {
            int r = 0, gr = 0, b = 0;
            for (int sy = 0; sy < FROST; sy++) {
                const pixel *row = target->pixels + (y * FROST + sy) * target->stride + x * FROST;
                for (int sx = 0; sx < FROST; sx++) {
                    pixel value = row[sx];
                    r += value >> 11;
                    gr += (value >> 5) & 63;
                    b += value & 31;
                }
            }
            uint16_t *out = frost_pixels + (y * width + x) * 3;
            out[0] = (uint16_t)r;
            out[1] = (uint16_t)gr;
            out[2] = (uint16_t)b;
        }
    }
    canvas_unclip(&backdrop);
    canvas_fill(&backdrop, 0, 0, backdrop.width, backdrop.height, g->colours.bg);
    for (int y = 0; y < height; y++) {
        for (int x = 0; x < width; x++) {
            int sum[3] = {0, 0, 0};
            int weight = 0;
            for (int dy = -1; dy <= 1; dy++) {
                for (int dx = -1; dx <= 1; dx++) {
                    int nx = x + dx, ny = y + dy;
                    if (nx < 0 || ny < 0 || nx >= width || ny >= height) {
                        continue;
                    }
                    const uint16_t *in = frost_pixels + (ny * width + nx) * 3;
                    int w = (dx == 0 ? 2 : 1) * (dy == 0 ? 2 : 1);
                    sum[0] += in[0] * w;
                    sum[1] += in[1] * w;
                    sum[2] += in[2] * w;
                    weight += w;
                }
            }
            int samples = weight * FROST * FROST;
            pixel value = (pixel)(((sum[0] / samples) << 11) | ((sum[1] / samples) << 5) | (sum[2] / samples));
            canvas_fill(&backdrop, x * FROST, y * FROST, FROST, FROST, value);
        }
    }
    const theme_spec *spec = g->colours.spec;
    canvas_blend(&backdrop, 0, 0, backdrop.width, backdrop.height, pack_rgb(spec->scrim), spec->scrim_alpha);
}

static void draw_row(game *g, canvas *target, const menu_layout *menu, int index) {
    const menu_row *row = &g->rows[index];
    const theme *colours = &g->colours;
    const screen_layout *screen = &g->screen;
    float unit = screen->unit;
    rect area = ui_row_rect(g, menu, index);
    int selected = index == g->menu_index && (g->press == PRESS_ROW || g->press == PRESS_NONE);
    pixel ink = selected ? colours->bg : colours->normal;
    pixel quiet = selected ? colours->bg : colours->faint;
    fill_rounded(target, area.x, area.y, area.w, area.h, 5.0f * unit, selected ? colours->accent : colours->panel, selected ? 256 : 236);
    float mid = area.y + area.h * 0.5f;
    if (row->kind == ROW_OPTION) {
        const char *value = game_option_value(g, row->param);
        font_text(target, row->label, area.x + 12.0f * unit, mid, scaled(screen, 12), ink, ALIGN_LEFT, 256);
        float right = area.x + area.w - 11.0f * unit;
        if (selected) {
            font_text(target, ">", right, mid, scaled(screen, 11), quiet, ALIGN_RIGHT, 256);
            font_text(target, value, right - 13.0f * unit, mid, scaled(screen, 12), ink, ALIGN_RIGHT, 256);
            font_text(target, "<", right - 17.0f * unit - font_measure(value, scaled(screen, 12)), mid, scaled(screen, 11), quiet, ALIGN_RIGHT, 256);
        } else {
            font_text(target, value, right, mid, scaled(screen, 12), quiet, ALIGN_RIGHT, 256);
        }
    } else {
        font_text(target, row->label, area.x + area.w * 0.5f, mid, scaled(screen, 13), ink, ALIGN_CENTRE, 256);
    }
}

static void draw_preview(game *g, canvas *target, const char *cells, float x, float y, float w, float h) {
    float cell = m_min(w / LEVEL_COLS, h / LEVEL_ROWS);
    int d = (int)(cell * 0.8f);
    if (d < 3) {
        d = 3;
    }
    float ox = x + (w - cell * LEVEL_COLS) * 0.5f + (cell - d) * 0.5f;
    float oy = y + (h - cell * LEVEL_ROWS) * 0.5f + (cell - d) * 0.5f;
    for (int row = 0; row < LEVEL_ROWS; row++) {
        for (int col = 0; col < LEVEL_COLS; col++) {
            char value = cells[row * LEVEL_COLS + col];
            if (value < '1' || value > '9') {
                continue;
            }
            const sprite *pip = preview_pip_for(&g->colours, (value - '1') % DOT_COLOURS, d);
            sprite_blit(target, pip, (int)(ox + col * cell), (int)(oy + row * cell), 256);
        }
    }
}

static void draw_levels_page(game *g, canvas *target, const menu_layout *menu) {
    const theme *colours = &g->colours;
    const screen_layout *screen = &g->screen;
    float unit = screen->unit;
    int lines = ui_level_lines(menu);
    for (int line = 0; line < menu->grid_lines; line++) {
        int source = g->grid_scroll + line;
        if (source >= lines) {
            break;
        }
        for (int column = 0; column < menu->grid_cols; column++) {
            int index = source * menu->grid_cols + column;
            if (index >= LEVEL_COUNT) {
                break;
            }
            rect cell = ui_level_rect(menu, line, column);
            int selected = (g->menu_index == 0 && g->grid_pick == index && g->press != PRESS_SCROLL) || (g->press == PRESS_LEVEL && g->press_item == index);
            fill_rounded(target, cell.x, cell.y, cell.w, cell.h, 4.0f * unit, selected ? colours->accent : colours->panel, selected ? 256 : 236);
            char number[8];
            format_int(number, index + 1);
            font_text(target, number, cell.x + 5.0f * unit, cell.y + 9.0f * unit, scaled(screen, 10), selected ? colours->bg : colours->dim, ALIGN_LEFT, 256);
            if (game_level_contested(index)) {
                int starred = game_level_starred(g, index);
                pixel tint = selected ? colours->bg : starred ? colours->accent : colours->faint;
                draw_star(target, cell.x + cell.w - 9.0f * unit, cell.y + 9.0f * unit, 5.0f * unit, tint, starred, unit);
            }
            if (!game_level_unlocked(g, index)) {
                draw_lock(target, cell.x + cell.w * 0.5f, cell.y + cell.h * 0.5f + 3.0f * unit, 7.0f * unit, selected ? colours->bg : colours->faint);
                continue;
            }
            draw_preview(g, target, level_list[index].cells, cell.x, cell.y + 13.0f * unit, cell.w, cell.h - 16.0f * unit);
        }
    }
    if (lines > menu->grid_lines) {
        float track = menu->cell_h * menu->grid_lines + menu->cell_gap * (menu->grid_lines - 1);
        float bar = track * menu->grid_lines / lines;
        float offset = track * g->grid_scroll / lines;
        fill_rounded(target, menu->scrollbar_x, menu->grid_y, 3.0f * unit, track, 1.5f * unit, colours->panel_edge, 256);
        fill_rounded(target, menu->scrollbar_x, menu->grid_y + offset, 3.0f * unit, bar, 1.5f * unit, colours->dim, 256);
    }
    draw_row(g, target, menu, 1);
    if (g->notice) {
        font_text(target, g->notice, screen->width * 0.5f, menu->back_y - 10.0f * unit, scaled(screen, 10), colours->warn, ALIGN_CENTRE, 256);
    }
}

static void draw_seed_page(game *g, canvas *target, const menu_layout *menu) {
    const theme *colours = &g->colours;
    const screen_layout *screen = &g->screen;
    float unit = screen->unit;
    int seed[SEED_DOTS];
    seed_colours(g->seed_draft, seed);
    float d = (float)bead_d;
    for (int index = 0; index < SEED_DOTS; index++) {
        float x = ui_seed_dot_x(g, menu, index);
        if (g->menu_index == 0 && g->seed_dot == index) {
            fill_ring(target, x, menu->seed_y, d * 0.5f + 3.0f * unit, d * 0.5f + 5.0f * unit, colours->accent, 256);
        }
        sprite_blit(target, &beads[seed[index]][0], (int)(x - d * 0.5f), (int)(menu->seed_y - d * 0.5f), 256);
    }
    char code[SEED_DOTS + 1];
    seed_code(g->seed_draft, code);
    font_text(target, code, screen->width * 0.5f, menu->seed_y + 30.0f * unit, scaled(screen, 13), colours->dim, ALIGN_CENTRE, 256);
    font_text(target, "Tap a dot to change it", screen->width * 0.5f, menu->seed_y + 46.0f * unit, scaled(screen, 10), colours->faint, ALIGN_CENTRE, 256);
    for (int index = 1; index < g->row_count; index++) {
        draw_row(g, target, menu, index);
    }
}

static void draw_rank(game *g, canvas *target, const menu_layout *menu) {
    const screen_layout *screen = &g->screen;
    int stars = game_rank(g);
    float mid = screen->width * 0.5f;
    float first = mid - menu->rank_gap * (RANK_MAX - 1) * 0.5f;
    for (int index = 0; index < RANK_MAX; index++) {
        int earned = index < stars;
        draw_star(target, first + index * menu->rank_gap, menu->rank_y, menu->rank_r, earned ? g->colours.accent : g->colours.faint, earned, screen->unit);
    }
    char note[48];
    if (game_over_note(g, note, sizeof(note))) {
        font_text(target, note, mid, menu->rank_note_y, scaled(screen, 10), g->colours.faint, ALIGN_CENTRE, 256);
    }
}

static const char *const about_lines[] = {
    "Freeware",
    "",
    "Created by Phil - @Gadgetoid",
    "github.com/Gadgetoid/dots-pda",
    "",
    "",
    "Mona Sans by GitHub, SIL OFL 1.1",
};

static void draw_about_page(game *g, canvas *target, const menu_layout *menu) {
    const screen_layout *screen = &g->screen;
    float unit = screen->unit;
    unsigned count = sizeof(about_lines) / sizeof(about_lines[0]);
    float height = 16.0f * unit;
    for (unsigned index = 0; index < count; index++) {
        height += (about_lines[index][0] ? 17.0f : 9.0f) * unit;
    }
    fill_rounded(target, menu->menu_x, menu->rows_top - 8.0f * unit, menu->menu_w, height, 5.0f * unit, g->colours.panel, 236);
    float y = menu->rows_top + 4.0f * unit;
    for (unsigned index = 0; index < count; index++) {
        const char *line = about_lines[index];
        if (line[0]) {
            int size = font_fitted(line, scaled(screen, 11), (int)(menu->menu_w - 12.0f * unit), scaled(screen, 8));
            font_text(target, line, screen->width * 0.5f, y, size, index == 0 ? g->colours.normal : g->colours.dim, ALIGN_CENTRE, 256);
        }
        y += (line[0] ? 17.0f : 9.0f) * unit;
    }
    draw_row(g, target, menu, 0);
}

static void draw_menu(game *g, canvas *target) {
    const theme *colours = &g->colours;
    const screen_layout *screen = &g->screen;
    float unit = screen->unit;
    menu_layout menu;
    ui_menu_layout(g, &menu);
    const char *heading = game_page_heading(g);
    if (heading[0]) {
        int size = font_fitted(heading, scaled(screen, 18), screen->width - (int)(24 * unit), scaled(screen, 11));
        font_text(target, heading, screen->width * 0.5f, menu.heading_y, size, colours->bright, ALIGN_CENTRE, 256);
    }
    char sub[64];
    if (game_page_sub(g, sub, sizeof(sub))) {
        int size = font_fitted(sub, scaled(screen, 11), screen->width - (int)(12 * unit), scaled(screen, 8));
        font_text(target, sub, screen->width * 0.5f, menu.sub_y, size, colours->dim, ALIGN_CENTRE, 256);
    }
    if (g->page == PAGE_LEVELS) {
        draw_levels_page(g, target, &menu);
        return;
    }
    if (g->page == PAGE_SEED) {
        draw_seed_page(g, target, &menu);
        return;
    }
    if (g->page == PAGE_ABOUT) {
        draw_about_page(g, target, &menu);
        return;
    }
    if (g->page == PAGE_OVER && modes[g->mode].turn_limit) {
        draw_rank(g, target, &menu);
    }
    for (int index = 0; index < g->row_count; index++) {
        draw_row(g, target, &menu, index);
    }
    if (g->notice) {
        font_text(target, g->notice, screen->width * 0.5f, menu.notice_y, scaled(screen, 10), colours->warn, ALIGN_CENTRE, 256);
    }
}

static uint32_t mix_signature(uint32_t hash, uint32_t value) {
    return (hash ^ value) * 16777619u;
}

static uint32_t signature(const game *g) {
    uint32_t hash = 2166136261u;
    hash = mix_signature(hash, g->page);
    hash = mix_signature(hash, g->menu_index);
    hash = mix_signature(hash, g->grid_pick);
    hash = mix_signature(hash, g->grid_scroll);
    hash = mix_signature(hash, g->seed_draft);
    hash = mix_signature(hash, g->seed_dot);
    hash = mix_signature(hash, (uint32_t)(uintptr_t)g->notice);
    hash = mix_signature(hash, g->score);
    hash = mix_signature(hash, g->press);
    hash = mix_signature(hash, g->press_item);
    for (int index = 0; index < SETTING_COUNT; index++) {
        hash = mix_signature(hash, g->settings[index]);
    }
    return hash;
}

int draw_frame(game *g, canvas *target) {
    if (g->rebake) {
        prepare(g);
        g->rebake = 0;
        has_backdrop = 0;
    }
    g->dirty = 0;
    if (g->page == PAGE_NONE) {
        has_backdrop = 0;
        menu_signed = 0;
        play_frame(g, target);
        return 1;
    }
    if (!has_backdrop) {
        play_frame(g, target);
        capture_backdrop(g, target);
        has_backdrop = 1;
        menu_signed = 0;
    }
    uint32_t sig = signature(g);
    if (menu_signed && sig == menu_signature) {
        return 0;
    }
    menu_signature = sig;
    menu_signed = 1;
    canvas_unclip(target);
    canvas_copy(target, &backdrop);
    draw_menu(g, target);
    return 1;
}
