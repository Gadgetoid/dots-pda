#include "sound.h"

#include <string.h>

#include "maths.h"
#include "platform.h"

#define QUEUE_SIZE 64
#define MAX_VOICES 24
#define SINE_BITS 10
#define SINE_SIZE (1 << SINE_BITS)
#define MASTER_VOLUME 4.5f
#define SOFT_CLIP 0.7f
#define CLIP_STEPS 4096
#define CLIP_RANGE 4
#define CLIP_SHIFT 5
#define WARMTH_HZ 3800.0f
#define POP_DETUNE 0.006f
#define FLOOR_LEVEL 0.0001f
#define OCTAVES 3
#define MAX_RATIOS (OCTAVES * 6)
#define ONE_Q30 (1 << 30)

typedef enum {
    WAVE_SINE,
    WAVE_TRIANGLE,
    WAVE_SQUARE,
    WAVE_NOISE,
} wave_kind;

typedef struct {
    wave_kind wave;
    float freq, end_freq, duration, volume, attack, delay;
    int bandpass;
    float filter_freq, q;
} voice_spec;

typedef struct {
    int active;
    wave_kind wave;
    uint32_t phase, step;
    uint32_t glide;
    int32_t gain;
    uint32_t attack_factor, decay_factor;
    int attack_left, decay_left, delay_left;
    int32_t low, band, f, damping;
    int bandpass;
    uint32_t noise;
} voice;

static volatile unsigned queue_head;
static volatile unsigned queue_tail;
static voice_spec queue[QUEUE_SIZE];
static voice voices[MAX_VOICES];
static int16_t sine_table[SINE_SIZE];
static int16_t clip_table[CLIP_STEPS + 1];
static int32_t warmth_alpha;
static int32_t warmth_state;
static int enabled = 1;
static float output_gain = 1.0f;
static mulberry random;
static float root_hz;
static float ratios[MAX_RATIOS];
static int ratio_count;
static int scale_length;

typedef struct {
    float root;
    int length;
    float cents[6];
} tuning_spec;

static const tuning_spec tunings[] = {
    {293.664768f, 5, {0.0f, 300.0f, 500.0f, 700.0f, 1000.0f}},
    {174.614116f, 5, {0.0f, 231.0f, 474.0f, 717.0f, 955.0f}},
    {164.813778f, 5, {0.0f, 200.0f, 300.0f, 700.0f, 900.0f}},
};

static const float menu_root = 293.664768f;

void sound_set_tuning(tuning_id tuning) {
    const tuning_spec *spec = &tunings[tuning];
    root_hz = spec->root;
    scale_length = spec->length;
    ratio_count = 0;
    for (int octave = 0; octave < OCTAVES; octave++) {
        for (int step = 0; step < spec->length; step++) {
            ratios[ratio_count++] = m_exp2(octave + spec->cents[step] / 1200.0f);
        }
    }
}

void sound_init(void) {
    for (int index = 0; index < SINE_SIZE; index++) {
        sine_table[index] = (int16_t)m_round(m_sin(TAU_F * index / SINE_SIZE) * 32767.0f);
    }
    for (int index = 0; index <= CLIP_STEPS; index++) {
        float size = (float)CLIP_RANGE * index / CLIP_STEPS;
        float shaped = size <= SOFT_CLIP ? size : SOFT_CLIP + (1.0f - SOFT_CLIP) * m_tanh((size - SOFT_CLIP) / (1.0f - SOFT_CLIP));
        clip_table[index] = (int16_t)m_round(m_min(shaped, 1.0f) * 32767.0f);
    }
    warmth_alpha = (int32_t)((1.0f - m_exp2(-TAU_F * WARMTH_HZ / SOUND_RATE * 1.44269504f)) * 32768.0f);
    mulberry_seed(&random, platform_entropy() ^ 0x5eedu);
    sound_set_tuning(TUNING_CLASSIC);
}

void sound_set_gain(float gain) {
    output_gain = gain;
}

void sound_set_enabled(int on) {
    enabled = on;
}

int sound_pending(void) {
    if (queue_head != queue_tail) {
        return 1;
    }
    for (int index = 0; index < MAX_VOICES; index++) {
        if (voices[index].active) {
            return 1;
        }
    }
    return 0;
}

static void push(const voice_spec *spec) {
    if (!enabled) {
        return;
    }
    unsigned next = (queue_head + 1) % QUEUE_SIZE;
    if (next == queue_tail) {
        return;
    }
    queue[queue_head] = *spec;
    queue_head = next;
    platform_sound_kick();
}

static void tone(wave_kind wave, float freq, float duration, float volume, float end_freq, float attack, float delay) {
    voice_spec spec;
    memset(&spec, 0, sizeof(spec));
    spec.wave = wave;
    spec.freq = freq;
    spec.end_freq = end_freq;
    spec.duration = duration;
    spec.volume = volume;
    spec.attack = attack;
    spec.delay = delay;
    push(&spec);
}

static void noise(float duration, float volume, float freq, float q, int bandpass, float delay) {
    voice_spec spec;
    memset(&spec, 0, sizeof(spec));
    spec.wave = WAVE_NOISE;
    spec.duration = duration;
    spec.volume = volume;
    spec.attack = 0.008f;
    spec.delay = delay;
    spec.filter_freq = freq;
    spec.q = q;
    spec.bandpass = bandpass;
    push(&spec);
}

static uint32_t factor_q30(float ratio) {
    return (uint32_t)(ratio * ONE_Q30);
}

static void start(const voice_spec *spec) {
    voice *slot = 0;
    for (int index = 0; index < MAX_VOICES; index++) {
        if (!voices[index].active) {
            slot = &voices[index];
            break;
        }
    }
    if (!slot) {
        return;
    }
    memset(slot, 0, sizeof(*slot));
    int total = (int)(spec->duration * SOUND_RATE);
    int attack = (int)(spec->attack * SOUND_RATE);
    if (attack < 1) {
        attack = 1;
    }
    if (total <= attack) {
        total = attack + 1;
    }
    float level = spec->volume * MASTER_VOLUME * output_gain;
    float floor = FLOOR_LEVEL * MASTER_VOLUME * output_gain;
    slot->active = 1;
    slot->wave = spec->wave;
    slot->gain = (int32_t)(floor * ONE_Q30);
    slot->attack_factor = factor_q30(m_pow(level / floor, 1.0f / attack));
    slot->decay_factor = factor_q30(m_pow(floor / level, 1.0f / (total - attack)));
    slot->attack_left = attack;
    slot->decay_left = total - attack;
    slot->delay_left = (int)(spec->delay * SOUND_RATE);
    slot->step = (uint32_t)(spec->freq / SOUND_RATE * 4294967296.0f);
    slot->glide = ONE_Q30;
    if (spec->end_freq > 0.0f && spec->freq > 0.0f) {
        slot->glide = factor_q30(m_pow(m_max(30.0f, spec->end_freq) / spec->freq, 1.0f / total));
    }
    if (spec->wave == WAVE_NOISE) {
        slot->f = (int32_t)(2.0f * m_sin(PI_F * m_min(spec->filter_freq, SOUND_RATE / 6.0f) / SOUND_RATE) * 16384.0f);
        slot->damping = (int32_t)(16384.0f / m_max(spec->q, 0.5f));
        slot->bandpass = spec->bandpass;
        slot->noise = mulberry_next(&random) | 1;
    }
}

static int32_t oscillate(voice *item) {
    uint32_t phase = item->phase;
    item->phase += item->step;
    if (item->glide != ONE_Q30) {
        item->step = (uint32_t)(((uint64_t)item->step * item->glide) >> 30);
    }
    switch (item->wave) {
    case WAVE_SINE:
        return sine_table[phase >> (32 - SINE_BITS)];
    case WAVE_TRIANGLE: {
        int32_t ramp = (int32_t)(phase >> 16);
        return ramp < 32768 ? ramp * 2 - 32768 : 32767 - (ramp - 32768) * 2;
    }
    case WAVE_SQUARE:
        return phase < 0x80000000u ? 24000 : -24000;
    case WAVE_NOISE: {
        item->noise = item->noise * 1664525u + 1013904223u;
        int32_t input = (int32_t)(item->noise >> 16) - 32768;
        item->low += (item->f * item->band) >> 14;
        int32_t high = input - item->low - ((item->damping * item->band) >> 14);
        item->band += (item->f * high) >> 14;
        int32_t out = item->bandpass ? item->band : item->low;
        if (out > 32767) {
            out = 32767;
        } else if (out < -32767) {
            out = -32767;
        }
        return out;
    }
    }
    return 0;
}

static int32_t clip(int32_t value) {
    int32_t size = value < 0 ? -value : value;
    int32_t index = size >> CLIP_SHIFT;
    if (index > CLIP_STEPS) {
        index = CLIP_STEPS;
    }
    int32_t shaped = clip_table[index];
    return value < 0 ? -shaped : shaped;
}

void sound_render(int16_t *out, int frames) {
    while (queue_tail != queue_head) {
        voice_spec spec = queue[queue_tail];
        queue_tail = (queue_tail + 1) % QUEUE_SIZE;
        start(&spec);
    }
    for (int frame = 0; frame < frames; frame++) {
        int32_t mix = 0;
        for (int index = 0; index < MAX_VOICES; index++) {
            voice *item = &voices[index];
            if (!item->active) {
                continue;
            }
            if (item->delay_left > 0) {
                item->delay_left--;
                continue;
            }
            int32_t sample = oscillate(item);
            mix += (int32_t)(((int64_t)sample * item->gain) >> 30);
            if (item->attack_left > 0) {
                item->attack_left--;
                item->gain = (int32_t)(((uint64_t)item->gain * item->attack_factor) >> 30);
            } else if (item->decay_left > 0) {
                item->decay_left--;
                item->gain = (int32_t)(((uint64_t)item->gain * item->decay_factor) >> 30);
            } else {
                item->active = 0;
            }
        }
        warmth_state += (int32_t)(((int64_t)(mix - warmth_state) * warmth_alpha) >> 15);
        out[frame] = (int16_t)clip(warmth_state);
    }
}

static float detune(void) {
    return mulberry_range(&random, 1.0f - POP_DETUNE, 1.0f + POP_DETUNE);
}

static float note(int step) {
    if (step < 0) {
        step = 0;
    }
    if (step >= ratio_count) {
        step = ratio_count - 1;
    }
    return root_hz * ratios[step];
}

static float climbing(int step) {
    if (step < 0) {
        step = 0;
    }
    return root_hz * ratios[step % scale_length] * m_exp2((float)(step / scale_length));
}

void sound_link(int index) {
    tone(WAVE_TRIANGLE, note(index) * detune(), 0.22f, 0.035f, 0.0f, 0.008f, 0.0f);
}

void sound_pop(int index) {
    float pitch = note(index) * detune();
    tone(WAVE_SINE, pitch, 0.16f, 0.055f, pitch * 1.5f, 0.006f, 0.0f);
    noise(0.09f, 0.014f, 1500.0f, 0.5f, 1, 0.0f);
}

void sound_land(float weight) {
    noise(0.07f, 0.012f * weight, 220.0f + 120.0f * weight, 0.9f, 0, 0.0f);
    tone(WAVE_SINE, 120.0f * mulberry_range(&random, 0.94f, 1.06f), 0.08f, 0.012f * weight, 0.0f, 0.004f, 0.0f);
}

void sound_multiplier(int level) {
    tone(WAVE_SINE, note(level + 2) * 2.0f, 0.5f, 0.03f, 0.0f, 0.03f, 0.0f);
}

void sound_cancel(void) {
    float root = note(0);
    tone(WAVE_SINE, root * 0.75f, 0.18f, 0.03f, root * 0.5f, 0.012f, 0.0f);
}

void sound_fail(void) {
    float root = note(0) * 0.5f;
    tone(WAVE_SINE, root, 0.9f, 0.045f, root * 0.75f, 0.05f, 0.0f);
    tone(WAVE_TRIANGLE, note(1) * 0.5f, 1.1f, 0.028f, root * 0.66f, 0.08f, 0.12f);
}

void sound_clear(void) {
    for (int index = 0; index < 4; index++) {
        tone(WAVE_SINE, note(index + 2), 0.55f, 0.035f, 0.0f, 0.02f, index * 0.09f);
    }
}

void sound_cursor(int reach, int min_chain) {
    if (reach < min_chain) {
        tone(WAVE_SINE, note(0) * 0.5f, 0.05f, 0.01f, 0.0f, 0.004f, 0.0f);
        return;
    }
    tone(WAVE_TRIANGLE, climbing(reach - 1), 0.08f, 0.018f, 0.0f, 0.005f, 0.0f);
}

void sound_blocked(void) {
    tone(WAVE_SQUARE, note(0) * 0.47f, 0.07f, 0.016f, 0.0f, 0.004f, 0.0f);
    noise(0.05f, 0.012f, 180.0f, 1.2f, 0, 0.0f);
}

void sound_menu_move(float semitones) {
    tone(WAVE_SINE, menu_root * m_exp2(semitones / 12.0f), 0.09f, 0.022f, 0.0f, 0.005f, 0.0f);
}

void sound_menu_confirm(void) {
    tone(WAVE_SINE, note(0), 0.12f, 0.03f, note(2), 0.012f, 0.0f);
}

void sound_menu_back(void) {
    float root = note(0);
    tone(WAVE_SINE, root, 0.12f, 0.026f, root * 0.67f, 0.012f, 0.0f);
}
