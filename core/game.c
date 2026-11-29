#include "game.h"

#include <string.h>

#include "platform.h"
#include "sound.h"
#include "ui.h"

#define LOSE_DELAY 1.1f
#define WIN_DELAY 0.4f
#define SETTLE_GRACE 0.15f
#define MULTIPLIER_CHAIN 4
#define MULTIPLIER_MAX 9
#define GLOW_BASE 0.13f
#define GLOW_PER_DOT 0.075f
#define GLOW_MAX 0.5f
#define GLOW_RATE 7.0f
#define CHAIN_SPARK_RATE 5.0f
#define HINT_DELAY 8.0f
#define HINT_REPEAT 4.0f
#define HINT_WOBBLE 6.0f
#define REDUCED_MOTION_RATE 0.62f
#define REFERENCE_RADIUS 30.0f
#define DRAG_SLOP 6.0f
#define LINK_REACH 0.45f
#define STATE_VERSION 2
#define LAND_AUDIBLE 6.0f
#define LAND_VOICES 3
#define BLOCKED_GAP 0.12f
#define STATE_SIZE 4096

const mode_spec modes[MODE_COUNT] = {
    {"Classic", "Six by six, until nothing matches", 6, 6, 2, 5, 1, 0, 0, 0, 0},
    {"Puzzle", "Designed boards, one after another", LEVEL_COLS, LEVEL_ROWS, 2, 5, 0, 1, 0, 0, 1},
    {"Seeded", "The same board and thirty turns for everyone", 6, 6, 2, 5, 1, 0, 1, 30, 0},
};

static const int rank_lengths[RANK_MAX] = {3, 4, 5, 6, 7};

static const char *const setting_labels[SETTING_COUNT] = {"Theme", "Shapes", "Hints", "Motion", "Sound"};
static const char *const shapes_names[2] = {"Off", "On"};
static const char *const hints_names[2] = {"On", "Off"};
static const char *const motion_names[2] = {"Full", "Reduced"};
static const char *const sound_names[2] = {"On", "Off"};

void format_int(char *out, int value) {
    char digits[12];
    int length = 0;
    unsigned magnitude = value < 0 ? (unsigned)-value : (unsigned)value;
    do {
        digits[length++] = (char)('0' + magnitude % 10);
        magnitude /= 10;
    } while (magnitude);
    int at = 0;
    if (value < 0) {
        out[at++] = '-';
    }
    while (length) {
        out[at++] = digits[--length];
    }
    out[at] = 0;
}

void append_text(char *out, int capacity, const char *text) {
    int length = (int)strlen(out);
    while (*text && length < capacity - 1) {
        out[length++] = *text++;
    }
    out[length] = 0;
}

void append_int(char *out, int capacity, int value) {
    char number[12];
    format_int(number, value);
    append_text(out, capacity, number);
}

static int chain_score(int length) {
    return length * length * length * length;
}

void seed_colours(int seed, int colours[SEED_DOTS]) {
    int left = seed;
    for (int index = SEED_DOTS - 1; index >= 0; index--) {
        colours[index] = left % SEED_COLOURS;
        left /= SEED_COLOURS;
    }
}

static int seed_from_colours(const int colours[SEED_DOTS]) {
    int seed = 0;
    for (int index = 0; index < SEED_DOTS; index++) {
        seed = seed * SEED_COLOURS + colours[index];
    }
    return seed;
}

void seed_code(int seed, char out[SEED_DOTS + 1]) {
    int colours[SEED_DOTS];
    seed_colours(seed, colours);
    for (int index = 0; index < SEED_DOTS; index++) {
        out[index] = (char)('1' + colours[index]);
    }
    out[SEED_DOTS] = 0;
}

static int valid_seed(int seed) {
    return seed >= 0 && seed < SEED_COUNT;
}

static int daily_seed(const game *g) {
    return g->today >= 0 ? g->today % SEED_COUNT : -1;
}

const mode_spec *game_mode(const game *g) {
    return &modes[g->mode];
}

int game_reduced_motion(const game *g) {
    return g->settings[SETTING_MOTION] == 1;
}

static int hints_on(const game *g) {
    return g->settings[SETTING_HINTS] == 0;
}

int game_shapes_on(const game *g) {
    return g->mono || g->settings[SETTING_SHAPES] == 1;
}

static void put_u32(uint8_t *out, int *at, uint32_t value) {
    out[(*at)++] = (uint8_t)value;
    out[(*at)++] = (uint8_t)(value >> 8);
    out[(*at)++] = (uint8_t)(value >> 16);
    out[(*at)++] = (uint8_t)(value >> 24);
}

static uint32_t get_u32(const uint8_t *in, int *at) {
    uint32_t value = in[*at] | (in[*at + 1] << 8) | (in[*at + 2] << 16) | ((uint32_t)in[*at + 3] << 24);
    *at += 4;
    return value;
}

static void store(game *g) {
    static uint8_t out[STATE_SIZE];
    int at = 0;
    out[at++] = 'D';
    out[at++] = 'O';
    out[at++] = 'T';
    out[at++] = 'S';
    out[at++] = STATE_VERSION;
    out[at++] = SETTING_COUNT;
    for (int index = 0; index < SETTING_COUNT; index++) {
        out[at++] = (uint8_t)g->settings[index];
    }
    out[at++] = (uint8_t)g->mode;
    out[at++] = (uint8_t)g->level;
    put_u32(out, &at, (uint32_t)g->seed);
    for (int index = 0; index < MODE_COUNT; index++) {
        put_u32(out, &at, (uint32_t)g->best[index]);
    }
    for (int index = 0; index < LEVEL_COUNT; index++) {
        put_u32(out, &at, (uint32_t)g->progress[index]);
    }
    put_u32(out, &at, (uint32_t)g->seed_records);
    for (int index = 0; index < g->seed_records; index++) {
        put_u32(out, &at, g->seed_codes[index]);
        put_u32(out, &at, (uint32_t)g->seed_scores[index]);
    }
    platform_save(out, at);
}

static void restore(game *g) {
    static uint8_t in[STATE_SIZE];
    int length = platform_load(in, STATE_SIZE);
    int at = 0;
    if (length < 5 + SETTING_COUNT + 2 + 4 || memcmp(in, "DOTS", 4) != 0) {
        return;
    }
    at = 4;
    int version = in[at++];
    int settings = version >= 2 ? in[at++] : 4;
    for (int index = 0; index < settings; index++) {
        int value = in[at++] % 2;
        if (index < SETTING_COUNT) {
            g->settings[index] = value;
        }
    }
    g->mode = in[at++] % MODE_COUNT;
    g->level = in[at++] % LEVEL_COUNT;
    int seed = (int)get_u32(in, &at);
    if (valid_seed(seed)) {
        g->seed = seed;
    }
    if (version < 1 || version > STATE_VERSION) {
        return;
    }
    int needed = at + 4 * (MODE_COUNT + LEVEL_COUNT + 1);
    if (length < needed) {
        return;
    }
    for (int index = 0; index < MODE_COUNT; index++) {
        g->best[index] = (int)get_u32(in, &at);
    }
    for (int index = 0; index < LEVEL_COUNT; index++) {
        g->progress[index] = (int)get_u32(in, &at);
    }
    int records = (int)get_u32(in, &at);
    if (records < 0 || records > MAX_SEED_RECORDS || at + records * 8 > length) {
        records = 0;
    }
    for (int index = 0; index < records; index++) {
        g->seed_codes[index] = (uint16_t)get_u32(in, &at);
        g->seed_scores[index] = (int)get_u32(in, &at);
    }
    g->seed_records = records;
}

static int seed_best(const game *g, int seed) {
    for (int index = 0; index < g->seed_records; index++) {
        if (g->seed_codes[index] == seed) {
            return g->seed_scores[index];
        }
    }
    return 0;
}

static void record_seed(game *g, int seed, int score) {
    for (int index = 0; index < g->seed_records; index++) {
        if (g->seed_codes[index] == seed) {
            if (score > g->seed_scores[index]) {
                g->seed_scores[index] = score;
            }
            return;
        }
    }
    if (g->seed_records == MAX_SEED_RECORDS) {
        memmove(&g->seed_codes[0], &g->seed_codes[1], (MAX_SEED_RECORDS - 1) * sizeof(g->seed_codes[0]));
        memmove(&g->seed_scores[0], &g->seed_scores[1], (MAX_SEED_RECORDS - 1) * sizeof(g->seed_scores[0]));
        g->seed_records--;
    }
    g->seed_codes[g->seed_records] = (uint16_t)seed;
    g->seed_scores[g->seed_records] = score;
    g->seed_records++;
}

const level *game_level(const game *g) {
    if (!modes[g->mode].levels) {
        return 0;
    }
    int index = g->level < 0 ? 0 : g->level >= LEVEL_COUNT ? LEVEL_COUNT - 1 : g->level;
    return &level_list[index];
}

int game_level_score(const game *g) {
    return g->score - g->level_start_score;
}

static int level_cleared(const game *g, int index) {
    return g->progress[index] >= 0;
}

int game_level_unlocked(const game *g, int index) {
    return index <= 0 || level_cleared(g, index - 1);
}

int game_level_contested(int index) {
    return level_list[index].par > 0 && level_list[index].floor < level_list[index].par;
}

int game_level_starred(const game *g, int index) {
    if (!game_level_contested(index)) {
        return 0;
    }
    return level_cleared(g, index) && g->progress[index] >= level_list[index].par;
}

static int furthest_level(const game *g) {
    int furthest = 0;
    for (int index = 1; index < LEVEL_COUNT; index++) {
        if (game_level_unlocked(g, index)) {
            furthest = index;
        }
    }
    return furthest;
}

static int record_level(game *g, int index, int scored) {
    if (!level_cleared(g, index) || scored > g->progress[index]) {
        g->progress[index] = scored;
    }
    store(g);
    return game_level_starred(g, index);
}

int game_best_score(const game *g) {
    if (modes[g->mode].seeded) {
        return seed_best(g, g->seed);
    }
    return g->best[g->mode];
}

int game_turns_left(const game *g) {
    int limit = modes[g->mode].turn_limit;
    return limit ? (limit - g->turns > 0 ? limit - g->turns : 0) : 0;
}

int game_rank(const game *g) {
    if (!modes[g->mode].turn_limit || g->turns <= 0) {
        return 0;
    }
    int stars = 0;
    for (int index = 0; index < RANK_MAX; index++) {
        if ((int64_t)g->score >= (int64_t)chain_score(rank_lengths[index]) * g->turns) {
            stars++;
        }
    }
    return stars;
}

int game_board_lines(const game *g, char lines[2][40]) {
    const level *current = game_level(g);
    if (current) {
        lines[0][0] = 0;
        append_int(lines[0], 40, g->level + 1);
        append_text(lines[0], 40, " of ");
        append_int(lines[0], 40, LEVEL_COUNT);
        lines[1][0] = 0;
        append_text(lines[1], 40, current->name);
        return 2;
    }
    if (modes[g->mode].seeded) {
        char code[SEED_DOTS + 1];
        seed_code(g->seed, code);
        lines[0][0] = 0;
        append_text(lines[0], 40, "Code ");
        append_text(lines[0], 40, code);
        return 1;
    }
    return 0;
}

int game_busy(const game *g) {
    return g->popping_count > 0;
}

static void reset_round_state(game *g) {
    g->chain_length = 0;
    g->glow = 0.0f;
    g->cursor_col = modes[g->mode].cols / 2;
    g->cursor_row = modes[g->mode].rows / 2;
    fx_clear(&g->fx);
    g->popping_count = 0;
    g->phase = PHASE_PLAYING;
    g->page = PAGE_NONE;
    g->page_depth = 0;
    g->outcome = OUTCOME_NONE;
    g->over_for = 0.0f;
    g->settle_for = 0.0f;
    g->since_move = 0.0f;
    g->hint_active = 0;
    g->banner_active = 0;
    g->press = PRESS_NONE;
    g->dirty = 1;
}

static void deal_board(game *g) {
    const mode_spec *mode = &modes[g->mode];
    mulberry *random = &g->random;
    if (mode->seeded) {
        mulberry_seed(&g->deal_random, (uint32_t)g->seed);
        random = &g->deal_random;
    }
    board_init(&g->field, mode->cols, mode->rows, mode->min_chain, mode->colours, random);
    const level *current = game_level(g);
    if (current) {
        board_load(&g->field, current->cells);
    } else {
        board_fill(&g->field);
    }
    g->hint_active = 0;
}

static void apply_layout(game *g) {
    const mode_spec *mode = &modes[g->mode];
    board_layout_build(&g->layout, &g->screen, mode->cols, mode->rows);
    g->fx.scale = g->layout.radius / REFERENCE_RADIUS;
    g->rebake = 1;
}

void game_start(game *g, int mode_index, int level_index, int seed) {
    if (mode_index >= 0 && mode_index < MODE_COUNT) {
        g->mode = mode_index;
    }
    const mode_spec *mode = &modes[g->mode];
    if (mode->seeded && valid_seed(seed)) {
        g->seed = seed;
        g->seed_draft = seed;
    }
    if (g->layout.cols != mode->cols || g->layout.rows != mode->rows) {
        apply_layout(g);
    }
    sound_set_tuning(mode->levels ? TUNING_PUZZLE : mode->seeded ? TUNING_SEEDED : TUNING_CLASSIC);
    if (mode->levels) {
        int wanted = level_index < 0 ? furthest_level(g) : level_index;
        g->level = game_level_unlocked(g, wanted) ? wanted : 0;
    } else {
        g->level = 0;
    }
    g->level_start_score = 0;
    g->score = 0;
    g->multiplier = 1;
    g->turns = 0;
    reset_round_state(g);
    deal_board(g);
    g->notice = 0;
    store(g);
}

static void retry_level(game *g) {
    if (!game_level(g)) {
        game_start(g, g->mode, -1, -1);
        return;
    }
    g->score = g->level_start_score;
    g->multiplier = 1;
    reset_round_state(g);
    deal_board(g);
}

static void next_level(game *g) {
    const level *cleared = game_level(g);
    int scored = game_level_score(g);
    int starred = record_level(g, g->level, scored);
    g->level++;
    g->level_start_score = g->score;
    deal_board(g);
    g->popping_count = 0;
    g->chain_length = 0;
    g->multiplier = 1;
    g->glow = 0.0f;
    g->settle_for = 0.0f;
    g->over_for = 0.0f;
    g->banner_active = 1;
    strcpy(g->banner_text, "Level cleared");
    g->banner_sub[0] = 0;
    append_int(g->banner_sub, sizeof(g->banner_sub), scored);
    if (cleared->par) {
        append_text(g->banner_sub, sizeof(g->banner_sub), " of ");
        append_int(g->banner_sub, sizeof(g->banner_sub), cleared->par);
    }
    g->banner_star = starred;
    g->banner_age = 0.0f;
    g->banner_life = 2.4f;
    sound_clear();
}

static void build_rows(game *g);

static float row_note(const game *g, int index) {
    const menu_row *row = &g->rows[index];
    switch (row->action) {
    case ACT_BACK:
        return -12.0f;
    case ACT_RESUME:
        return -10.0f;
    case ACT_RESTART:
        return g->page == PAGE_OVER ? -7.0f : -9.0f;
    case ACT_RETRY:
        return -6.0f;
    case ACT_SEED_PLAY:
        return -6.5f;
    case ACT_SEED_TODAY:
        return -5.5f;
    case ACT_SEED_RANDOM:
        return -5.25f;
    case ACT_PAGE:
        if (row->param == PAGE_MODES) {
            return -8.0f;
        }
        if (row->param == PAGE_LEVELS) {
            return -7.5f;
        }
        if (row->param == PAGE_SETTINGS) {
            return -4.0f;
        }
        break;
    default:
        break;
    }
    return index * 2.0f;
}

static void open_page(game *g, page_id page, int nest) {
    if (nest && g->page != PAGE_NONE) {
        if (g->page_depth < MAX_PAGE_DEPTH) {
            g->page_stack[g->page_depth++] = g->page;
        }
    } else if (!nest) {
        g->page_depth = 0;
    }
    g->page = page;
    g->notice = 0;
    build_rows(g);
    g->menu_index = 0;
    g->press = PRESS_NONE;
    if (page == PAGE_LEVELS) {
        g->grid_pick = furthest_level(g);
        menu_layout menu;
        ui_menu_layout(g, &menu);
        int line = g->grid_pick / menu.grid_cols;
        g->grid_scroll = line - menu.grid_lines + 1 > 0 ? line - menu.grid_lines + 1 : 0;
    } else if (page == PAGE_SEED) {
        g->seed_draft = g->seed;
        g->seed_dot = 0;
    } else if (page == PAGE_MODES) {
        for (int index = 0; index < g->row_count; index++) {
            if (g->rows[index].action == ACT_MODE && g->rows[index].param == g->mode) {
                g->menu_index = index;
            }
        }
    }
    g->dirty = 1;
}

static void close_page(game *g) {
    g->page = PAGE_NONE;
    g->page_depth = 0;
    g->notice = 0;
    g->dirty = 1;
}

static void drop_chain(game *g, int quiet) {
    if (!g->chain_length) {
        return;
    }
    for (int index = 0; index < g->chain_length; index++) {
        g->chain[index]->linked = 0;
        g->chain[index]->grow = 0.0f;
    }
    g->chain_length = 0;
    if (!quiet) {
        g->since_move = 0.0f;
        sound_cancel();
    }
}

static void finish(game *g, outcome_id outcome) {
    g->outcome = outcome;
    g->phase = PHASE_OVER;
    drop_chain(g, 1);
    open_page(g, PAGE_OVER, 0);
    if (g->score > g->best[g->mode]) {
        g->best[g->mode] = g->score;
    }
    if (modes[g->mode].seeded) {
        record_seed(g, g->seed, g->score);
    }
    store(g);
    if (outcome == OUTCOME_WON) {
        sound_clear();
    } else {
        sound_fail();
    }
}

static void menu_back(game *g) {
    if (g->page == PAGE_NONE) {
        return;
    }
    sound_menu_back();
    if (g->page_depth) {
        g->page = g->page_stack[--g->page_depth];
        g->notice = 0;
        build_rows(g);
        g->menu_index = 0;
        g->dirty = 1;
        return;
    }
    if (g->phase == PHASE_PLAYING) {
        close_page(g);
    }
}

static void add_row(game *g, row_kind kind, const char *label, action_id action, int param) {
    if (g->row_count >= MAX_ROWS_ON_PAGE) {
        return;
    }
    menu_row *row = &g->rows[g->row_count++];
    row->kind = kind;
    row->label = label;
    row->action = action;
    row->param = param;
}

static void build_rows(game *g) {
    g->row_count = 0;
    int has_levels = modes[g->mode].levels;
    switch (g->page) {
    case PAGE_PAUSE:
        add_row(g, ROW_ACTION, "Resume", ACT_RESUME, 0);
        add_row(g, ROW_ACTION, "Restart", ACT_RESTART, 0);
        add_row(g, ROW_ACTION, "New game", ACT_PAGE, PAGE_MODES);
        add_row(g, ROW_ACTION, "Settings", ACT_PAGE, PAGE_SETTINGS);
        add_row(g, ROW_ACTION, "Exit", ACT_QUIT, 0);
        break;
    case PAGE_OVER:
        if (!has_levels) {
            add_row(g, ROW_ACTION, "Play again", ACT_RESTART, 0);
        } else if (g->outcome != OUTCOME_WON) {
            add_row(g, ROW_ACTION, "Retry level", ACT_RETRY, 0);
        }
        if (has_levels) {
            add_row(g, ROW_ACTION, "Puzzles", ACT_PAGE, PAGE_LEVELS);
        }
        add_row(g, ROW_ACTION, "New game", ACT_PAGE, PAGE_MODES);
        add_row(g, ROW_ACTION, "Settings", ACT_PAGE, PAGE_SETTINGS);
        add_row(g, ROW_ACTION, "Exit", ACT_QUIT, 0);
        break;
    case PAGE_MODES:
        for (int index = 0; index < MODE_COUNT; index++) {
            add_row(g, ROW_ACTION, modes[index].name, ACT_MODE, index);
        }
        add_row(g, ROW_ACTION, "Back", ACT_BACK, 0);
        break;
    case PAGE_LEVELS:
        add_row(g, ROW_GRID, 0, ACT_NONE, 0);
        add_row(g, ROW_ACTION, "Back", ACT_BACK, 0);
        break;
    case PAGE_SEED:
        add_row(g, ROW_SEED, 0, ACT_NONE, 0);
        add_row(g, ROW_ACTION, "Play this code", ACT_SEED_PLAY, 0);
        if (daily_seed(g) >= 0) {
            add_row(g, ROW_ACTION, "Board of the day", ACT_SEED_TODAY, 0);
        }
        add_row(g, ROW_ACTION, "Surprise me", ACT_SEED_RANDOM, 0);
        add_row(g, ROW_ACTION, "Back", ACT_BACK, 0);
        break;
    case PAGE_SETTINGS:
        for (int index = 0; index < SETTING_COUNT; index++) {
            if (index == SETTING_SHAPES && g->mono) {
                continue;
            }
            add_row(g, ROW_OPTION, setting_labels[index], ACT_NONE, index);
        }
        add_row(g, ROW_ACTION, "About", ACT_PAGE, PAGE_ABOUT);
        add_row(g, ROW_ACTION, "Back", ACT_BACK, 0);
        break;
    case PAGE_ABOUT:
        add_row(g, ROW_ACTION, "Back", ACT_BACK, 0);
        break;
    case PAGE_NONE:
        break;
    }
}

const char *game_setting_label(int setting) {
    return setting_labels[setting];
}

const char *game_option_value(const game *g, int setting) {
    int value = g->settings[setting] & 1;
    switch (setting) {
    case SETTING_THEME:
        return g->mono ? mono_theme_specs[value].name : theme_specs[value].name;
    case SETTING_SHAPES:
        return shapes_names[value];
    case SETTING_HINTS:
        return hints_names[value];
    case SETTING_SOUND:
        return sound_names[value];
    default:
        return motion_names[value];
    }
}

static void on_setting_changed(game *g, int setting) {
    if (setting == SETTING_THEME) {
        theme_build(&g->colours, g->settings[SETTING_THEME], g->mono);
        g->rebake = 1;
    } else if (setting == SETTING_SHAPES) {
        g->rebake = 1;
    } else if (setting == SETTING_SOUND) {
        sound_set_enabled(g->settings[SETTING_SOUND] == 0);
    }
    store(g);
}

static void scroll_to_pick(game *g) {
    menu_layout menu;
    ui_menu_layout(g, &menu);
    int line = g->grid_pick / menu.grid_cols;
    if (line < g->grid_scroll) {
        g->grid_scroll = line;
    } else if (line >= g->grid_scroll + menu.grid_lines) {
        g->grid_scroll = line - menu.grid_lines + 1;
    }
}

static void menu_move(game *g, int dy) {
    if (!g->row_count) {
        return;
    }
    if (g->rows[g->menu_index].kind == ROW_GRID) {
        menu_layout menu;
        ui_menu_layout(g, &menu);
        int line = g->grid_pick / menu.grid_cols;
        int lines = ui_level_lines(&menu);
        if (line + dy >= 0 && line + dy < lines) {
            int pick = (line + dy) * menu.grid_cols + g->grid_pick % menu.grid_cols;
            g->grid_pick = pick < LEVEL_COUNT ? pick : LEVEL_COUNT - 1;
            scroll_to_pick(g);
            sound_menu_move((float)(g->grid_pick % 12));
            return;
        }
        if (dy < 0) {
            return;
        }
    }
    int index = g->menu_index + dy;
    if (index >= 0 && index < g->row_count) {
        g->menu_index = index;
        sound_menu_move(row_note(g, index));
    }
}

static void menu_adjust(game *g, int dx) {
    menu_row *row = &g->rows[g->menu_index];
    if (row->kind == ROW_OPTION) {
        g->settings[row->param] = (g->settings[row->param] + dx + 2) % 2;
        on_setting_changed(g, row->param);
    } else if (row->kind == ROW_GRID) {
        int pick = g->grid_pick + dx;
        g->grid_pick = pick < 0 ? 0 : pick >= LEVEL_COUNT ? LEVEL_COUNT - 1 : pick;
        scroll_to_pick(g);
        sound_menu_move((float)(g->grid_pick % 12));
    } else if (row->kind == ROW_SEED) {
        g->seed_dot = (g->seed_dot + dx + SEED_DOTS) % SEED_DOTS;
        sound_menu_move(g->seed_dot * 2.0f);
    }
}

static void cycle_seed_dot(game *g) {
    sound_menu_confirm();
    int colours[SEED_DOTS];
    seed_colours(g->seed_draft, colours);
    colours[g->seed_dot] = (colours[g->seed_dot] + 1) % SEED_COLOURS;
    g->seed_draft = seed_from_colours(colours);
}

static void do_action(game *g, action_id action, int param) {
    switch (action) {
    case ACT_RESUME:
        sound_menu_back();
        close_page(g);
        break;
    case ACT_RESTART:
        if (modes[g->mode].levels) {
            retry_level(g);
        } else {
            game_start(g, g->mode, -1, -1);
        }
        break;
    case ACT_RETRY:
        retry_level(g);
        break;
    case ACT_QUIT:
        g->quit = 1;
        break;
    case ACT_BACK:
        menu_back(g);
        break;
    case ACT_PAGE:
        open_page(g, (page_id)param, 1);
        break;
    case ACT_MODE:
        if (modes[param].levels) {
            open_page(g, PAGE_LEVELS, 1);
        } else if (modes[param].seeded) {
            open_page(g, PAGE_SEED, 1);
        } else {
            game_start(g, param, -1, -1);
        }
        break;
    case ACT_SEED_PLAY:
        game_start(g, MODE_SEEDED, -1, g->seed_draft);
        break;
    case ACT_SEED_TODAY:
        if (daily_seed(g) >= 0) {
            game_start(g, MODE_SEEDED, -1, daily_seed(g));
        }
        break;
    case ACT_SEED_RANDOM:
        game_start(g, MODE_SEEDED, -1, mulberry_below(&g->random, SEED_COUNT));
        break;
    case ACT_NONE:
        break;
    }
}

static void menu_confirm(game *g) {
    menu_row *row = &g->rows[g->menu_index];
    if (row->kind == ROW_ACTION && row->action != ACT_BACK && row->action != ACT_RESUME) {
        sound_menu_confirm();
    }
    if (row->kind == ROW_OPTION) {
        sound_menu_confirm();
        menu_adjust(g, 1);
        return;
    }
    if (row->kind == ROW_SEED) {
        cycle_seed_dot(g);
        return;
    }
    if (row->kind == ROW_GRID) {
        if (game_level_unlocked(g, g->grid_pick)) {
            sound_menu_confirm();
            game_start(g, MODE_PUZZLE, g->grid_pick, -1);
        } else {
            sound_blocked();
            g->notice = "Clear the level before it first";
        }
        return;
    }
    do_action(g, row->action, row->param);
}

static void claim(game *g, dot *item) {
    item->linked = 1;
    item->grow = 0.0f;
    g->chain[g->chain_length++] = item;
}

static int start_chain(game *g) {
    if (game_busy(g) || g->page != PAGE_NONE || g->chain_length) {
        return 0;
    }
    dot *item = board_at(&g->field, g->cursor_col, g->cursor_row);
    if (!item) {
        return 0;
    }
    claim(g, item);
    g->since_move = 0.0f;
    sound_link(0);
    return 1;
}

static int extend_to(game *g, int col, int row) {
    if (g->page != PAGE_NONE || !g->chain_length) {
        return 0;
    }
    dot *item = board_at(&g->field, col, row);
    link_action action = board_link_action(&g->field, g->chain, g->chain_length, item);
    if (action == LINK_EXTEND) {
        claim(g, item);
        g->since_move = 0.0f;
        sound_link(g->chain_length - 1);
        return 1;
    }
    if (action == LINK_RETRACT) {
        dot *last = g->chain[--g->chain_length];
        last->linked = 0;
        last->grow = 0.0f;
        sound_link(g->chain_length - 1);
        return 1;
    }
    return 0;
}

static int pop_chain(game *g) {
    const mode_spec *mode = &modes[g->mode];
    int length = g->chain_length;
    if (length < mode->min_chain) {
        return 0;
    }
    if (mode->turn_limit && g->turns >= mode->turn_limit) {
        return 0;
    }
    g->turns++;
    dot *chain[MAX_DOTS];
    memcpy(chain, g->chain, length * sizeof(dot *));
    int scored = chain_score(length) * g->multiplier;
    g->score += scored;
    dot *middle = chain[length / 2];
    float middle_x = board_centre_x(&g->layout, (float)middle->col);
    float middle_y = board_centre_y(&g->layout, middle->y);
    int colour = chain[0]->colour;
    for (int index = 0; index < length; index++) {
        dot *item = chain[index];
        item->linked = 0;
        item->grow = 0.0f;
        popping_dot *going = &g->popping[g->popping_count++];
        going->x = board_centre_x(&g->layout, (float)item->col);
        going->y = board_centre_y(&g->layout, item->y);
        going->colour = item->colour;
        going->index = index;
        going->at = index * POP_STAGGER;
        going->burst = 0;
    }
    board_remove(&g->field, chain, length);
    char label[16] = "+";
    append_int(label, sizeof(label), scored);
    fx_floater(&g->fx, middle_x, middle_y, label, colour, m_min(2.0f, m_max(1.0f, length / 4.0f)));
    g->chain_length = 0;
    g->since_move = 0.0f;
    g->hint_active = 0;
    if (length >= MULTIPLIER_CHAIN) {
        g->multiplier = g->multiplier + 1 < MULTIPLIER_MAX ? g->multiplier + 1 : MULTIPLIER_MAX;
        sound_multiplier(g->multiplier);
    } else {
        g->multiplier = 1;
    }
    return scored;
}

static void link_press(game *g) {
    if (g->page != PAGE_NONE) {
        menu_confirm(g);
        return;
    }
    if (g->phase != PHASE_PLAYING || game_busy(g)) {
        return;
    }
    if (!g->chain_length) {
        start_chain(g);
        return;
    }
    if (g->chain_length >= modes[g->mode].min_chain) {
        pop_chain(g);
    } else {
        drop_chain(g, 0);
    }
}

static int reach_from(const game *g, int col, int row) {
    dot *start = board_at(&g->field, col, row);
    if (!start) {
        return 0;
    }
    dot *stack[MAX_DOTS];
    int seen[MAX_DOTS] = {0};
    int count = 0;
    int depth = 0;
    stack[depth++] = start;
    seen[start->col + start->row * g->field.cols] = 1;
    while (depth) {
        dot *item = stack[--depth];
        count++;
        static const int steps[4][2] = {{0, -1}, {1, 0}, {0, 1}, {-1, 0}};
        for (int direction = 0; direction < 4; direction++) {
            int c = item->col + steps[direction][0];
            int r = item->row + steps[direction][1];
            dot *next = board_at(&g->field, c, r);
            if (next && next->colour == start->colour && !seen[c + r * g->field.cols]) {
                seen[c + r * g->field.cols] = 1;
                stack[depth++] = next;
            }
        }
    }
    return count;
}

static void refuse(game *g) {
    if (g->time - g->blocked_at < BLOCKED_GAP) {
        return;
    }
    g->blocked_at = g->time;
    sound_blocked();
}

static void move_cursor(game *g, int dx, int dy) {
    if (g->page != PAGE_NONE) {
        if (dy) {
            menu_move(g, dy);
        } else if (dx) {
            menu_adjust(g, dx);
        }
        return;
    }
    if (g->phase != PHASE_PLAYING) {
        return;
    }
    int col = g->cursor_col + dx;
    int row = g->cursor_row + dy;
    col = col < 0 ? 0 : col >= g->field.cols ? g->field.cols - 1 : col;
    row = row < 0 ? 0 : row >= g->field.rows ? g->field.rows - 1 : row;
    if (col == g->cursor_col && row == g->cursor_row) {
        refuse(g);
        return;
    }
    if (g->chain_length && !extend_to(g, col, row)) {
        refuse(g);
        return;
    }
    g->cursor_col = col;
    g->cursor_row = row;
    if (!g->chain_length) {
        sound_cursor(reach_from(g, col, row), modes[g->mode].min_chain);
    }
}

static void show_hint(game *g, dot **dots, int count) {
    g->hint_active = 1;
    g->hint_count = count;
    memcpy(g->hint_dots, dots, count * sizeof(dot *));
    g->hint_age = 0.0f;
    if (!game_reduced_motion(g)) {
        for (int index = 0; index < count; index++) {
            dot_nudge(dots[index], HINT_WOBBLE);
        }
    }
}

static void age_hint(game *g, float dt) {
    if (!g->hint_active) {
        return;
    }
    g->hint_age += dt;
    if (g->hint_age >= HINT_RING_LIFE) {
        g->hint_active = 0;
    }
}

static void advance_hint(game *g, float dt) {
    age_hint(g, dt);
    if (!hints_on(g) || game_busy(g) || g->outcome != OUTCOME_NONE || !board_settled(&g->field)) {
        return;
    }
    if (g->chain_length) {
        g->since_move = 0.0f;
        return;
    }
    g->since_move += dt;
    if (g->since_move < HINT_DELAY) {
        return;
    }
    g->since_move = HINT_DELAY - HINT_REPEAT;
    dot *found[MAX_DOTS];
    int count = board_find_chain(&g->field, HINT_DOTS, found);
    if (count >= modes[g->mode].min_chain) {
        show_hint(g, found, count);
    }
}

static void advance_popping(game *g, float dt) {
    if (!g->popping_count) {
        return;
    }
    int pending = 0;
    for (int index = 0; index < g->popping_count; index++) {
        popping_dot *going = &g->popping[index];
        going->at -= dt;
        if (going->at > 0.0f) {
            pending = 1;
            continue;
        }
        if (!going->burst) {
            going->burst = 1;
            sound_pop(going->index);
            if (!game_reduced_motion(g)) {
                fx_pop(&g->fx, going->x, going->y, going->colour, g->layout.radius, going->index);
            }
        }
    }
    if (pending) {
        return;
    }
    g->popping_count = 0;
    board_collapse(&g->field);
    if (modes[g->mode].refill) {
        board_refill(&g->field);
    }
    g->settle_for = 0.0f;
}

static void advance_glow(game *g, float dt) {
    float target = 0.0f;
    if (g->chain_length >= 2) {
        target = m_min(GLOW_BASE + (g->chain_length - 2) * GLOW_PER_DOT, GLOW_MAX);
    }
    g->glow += (target - g->glow) * m_min(1.0f, GLOW_RATE * dt);
    if (target == 0.0f && g->glow < 0.005f) {
        g->glow = 0.0f;
    }
}

static void advance_trail(game *g, float dt) {
    if (game_reduced_motion(g) || g->mono || g->chain_length < 2) {
        return;
    }
    float expected = CHAIN_SPARK_RATE * (g->chain_length - 1) * dt;
    int spawn = (int)expected;
    if (mulberry_float(&g->fx.random) < expected - spawn) {
        spawn++;
    }
    for (int count = 0; count < spawn; count++) {
        float along = mulberry_float(&g->fx.random) * (g->chain_length - 1);
        int index = (int)along;
        float t = along - index;
        dot *a = g->chain[index];
        dot *b = g->chain[index + 1];
        float ax = board_centre_x(&g->layout, (float)a->col);
        float ay = board_centre_y(&g->layout, a->y);
        float bx = board_centre_x(&g->layout, (float)b->col);
        float by = board_centre_y(&g->layout, b->y);
        fx_trail(&g->fx, ax + (bx - ax) * t, ay + (by - ay) * t, g->chain[0]->colour);
    }
}

static void advance_outcome(game *g, float dt) {
    const mode_spec *mode = &modes[g->mode];
    if (g->outcome != OUTCOME_NONE || game_busy(g) || !board_settled(&g->field)) {
        g->settle_for = 0.0f;
        return;
    }
    g->settle_for += dt;
    if (g->settle_for < SETTLE_GRACE) {
        return;
    }
    dot *stranded = mode->stranded ? board_stranded_dot(&g->field) : 0;
    outcome_id verdict;
    if (!g->field.count) {
        verdict = OUTCOME_WON;
    } else if (stranded) {
        verdict = OUTCOME_STRANDED;
    } else if (!board_move_available(&g->field)) {
        verdict = OUTCOME_LOST;
    } else {
        if (mode->turn_limit && g->turns >= mode->turn_limit) {
            finish(g, OUTCOME_TURNS_UP);
            return;
        }
        g->over_for = 0.0f;
        return;
    }
    if (stranded && g->over_for == 0.0f) {
        show_hint(g, &stranded, 1);
    }
    g->over_for += dt;
    if (g->over_for < (verdict == OUTCOME_WON ? WIN_DELAY : LOSE_DELAY)) {
        return;
    }
    if (verdict == OUTCOME_WON && mode->levels && g->level < LEVEL_COUNT - 1) {
        next_level(g);
        return;
    }
    if (verdict == OUTCOME_WON && game_level(g)) {
        record_level(g, g->level, game_level_score(g));
    }
    finish(g, verdict);
}

void game_advance(game *g, float dt) {
    g->time += dt;
    g->fx.motion = game_reduced_motion(g) ? 0.0f : 1.0f;
    fx_step(&g->fx, dt);
    if (g->banner_active) {
        g->banner_age += dt;
        if (g->banner_age >= g->banner_life) {
            g->banner_active = 0;
        }
    }
    float rate = game_reduced_motion(g) ? REDUCED_MOTION_RATE : 1.0f;
    int landings = 0;
    float hardest = board_step(&g->field, dt * rate, LAND_AUDIBLE, &landings);
    if (landings && g->page == PAGE_NONE) {
        float weight = m_clamp(hardest / 22.0f, 0.3f, 1.4f);
        for (int count = 0; count < landings && count < LAND_VOICES; count++) {
            sound_land(weight);
        }
    }
    if (g->page != PAGE_NONE) {
        age_hint(g, dt);
        return;
    }
    advance_popping(g, dt);
    advance_glow(g, dt);
    advance_trail(g, dt);
    advance_hint(g, dt);
    advance_outcome(g, dt);
}

static int board_moving(const game *g) {
    for (int index = 0; index < g->field.count; index++) {
        const dot *item = g->field.dots[index];
        if (item->vy != 0.0f || item->y != (float)item->row || item->wobble != 0.0f || item->wobble_v != 0.0f) {
            return 1;
        }
        if (item->swell != 0.0f || (item->linked && item->grow < 1.0f)) {
            return 1;
        }
    }
    return 0;
}

int game_wake_ms(const game *g) {
    if (g->page != PAGE_NONE) {
        return g->dirty ? 0 : -1;
    }
    if (g->dirty || board_moving(g) || game_busy(g) || fx_active(&g->fx) || g->chain_length || g->glow > 0.0f) {
        return 0;
    }
    if (g->banner_active || g->hint_active || g->cursor_visible) {
        return 0;
    }
    if (g->outcome == OUTCOME_NONE && (g->settle_for < SETTLE_GRACE || g->over_for > 0.0f)) {
        return 0;
    }
    if (hints_on(g) && g->outcome == OUTCOME_NONE) {
        float left = HINT_DELAY - g->since_move;
        return left > 0.0f ? (int)(left * 1000.0f) + 1 : 0;
    }
    return -1;
}

void game_init(game *g, int width, int height, int mono) {
    memset(g, 0, sizeof(*g));
    g->mono = mono;
    for (int index = 0; index < LEVEL_COUNT; index++) {
        g->progress[index] = -1;
    }
    uint32_t entropy = platform_entropy();
    mulberry_seed(&g->random, entropy);
    fx_init(&g->fx, entropy ^ 0x9e3779b9u);
    g->fx.sparkless = mono;
    g->today = platform_today();
    restore(g);
    if (daily_seed(g) >= 0) {
        g->seed = daily_seed(g);
    }
    g->seed_draft = g->seed;
    theme_build(&g->colours, g->settings[SETTING_THEME], g->mono);
    sound_init();
    sound_set_enabled(g->settings[SETTING_SOUND] == 0);
    screen_layout_build(&g->screen, width, height);
    g->layout.cols = 0;
    game_start(g, g->mode, g->level, g->seed);
}

void game_resize(game *g, int width, int height) {
    screen_layout_build(&g->screen, width, height);
    apply_layout(g);
    g->dirty = 1;
}

void game_key(game *g, key_id key) {
    g->dirty = 1;
    switch (key) {
    case KEY_UP:
        g->cursor_visible = g->page == PAGE_NONE;
        move_cursor(g, 0, -1);
        break;
    case KEY_DOWN:
        g->cursor_visible = g->page == PAGE_NONE;
        move_cursor(g, 0, 1);
        break;
    case KEY_LEFT:
        g->cursor_visible = g->page == PAGE_NONE;
        move_cursor(g, -1, 0);
        break;
    case KEY_RIGHT:
        g->cursor_visible = g->page == PAGE_NONE;
        move_cursor(g, 1, 0);
        break;
    case KEY_ACTION:
        if (g->page == PAGE_NONE && !g->cursor_visible && !g->chain_length) {
            g->cursor_visible = 1;
            break;
        }
        link_press(g);
        break;
    case KEY_MENU:
        if (g->page == PAGE_NONE) {
            drop_chain(g, 1);
            sound_menu_confirm();
            open_page(g, PAGE_PAUSE, 0);
        } else {
            menu_back(g);
        }
        break;
    }
}

static int cell_under(const game *g, float x, float y, float reach, int *col, int *row) {
    const board_layout *layout = &g->layout;
    float fx = (x - layout->x) / layout->cell;
    float fy = (y - layout->y) / layout->cell;
    int c = (int)m_floor(fx);
    int r = (int)m_floor(fy);
    if (c < 0 || r < 0 || c >= layout->cols || r >= layout->rows) {
        return 0;
    }
    float dx = fx - c - 0.5f;
    float dy = fy - r - 0.5f;
    if (dx * dx + dy * dy > reach * reach) {
        return 0;
    }
    *col = c;
    *row = r;
    return 1;
}

static void drag_chain_to(game *g, int col, int row) {
    for (int steps = 0; steps < MAX_COLS + MAX_ROWS && g->chain_length; steps++) {
        dot *last = g->chain[g->chain_length - 1];
        if (last->col == col && last->row == row) {
            break;
        }
        int dc = col - last->col;
        int dr = row - last->row;
        int step_c = dc > 0 ? 1 : dc < 0 ? -1 : 0;
        int step_r = dr > 0 ? 1 : dr < 0 ? -1 : 0;
        int horizontal_first = (dc < 0 ? -dc : dc) >= (dr < 0 ? -dr : dr);
        int moved = 0;
        if (horizontal_first) {
            moved = step_c && extend_to(g, last->col + step_c, last->row);
            if (!moved) {
                moved = step_r && extend_to(g, last->col, last->row + step_r);
            }
        } else {
            moved = step_r && extend_to(g, last->col, last->row + step_r);
            if (!moved) {
                moved = step_c && extend_to(g, last->col + step_c, last->row);
            }
        }
        if (!moved) {
            break;
        }
    }
    if (g->chain_length) {
        dot *last = g->chain[g->chain_length - 1];
        g->cursor_col = last->col;
        g->cursor_row = last->row;
    }
}

static void menu_press(game *g, float x, float y) {
    menu_layout menu;
    ui_menu_layout(g, &menu);
    g->press = PRESS_NONE;
    g->press_x = x;
    g->press_y = y;
    if (g->page == PAGE_LEVELS) {
        for (int line = 0; line < menu.grid_lines; line++) {
            for (int column = 0; column < menu.grid_cols; column++) {
                int index = (g->grid_scroll + line) * menu.grid_cols + column;
                rect cell = ui_level_rect(&menu, line, column);
                if (index < LEVEL_COUNT && rect_contains(&cell, x, y)) {
                    g->press = PRESS_LEVEL;
                    g->press_item = index;
                    g->press_scroll = g->grid_scroll;
                    return;
                }
            }
        }
        rect grid = {0.0f, menu.grid_y, (float)g->screen.width, menu.grid_lines * (menu.cell_h + menu.cell_gap)};
        if (rect_contains(&grid, x, y)) {
            g->press = PRESS_SCROLL;
            g->press_scroll = g->grid_scroll;
            return;
        }
    }
    if (g->page == PAGE_SEED) {
        for (int index = 0; index < SEED_DOTS; index++) {
            float dx = x - ui_seed_dot_x(g, &menu, index);
            float dy = y - menu.seed_y;
            float reach = menu.seed_step * 0.5f;
            if (dx * dx + dy * dy <= reach * reach) {
                g->press = PRESS_SEED_DOT;
                g->press_item = index;
                return;
            }
        }
    }
    for (int index = 0; index < g->row_count; index++) {
        if (g->rows[index].kind == ROW_GRID || g->rows[index].kind == ROW_SEED) {
            continue;
        }
        rect area = ui_row_rect(g, &menu, index);
        if (rect_contains(&area, x, y)) {
            g->press = PRESS_ROW;
            g->press_item = index;
            g->menu_index = index;
            sound_menu_move(row_note(g, index));
            g->dirty = 1;
            return;
        }
    }
}

void game_pointer_down(game *g, float x, float y) {
    g->dirty = 1;
    g->cursor_visible = 0;
    if (g->page != PAGE_NONE) {
        menu_press(g, x, y);
        return;
    }
    if (rect_contains(&g->screen.menu_button, x, y)) {
        drop_chain(g, 1);
        sound_menu_confirm();
        open_page(g, PAGE_PAUSE, 0);
        return;
    }
    if (g->phase != PHASE_PLAYING || game_busy(g) || g->chain_length) {
        return;
    }
    int col, row;
    if (!cell_under(g, x, y, 0.75f, &col, &row) || !board_at(&g->field, col, row)) {
        return;
    }
    g->cursor_col = col;
    g->cursor_row = row;
    if (start_chain(g)) {
        g->press = PRESS_CHAIN;
    }
}

void game_pointer_move(game *g, float x, float y) {
    if (g->press == PRESS_CHAIN) {
        int col, row;
        if (g->page == PAGE_NONE && cell_under(g, x, y, LINK_REACH, &col, &row)) {
            int before = g->chain_length;
            dot *last = before ? g->chain[before - 1] : 0;
            drag_chain_to(g, col, row);
            if (g->chain_length != before || (g->chain_length && g->chain[g->chain_length - 1] != last)) {
                g->dirty = 1;
            }
        }
        return;
    }
    float slop = DRAG_SLOP * g->screen.unit;
    if (g->press == PRESS_LEVEL || g->press == PRESS_SCROLL) {
        float dy = y - g->press_y;
        if (g->press == PRESS_SCROLL || dy > slop || dy < -slop) {
            menu_layout menu;
            ui_menu_layout(g, &menu);
            int lines = ui_level_lines(&menu);
            int most = lines - menu.grid_lines > 0 ? lines - menu.grid_lines : 0;
            int scroll = g->press_scroll - m_round(dy / (menu.cell_h + menu.cell_gap));
            scroll = scroll < 0 ? 0 : scroll > most ? most : scroll;
            g->press = PRESS_SCROLL;
            if (scroll != g->grid_scroll) {
                g->grid_scroll = scroll;
                g->dirty = 1;
            }
        }
        return;
    }
    if (g->press == PRESS_ROW || g->press == PRESS_SEED_DOT) {
        float dx = x - g->press_x;
        float dy = y - g->press_y;
        if (dx * dx + dy * dy > 4.0f * slop * slop) {
            g->press = PRESS_NONE;
            g->dirty = 1;
        }
    }
}

void game_pointer_up(game *g, float x, float y) {
    press_kind press = g->press;
    g->press = PRESS_NONE;
    g->dirty = 1;
    (void)x;
    (void)y;
    switch (press) {
    case PRESS_CHAIN:
        if (g->page != PAGE_NONE) {
            break;
        }
        if (g->chain_length >= modes[g->mode].min_chain) {
            pop_chain(g);
        } else {
            drop_chain(g, 0);
        }
        break;
    case PRESS_ROW:
        if (g->press_item < g->row_count) {
            g->menu_index = g->press_item;
            int option = g->rows[g->menu_index].kind == ROW_OPTION;
            menu_confirm(g);
            if (option) {
                for (int index = 0; index < g->row_count; index++) {
                    if (g->rows[index].action == ACT_BACK) {
                        g->menu_index = index;
                    }
                }
            }
        }
        break;
    case PRESS_LEVEL:
        g->menu_index = 0;
        g->grid_pick = g->press_item;
        menu_confirm(g);
        break;
    case PRESS_SEED_DOT:
        g->menu_index = 0;
        g->seed_dot = g->press_item;
        cycle_seed_dot(g);
        break;
    default:
        break;
    }
}

const char *game_page_heading(const game *g) {
    switch (g->page) {
    case PAGE_PAUSE:
        return modes[g->mode].name;
    case PAGE_OVER:
        switch (g->outcome) {
        case OUTCOME_WON:
            return modes[g->mode].levels ? "Ladder cleared" : "Board cleared";
        case OUTCOME_TURNS_UP:
            return "Out of turns";
        case OUTCOME_STRANDED:
            return "A colour is stranded";
        default:
            return "No moves left";
        }
    case PAGE_MODES:
        return "New game";
    case PAGE_LEVELS:
        return level_set_name;
    case PAGE_SEED:
        return "Seeded";
    case PAGE_SETTINGS:
        return "Settings";
    case PAGE_ABOUT:
        return "Dots";
    default:
        return "";
    }
}

int game_page_sub(const game *g, char *out, int capacity) {
    out[0] = 0;
    switch (g->page) {
    case PAGE_PAUSE: {
        char lines[2][40];
        int count = game_board_lines(g, lines);
        if (!count) {
            append_text(out, capacity, modes[g->mode].blurb);
        }
        for (int index = 0; index < count; index++) {
            if (index) {
                append_text(out, capacity, " ");
            }
            append_text(out, capacity, lines[index]);
        }
        return 1;
    }
    case PAGE_OVER: {
        const level *current = game_level(g);
        if (current && current->par) {
            append_text(out, capacity, "Scored ");
            append_int(out, capacity, game_level_score(g));
            append_text(out, capacity, " of ");
            append_int(out, capacity, current->par);
            return 1;
        }
        append_text(out, capacity, "Scored ");
        append_int(out, capacity, g->score);
        int best = game_best_score(g);
        if (best > g->score) {
            append_text(out, capacity, ", best ");
            append_int(out, capacity, best);
        }
        return 1;
    }
    case PAGE_LEVELS: {
        int cleared = 0, stars = 0, contested = 0;
        for (int index = 0; index < LEVEL_COUNT; index++) {
            cleared += level_cleared(g, index);
            if (game_level_contested(index)) {
                contested++;
                stars += game_level_starred(g, index);
            }
        }
        append_int(out, capacity, cleared);
        append_text(out, capacity, " of ");
        append_int(out, capacity, LEVEL_COUNT);
        append_text(out, capacity, " cleared, ");
        append_int(out, capacity, stars);
        append_text(out, capacity, " of ");
        append_int(out, capacity, contested);
        append_text(out, capacity, " stars");
        return 1;
    }
    case PAGE_SEED: {
        int best = seed_best(g, g->seed_draft);
        if (best) {
            append_text(out, capacity, "Best on this code: ");
            append_int(out, capacity, best);
        } else {
            append_text(out, capacity, "Six dots, the same board for anyone");
        }
        return 1;
    }
    case PAGE_MODES:
        if (g->rows[g->menu_index].action == ACT_MODE) {
            append_text(out, capacity, modes[g->rows[g->menu_index].param].blurb);
            return 1;
        }
        return 0;
    case PAGE_SETTINGS:
        append_text(out, capacity, "Tap to change");
        return 1;
    case PAGE_ABOUT:
        append_text(out, capacity, "Version ");
        append_text(out, capacity, DOTS_VERSION);
        return 1;
    default:
        return 0;
    }
}

int game_over_note(const game *g, char *out, int capacity) {
    out[0] = 0;
    if (!modes[g->mode].turn_limit) {
        return 0;
    }
    append_int(out, capacity, g->turns);
    append_text(out, capacity, g->turns == 1 ? " turn" : " turns");
    if (modes[g->mode].seeded) {
        char code[SEED_DOTS + 1];
        seed_code(g->seed, code);
        append_text(out, capacity, " on code ");
        append_text(out, capacity, code);
    }
    return 1;
}
