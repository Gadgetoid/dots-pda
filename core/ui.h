#ifndef DOTS_UI_H
#define DOTS_UI_H

#include "game.h"

typedef struct {
    float heading_y, sub_y;
    float menu_x, menu_w;
    float rows_top, row_pitch, row_h;
    float rank_y, rank_note_y, rank_r, rank_gap;
    float grid_x, grid_y, cell_w, cell_h, cell_gap;
    int grid_cols, grid_lines;
    float scrollbar_x;
    float back_y;
    float seed_y, seed_d, seed_step, seed_rows_top;
    float notice_y;
} menu_layout;

void ui_menu_layout(const game *g, menu_layout *out);
rect ui_row_rect(const game *g, const menu_layout *menu, int index);
rect ui_level_rect(const menu_layout *menu, int line, int column);
float ui_seed_dot_x(const game *g, const menu_layout *menu, int index);
int ui_level_lines(const menu_layout *menu);

#endif
