#ifndef DOTS_BOARD_H
#define DOTS_BOARD_H

#include "maths.h"

#define MAX_COLS 8
#define MAX_ROWS 8
#define MAX_DOTS (MAX_COLS * MAX_ROWS)

#define WOBBLE_MAX 0.34f

typedef struct {
    int col, row, colour;
    float y, vy;
    float wobble, wobble_v;
    float swell, grow;
    int linked;
    int alive;
} dot;

typedef struct {
    int cols, rows, min_chain, colours;
    mulberry *random;
    dot pool[MAX_DOTS];
    dot *grid[MAX_DOTS];
    dot *dots[MAX_DOTS];
    int count;
} board;

typedef enum {
    LINK_NONE,
    LINK_EXTEND,
    LINK_RETRACT,
} link_action;

void board_init(board *field, int cols, int rows, int min_chain, int colours, mulberry *random);
dot *board_at(const board *field, int col, int row);
int board_settled(const board *field);
void board_fill(board *field);
void board_load(board *field, const char *cells);
link_action board_link_action(const board *field, dot *const *chain, int length, const dot *next);
int board_move_available(const board *field);
dot *board_stranded_dot(const board *field);
int board_find_chain(const board *field, int want, dot **out);
void board_remove(board *field, dot *const *cells, int count);
void board_collapse(board *field);
void board_refill(board *field);
float board_step(board *field, float dt, float audible, int *landings);
void dot_nudge(dot *item, float amount);
float dot_wobble_amount(const dot *item);

#endif
