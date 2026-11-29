#include "fx.h"

#include <string.h>

#define PARTICLE_GRAVITY 620.0f
#define PARTICLE_DRAG 1.4f
#define SPARK_LIFE_LOW 0.34f
#define SPARK_LIFE_HIGH 0.72f
#define DUST_LIFE_LOW 0.5f
#define DUST_LIFE_HIGH 1.1f
#define POP_SPARKS 10
#define POP_DUST 4
#define POP_SPARK_SPEED_LOW 110.0f
#define POP_SPARK_SPEED_HIGH 380.0f
#define POP_DUST_SPEED_LOW 10.0f
#define POP_DUST_SPEED_HIGH 70.0f
#define POP_SPARK_SIZE_LOW 3.0f
#define POP_SPARK_SIZE_HIGH 6.5f
#define POP_DUST_SIZE_LOW 5.0f
#define POP_DUST_SIZE_HIGH 11.0f
#define POP_FLASH_LIFE 0.16f
#define POP_FLASH_SIZE 2.2f
#define POP_RING_LIFE 0.42f
#define POP_RING_RADIUS 1.75f
#define FLOATER_RISE 34.0f

void fx_init(particles *fx, uint32_t seed) {
    memset(fx, 0, sizeof(*fx));
    fx->motion = 1.0f;
    fx->scale = 1.0f;
    mulberry_seed(&fx->random, seed);
}

void fx_clear(particles *fx) {
    fx->spark_count = 0;
    fx->dust_count = 0;
    fx->ring_count = 0;
    fx->flash_count = 0;
    fx->floater_count = 0;
}

int fx_active(const particles *fx) {
    return fx->spark_count || fx->dust_count || fx->ring_count || fx->flash_count || fx->floater_count;
}

static void launch(particles *fx, particle *item, float x, float y, int colour, float speed, float size, float life) {
    float angle = mulberry_range(&fx->random, 0.0f, TAU_F);
    item->x = x;
    item->y = y;
    item->vx = m_cos(angle) * speed;
    item->vy = m_sin(angle) * speed;
    item->colour = colour;
    item->size = size;
    item->age = 0.0f;
    item->life = life;
}

static void spark(particles *fx, float x, float y, int colour, float speed, float size) {
    if (fx->spark_count >= MAX_PARTICLES) {
        return;
    }
    float life = mulberry_range(&fx->random, SPARK_LIFE_LOW, SPARK_LIFE_HIGH);
    launch(fx, &fx->sparks[fx->spark_count++], x, y, colour, speed, size, life);
}

static void mote(particles *fx, float x, float y, int colour, float speed, float size) {
    if (fx->dust_count >= MAX_PARTICLES) {
        return;
    }
    float scaled = size * mulberry_range(&fx->random, 0.7f, 1.4f);
    float life = mulberry_range(&fx->random, DUST_LIFE_LOW, DUST_LIFE_HIGH);
    launch(fx, &fx->dust[fx->dust_count++], x, y, colour, speed, scaled, life);
}

void fx_pop(particles *fx, float x, float y, int colour, float radius, int index) {
    float scale = fx->scale;
    if (fx->sparkless) {
        if (fx->ring_count < MAX_RINGS) {
            ring *item = &fx->rings[fx->ring_count++];
            item->x = x;
            item->y = y;
            item->colour = colour;
            item->radius = POP_RING_RADIUS * radius;
            item->width = m_max(1.5f, radius * 0.18f);
            item->age = 0.0f;
            item->life = POP_RING_LIFE;
        }
        return;
    }
    if (fx->flash_count < MAX_FLASHES) {
        flash *item = &fx->flashes[fx->flash_count++];
        item->x = x;
        item->y = y;
        item->colour = colour;
        item->size = radius * POP_FLASH_SIZE;
        item->age = 0.0f;
        item->life = POP_FLASH_LIFE;
    }
    for (int count = 0; count < POP_SPARKS; count++) {
        float speed = mulberry_range(&fx->random, POP_SPARK_SPEED_LOW, POP_SPARK_SPEED_HIGH) * scale;
        spark(fx, x, y, colour, speed, mulberry_range(&fx->random, POP_SPARK_SIZE_LOW, POP_SPARK_SIZE_HIGH) * fx->scale * 30.0f / 12.0f);
    }
    for (int count = 0; count < POP_DUST; count++) {
        float speed = mulberry_range(&fx->random, POP_DUST_SPEED_LOW, POP_DUST_SPEED_HIGH) * scale;
        mote(fx, x, y, colour, speed, mulberry_range(&fx->random, POP_DUST_SIZE_LOW, POP_DUST_SIZE_HIGH) * fx->scale * 30.0f / 12.0f);
    }
    if (index % POP_STAGGER_RING_EVERY == 0 && fx->ring_count < MAX_RINGS) {
        ring *item = &fx->rings[fx->ring_count++];
        item->x = x;
        item->y = y;
        item->colour = colour;
        item->radius = POP_RING_RADIUS * radius;
        item->width = m_max(1.0f, radius * 0.12f);
        item->age = 0.0f;
        item->life = POP_RING_LIFE;
    }
}

void fx_trail(particles *fx, float x, float y, int colour) {
    float speed = mulberry_range(&fx->random, 8.0f, 40.0f) * fx->scale;
    spark(fx, x, y, colour, speed, mulberry_range(&fx->random, 2.5f, 4.5f) * fx->scale * 30.0f / 12.0f);
}

void fx_floater(particles *fx, float x, float y, const char *text, int colour, float scale) {
    if (fx->floater_count >= MAX_FLOATERS) {
        memmove(&fx->floaters[0], &fx->floaters[1], (MAX_FLOATERS - 1) * sizeof(floater));
        fx->floater_count--;
    }
    floater *item = &fx->floaters[fx->floater_count++];
    item->x = x;
    item->y = y;
    item->colour = colour;
    item->scale = scale;
    item->age = 0.0f;
    item->life = FLOATER_LIFE;
    int length = 0;
    while (text[length] && length < (int)sizeof(item->text) - 1) {
        item->text[length] = text[length];
        length++;
    }
    item->text[length] = 0;
}

static int step_particles(particle *items, int count, float drag, float gravity, float dt) {
    int kept = 0;
    for (int index = 0; index < count; index++) {
        particle item = items[index];
        item.age += dt;
        if (item.age >= item.life) {
            continue;
        }
        item.vx *= drag;
        item.vy = item.vy * drag + gravity;
        item.x += item.vx * dt;
        item.y += item.vy * dt;
        items[kept++] = item;
    }
    return kept;
}

void fx_step(particles *fx, float dt) {
    float drag = m_max(0.0f, 1.0f - PARTICLE_DRAG * dt);
    float gravity = PARTICLE_GRAVITY * fx->scale * dt;
    fx->spark_count = step_particles(fx->sparks, fx->spark_count, drag, gravity, dt);
    fx->dust_count = step_particles(fx->dust, fx->dust_count, drag, gravity * 0.06f, dt);

    int kept = 0;
    for (int index = 0; index < fx->ring_count; index++) {
        fx->rings[index].age += dt;
        if (fx->rings[index].age < fx->rings[index].life) {
            fx->rings[kept++] = fx->rings[index];
        }
    }
    fx->ring_count = kept;

    kept = 0;
    for (int index = 0; index < fx->flash_count; index++) {
        fx->flashes[index].age += dt;
        if (fx->flashes[index].age < fx->flashes[index].life) {
            fx->flashes[kept++] = fx->flashes[index];
        }
    }
    fx->flash_count = kept;

    kept = 0;
    for (int index = 0; index < fx->floater_count; index++) {
        floater *item = &fx->floaters[index];
        item->age += dt;
        if (item->age >= item->life) {
            continue;
        }
        item->y -= FLOATER_RISE * fx->scale * 30.0f / 12.0f * fx->motion * dt * (1.0f - item->age / item->life);
        fx->floaters[kept++] = *item;
    }
    fx->floater_count = kept;
}

float fx_ring_radius(const ring *item) {
    float t = 1.0f - item->age / item->life;
    return 2.0f + (item->radius - 2.0f) * (1.0f - t * t * t);
}
