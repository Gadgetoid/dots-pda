#include <windows.h>
#include <stdlib.h>

#include "../core/draw.h"
#include "../core/game.h"
#include "../core/grey.h"
#include "../core/platform.h"
#include "audio.h"

#define WINDOW_CLASS L"DotsGame"
#define FRAME_MS 33
#define MAX_STEP_MS 50
#define SHFS_HIDETASKBAR 0x0002
#define SHFS_HIDESIPBUTTON 0x0008
#define SHFS_SHOWTASKBAR 0x0001
#define SHFS_SHOWSIPBUTTON 0x0004

typedef BOOL (*FullScreenFunction)(HWND window, DWORD state);
typedef BOOL (*MainMenuFunction)(HWND from);

static game *play;
static canvas screen;
static HBITMAP frame_bitmap;
static HDC frame_dc;
static HWND main_window;
static int active = 1;
static int pen_down;
static WCHAR state_path[MAX_PATH];
static FullScreenFunction full_screen;
static MainMenuFunction main_menu;
static RECT area;
static int grey_bits;
static uint8_t *grey_out;
static int grey_stride;

uint32_t platform_entropy(void) {
    SYSTEMTIME now;
    GetLocalTime(&now);
    return GetTickCount() ^ ((uint32_t)now.wMilliseconds << 16) ^ ((uint32_t)now.wSecond << 8) ^ now.wMinute;
}

static int days_from_civil(int year, int month, int day) {
    year -= month <= 2;
    int era = (year >= 0 ? year : year - 399) / 400;
    int year_of_era = year - era * 400;
    int day_of_year = (153 * (month + (month > 2 ? -3 : 9)) + 2) / 5 + day - 1;
    int day_of_era = year_of_era * 365 + year_of_era / 4 - year_of_era / 100 + day_of_year;
    return era * 146097 + day_of_era - 719468;
}

int platform_today(void) {
    SYSTEMTIME now;
    GetLocalTime(&now);
    if (now.wYear < 2025) {
        return -1;
    }
    return days_from_civil(now.wYear, now.wMonth, now.wDay);
}

int platform_load(uint8_t *buffer, int capacity) {
    HANDLE file = CreateFileW(state_path, GENERIC_READ, FILE_SHARE_READ, 0, OPEN_EXISTING, FILE_ATTRIBUTE_NORMAL, 0);
    if (file == INVALID_HANDLE_VALUE) {
        return 0;
    }
    DWORD read = 0;
    if (!ReadFile(file, buffer, (DWORD)capacity, &read, 0)) {
        read = 0;
    }
    CloseHandle(file);
    return (int)read;
}

void platform_save(const uint8_t *buffer, int length) {
    HANDLE file = CreateFileW(state_path, GENERIC_WRITE, 0, 0, CREATE_ALWAYS, FILE_ATTRIBUTE_NORMAL, 0);
    if (file == INVALID_HANDLE_VALUE) {
        return;
    }
    DWORD written = 0;
    WriteFile(file, buffer, (DWORD)length, &written, 0);
    CloseHandle(file);
}

static void find_state_path(void) {
    int length = (int)GetModuleFileNameW(0, state_path, MAX_PATH);
    while (length > 0 && state_path[length - 1] != L'\\') {
        length--;
    }
    if (length == 0 || length + 9 >= MAX_PATH) {
        lstrcpyW(state_path, L"\\Dots.dat");
        return;
    }
    lstrcpyW(state_path + length, L"Dots.dat");
}

static void load_shell_functions(void) {
    HINSTANCE library = LoadLibraryW(L"aygshell.dll");
    if (library) {
        full_screen = (FullScreenFunction)GetProcAddressW(library, L"SHFullScreen");
    }
    library = LoadLibraryW(L"coshellapi.dll");
    if (library) {
        main_menu = (MainMenuFunction)GetProcAddressW(library, L"CoshMainMenuExec");
    }
}

static void take_screen(HWND window) {
    if (full_screen) {
        full_screen(window, SHFS_HIDETASKBAR | SHFS_HIDESIPBUTTON);
    }
    SetWindowPos(window, HWND_TOPMOST, area.left, area.top, area.right - area.left, area.bottom - area.top, SWP_SHOWWINDOW);
}

static void give_screen(HWND window) {
    if (full_screen) {
        full_screen(window, SHFS_SHOWTASKBAR | SHFS_SHOWSIPBUTTON);
    }
    SetWindowPos(window, HWND_NOTOPMOST, 0, 0, 0, 0, SWP_NOMOVE | SWP_NOSIZE | SWP_NOACTIVATE);
}

static void find_area(void) {
    area.left = 0;
    area.top = 0;
    area.right = GetSystemMetrics(SM_CXSCREEN);
    area.bottom = GetSystemMetrics(SM_CYSCREEN);
    if (full_screen) {
        return;
    }
    RECT work;
    if (SystemParametersInfoW(SPI_GETWORKAREA, 0, &work, 0) && work.right > work.left && work.bottom > work.top) {
        area = work;
    }
}

static int find_grey_bits(void) {
    HDC dc = GetDC(0);
    int bits = GetDeviceCaps(dc, BITSPIXEL) * GetDeviceCaps(dc, PLANES);
    ReleaseDC(0, dc);
    return bits == 1 || bits == 2 || bits == 4 ? bits : 0;
}

static int create_grey_frame(HWND window, int width, int height) {
    int colours = 1 << grey_bits;
    struct {
        BITMAPINFOHEADER header;
        RGBQUAD palette[16];
    } info;
    ZeroMemory(&info, sizeof(info));
    info.header.biSize = sizeof(BITMAPINFOHEADER);
    info.header.biWidth = width;
    info.header.biHeight = -height;
    info.header.biPlanes = 1;
    info.header.biBitCount = (WORD)grey_bits;
    info.header.biCompression = BI_RGB;
    info.header.biClrUsed = colours;
    for (int index = 0; index < colours; index++) {
        BYTE level = (BYTE)grey_level(index);
        info.palette[index].rgbRed = level;
        info.palette[index].rgbGreen = level;
        info.palette[index].rgbBlue = level;
    }
    pixel *pixels = malloc(width * height * sizeof(pixel));
    HDC window_dc = GetDC(window);
    void *bits = 0;
    frame_bitmap = CreateDIBSection(window_dc, (BITMAPINFO *)&info, DIB_RGB_COLORS, &bits, 0, 0);
    frame_dc = CreateCompatibleDC(window_dc);
    ReleaseDC(window, window_dc);
    if (!pixels || !frame_bitmap || !frame_dc || !bits) {
        free(pixels);
        return 0;
    }
    SelectObject(frame_dc, frame_bitmap);
    grey_out = bits;
    grey_stride = ((width * grey_bits + 31) / 32) * 4;
    canvas_init(&screen, pixels, width, height, width);
    return 1;
}

static int create_frame(HWND window, int width, int height) {
    if (grey_bits) {
        if (grey_init(grey_bits) && create_grey_frame(window, width, height)) {
            return 1;
        }
        grey_bits = 0;
    }
    struct {
        BITMAPINFOHEADER header;
        DWORD masks[3];
    } info;
    ZeroMemory(&info, sizeof(info));
    info.header.biSize = sizeof(BITMAPINFOHEADER);
    info.header.biWidth = width;
    info.header.biHeight = -height;
    info.header.biPlanes = 1;
    info.header.biBitCount = 16;
    info.header.biCompression = BI_BITFIELDS;
    info.masks[0] = 0xf800;
    info.masks[1] = 0x07e0;
    info.masks[2] = 0x001f;
    HDC window_dc = GetDC(window);
    void *bits = 0;
    frame_bitmap = CreateDIBSection(window_dc, (BITMAPINFO *)&info, DIB_RGB_COLORS, &bits, 0, 0);
    frame_dc = CreateCompatibleDC(window_dc);
    ReleaseDC(window, window_dc);
    if (!frame_bitmap || !frame_dc || !bits) {
        return 0;
    }
    SelectObject(frame_dc, frame_bitmap);
    int stride = ((width * 2 + 3) & ~3) / 2;
    canvas_init(&screen, (pixel *)bits, width, height, stride);
    return 1;
}

static void present(HWND window) {
    if (grey_bits) {
        grey_pack(&screen, grey_out, grey_stride);
    }
    HDC window_dc = GetDC(window);
    BitBlt(window_dc, 0, 0, screen.width, screen.height, frame_dc, 0, 0, SRCCOPY);
    ReleaseDC(window, window_dc);
}

static void leave(HWND window) {
    give_screen(window);
    if (main_menu) {
        main_menu(window);
    }
    DestroyWindow(window);
}

static float pointer_x(LPARAM lparam) {
    return (float)(short)LOWORD(lparam);
}

static float pointer_y(LPARAM lparam) {
    return (float)(short)HIWORD(lparam);
}

static LRESULT CALLBACK window_procedure(HWND window, UINT message, WPARAM wparam, LPARAM lparam) {
    switch (message) {
    case WM_PAINT: {
        PAINTSTRUCT paint;
        HDC dc = BeginPaint(window, &paint);
        BitBlt(dc, 0, 0, screen.width, screen.height, frame_dc, 0, 0, SRCCOPY);
        EndPaint(window, &paint);
        return 0;
    }
    case WM_ERASEBKGND:
        return 1;
    case WM_LBUTTONDOWN:
        SetCapture(window);
        pen_down = 1;
        game_pointer_down(play, pointer_x(lparam), pointer_y(lparam));
        return 0;
    case WM_MOUSEMOVE:
        if (pen_down) {
            game_pointer_move(play, pointer_x(lparam), pointer_y(lparam));
        }
        return 0;
    case WM_LBUTTONUP:
        if (pen_down) {
            pen_down = 0;
            ReleaseCapture();
            game_pointer_up(play, pointer_x(lparam), pointer_y(lparam));
        }
        return 0;
    case WM_KEYDOWN:
        switch (wparam) {
        case VK_UP:
            game_key(play, KEY_UP);
            break;
        case VK_DOWN:
            game_key(play, KEY_DOWN);
            break;
        case VK_LEFT:
            game_key(play, KEY_LEFT);
            break;
        case VK_RIGHT:
            game_key(play, KEY_RIGHT);
            break;
        case VK_RETURN:
        case VK_SPACE:
            game_key(play, KEY_ACTION);
            break;
        case VK_ESCAPE:
        case VK_BACK:
            game_key(play, KEY_MENU);
            break;
        }
        return 0;
    case WM_ACTIVATE:
        active = LOWORD(wparam) != WA_INACTIVE;
        if (active) {
            take_screen(window);
            play->dirty = 1;
        } else {
            if (pen_down) {
                pen_down = 0;
                ReleaseCapture();
                game_pointer_up(play, -1.0f, -1.0f);
            }
            give_screen(window);
        }
        return 0;
    case WM_DESTROY:
        PostQuitMessage(0);
        return 0;
    }
    return DefWindowProcW(window, message, wparam, lparam);
}

static void run(void) {
    MSG message;
    DWORD last = GetTickCount();
    for (;;) {
        while (PeekMessageW(&message, 0, 0, 0, PM_REMOVE)) {
            if (message.message == WM_QUIT) {
                return;
            }
            TranslateMessage(&message);
            DispatchMessageW(&message);
        }
        if (play->quit) {
            play->quit = 0;
            leave(main_window);
            continue;
        }
        DWORD now = GetTickCount();
        DWORD elapsed = now - last;
        last = now;
        if (elapsed > MAX_STEP_MS) {
            elapsed = MAX_STEP_MS;
        }
        if (!active) {
            MsgWaitForMultipleObjects(0, 0, FALSE, INFINITE, QS_ALLINPUT);
            last = GetTickCount();
            continue;
        }
        game_advance(play, elapsed / 1000.0f);
        int wake = game_wake_ms(play);
        if (play->dirty || wake == 0) {
            if (draw_frame(play, &screen)) {
                present(main_window);
            }
        }
        wake = game_wake_ms(play);
        DWORD spent = GetTickCount() - now;
        DWORD wait;
        if (wake == 0) {
            wait = spent < FRAME_MS ? FRAME_MS - spent : 0;
        } else if (wake < 0) {
            wait = INFINITE;
        } else {
            wait = (DWORD)wake;
        }
        if (wait) {
            MsgWaitForMultipleObjects(0, 0, FALSE, wait, QS_ALLINPUT);
        }
    }
}

int WINAPI WinMain(HINSTANCE instance, HINSTANCE previous, LPWSTR command_line, int show) {
    (void)previous;
    (void)command_line;
    (void)show;
    HWND existing = FindWindowW(WINDOW_CLASS, 0);
    if (existing) {
        SetForegroundWindow((HWND)((DWORD)existing | 1));
        return 0;
    }
    find_state_path();
    load_shell_functions();
    WNDCLASSW window_class;
    ZeroMemory(&window_class, sizeof(window_class));
    window_class.lpfnWndProc = window_procedure;
    window_class.hInstance = instance;
    window_class.hIcon = LoadIconW(instance, MAKEINTRESOURCEW(1));
    window_class.lpszClassName = WINDOW_CLASS;
    RegisterClassW(&window_class);
    find_area();
    grey_bits = find_grey_bits();
    int width = area.right - area.left;
    int height = area.bottom - area.top;
    play = malloc(sizeof(game));
    if (!play) {
        return 1;
    }
    main_window = CreateWindowExW(0, WINDOW_CLASS, L"Dots", WS_VISIBLE, area.left, area.top, width, height, 0, 0, instance, 0);
    if (!main_window || !create_frame(main_window, width, height) || !draw_init(width, height)) {
        MessageBoxW(0, L"Not enough memory to start.", L"Dots", MB_OK | MB_ICONSTOP);
        return 1;
    }
    game_init(play, width, height, grey_bits != 0);
    audio_start();
    take_screen(main_window);
    SetFocus(main_window);
    draw_frame(play, &screen);
    present(main_window);
    run();
    audio_stop();
    draw_shutdown();
    DeleteDC(frame_dc);
    DeleteObject(frame_bitmap);
    free(play);
    return 0;
}
