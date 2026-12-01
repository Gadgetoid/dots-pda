#include <PalmOS.h>
#include <string.h>

#include "../core/platform.h"
#include "../core/sound.h"
#include "audio.h"

#define RENDER_FRAMES 1024
#define STREAM_FRAMES 1024
#define SPEAKER_GAIN 3.0f

static SndStreamRef stream;
static int started;
static int halved;
static int16_t rendered[RENDER_FRAMES * 2];

void platform_sound_kick(void) {
}

static void render_halved(int16_t *out, UInt32 frames) {
    while (frames) {
        UInt32 count = frames > RENDER_FRAMES ? RENDER_FRAMES : frames;
        sound_render(rendered, (int)count * 2);
        for (UInt32 frame = 0; frame < count; frame++) {
            out[frame] = (int16_t)(((int32_t)rendered[frame * 2] + rendered[frame * 2 + 1]) / 2);
        }
        out += count;
        frames -= count;
    }
}

static Err fill(void *userData, SndStreamRef channel, void *buffer, UInt32 frameCount) {
    (void)userData;
    (void)channel;
    int16_t *out = buffer;
    if (!sound_pending()) {
        memset(out, 0, frameCount * sizeof(int16_t));
        return errNone;
    }
    if (halved) {
        render_halved(out, frameCount);
    } else {
        sound_render(out, (int)frameCount);
    }
    return errNone;
}

static int open_at(UInt32 rate) {
    if (SndStreamCreate(&stream, sndOutput, rate, sndInt16Little, sndMono, fill, 0, STREAM_FRAMES, true)) {
        stream = 0;
        return 0;
    }
    halved = rate != SOUND_RATE;
    return 1;
}

int audio_start(void) {
    if (!open_at(SOUND_RATE) && !open_at(SOUND_RATE / 2)) {
        return 0;
    }
    SndStreamSetVolume(stream, sndGameVolume);
    sound_set_gain(SPEAKER_GAIN);
    if (SndStreamStart(stream)) {
        SndStreamDelete(stream);
        stream = 0;
        return 0;
    }
    started = 1;
    return 1;
}

void audio_stop(void) {
    if (!stream) {
        return;
    }
    if (started) {
        SndStreamStop(stream);
        started = 0;
    }
    SndStreamDelete(stream);
    stream = 0;
}

int audio_rate(void) {
    if (!stream) {
        return 0;
    }
    return halved ? SOUND_RATE / 2 : SOUND_RATE;
}
