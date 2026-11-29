#ifndef DOTS_FX_H
#define DOTS_FX_H

#include "maths.h"

#define MAX_PARTICLES 130
#define MAX_RINGS 32
#define MAX_FLASHES 48
#define MAX_FLOATERS 12

#define POP_STAGGER_RING_EVERY 3
#define FLOATER_LIFE 1.05f

typedef struct {
    float x, y, vx, vy, size, age, life;
    int colour;
} particle;

typedef struct {
    float x, y, radius, width, age, life;
    int colour;
} ring;

typedef struct {
    float x, y, size, age, life;
    int colour;
} flash;

typedef struct {
    float x, y, scale, age, life;
    int colour;
    char text[16];
} floater;

typedef struct {
    particle sparks[MAX_PARTICLES];
    int spark_count;
    particle dust[MAX_PARTICLES];
    int dust_count;
    ring rings[MAX_RINGS];
    int ring_count;
    flash flashes[MAX_FLASHES];
    int flash_count;
    floater floaters[MAX_FLOATERS];
    int floater_count;
    float motion;
    float scale;
    int sparkless;
    mulberry random;
} particles;

void fx_init(particles *fx, uint32_t seed);
void fx_clear(particles *fx);
int fx_active(const particles *fx);
void fx_pop(particles *fx, float x, float y, int colour, float radius, int index);
void fx_trail(particles *fx, float x, float y, int colour);
void fx_floater(particles *fx, float x, float y, const char *text, int colour, float scale);
void fx_step(particles *fx, float dt);
float fx_ring_radius(const ring *item);

#endif
