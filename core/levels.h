#ifndef DOTS_LEVELS_H
#define DOTS_LEVELS_H

#define LEVEL_COUNT 52
#define LEVEL_COLS 6
#define LEVEL_ROWS 7

typedef struct {
    const char *name;
    int par;
    int floor;
    const char *cells;
} level;

extern const char level_set_name[];
extern const level level_list[LEVEL_COUNT];

#endif
