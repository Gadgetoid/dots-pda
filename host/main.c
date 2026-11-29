#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <time.h>

#include "../core/draw.h"
#include "../core/game.h"
#include "../core/grey.h"
#include "../core/platform.h"
#include "../core/sound.h"
#include "png.h"

static const char *out_dir = ".";
static char state_path[512];
static game play;
static canvas screen;
static uint16_t *pixels;
static double draw_seconds;
static int draw_count;
static int grey_bits;
static uint16_t *preview;
static int16_t *audio;
static int audio_frames;
static int audio_capacity;

void platform_sound_kick(void) {
}

static void capture_audio(float seconds) {
    int frames = (int)(seconds * SOUND_RATE + 0.5f);
    if (audio_frames + frames > audio_capacity) {
        audio_capacity = (audio_frames + frames) * 2;
        audio = realloc(audio, audio_capacity * sizeof(int16_t));
    }
    sound_render(audio + audio_frames, frames);
    audio_frames += frames;
}

static void put_le(FILE *file, uint32_t value, int bytes) {
    for (int index = 0; index < bytes; index++) {
        fputc((int)(value >> (index * 8)) & 0xff, file);
    }
}

static void write_wav(const char *path) {
    FILE *file = fopen(path, "wb");
    if (!file) {
        return;
    }
    uint32_t data = (uint32_t)audio_frames * 2;
    fwrite("RIFF", 1, 4, file);
    put_le(file, 36 + data, 4);
    fwrite("WAVEfmt ", 1, 8, file);
    put_le(file, 16, 4);
    put_le(file, 1, 2);
    put_le(file, 1, 2);
    put_le(file, SOUND_RATE, 4);
    put_le(file, SOUND_RATE * 2, 4);
    put_le(file, 2, 2);
    put_le(file, 16, 2);
    fwrite("data", 1, 4, file);
    put_le(file, data, 4);
    for (int index = 0; index < audio_frames; index++) {
        put_le(file, (uint16_t)audio[index], 2);
    }
    fclose(file);
    int32_t peak = 0;
    int clipped = 0;
    for (int index = 0; index < audio_frames; index++) {
        int32_t value = audio[index] < 0 ? -audio[index] : audio[index];
        if (value > peak) {
            peak = value;
        }
        clipped += value >= 32700;
    }
    printf("wrote %s: %.1f s, peak %d, %d samples at full scale\n", path, (double)audio_frames / SOUND_RATE, peak, clipped);
}

uint32_t platform_entropy(void) {
    return 12345u;
}

int platform_today(void) {
    return 20421;
}

int platform_load(uint8_t *buffer, int capacity) {
    FILE *file = fopen(state_path, "rb");
    if (!file) {
        return 0;
    }
    int length = (int)fread(buffer, 1, capacity, file);
    fclose(file);
    return length;
}

void platform_save(const uint8_t *buffer, int length) {
    FILE *file = fopen(state_path, "wb");
    if (file) {
        fwrite(buffer, 1, length, file);
        fclose(file);
    }
}

static void frame(void) {
    clock_t start = clock();
    if (draw_frame(&play, &screen)) {
        draw_seconds += (double)(clock() - start) / CLOCKS_PER_SEC;
        draw_count++;
    }
}

static void run(float seconds) {
    for (float t = 0.0f; t < seconds; t += 1.0f / 30.0f) {
        game_advance(&play, 1.0f / 30.0f);
        capture_audio(1.0f / 30.0f);
        frame();
    }
}

static void shot(const char *name) {
    frame();
    char path[600];
    snprintf(path, sizeof(path), "%s/%s.png", out_dir, name);
    if (grey_bits) {
        canvas copy;
        canvas_init(&copy, preview, screen.width, screen.height, screen.width);
        canvas_copy(&copy, &screen);
        grey_preview(&copy);
        png_write(path, copy.pixels, copy.width, copy.height, copy.stride);
    } else {
        png_write(path, screen.pixels, screen.width, screen.height, screen.stride);
    }
    printf("wrote %s\n", path);
}

static float cx(int col) {
    return board_centre_x(&play.layout, (float)col);
}

static float cy(int row) {
    return board_centre_y(&play.layout, (float)row);
}

static int drag_best_chain(int release) {
    dot *found[MAX_DOTS];
    int count = board_find_chain(&play.field, 6, found);
    if (count < 2) {
        return 0;
    }
    game_pointer_down(&play, cx(found[0]->col), cy(found[0]->row));
    for (int index = 1; index < count; index++) {
        game_pointer_move(&play, cx(found[index]->col), cy(found[index]->row));
        run(0.05f);
    }
    if (release) {
        game_pointer_up(&play, cx(found[count - 1]->col), cy(found[count - 1]->row));
    }
    return count;
}

static void tap(float x, float y) {
    game_pointer_down(&play, x, y);
    game_pointer_up(&play, x, y);
    frame();
}

static int check_seeded(void) {
    static const char expected[] = SEEDED_REFERENCE;
    game_start(&play, MODE_SEEDED, -1, 0);
    char got[64] = "";
    for (int row = 0; row < play.field.rows; row++) {
        for (int col = 0; col < play.field.cols; col++) {
            dot *item = board_at(&play.field, col, row);
            got[row * play.field.cols + col] = (char)('1' + item->colour);
        }
    }
    got[play.field.rows * play.field.cols] = 0;
    int same = strcmp(got, expected) == 0;
    printf("seeded board 111111: %s (%s)\n", same ? "matches Python" : "DIFFERS", got);
    return same;
}

int main(int argc, char **argv) {
    int width = argc > 1 ? atoi(argv[1]) : 240;
    int height = argc > 2 ? atoi(argv[2]) : 320;
    out_dir = argc > 3 ? argv[3] : ".";
    grey_bits = argc > 4 ? atoi(argv[4]) : 0;
    if (grey_bits && !grey_init(grey_bits)) {
        return 1;
    }
    snprintf(state_path, sizeof(state_path), "%s/dots.dat", out_dir);
    remove(state_path);
    pixels = calloc(width * height, sizeof(uint16_t));
    preview = calloc(width * height, sizeof(uint16_t));
    canvas_init(&screen, pixels, width, height, width);
    if (!draw_init(width, height)) {
        return 1;
    }
    game_init(&play, width, height, grey_bits != 0);
    int ok = check_seeded();

    game_start(&play, MODE_CLASSIC, -1, -1);
    run(0.3f);
    shot("01-dealing");
    run(2.0f);
    shot("02-classic");
    drag_best_chain(0);
    run(0.3f);
    shot("03-chain");
    game_pointer_up(&play, 0, 0);
    run(0.12f);
    shot("04-popping");
    run(2.5f);
    shot("05-after");
    run(8.2f);
    shot("06-hint");

    tap(play.screen.menu_button.x + play.screen.menu_button.w * 0.5f, play.screen.menu_button.y + play.screen.menu_button.h * 0.5f);
    run(0.1f);
    shot("07-pause");
    game_key(&play, KEY_DOWN);
    game_key(&play, KEY_DOWN);
    game_key(&play, KEY_DOWN);
    game_key(&play, KEY_ACTION);
    run(0.1f);
    shot("08-settings");
    for (int step = 0; step < SETTING_COUNT - (play.mono ? 1 : 0); step++) {
        game_key(&play, KEY_DOWN);
    }
    game_key(&play, KEY_ACTION);
    run(0.1f);
    shot("08b-about");
    game_key(&play, KEY_MENU);
    game_key(&play, KEY_MENU);
    game_key(&play, KEY_DOWN);
    game_key(&play, KEY_DOWN);
    game_key(&play, KEY_ACTION);
    run(0.1f);
    shot("09-modes");
    game_key(&play, KEY_DOWN);
    game_key(&play, KEY_ACTION);
    run(0.1f);
    shot("10-levels");
    game_key(&play, KEY_ACTION);
    run(2.5f);
    shot("11-puzzle");

    for (int turn = 0; turn < 12 && play.page == PAGE_NONE; turn++) {
        if (!drag_best_chain(1)) {
            break;
        }
        run(1.2f);
    }
    run(2.0f);
    shot("12-puzzle-later");

    game_start(&play, MODE_SEEDED, -1, 1234);
    run(2.0f);
    for (int turn = 0; turn < 40 && play.page == PAGE_NONE; turn++) {
        if (!drag_best_chain(1)) {
            break;
        }
        run(1.0f);
    }
    run(1.5f);
    shot("13-seeded-over");
    game_key(&play, KEY_DOWN);
    game_key(&play, KEY_ACTION);
    run(0.1f);
    game_key(&play, KEY_ACTION);
    run(0.1f);
    shot("14-seed-picker");

    play.settings[SETTING_THEME] = 1;
    play.settings[SETTING_SHAPES] = 1;
    theme_build(&play.colours, 1, play.mono);
    play.rebake = 1;
    game_start(&play, MODE_CLASSIC, -1, -1);
    run(2.5f);
    drag_best_chain(0);
    run(0.3f);
    shot("15-light-shapes");

    char wav[600];
    snprintf(wav, sizeof(wav), "%s/session.wav", out_dir);
    write_wav(wav);
    printf("draw: %d frames, %.3f ms each on this host\n", draw_count, draw_count ? draw_seconds * 1000.0 / draw_count : 0.0);
    draw_shutdown();
    return ok ? 0 : 1;
}
