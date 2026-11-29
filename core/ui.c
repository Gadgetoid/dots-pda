#include "ui.h"

#include "maths.h"

void ui_menu_layout(const game *g, menu_layout *out) {
    float unit = g->screen.unit;
    float width = (float)g->screen.width;
    float height = (float)g->screen.height;
    out->heading_y = 20.0f * unit;
    out->sub_y = 38.0f * unit;
    out->menu_w = m_min(212.0f * unit, width - 28.0f * unit);
    out->menu_x = (width - out->menu_w) * 0.5f;
    out->rows_top = 54.0f * unit;
    out->row_pitch = 31.0f * unit;
    out->row_h = 27.0f * unit;
    out->rank_y = 66.0f * unit;
    out->rank_note_y = 86.0f * unit;
    out->rank_r = 7.0f * unit;
    out->rank_gap = 19.0f * unit;
    out->cell_gap = 3.0f * unit;
    out->grid_cols = g->screen.portrait ? 4 : 5;
    out->grid_x = 12.0f * unit;
    out->grid_y = 54.0f * unit;
    out->scrollbar_x = width - 8.0f * unit;
    out->cell_w = (out->scrollbar_x - 4.0f * unit - out->grid_x - out->cell_gap * (out->grid_cols - 1)) / out->grid_cols;
    out->cell_h = 46.0f * unit;
    out->back_y = height - 34.0f * unit;
    float room = out->back_y - 16.0f * unit - out->grid_y;
    out->grid_lines = (int)((room + out->cell_gap) / (out->cell_h + out->cell_gap));
    if (out->grid_lines < 1) {
        out->grid_lines = 1;
    }
    out->seed_d = 26.0f * unit;
    out->seed_step = m_min(out->seed_d + 8.0f * unit, (width - 16.0f * unit) / SEED_DOTS);
    out->seed_y = 76.0f * unit;
    out->seed_rows_top = out->seed_y + 64.0f * unit;
    out->notice_y = height - 12.0f * unit;
}

static void row_metrics(const game *g, const menu_layout *menu, int count, float top, float *first, float *pitch, float *height) {
    float room = g->screen.height - top - 8.0f * g->screen.unit;
    float gap = menu->row_pitch - menu->row_h;
    *pitch = menu->row_pitch;
    if (count * *pitch - gap > room) {
        *pitch = room / count;
    }
    *height = *pitch - gap;
    float used = count * *pitch - gap;
    *first = top + m_max(0.0f, (room - used) * 0.5f);
}

rect ui_row_rect(const game *g, const menu_layout *menu, int index) {
    rect area = {menu->menu_x, 0.0f, menu->menu_w, menu->row_h};
    if (g->page == PAGE_LEVELS || g->page == PAGE_ABOUT) {
        area.y = menu->back_y;
        return area;
    }
    if (g->page == PAGE_SEED) {
        if (index == 0) {
            area.x = 0.0f;
            area.y = menu->seed_y - menu->seed_d;
            area.w = (float)g->screen.width;
            area.h = menu->seed_d * 2.0f;
            return area;
        }
        int count = g->row_count - 1;
        float pitch = m_min(menu->row_pitch, (g->screen.height - menu->seed_rows_top - 2.0f * g->screen.unit) / count);
        area.y = menu->seed_rows_top + (index - 1) * pitch;
        area.h = pitch - (menu->row_pitch - menu->row_h);
        return area;
    }
    float top = menu->rows_top;
    if (g->page == PAGE_OVER && modes[g->mode].turn_limit) {
        top = menu->rank_note_y + 16.0f * g->screen.unit;
    }
    float first, pitch, height;
    row_metrics(g, menu, g->row_count, top, &first, &pitch, &height);
    area.y = first + index * pitch;
    area.h = height;
    return area;
}

rect ui_level_rect(const menu_layout *menu, int line, int column) {
    rect area;
    area.x = menu->grid_x + column * (menu->cell_w + menu->cell_gap);
    area.y = menu->grid_y + line * (menu->cell_h + menu->cell_gap);
    area.w = menu->cell_w;
    area.h = menu->cell_h;
    return area;
}

float ui_seed_dot_x(const game *g, const menu_layout *menu, int index) {
    return g->screen.width * 0.5f - menu->seed_step * (SEED_DOTS - 1) * 0.5f + index * menu->seed_step;
}

int ui_level_lines(const menu_layout *menu) {
    return (LEVEL_COUNT + menu->grid_cols - 1) / menu->grid_cols;
}
