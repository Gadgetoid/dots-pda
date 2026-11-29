#ifndef DOTS_LOOK_H
#define DOTS_LOOK_H

#include "gfx.h"

#define DOT_COLOURS 5
#define THEME_COUNT 2
#define DOT_RADIUS_RATIO 0.34f
#define WELL_PAD 0.22f

typedef struct {
    const char *name;
    rgb bg, well, cell, panel, panel_edge;
    rgb bright, normal, dim, faint, cursor, cursor_live, accent, warn;
    rgb scrim;
    int scrim_alpha;
    float glow, sheen, shade;
    rgb dots[DOT_COLOURS][2];
    int mono;
    float shape_strength;
    int hollow[DOT_COLOURS];
    int cross[DOT_COLOURS];
} theme_spec;

typedef struct {
    const theme_spec *spec;
    int index;
    pixel bg, well, cell, panel, panel_edge;
    pixel bright, normal, dim, faint, cursor, cursor_live, accent, warn;
    pixel base[DOT_COLOURS], lit[DOT_COLOURS], hot[DOT_COLOURS];
    rgb hot_rgb[DOT_COLOURS], sheen_rgb[DOT_COLOURS], shade_rgb[DOT_COLOURS];
} theme;

extern const theme_spec theme_specs[THEME_COUNT];
extern const theme_spec mono_theme_specs[THEME_COUNT];
extern const int dot_shape_sides[DOT_COLOURS];
extern const float dot_shape_corner[DOT_COLOURS];

void theme_build(theme *out, int index, int mono);

typedef struct {
    float x, y, w, h;
} rect;

typedef struct {
    int width, height;
    int portrait;
    float unit;
    float margin;
    rect field;
    rect hud;
    rect menu_button;
} screen_layout;

typedef struct {
    int cols, rows;
    float cell, radius, width, height, x, y;
    rect well;
} board_layout;

void screen_layout_build(screen_layout *out, int width, int height);
void board_layout_build(board_layout *out, const screen_layout *screen, int cols, int rows);
float board_centre_x(const board_layout *layout, float col);
float board_centre_y(const board_layout *layout, float row);
int scaled(const screen_layout *screen, float size);
int rect_contains(const rect *area, float x, float y);

#endif
