#ifndef DOTS_SOUND_H
#define DOTS_SOUND_H

#include <stdint.h>

#define SOUND_RATE 22050

typedef enum {
    TUNING_CLASSIC,
    TUNING_PUZZLE,
    TUNING_SEEDED,
} tuning_id;

void sound_init(void);
void sound_set_enabled(int enabled);
void sound_set_gain(float gain);
void sound_set_tuning(tuning_id tuning);
int sound_pending(void);
void sound_render(int16_t *out, int frames);

void sound_link(int index);
void sound_pop(int index);
void sound_land(float weight);
void sound_multiplier(int level);
void sound_cancel(void);
void sound_fail(void);
void sound_clear(void);
void sound_cursor(int reach, int min_chain);
void sound_blocked(void);
void sound_menu_move(float semitones);
void sound_menu_confirm(void);
void sound_menu_back(void);

#endif
