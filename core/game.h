#ifndef DOTS_GAME_H
#define DOTS_GAME_H

#include "board.h"
#include "fx.h"
#include "levels.h"
#include "look.h"

#define MODE_COUNT 3
#define MODE_CLASSIC 0
#define MODE_PUZZLE 1
#define MODE_SEEDED 2

#define SETTING_THEME 0
#define SETTING_SHAPES 1
#define SETTING_HINTS 2
#define SETTING_MOTION 3
#define SETTING_SOUND 4
#define SETTING_COUNT 5

#define SEED_DOTS 6
#define SEED_COLOURS 5
#define SEED_COUNT 15625
#define MAX_SEED_RECORDS 200

#define HINT_DOTS 6
#define HINT_RING_LIFE 1.1f
#define POP_STAGGER 0.045f
#define RANK_MAX 5
#define MAX_ROWS_ON_PAGE 10
#define MAX_PAGE_DEPTH 6

#ifndef DOTS_VERSION
#define DOTS_VERSION "dev"
#endif

typedef struct {
    const char *name;
    const char *blurb;
    int cols, rows, min_chain, colours;
    int refill, levels, seeded, turn_limit, stranded;
} mode_spec;

typedef enum {
    PHASE_PLAYING,
    PHASE_OVER,
} phase_id;

typedef enum {
    OUTCOME_NONE,
    OUTCOME_WON,
    OUTCOME_LOST,
    OUTCOME_STRANDED,
    OUTCOME_TURNS_UP,
} outcome_id;

typedef enum {
    PAGE_NONE,
    PAGE_PAUSE,
    PAGE_OVER,
    PAGE_MODES,
    PAGE_LEVELS,
    PAGE_SEED,
    PAGE_SETTINGS,
    PAGE_ABOUT,
} page_id;

typedef enum {
    ROW_ACTION,
    ROW_OPTION,
    ROW_GRID,
    ROW_SEED,
} row_kind;

typedef enum {
    ACT_NONE,
    ACT_RESUME,
    ACT_RESTART,
    ACT_RETRY,
    ACT_QUIT,
    ACT_BACK,
    ACT_PAGE,
    ACT_MODE,
    ACT_SEED_PLAY,
    ACT_SEED_TODAY,
    ACT_SEED_RANDOM,
} action_id;

typedef struct {
    row_kind kind;
    const char *label;
    action_id action;
    int param;
} menu_row;

typedef struct {
    float x, y, at;
    int colour, index, burst;
} popping_dot;

typedef enum {
    KEY_UP,
    KEY_DOWN,
    KEY_LEFT,
    KEY_RIGHT,
    KEY_ACTION,
    KEY_MENU,
} key_id;

typedef enum {
    PRESS_NONE,
    PRESS_CHAIN,
    PRESS_ROW,
    PRESS_LEVEL,
    PRESS_SEED_DOT,
    PRESS_SCROLL,
} press_kind;

typedef struct {
    int settings[SETTING_COUNT];
    int best[MODE_COUNT];
    int progress[LEVEL_COUNT];
    uint16_t seed_codes[MAX_SEED_RECORDS];
    int seed_scores[MAX_SEED_RECORDS];
    int seed_records;

    int mode;
    int level;
    int level_start_score;
    int seed;
    int seed_draft;
    int seed_dot;
    int today;

    theme colours;
    particles fx;
    board field;
    mulberry deal_random;
    mulberry random;
    screen_layout screen;
    board_layout layout;

    int score;
    int multiplier;
    int turns;
    dot *chain[MAX_DOTS];
    int chain_length;
    float glow;
    int cursor_col, cursor_row;
    int cursor_visible;

    phase_id phase;
    page_id page;
    page_id page_stack[MAX_PAGE_DEPTH];
    int page_depth;
    menu_row rows[MAX_ROWS_ON_PAGE];
    int row_count;
    int menu_index;
    int grid_pick;
    int grid_scroll;
    const char *notice;

    float time;
    float blocked_at;
    popping_dot popping[MAX_DOTS];
    int popping_count;
    float settle_for;
    float over_for;
    outcome_id outcome;

    int banner_active;
    char banner_text[32];
    char banner_sub[32];
    int banner_star;
    float banner_age, banner_life;

    float since_move;
    int hint_active;
    dot *hint_dots[MAX_DOTS];
    int hint_count;
    float hint_age;

    press_kind press;
    int press_item;
    float press_x, press_y;
    int press_scroll;

    int quit;
    int rebake;
    int dirty;
    int mono;
} game;

extern const mode_spec modes[MODE_COUNT];

void game_init(game *g, int width, int height, int mono);
void game_resize(game *g, int width, int height);
void game_start(game *g, int mode, int level, int seed);
void game_advance(game *g, float dt);
int game_wake_ms(const game *g);

void game_key(game *g, key_id key);
void game_pointer_down(game *g, float x, float y);
void game_pointer_move(game *g, float x, float y);
void game_pointer_up(game *g, float x, float y);

const mode_spec *game_mode(const game *g);
const level *game_level(const game *g);
int game_level_score(const game *g);
int game_best_score(const game *g);
int game_level_unlocked(const game *g, int index);
int game_level_contested(int index);
int game_level_starred(const game *g, int index);
int game_turns_left(const game *g);
int game_rank(const game *g);
int game_board_lines(const game *g, char lines[2][40]);
const char *game_page_heading(const game *g);
int game_page_sub(const game *g, char *out, int capacity);
int game_over_note(const game *g, char *out, int capacity);
const char *game_option_value(const game *g, int setting);
const char *game_setting_label(int setting);
int game_busy(const game *g);
int game_reduced_motion(const game *g);
int game_shapes_on(const game *g);

void seed_colours(int seed, int colours[SEED_DOTS]);
void seed_code(int seed, char out[SEED_DOTS + 1]);

void format_int(char *out, int value);
void append_text(char *out, int capacity, const char *text);
void append_int(char *out, int capacity, int value);

#endif
