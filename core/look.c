#include "look.h"

#include "maths.h"

#define REFERENCE_SIDE 240.0f
#define MARGIN 5.0f
#define HUD_BAR 40.0f
#define HUD_COLUMN 82.0f

const theme_spec theme_specs[THEME_COUNT] = {
    {
        "Dark",
        {0x12, 0x14, 0x1c},
        {0x18, 0x1b, 0x25},
        {0x27, 0x2c, 0x3c},
        {0x1a, 0x1e, 0x2b},
        {0x2c, 0x33, 0x46},
        {0xf2, 0xf5, 0xff},
        {0xc3, 0xcb, 0xe2},
        {0x8b, 0x93, 0xab},
        {0x79, 0x80, 0x9a},
        {0x8b, 0x93, 0xab},
        {0xf2, 0xf5, 0xff},
        {0x5f, 0xd7, 0xff},
        {0xff, 0x6b, 0x6b},
        {0x0a, 0x0c, 0x12},
        96,
        1.0f,
        0.42f,
        0.24f,
        {
            {{0xab, 0x8e, 0xfe}, {0xb0, 0x96, 0xfd}},
            {{0x06, 0x73, 0x96}, {0x2b, 0x88, 0xac}},
            {{0x38, 0xe8, 0xd1}, {0x6d, 0xfd, 0xe7}},
            {{0xd7, 0x19, 0x08}, {0xf1, 0x3c, 0x29}},
            {{0xec, 0x9f, 0x07}, {0xfe, 0xb0, 0x2e}},
        },
        0,
        0.16f,
        {0, 0, 0, 0, 0},
        {0, 0, 0, 0, 0},
    },
    {
        "Light",
        {0xfa, 0xf7, 0xf2},
        {0xf0, 0xec, 0xe4},
        {0xe4, 0xdf, 0xd5},
        {0xfd, 0xfb, 0xf7},
        {0xd8, 0xd1, 0xc3},
        {0x1e, 0x1a, 0x14},
        {0x4b, 0x44, 0x3a},
        {0x66, 0x5e, 0x52},
        {0x84, 0x7c, 0x6a},
        {0x8f, 0x86, 0x77},
        {0x4b, 0x44, 0x3a},
        {0x00, 0x91, 0xc2},
        {0xd9, 0x2b, 0x3f},
        {0x1e, 0x1a, 0x14},
        40,
        0.22f,
        0.30f,
        0.16f,
        {
            {{0x97, 0x1e, 0xf8}, {0x7f, 0x02, 0xd5}},
            {{0x11, 0x57, 0x85}, {0x00, 0x43, 0x6c}},
            {{0x10, 0x91, 0x9d}, {0x03, 0x7a, 0x85}},
            {{0x8a, 0x03, 0x16}, {0x6a, 0x00, 0x0d}},
            {{0xbc, 0x67, 0x0c}, {0xa0, 0x56, 0x02}},
        },
        0,
        0.16f,
        {0, 0, 0, 0, 0},
        {0, 0, 0, 0, 0},
    },
};

#define WHITE {0xff, 0xff, 0xff}
#define LIGHT {0xaa, 0xaa, 0xaa}
#define DARK {0x55, 0x55, 0x55}
#define BLACK {0x00, 0x00, 0x00}

const theme_spec mono_theme_specs[THEME_COUNT] = {
    {
        "Paper",
        LIGHT,
        WHITE,
        LIGHT,
        WHITE,
        BLACK,
        BLACK,
        BLACK,
        DARK,
        DARK,
        DARK,
        BLACK,
        BLACK,
        BLACK,
        WHITE,
        0,
        0.0f,
        0.0f,
        0.0f,
        {
            {BLACK, BLACK},
            {DARK, DARK},
            {DARK, DARK},
            {BLACK, BLACK},
            {BLACK, BLACK},
        },
        1,
        0.9f,
        {0, 0, 0, 0, 1},
        {0, 0, 0, 1, 0},
    },
    {
        "Ink",
        DARK,
        BLACK,
        DARK,
        BLACK,
        WHITE,
        WHITE,
        WHITE,
        LIGHT,
        LIGHT,
        LIGHT,
        WHITE,
        WHITE,
        WHITE,
        BLACK,
        0,
        0.0f,
        0.0f,
        0.0f,
        {
            {WHITE, WHITE},
            {LIGHT, LIGHT},
            {LIGHT, LIGHT},
            {WHITE, WHITE},
            {WHITE, WHITE},
        },
        1,
        0.9f,
        {0, 0, 0, 0, 1},
        {0, 0, 0, 1, 0},
    },
};

const int dot_shape_sides[DOT_COLOURS] = {3, 4, 4, 3, 0};
const float dot_shape_corner[DOT_COLOURS] = {-90.0f, 45.0f, 0.0f, 90.0f, 0.0f};

void theme_build(theme *out, int index, int mono) {
    const theme_spec *spec = mono ? &mono_theme_specs[index % THEME_COUNT] : &theme_specs[index % THEME_COUNT];
    rgb white = {255, 255, 255};
    rgb black = {0, 0, 0};
    out->spec = spec;
    out->index = index % THEME_COUNT;
    out->bg = pack_rgb(spec->bg);
    out->well = pack_rgb(spec->well);
    out->cell = pack_rgb(spec->cell);
    out->panel = pack_rgb(spec->panel);
    out->panel_edge = pack_rgb(spec->panel_edge);
    out->bright = pack_rgb(spec->bright);
    out->normal = pack_rgb(spec->normal);
    out->dim = pack_rgb(spec->dim);
    out->faint = pack_rgb(spec->faint);
    out->cursor = pack_rgb(spec->cursor);
    out->cursor_live = pack_rgb(spec->cursor_live);
    out->accent = pack_rgb(spec->accent);
    out->warn = pack_rgb(spec->warn);
    for (int colour = 0; colour < DOT_COLOURS; colour++) {
        rgb base = spec->dots[colour][0];
        rgb lit = spec->dots[colour][1];
        out->base[colour] = pack_rgb(base);
        out->lit[colour] = pack_rgb(lit);
        out->hot_rgb[colour] = spec->mono ? lit : mix_rgb(lit, white, 0.5f);
        out->hot[colour] = pack_rgb(out->hot_rgb[colour]);
        out->sheen_rgb[colour] = mix_rgb(base, white, spec->sheen);
        out->shade_rgb[colour] = mix_rgb(base, black, spec->shade);
    }
}

void screen_layout_build(screen_layout *out, int width, int height) {
    out->width = width;
    out->height = height;
    out->portrait = height >= width;
    out->unit = (width < height ? width : height) / REFERENCE_SIDE;
    float margin = MARGIN * out->unit;
    out->margin = margin;
    if (out->portrait) {
        float bar = HUD_BAR * out->unit;
        out->hud.x = margin;
        out->hud.y = margin;
        out->hud.w = width - margin * 2;
        out->hud.h = bar;
        out->field.x = margin;
        out->field.y = margin * 2 + bar;
        out->field.w = width - margin * 2;
        out->field.h = height - out->field.y - margin;
        float button = bar;
        out->menu_button.x = out->hud.x + out->hud.w - button;
        out->menu_button.y = out->hud.y;
        out->menu_button.w = button;
        out->menu_button.h = button;
    } else {
        float column = HUD_COLUMN * out->unit;
        out->hud.x = width - margin - column;
        out->hud.y = margin;
        out->hud.w = column;
        out->hud.h = height - margin * 2;
        out->field.x = margin;
        out->field.y = margin;
        out->field.w = out->hud.x - margin * 2;
        out->field.h = height - margin * 2;
        float button = HUD_BAR * out->unit;
        out->menu_button.x = out->hud.x;
        out->menu_button.y = out->hud.y + out->hud.h - button;
        out->menu_button.w = out->hud.w;
        out->menu_button.h = button;
    }
}

void board_layout_build(board_layout *out, const screen_layout *screen, int cols, int rows) {
    const rect *field = &screen->field;
    float cell = m_min(field->w / (cols + WELL_PAD * 2), field->h / (rows + WELL_PAD * 2));
    out->cols = cols;
    out->rows = rows;
    out->cell = cell;
    out->radius = cell * DOT_RADIUS_RATIO;
    out->width = cell * cols;
    out->height = cell * rows;
    out->x = field->x + (field->w - out->width) / 2;
    out->y = field->y + (field->h - out->height) / 2;
    float pad = cell * WELL_PAD;
    out->well.x = out->x - pad;
    out->well.y = out->y - pad;
    out->well.w = out->width + pad * 2;
    out->well.h = out->height + pad * 2;
}

float board_centre_x(const board_layout *layout, float col) {
    return layout->x + (col + 0.5f) * layout->cell;
}

float board_centre_y(const board_layout *layout, float row) {
    return layout->y + (row + 0.5f) * layout->cell;
}

int scaled(const screen_layout *screen, float size) {
    return m_round(size * screen->unit);
}

int rect_contains(const rect *area, float x, float y) {
    return x >= area->x && y >= area->y && x < area->x + area->w && y < area->y + area->h;
}
