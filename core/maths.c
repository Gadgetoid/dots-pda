#include "maths.h"

float m_abs(float value) {
    return value < 0.0f ? -value : value;
}

float m_min(float a, float b) {
    return a < b ? a : b;
}

float m_max(float a, float b) {
    return a > b ? a : b;
}

float m_clamp(float value, float low, float high) {
    if (value < low) {
        return low;
    }
    if (value > high) {
        return high;
    }
    return value;
}

float m_floor(float value) {
    int whole = (int)value;
    if ((float)whole > value) {
        whole--;
    }
    return (float)whole;
}

int m_round(float value) {
    return (int)m_floor(value + 0.5f);
}

float m_sqrt(float value) {
    if (value <= 0.0f) {
        return 0.0f;
    }
    union {
        float f;
        uint32_t i;
    } bits = {value};
    bits.i = 0x1fbd1df5 + (bits.i >> 1);
    float guess = bits.f;
    guess = 0.5f * (guess + value / guess);
    guess = 0.5f * (guess + value / guess);
    guess = 0.5f * (guess + value / guess);
    return guess;
}

float m_sin(float angle) {
    float turns = angle / TAU_F;
    angle -= m_floor(turns + 0.5f) * TAU_F;
    if (angle > PI_F * 0.5f) {
        angle = PI_F - angle;
    } else if (angle < -PI_F * 0.5f) {
        angle = -PI_F - angle;
    }
    float squared = angle * angle;
    return angle * (1.0f - squared * (1.0f / 6.0f - squared * (1.0f / 120.0f - squared * (1.0f / 5040.0f - squared / 362880.0f))));
}

float m_cos(float angle) {
    return m_sin(angle + PI_F * 0.5f);
}

float m_exp2(float value) {
    if (value < -126.0f) {
        return 0.0f;
    }
    if (value > 127.0f) {
        value = 127.0f;
    }
    float whole = m_floor(value);
    float part = value - whole;
    float result = 1.0f + part * (0.693147181f + part * (0.240226507f + part * (0.0555041087f + part * (0.00961812911f + part * 0.00133335581f))));
    union {
        float f;
        uint32_t i;
    } bits = {result};
    bits.i += (uint32_t)((int)whole) << 23;
    return bits.f;
}

float m_log2(float value) {
    if (value <= 0.0f) {
        return -127.0f;
    }
    union {
        float f;
        uint32_t i;
    } bits = {value};
    int exponent = (int)((bits.i >> 23) & 0xff) - 127;
    bits.i = (bits.i & 0x007fffffu) | 0x3f800000u;
    float mantissa = bits.f;
    float ratio = (mantissa - 1.0f) / (mantissa + 1.0f);
    float squared = ratio * ratio;
    float ln = 2.0f * ratio * (1.0f + squared * (1.0f / 3.0f + squared * (1.0f / 5.0f + squared * (1.0f / 7.0f + squared / 9.0f))));
    return exponent + ln * 1.44269504f;
}

float m_pow(float base, float power) {
    return m_exp2(power * m_log2(base));
}

float m_tanh(float value) {
    if (value > 9.0f) {
        return 1.0f;
    }
    if (value < -9.0f) {
        return -1.0f;
    }
    float twice = m_exp2(2.0f * value * 1.44269504f);
    return (twice - 1.0f) / (twice + 1.0f);
}

uint32_t isqrt(uint32_t value) {
    uint32_t result = 0;
    uint32_t bit = 1u << 30;
    while (bit > value) {
        bit >>= 2;
    }
    while (bit) {
        if (value >= result + bit) {
            value -= result + bit;
            result = (result >> 1) + bit;
        } else {
            result >>= 1;
        }
        bit >>= 2;
    }
    return result;
}

void mulberry_seed(mulberry *generator, uint32_t seed) {
    generator->state = seed;
}

uint32_t mulberry_next(mulberry *generator) {
    generator->state += 0x6d2b79f5u;
    uint32_t t = generator->state;
    t = (t ^ (t >> 15)) * (t | 1u);
    t = t ^ (t + (t ^ (t >> 7)) * (t | 61u));
    return t ^ (t >> 14);
}

float mulberry_float(mulberry *generator) {
    return (float)(mulberry_next(generator) >> 8) * (1.0f / 16777216.0f);
}

int mulberry_below(mulberry *generator, int count) {
    return (int)(((uint64_t)mulberry_next(generator) * (uint32_t)count) >> 32);
}

float mulberry_range(mulberry *generator, float low, float high) {
    return low + (high - low) * mulberry_float(generator);
}
