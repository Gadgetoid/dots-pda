#include "board.h"

#include <string.h>

#define GRAVITY 46.0f
#define BOUNCE 0.26f
#define BOUNCE_FLOOR 3.5f
#define SPAWN_HEIGHT 1.4f
#define SPAWN_STAGGER 0.85f
#define WOBBLE_STIFFNESS 460.0f
#define WOBBLE_DAMPING 9.0f
#define WOBBLE_REST 0.002f
#define LINK_SWELL 0.16f
#define LINK_SWELL_RATE 9.0f
#define LINK_GROW_RATE 13.0f
#define HINT_BUDGET 700

static const int cardinals[4][2] = {{0, -1}, {1, 0}, {0, 1}, {-1, 0}};

void board_init(board *field, int cols, int rows, int min_chain, int colours, mulberry *random) {
    memset(field, 0, sizeof(*field));
    field->cols = cols;
    field->rows = rows;
    field->min_chain = min_chain;
    field->colours = colours;
    field->random = random;
}

dot *board_at(const board *field, int col, int row) {
    if (col >= 0 && col < field->cols && row >= 0 && row < field->rows) {
        return field->grid[col + row * field->cols];
    }
    return 0;
}

static void put(board *field, int col, int row, dot *item) {
    field->grid[col + row * field->cols] = item;
    if (item) {
        item->col = col;
        item->row = row;
    }
}

int board_settled(const board *field) {
    for (int index = 0; index < field->count; index++) {
        const dot *item = field->dots[index];
        if (item->vy != 0.0f || item->y != (float)item->row) {
            return 0;
        }
    }
    return 1;
}

static dot *new_dot(board *field, int col, int row, int colour) {
    for (int index = 0; index < MAX_DOTS; index++) {
        dot *item = &field->pool[index];
        if (item->alive) {
            continue;
        }
        memset(item, 0, sizeof(*item));
        item->alive = 1;
        item->colour = colour;
        put(field, col, row, item);
        item->y = (float)row;
        field->dots[field->count++] = item;
        return item;
    }
    return 0;
}

static void clear(board *field) {
    memset(field->grid, 0, sizeof(field->grid));
    for (int index = 0; index < MAX_DOTS; index++) {
        field->pool[index].alive = 0;
    }
    field->count = 0;
}

static void drop_in(board *field) {
    for (int index = 0; index < field->count; index++) {
        dot *item = field->dots[index];
        item->y = item->row - field->rows - SPAWN_HEIGHT - item->col * SPAWN_STAGGER * 0.4f;
    }
}

void board_fill(board *field) {
    clear(field);
    for (int row = field->rows - 1; row >= 0; row--) {
        for (int col = 0; col < field->cols; col++) {
            new_dot(field, col, row, mulberry_below(field->random, field->colours));
        }
    }
    drop_in(field);
}

void board_load(board *field, const char *cells) {
    clear(field);
    for (int row = field->rows - 1; row >= 0; row--) {
        for (int col = 0; col < field->cols; col++) {
            char cell = cells[row * field->cols + col];
            if (cell < '1' || cell > '9') {
                continue;
            }
            new_dot(field, col, row, cell - '1');
        }
    }
    board_collapse(field);
    drop_in(field);
}

static int adjacent(const dot *a, const dot *b) {
    int dc = a->col - b->col;
    int dr = a->row - b->row;
    return (dc < 0 ? -dc : dc) + (dr < 0 ? -dr : dr) == 1;
}

link_action board_link_action(const board *field, dot *const *chain, int length, const dot *next) {
    (void)field;
    if (!next || !length) {
        return LINK_NONE;
    }
    if (length >= 2 && next == chain[length - 2]) {
        return LINK_RETRACT;
    }
    for (int index = 0; index < length; index++) {
        if (chain[index] == next) {
            return LINK_NONE;
        }
    }
    if (next->colour != chain[0]->colour || !adjacent(next, chain[length - 1])) {
        return LINK_NONE;
    }
    return LINK_EXTEND;
}

static int has_pair(const board *field) {
    for (int row = 0; row < field->rows; row++) {
        for (int col = 0; col < field->cols; col++) {
            const dot *item = field->grid[row * field->cols + col];
            if (!item) {
                continue;
            }
            if (col + 1 < field->cols) {
                const dot *other = field->grid[row * field->cols + col + 1];
                if (other && other->colour == item->colour) {
                    return 1;
                }
            }
            if (row + 1 < field->rows) {
                const dot *other = field->grid[(row + 1) * field->cols + col];
                if (other && other->colour == item->colour) {
                    return 1;
                }
            }
        }
    }
    return 0;
}

static int in_path(dot *const *path, int length, const dot *item) {
    for (int index = 0; index < length; index++) {
        if (path[index] == item) {
            return 1;
        }
    }
    return 0;
}

static int walk_chain(const board *field, dot **path, int length, int want) {
    if (length >= want) {
        return 1;
    }
    dot *last = path[length - 1];
    for (int direction = 0; direction < 4; direction++) {
        dot *next = board_at(field, last->col + cardinals[direction][0], last->row + cardinals[direction][1]);
        if (!next || next->colour != last->colour || in_path(path, length, next)) {
            continue;
        }
        path[length] = next;
        if (walk_chain(field, path, length + 1, want)) {
            return 1;
        }
    }
    return 0;
}

static int has_chain(const board *field, int length) {
    if (length <= 1) {
        return field->count > 0;
    }
    if (length == 2) {
        return has_pair(field);
    }
    dot *path[MAX_DOTS];
    for (int index = 0; index < field->count; index++) {
        path[0] = field->dots[index];
        if (walk_chain(field, path, 1, length)) {
            return 1;
        }
    }
    return 0;
}

int board_move_available(const board *field) {
    if (field->min_chain <= 2) {
        return has_pair(field);
    }
    return has_chain(field, field->min_chain);
}

dot *board_stranded_dot(const board *field) {
    int counts[16] = {0};
    for (int index = 0; index < field->count; index++) {
        int colour = field->dots[index]->colour;
        if (colour >= 0 && colour < field->colours) {
            counts[colour]++;
        }
    }
    for (int index = 0; index < field->count; index++) {
        int colour = field->dots[index]->colour;
        if (colour >= 0 && colour < field->colours && counts[colour] < field->min_chain) {
            return field->dots[index];
        }
    }
    return 0;
}

typedef struct {
    const board *field;
    dot *path[MAX_DOTS];
    int length;
    dot *best[MAX_DOTS];
    int best_length;
    int want;
    int steps;
} search;

static int find_walk(search *state) {
    if (state->length > state->best_length) {
        memcpy(state->best, state->path, state->length * sizeof(dot *));
        state->best_length = state->length;
        if (state->best_length >= state->want) {
            return 1;
        }
    }
    if (--state->steps <= 0) {
        return 0;
    }
    dot *last = state->path[state->length - 1];
    for (int direction = 0; direction < 4; direction++) {
        dot *next = board_at(state->field, last->col + cardinals[direction][0], last->row + cardinals[direction][1]);
        if (!next || next->colour != last->colour || in_path(state->path, state->length, next)) {
            continue;
        }
        state->path[state->length++] = next;
        if (find_walk(state)) {
            return 1;
        }
        state->length--;
    }
    return 0;
}

int board_find_chain(const board *field, int want, dot **out) {
    static search state;
    state.field = field;
    state.best_length = 0;
    state.want = want;
    state.steps = HINT_BUDGET;
    for (int index = 0; index < field->count; index++) {
        if (state.steps <= 0) {
            break;
        }
        state.path[0] = field->dots[index];
        state.length = 1;
        if (find_walk(&state)) {
            break;
        }
    }
    memcpy(out, state.best, state.best_length * sizeof(dot *));
    return state.best_length;
}

void board_remove(board *field, dot *const *cells, int count) {
    for (int index = 0; index < count; index++) {
        dot *item = cells[index];
        if (board_at(field, item->col, item->row) == item) {
            put(field, item->col, item->row, 0);
        }
        for (int at = 0; at < field->count; at++) {
            if (field->dots[at] == item) {
                memmove(&field->dots[at], &field->dots[at + 1], (field->count - at - 1) * sizeof(dot *));
                field->count--;
                break;
            }
        }
        item->alive = 0;
    }
}

void board_collapse(board *field) {
    for (int col = 0; col < field->cols; col++) {
        int free_row = field->rows - 1;
        for (int row = field->rows - 1; row >= 0; row--) {
            dot *item = board_at(field, col, row);
            if (!item) {
                continue;
            }
            if (row != free_row) {
                put(field, col, row, 0);
                put(field, col, free_row, item);
            }
            free_row--;
        }
    }
}

void board_refill(board *field) {
    for (int col = 0; col < field->cols; col++) {
        int above = 0;
        for (int row = field->rows - 1; row >= 0; row--) {
            if (board_at(field, col, row)) {
                continue;
            }
            dot *item = new_dot(field, col, row, mulberry_below(field->random, field->colours));
            if (item) {
                item->y = -1.0f - SPAWN_HEIGHT - above * SPAWN_STAGGER;
            }
            above++;
        }
    }
}

void dot_nudge(dot *item, float amount) {
    item->wobble_v += amount;
}

float dot_wobble_amount(const dot *item) {
    return m_clamp(item->wobble, -WOBBLE_MAX, WOBBLE_MAX);
}

static float dot_step(dot *item, float dt) {
    float landed = 0.0f;
    float row = (float)item->row;
    if (item->y < row || item->vy != 0.0f) {
        item->vy += GRAVITY * dt;
        item->y += item->vy * dt;
        if (item->y >= row) {
            item->y = row;
            landed = item->vy;
            item->vy = landed > BOUNCE_FLOOR ? -landed * BOUNCE : 0.0f;
        }
    }
    float velocity = item->wobble_v;
    float wobble = item->wobble;
    if (velocity != 0.0f || wobble != 0.0f) {
        velocity += (-WOBBLE_STIFFNESS * wobble - WOBBLE_DAMPING * velocity) * dt;
        wobble += velocity * dt;
        if (m_abs(wobble) < WOBBLE_REST && m_abs(velocity) < WOBBLE_REST) {
            velocity = 0.0f;
            wobble = 0.0f;
        }
        item->wobble_v = velocity;
        item->wobble = wobble;
    }
    if (item->linked) {
        item->swell += (LINK_SWELL - item->swell) * m_min(1.0f, LINK_SWELL_RATE * dt);
        if (item->grow < 1.0f) {
            item->grow = m_min(1.0f, item->grow + LINK_GROW_RATE * dt);
        }
    } else if (item->swell != 0.0f) {
        item->swell -= item->swell * m_min(1.0f, LINK_SWELL_RATE * dt);
        if (item->swell < 0.001f) {
            item->swell = 0.0f;
        }
    }
    return landed;
}

float board_step(board *field, float dt, float audible, int *landings) {
    float hardest = 0.0f;
    for (int index = 0; index < field->count; index++) {
        float landed = dot_step(field->dots[index], dt);
        if (landings && landed >= audible) {
            (*landings)++;
        }
        if (landed > hardest) {
            hardest = landed;
        }
    }
    return hardest;
}
