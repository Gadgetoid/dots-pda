#ifndef DOTS_PLATFORM_H
#define DOTS_PLATFORM_H

#include <stdint.h>

uint32_t platform_entropy(void);
int platform_today(void);
int platform_load(uint8_t *buffer, int capacity);
void platform_save(const uint8_t *buffer, int length);
void platform_sound_kick(void);

#endif
