#ifndef DOTS_MATHS_H
#define DOTS_MATHS_H

#include <stdint.h>

#define PI_F 3.14159265f
#define TAU_F 6.28318531f

float m_sqrt(float value);
float m_sin(float angle);
float m_exp2(float value);
float m_log2(float value);
float m_pow(float base, float power);
float m_tanh(float value);
float m_cos(float angle);
float m_floor(float value);
float m_abs(float value);
float m_min(float a, float b);
float m_max(float a, float b);
float m_clamp(float value, float low, float high);
int m_round(float value);
uint32_t isqrt(uint32_t value);

typedef struct {
    uint32_t state;
} mulberry;

void mulberry_seed(mulberry *generator, uint32_t seed);
uint32_t mulberry_next(mulberry *generator);
float mulberry_float(mulberry *generator);
int mulberry_below(mulberry *generator, int count);
float mulberry_range(mulberry *generator, float low, float high);

#endif
