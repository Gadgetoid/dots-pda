#include <PalmOS.h>
#include <grimpalm/screen.h>
#include <stdlib.h>
#include <string.h>

#include "../core/draw.h"
#include "../core/game.h"
#include "../core/platform.h"
#include "audio.h"

#define CREATOR PALM_CODE('D', 't', 's', 'P')
#define STATE_PREFERENCE 0
#define STATE_PREFERENCE_VERSION 1
#define FORM_ID 1000
#define FRAME_MS 33
#define MAX_STEP_MS 50
#define PALM_EPOCH_TO_UNIX 2082844800u
#define SECONDS_PER_DAY 86400u
#define FIRST_DAY_OF_2025 20089
#define MAXIMUM_WIDTH 320
#define MAXIMUM_HEIGHT 480

static game *play;
static canvas frame;
static grimpalm_screen display;
static BitmapType *offscreen;
static pixel *offscreen_pixels;
static int offscreen_stride;
static int frame_width;
static int frame_height;
static int active = 1;
static int pen_down;
static UInt16 ticks_per_second = 100;

uint32_t platform_entropy(void) {
    return TimGetTicks() ^ (TimGetSeconds() << 7) ^ (uint32_t)SysRandom(0);
}

int platform_today(void) {
    UInt32 seconds = TimGetSeconds();
    if (seconds < PALM_EPOCH_TO_UNIX) {
        return -1;
    }
    int day = (int)((seconds - PALM_EPOCH_TO_UNIX) / SECONDS_PER_DAY);
    return day < FIRST_DAY_OF_2025 ? -1 : day;
}

int platform_load(uint8_t *buffer, int capacity) {
    UInt16 size = (UInt16)capacity;
    Int16 version = PrefGetAppPreferences(CREATOR, STATE_PREFERENCE, buffer, &size, true);
    if (version == noPreferenceFound || size > capacity) {
        return 0;
    }
    return size;
}

void platform_save(const uint8_t *buffer, int length) {
    PrefSetAppPreferences(CREATOR, STATE_PREFERENCE, STATE_PREFERENCE_VERSION, buffer, (UInt16)length, true);
}

static UInt32 milliseconds_to_ticks(int milliseconds) {
    UInt32 ticks = ((UInt32)milliseconds * ticks_per_second + 999) / 1000;
    return ticks ? ticks : 1;
}

static int make_offscreen(void) {
    UInt16 error = 0;
    offscreen = BmpCreate(MAXIMUM_WIDTH, MAXIMUM_HEIGHT, 16, 0, &error);
    if (!offscreen) {
        return 0;
    }
    UInt16 row_bytes = 0;
    BmpGetDimensions(offscreen, 0, 0, &row_bytes);
    offscreen_pixels = BmpGetBits(offscreen);
    offscreen_stride = row_bytes / 2;
    return offscreen_pixels != 0;
}

static void point_frame(void) {
    frame_width = display.width < MAXIMUM_WIDTH ? display.width : MAXIMUM_WIDTH;
    frame_height = display.height < MAXIMUM_HEIGHT ? display.height : MAXIMUM_HEIGHT;
    if (offscreen_pixels) {
        canvas_init(&frame, offscreen_pixels, frame_width, frame_height, offscreen_stride);
    } else {
        canvas_init(&frame, display.pixels, frame_width, frame_height, display.stride);
    }
}

static void present(void) {
    if (!offscreen_pixels) {
        return;
    }
    for (int y = 0; y < frame_height; y++) {
        const pixel *source = offscreen_pixels + y * offscreen_stride;
        UInt16 *target = display.pixels + y * display.stride;
        if (display.big_endian) {
            for (int x = 0; x < frame_width; x++) {
                target[x] = (UInt16)((source[x] >> 8) | (source[x] << 8));
            }
        } else {
            memcpy(target, source, (size_t)frame_width * sizeof(pixel));
        }
    }
}

#ifdef DOTS_PALM_PROBE
static void append_number(char *text, int capacity, const char *label, int value) {
    append_text(text, capacity, label);
    append_int(text, capacity, value);
}

static void report_size(const char *reason) {
    static int reported_width = -1;
    static int reported_height = -1;
    if (display.width == reported_width && display.height == reported_height) {
        return;
    }
    reported_width = display.width;
    reported_height = display.height;
    char text[96] = "";
    append_number(text, sizeof(text), "extent ", display.extent_x);
    append_number(text, sizeof(text), "x", display.extent_y);
    append_number(text, sizeof(text), " display ", display.width);
    append_number(text, sizeof(text), "x", display.height);
    append_number(text, sizeof(text), " frame ", frame_width);
    append_number(text, sizeof(text), "x", frame_height);
    append_number(text, sizeof(text), " api ", display.input_area_api);
    FrmCustomAlert(grimpalmMessageAlert, reason, ": ", text);
}
#else
static void report_size(const char *reason) {
    (void)reason;
}
#endif

static int resize(void) {
    point_frame();
    report_size("Resize");
    draw_shutdown();
    if (!draw_init(frame_width, frame_height)) {
        return 0;
    }
    game_resize(play, frame_width, frame_height);
    return 1;
}

static float pointer(Coord coordinate) {
    return (float)(coordinate * display.scale);
}

static int handle_pen(const EventType *event) {
    if (event->eType == penDownEvent) {
        if (event->screenY * display.scale >= frame_height || event->screenX * display.scale >= frame_width) {
            return 0;
        }
        pen_down = 1;
        game_pointer_down(play, pointer(event->screenX), pointer(event->screenY));
        return 1;
    }
    if (!pen_down) {
        return 0;
    }
    if (event->eType == penMoveEvent) {
        game_pointer_move(play, pointer(event->screenX), pointer(event->screenY));
        return 1;
    }
    pen_down = 0;
    game_pointer_up(play, pointer(event->screenX), pointer(event->screenY));
    return 1;
}

static int navigator_pressed(UInt16 code, UInt16 change, UInt16 bit) {
    return (code & change) && (code & bit);
}

static int handle_key(const EventType *event) {
    WChar character = event->data.keyDown.chr;
    UInt16 code = event->data.keyDown.keyCode;
    switch (character) {
    case vchrPageUp:
    case vchrRockerUp:
        game_key(play, KEY_UP);
        return 1;
    case vchrPageDown:
    case vchrRockerDown:
        game_key(play, KEY_DOWN);
        return 1;
    case vchrRockerLeft:
        game_key(play, KEY_LEFT);
        return 1;
    case vchrRockerRight:
        game_key(play, KEY_RIGHT);
        return 1;
    case vchrRockerCenter:
        game_key(play, KEY_ACTION);
        return 1;
    case vchrMenu:
    case vchrHard1:
        game_key(play, KEY_MENU);
        return 1;
    case vchrNavChange:
        if (navigator_pressed(code, navChangeLeft, navBitLeft)) {
            game_key(play, KEY_LEFT);
        }
        if (navigator_pressed(code, navChangeRight, navBitRight)) {
            game_key(play, KEY_RIGHT);
        }
        if (navigator_pressed(code, navChangeSelect, navBitSelect)) {
            game_key(play, KEY_ACTION);
        }
        return 1;
    case '\n':
    case ' ':
        game_key(play, KEY_ACTION);
        return 1;
    case '\b':
        game_key(play, KEY_MENU);
        return 1;
    }
    return 0;
}

static void release_pen(void) {
    if (pen_down) {
        pen_down = 0;
        game_pointer_up(play, -1.0f, -1.0f);
    }
}

static void run(void) {
    EventType event;
    UInt32 last = TimGetTicks();
    Int32 timeout = 0;
    for (;;) {
        EvtGetEvent(&event, timeout);
        if (event.eType == appStopEvent) {
            return;
        }
        int was_active = active;
        if (grimpalm_screen_handle_event(&display, &event, &active)) {
            if (!active) {
                release_pen();
            } else if (!was_active) {
                play->dirty = 1;
            }
        }
        int handled = 0;
        if (event.eType == keyDownEvent) {
            handled = handle_key(&event);
        } else if (event.eType == penDownEvent || event.eType == penMoveEvent || event.eType == penUpEvent) {
            handled = handle_pen(&event);
        }
        if (!handled) {
            SysHandleEvent(&event);
        }
        if (play->quit) {
            return;
        }
        if (!active) {
            timeout = evtWaitForever;
            last = TimGetTicks();
            continue;
        }
        UInt32 now = TimGetTicks();
        UInt32 elapsed_ms = (now - last) * 1000 / ticks_per_second;
        if (EvtEventAvail() && elapsed_ms < FRAME_MS) {
            timeout = 0;
            continue;
        }
        last = now;
        if (elapsed_ms > MAX_STEP_MS) {
            elapsed_ms = MAX_STEP_MS;
        }
        if (grimpalm_screen_changed(&display) && !resize()) {
            return;
        }
        game_advance(play, elapsed_ms / 1000.0f);
        int wake = game_wake_ms(play);
        if (play->dirty || wake == 0) {
            if (draw_frame(play, &frame)) {
                present();
            }
        }
        wake = game_wake_ms(play);
        UInt32 spent_ms = (TimGetTicks() - now) * 1000 / ticks_per_second;
        if (wake == 0) {
            timeout = (Int32)milliseconds_to_ticks(spent_ms < FRAME_MS ? (int)(FRAME_MS - spent_ms) : 1);
        } else if (wake < 0) {
            timeout = evtWaitForever;
        } else {
            timeout = (Int32)milliseconds_to_ticks(wake);
        }
    }
}

UInt32 PilotMain(UInt16 command, MemPtr commandParameters, UInt16 launchFlags) {
    (void)commandParameters;
    (void)launchFlags;
    if (command != sysAppLaunchCmdNormalLaunch) {
        return 0;
    }
    ticks_per_second = SysTicksPerSecond();
    if (!grimpalm_screen_open(&display, FORM_ID, 1)) {
        grimpalm_screen_close(&display);
        return 0;
    }
    make_offscreen();
    point_frame();
    play = malloc(sizeof(game));
    if (!play || !draw_init(frame_width, frame_height)) {
        free(play);
        draw_shutdown();
        if (offscreen) {
            BmpDelete(offscreen);
        }
        grimpalm_screen_close(&display);
        FrmAlert(1001);
        return 0;
    }
    game_init(play, frame_width, frame_height, 0);
    report_size("Start");
    audio_start();
    if (draw_frame(play, &frame)) {
        present();
    }
    run();
    audio_stop();
    draw_shutdown();
    free(play);
    if (offscreen) {
        BmpDelete(offscreen);
    }
    grimpalm_screen_close(&display);
    return 0;
}
