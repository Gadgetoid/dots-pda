#ifndef DOTS_DRAW_H
#define DOTS_DRAW_H

#include "game.h"

int draw_init(int width, int height);
void draw_shutdown(void);
int draw_frame(game *g, canvas *target);

#endif
