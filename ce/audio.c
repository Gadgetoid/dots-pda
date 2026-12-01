#include <windows.h>
#include <mmsystem.h>

#include "../core/platform.h"
#include "../core/sound.h"
#include "audio.h"

#define BUFFERS 4
#define FRAMES 512
#define POLL_MS 10

typedef struct {
    int rate;
    int bits;
} output_format;

#if _WIN32_WCE < 300
static const output_format formats[] = {{SOUND_RATE / 2, 8}, {SOUND_RATE, 16}, {SOUND_RATE / 2, 16}};
#else
static const output_format formats[] = {{SOUND_RATE, 16}, {SOUND_RATE / 2, 16}, {SOUND_RATE / 2, 8}};
#endif

static HWAVEOUT device;
static WAVEHDR headers[BUFFERS];
static int16_t samples[BUFFERS][FRAMES];
static int16_t rendered[FRAMES * 2];
static int halved;
static int eight_bit;
static int in_flight[BUFFERS];
static HANDLE kick;
static HANDLE thread;
static volatile int running;

void platform_sound_kick(void) {
    if (kick) {
        SetEvent(kick);
    }
}

static void fill(int16_t *out) {
    int16_t *source = rendered;
    if (halved) {
        sound_render(rendered, FRAMES * 2);
        for (int frame = 0; frame < FRAMES; frame++) {
            rendered[frame] = (int16_t)(((int32_t)rendered[frame * 2] + rendered[frame * 2 + 1]) / 2);
        }
    } else {
        sound_render(rendered, FRAMES);
    }
    if (eight_bit) {
        uint8_t *bytes = (uint8_t *)out;
        for (int frame = 0; frame < FRAMES; frame++) {
            bytes[frame] = (uint8_t)((source[frame] >> 8) + 128);
        }
        return;
    }
    for (int frame = 0; frame < FRAMES; frame++) {
        out[frame] = source[frame];
    }
}

static int open_as(const output_format *wanted) {
    WAVEFORMATEX format;
    ZeroMemory(&format, sizeof(format));
    format.wFormatTag = WAVE_FORMAT_PCM;
    format.nChannels = 1;
    format.nSamplesPerSec = wanted->rate;
    format.wBitsPerSample = (WORD)wanted->bits;
    format.nBlockAlign = (WORD)(wanted->bits / 8);
    format.nAvgBytesPerSec = wanted->rate * (wanted->bits / 8);
    if (waveOutOpen(&device, WAVE_MAPPER, &format, 0, 0, CALLBACK_NULL) != MMSYSERR_NOERROR) {
        device = 0;
        return 0;
    }
    halved = wanted->rate != SOUND_RATE;
    eight_bit = wanted->bits == 8;
    return 1;
}

static DWORD WINAPI feed(LPVOID unused) {
    (void)unused;
    while (running) {
        int busy = 0;
        for (int index = 0; index < BUFFERS; index++) {
            if (in_flight[index] && (headers[index].dwFlags & WHDR_DONE)) {
                in_flight[index] = 0;
            }
            if (!in_flight[index] && sound_pending()) {
                fill(samples[index]);
                headers[index].dwFlags &= ~WHDR_DONE;
                if (waveOutWrite(device, &headers[index], sizeof(WAVEHDR)) == MMSYSERR_NOERROR) {
                    in_flight[index] = 1;
                }
            }
            busy |= in_flight[index];
        }
        if (busy || sound_pending()) {
            Sleep(POLL_MS);
        } else {
            WaitForSingleObject(kick, INFINITE);
        }
    }
    return 0;
}

int audio_start(void) {
    int opened = 0;
    for (unsigned index = 0; index < sizeof(formats) / sizeof(formats[0]) && !opened; index++) {
        opened = open_as(&formats[index]);
    }
    if (!opened) {
        return 0;
    }
    for (int index = 0; index < BUFFERS; index++) {
        ZeroMemory(&headers[index], sizeof(WAVEHDR));
        headers[index].lpData = (LPSTR)samples[index];
        headers[index].dwBufferLength = FRAMES * (eight_bit ? 1 : sizeof(int16_t));
        waveOutPrepareHeader(device, &headers[index], sizeof(WAVEHDR));
    }
    kick = CreateEventW(0, FALSE, FALSE, 0);
    running = 1;
    thread = CreateThread(0, 0, feed, 0, 0, 0);
    if (!thread) {
        running = 0;
        return 0;
    }
    SetThreadPriority(thread, THREAD_PRIORITY_ABOVE_NORMAL);
    return 1;
}

void audio_stop(void) {
    if (!device) {
        return;
    }
    if (thread) {
        running = 0;
        SetEvent(kick);
        WaitForSingleObject(thread, 1000);
        CloseHandle(thread);
        thread = 0;
    }
    waveOutReset(device);
    for (int index = 0; index < BUFFERS; index++) {
        waveOutUnprepareHeader(device, &headers[index], sizeof(WAVEHDR));
    }
    waveOutClose(device);
    device = 0;
    if (kick) {
        CloseHandle(kick);
        kick = 0;
    }
}
