// Checks the Windows backend against the real screen. It shows small colored windows for a few
// seconds without taking the focus, and reads only their pixels. It never moves the pointer. The
// clipboard check runs in a hidden window station with a clipboard of its own, not yours.
//
// Each part (screen, windows, pointer, leaks, stuck, clipboard, text) can run alone: `live.exe windows`.
// All but `pointer`, whose window goes wherever the pointer is, can run at the same time.
#include <windows.h>
#include <stdbool.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include "../native/blood_screen.h"

static int failures, skips;

#define CHECK(what, condition) do { \
    if (condition) { printf("ok    %s\n", what); } \
    else { printf("FAIL  %s (line %d)\n", what, __LINE__); failures++; } \
} while (0)

static void pump(DWORD ms) {
    ULONGLONG end = GetTickCount64() + ms;
    MSG message;
    do {
        while (PeekMessageW(&message, NULL, 0, 0, PM_REMOVE)) DispatchMessageW(&message);
        Sleep(5);
    } while (GetTickCount64() < end);
}

// Left half is the window's color, right half its opposite, so mirrored or shifted copies show.
static LRESULT CALLBACK window_proc(HWND window, UINT message, WPARAM w, LPARAM l) {
    if (message == WM_PAINT) {
        PAINTSTRUCT paint;
        RECT all;
        HDC dc = BeginPaint(window, &paint);
        GetClientRect(window, &all);
        COLORREF color = (COLORREF)GetWindowLongPtrW(window, GWLP_USERDATA);
        HBRUSH left = CreateSolidBrush(color), right = CreateSolidBrush(color ^ 0xFFFFFF);
        RECT half = all;
        half.right = all.right / 2;
        FillRect(dc, &half, left);
        half.left = half.right;
        half.right = all.right;
        FillRect(dc, &half, right);
        DeleteObject(left);
        DeleteObject(right);
        EndPaint(window, &paint);
        return 0;
    }
    return DefWindowProcW(window, message, w, l);
}

static HWND open_window(const wchar_t *title, DWORD style, int x, int y, int width, int height, COLORREF color) {
    HWND window = CreateWindowExW(WS_EX_TOPMOST | WS_EX_NOACTIVATE, L"BloodScreenTest", title, style, x, y, width, height, NULL, NULL, GetModuleHandleW(NULL), NULL);
    SetWindowLongPtrW(window, GWLP_USERDATA, (LONG_PTR)color);
    ShowWindow(window, SW_SHOWNOACTIVATE);
    SetWindowPos(window, HWND_TOPMOST, 0, 0, 0, 0, SWP_NOMOVE | SWP_NOSIZE | SWP_NOACTIVATE);
    InvalidateRect(window, NULL, TRUE);
    pump(400);
    return window;
}

static bool pixel_is(const uint8_t *pixels, int width, int x, int y, uint32_t rgb) {
    const uint8_t *p = pixels + ((size_t)y * (size_t)width + (size_t)x) * 4;
    bool same = p[0] == (rgb >> 16 & 255) && p[1] == (rgb >> 8 & 255) && p[2] == (rgb & 255) && p[3] == 255;
    if (!same) printf("      wanted %06x, saw %02x%02x%02x %u at %d,%d\n", rgb, p[0], p[1], p[2], p[3], x, y);
    return same;
}

static uint64_t id_of(HWND window) { return (uint64_t)(uintptr_t)window; }

static uint8_t *capture_window(HWND window, BloodScreenRect *area, int32_t *status) {
    *status = blood_screen_window_capture(id_of(window), 0, area, NULL, 0);
    if (*status != BLOOD_SCREEN_SIZE_CHANGED) return NULL;
    size_t len = (size_t)area->width * (size_t)area->height * 4;
    uint8_t *pixels = calloc(len, 1);
    *status = blood_screen_window_capture(id_of(window), 0, area, pixels, len);
    return pixels;
}

static void check_monitors(void) {
    BloodScreenMonitor monitors[16];
    uint64_t count = 0;
    static uint8_t pixels[200 * 100 * 4];
    CHECK("monitors listed", blood_screen_monitors(monitors, 16, &count) == BLOOD_SCREEN_OK && count > 0);
    CHECK("main monitor first", monitors[0].area.x == 0 && monitors[0].area.y == 0);
    CHECK("small list still counts all", blood_screen_monitors(monitors + 15, 0, &count) == BLOOD_SCREEN_OK && count > 0);
    for (uint64_t i = 0; i < count && i < 16; i++) {
        BloodScreenRect a = monitors[i].area;
        printf("      monitor %llu: %d,%d %dx%d at %u%%\n", (unsigned long long)i, a.x, a.y, a.width, a.height, monitors[i].scale_percent);
        // Red on the left, its opposite on the right.
        HWND window = open_window(L"monitor", WS_POPUP, a.x + 40, a.y + 40, 200, 100, RGB(200, 30, 10));
        CHECK("captured on this monitor", blood_screen_capture(a.x + 40, a.y + 40, 200, 100, 0, pixels, sizeof pixels) == BLOOD_SCREEN_OK);
        CHECK("exact colors, right way round", pixel_is(pixels, 200, 0, 0, 0xC81E0A) && pixel_is(pixels, 200, 99, 99, 0xC81E0A)
            && pixel_is(pixels, 200, 100, 0, 0x37E1F5) && pixel_is(pixels, 200, 199, 99, 0x37E1F5));
        DestroyWindow(window);
    }
}

static void check_limits(void) {
    uint8_t few[16];
    int x = GetSystemMetrics(SM_XVIRTUALSCREEN), y = GetSystemMetrics(SM_YVIRTUALSCREEN);
    int w = GetSystemMetrics(SM_CXVIRTUALSCREEN), h = GetSystemMetrics(SM_CYVIRTUALSCREEN);
    CHECK("last corner captured", blood_screen_capture(x + w - 2, y + h - 2, 2, 2, 0, few, 16) == BLOOD_SCREEN_OK);
    CHECK("past each edge refused", blood_screen_capture(x + w - 1, y, 2, 2, 0, few, 16) == BLOOD_SCREEN_OFF_SCREEN
        && blood_screen_capture(x - 1, y, 2, 2, 0, few, 16) == BLOOD_SCREEN_OFF_SCREEN
        && blood_screen_capture(x, y - 1, 2, 2, 0, few, 16) == BLOOD_SCREEN_OFF_SCREEN
        && blood_screen_capture(x, y + h - 1, 2, 2, 0, few, 16) == BLOOD_SCREEN_OFF_SCREEN);
    CHECK("huge position refused", blood_screen_capture(INT32_MAX, INT32_MAX, 2, 2, 0, few, 16) == BLOOD_SCREEN_OFF_SCREEN);
    CHECK("empty and wrong sizes refused", blood_screen_capture(0, 0, 0, 2, 0, few, 0) == BLOOD_SCREEN_INVALID
        && blood_screen_capture(0, 0, -2, -2, 0, few, 16) == BLOOD_SCREEN_INVALID && blood_screen_capture(0, 0, 2, 2, 0, few, 15) == BLOOD_SCREEN_INVALID);
}

static void check_screen(void) { check_monitors(); check_limits(); }

static bool listed(HWND window) {
    uint64_t ids[1024], count = 0;
    blood_screen_window_list(ids, 1024, &count);
    for (uint64_t i = 0; i < count && i < 1024; i++) if (ids[i] == id_of(window)) return true;
    return false;
}

static void check_windows(void) {
    BloodScreenRect area;
    BloodScreenWindow info;
    int32_t status;
    uint8_t text[64];
    uint64_t len = 0;
    HWND below = open_window(L"Bl\u00f8od below", WS_OVERLAPPEDWINDOW, 320, 220, 420, 320, RGB(10, 120, 240));
    CHECK("window listed", listed(below));
    CHECK("title in UTF-8", blood_screen_window_title(id_of(below), text, sizeof text, &len) == BLOOD_SCREEN_OK && len == 12 && memcmp(text, "Bl\xc3\xb8od below", 12) == 0);
    CHECK("program named", blood_screen_window_program(id_of(below), text, sizeof text, &len) == BLOOD_SCREEN_OK && len > 4);
    HWND above = open_window(L"above", WS_POPUP, 300, 200, 480, 380, RGB(250, 250, 0));
    uint64_t at = 0;
    CHECK("the window on top is the one at a point", blood_screen_window_at(500, 380, &at) == BLOOD_SCREEN_OK && at == id_of(above));
    HWND dialog = CreateWindowExW(WS_EX_NOACTIVATE, L"BloodScreenTest", L"dialog", WS_POPUP, 0, 0, 10, 10, below, NULL, GetModuleHandleW(NULL), NULL);
    blood_screen_window_info(id_of(dialog), &info);
    CHECK("a dialog names its main window", info.owner == id_of(below));
    DestroyWindow(dialog);
    uint8_t *pixels = capture_window(below, &area, &status);
    CHECK("covered window captured", status == BLOOD_SCREEN_OK && pixels != NULL);
    blood_screen_window_info(id_of(below), &info);
    CHECK("area matches its visible edges", memcmp(&info.area, &area, sizeof area) == 0 && info.flags == 0 && info.owner == id_of(below));
    if (pixels != NULL) {
        CHECK("its own colors, not the cover's", pixel_is(pixels, area.width, area.width / 4, area.height / 2, 0x0A78F0)
            && pixel_is(pixels, area.width, area.width * 3 / 4, area.height / 2, 0xF5870F));
        // The client area starts where the window says, so clicks computed from a picture land right.
        POINT client = {0, 0};
        ClientToScreen(below, &client);
        CHECK("no invisible border left in", pixel_is(pixels, area.width, client.x - area.x, client.y - area.y, 0x0A78F0));
    }
    free(pixels);
    CHECK("size asked for must match", blood_screen_window_capture(id_of(below), 0, &area, text, 4) == BLOOD_SCREEN_SIZE_CHANGED && area.width > 0);
    DestroyWindow(above);

    if (SetWindowDisplayAffinity(below, WDA_MONITOR)) {
        capture_window(below, &area, &status);
        CHECK("protected window reported", status == BLOOD_SCREEN_PROTECTED);
        blood_screen_window_info(id_of(below), &info);
        CHECK("protected flag set", info.flags == BLOOD_SCREEN_WINDOW_PROTECTED);
        SetWindowDisplayAffinity(below, WDA_NONE);
    } else { printf("skip  protected windows\n"); skips++; }

    ShowWindow(below, SW_SHOWMINNOACTIVE);
    pump(400);
    capture_window(below, &area, &status);
    CHECK("minimized window reported", status == BLOOD_SCREEN_MINIMIZED);
    blood_screen_window_info(id_of(below), &info);
    CHECK("minimized flag set", info.flags == BLOOD_SCREEN_WINDOW_MINIMIZED);
    DestroyWindow(below);
    capture_window(below, &area, &status);
    CHECK("closed window reported", status == BLOOD_SCREEN_NO_WINDOW && blood_screen_window_info(id_of(below), &info) == BLOOD_SCREEN_NO_WINDOW);
}

static DWORD WINAPI stuck_program(void *param) {
    HWND *made = param;
    *made = open_window(L"stuck", WS_POPUP, 900, 60, 200, 100, RGB(1, 2, 3));
    Sleep(3500); // no messages answered
    DestroyWindow(*made);
    return 0;
}

static void check_stuck(void) {
    HWND window = NULL;
    BloodScreenRect area;
    int32_t status;
    HANDLE thread = CreateThread(NULL, 0, stuck_program, &window, 0, NULL);
    Sleep(700);
    ULONGLONG start = GetTickCount64();
    free(capture_window(window, &area, &status));
    CHECK("a stuck program is reported, not waited for", status == BLOOD_SCREEN_NOT_RESPONDING && GetTickCount64() - start < 3500);
    WaitForSingleObject(thread, 10000);
    CloseHandle(thread);
}

// The pointer is only read. The window goes under it, so nothing else changes between the pictures.
static void check_pointer(void) {
    BloodScreenRect at;
    static uint8_t with[128 * 128 * 4], without[128 * 128 * 4];
    CURSORINFO cursor = {.cbSize = sizeof cursor};
    CHECK("pointer found", blood_screen_pointer(&at) == BLOOD_SCREEN_OK);
    int left = GetSystemMetrics(SM_XVIRTUALSCREEN), top = GetSystemMetrics(SM_YVIRTUALSCREEN);
    int right = left + GetSystemMetrics(SM_CXVIRTUALSCREEN) - 128, bottom = top + GetSystemMetrics(SM_CYVIRTUALSCREEN) - 128;
    int x = min(max(at.x - 64, left), right), y = min(max(at.y - 64, top), bottom);
    HWND window = open_window(L"pointer", WS_POPUP, x, y, 128, 128, RGB(0, 200, 0));
    int32_t a = blood_screen_capture(x, y, 128, 128, 0, without, sizeof without), b = blood_screen_capture(x, y, 128, 128, 1, with, sizeof with);
    DestroyWindow(window);
    if (a != BLOOD_SCREEN_OK || b != BLOOD_SCREEN_OK || !GetCursorInfo(&cursor) || !(cursor.flags & CURSOR_SHOWING)) {
        printf("skip  pointer drawing (captures %d and %d, cursor flags %lu)\n", a, b, cursor.flags);
        skips++;
        return;
    }
    CHECK("pointer drawn only when asked", memcmp(with, without, sizeof with) != 0);
}

static void check_leaks(void) {
    static uint8_t pixels[64 * 64 * 4];
    BloodScreenRect area;
    int32_t status;
    HWND window = open_window(L"leaks", WS_POPUP, 700, 60, 100, 100, RGB(9, 9, 9));
    free(capture_window(window, &area, &status));
    blood_screen_capture(0, 0, 64, 64, 1, pixels, sizeof pixels);
    DWORD before = GetGuiResources(GetCurrentProcess(), GR_GDIOBJECTS);
    for (int i = 0; i < 100; i++) {
        blood_screen_capture(0, 0, 64, 64, 1, pixels, sizeof pixels);
        free(capture_window(window, &area, &status));
    }
    CHECK("200 captures leave nothing behind", GetGuiResources(GetCurrentProcess(), GR_GDIOBJECTS) <= before + 2);
    DestroyWindow(window);
}

// Runs in its own process, because a process can't change window station once it has windows.
static int clipboard_check(void) {
    HWINSTA station = CreateWindowStationW(NULL, 0, WINSTA_ALL_ACCESS, NULL);
    if (station == NULL || !SetProcessWindowStation(station)) return 2;
    HDESK desk = CreateDesktopW(L"blood_screen_test", NULL, NULL, 0, GENERIC_ALL, NULL);
    if (desk == NULL || !SetThreadDesktop(desk)) return 2;
    const uint8_t pixels[] = {1, 2, 3, 255, 4, 5, 6, 255, 7, 8, 9, 255, 10, 11, 12, 255};
    const uint8_t want[] = {9, 8, 7, 0, 12, 11, 10, 0, 3, 2, 1, 0, 6, 5, 4, 0};
    if (blood_screen_clipboard_write(2, 2, pixels, 15) != BLOOD_SCREEN_INVALID) return 1;
    if (blood_screen_clipboard_write(2, 2, pixels, 16) != BLOOD_SCREEN_OK || !OpenClipboard(NULL)) return 1;
    HANDLE data = GetClipboardData(CF_DIB);
    const uint8_t *dib = data != NULL ? GlobalLock(data) : NULL;
    int result = dib != NULL && memcmp(dib + sizeof(BITMAPINFOHEADER), want, sizeof want) == 0 ? 0 : 1;
    CloseClipboard();
    // This desktop isn't the one showing, just as when the computer is locked.
    uint8_t few[4];
    if (blood_screen_capture(0, 0, 1, 1, 0, few, 4) != BLOOD_SCREEN_BLOCKED) result = 3;
    return result;
}

static void check_clipboard(void) {
    wchar_t command[1100];
    STARTUPINFOW start = {.cb = sizeof start};
    PROCESS_INFORMATION child;
    DWORD code = 99;
    wchar_t path[1024];
    GetModuleFileNameW(NULL, path, 1024);
    swprintf(command, 1100, L"\"%ls\" clipboard-child", path);
    if (CreateProcessW(NULL, command, NULL, NULL, FALSE, 0, NULL, NULL, &start, &child)) {
        WaitForSingleObject(child.hProcess, 10000);
        GetExitCodeProcess(child.hProcess, &code);
        CloseHandle(child.hThread);
        CloseHandle(child.hProcess);
    }
    if (code == 2) { printf("skip  clipboard (no private window station here)\n"); skips++; return; }
    CHECK("picture on a private clipboard", code == 0 || code == 3);
    CHECK("another desktop showing is reported", code == 0);
}

// Draws text in memory, so nothing shows on the screen.
static uint8_t *drawn_text(int width, int height, COLORREF ink, COLORREF paper) {
    const char *lines[] = {"Save changes to document?", "Total 1,284.50 due December"};
    BITMAPINFO info = {.bmiHeader = {sizeof(BITMAPINFOHEADER), width, -height, 1, 32, BI_RGB, 0, 0, 0, 0, 0}};
    void *bits = NULL;
    HDC dc = CreateCompatibleDC(NULL);
    HBITMAP bitmap = CreateDIBSection(dc, &info, DIB_RGB_COLORS, &bits, NULL, 0);
    HGDIOBJ old = SelectObject(dc, bitmap);
    HBRUSH brush = CreateSolidBrush(paper);
    HFONT font = CreateFontW(-15, 0, 0, 0, FW_NORMAL, 0, 0, 0, DEFAULT_CHARSET, 0, 0, CLEARTYPE_QUALITY, 0, L"Segoe UI");
    FillRect(dc, &(RECT){0, 0, width, height}, brush);
    HGDIOBJ old_font = SelectObject(dc, font);
    SetTextColor(dc, ink);
    SetBkMode(dc, TRANSPARENT);
    for (int i = 0; i < 2; i++) TextOutA(dc, 100, 50 + i * 60, lines[i], (int)strlen(lines[i]));
    GdiFlush();
    size_t len = (size_t)width * (size_t)height * 4;
    uint8_t *pixels = malloc(len);
    for (size_t i = 0; i < len; i += 4) {
        const uint8_t *from = (uint8_t *)bits + i;
        pixels[i] = from[2]; pixels[i + 1] = from[1]; pixels[i + 2] = from[0]; pixels[i + 3] = 255;
    }
    SelectObject(dc, old_font);
    SelectObject(dc, old);
    DeleteObject(font);
    DeleteObject(brush);
    DeleteObject(bitmap);
    DeleteDC(dc);
    return pixels;
}

static void check_text(void) {
    static uint8_t out[65536];
    uint8_t tags[1024];
    uint64_t len = 0, needed = 0;
    const size_t size = 600 * 200 * 4;
    CHECK("languages listed", blood_screen_read_languages(tags, sizeof tags, &len) == BLOOD_SCREEN_OK);
    if (len == 0) { printf("skip  reading text (no language installed)\n"); skips++; return; }
    printf("      languages: %.*s\n", (int)len, tags);
    const COLORREF looks[][2] = {{RGB(0, 0, 0), RGB(255, 255, 255)}, {RGB(230, 230, 230), RGB(32, 32, 32)}};
    for (int i = 0; i < 2; i++) {
        uint8_t *pixels = drawn_text(600, 200, looks[i][0], looks[i][1]);
        char all[1024] = "";
        bool placed = false;
        CHECK("text read", blood_screen_read_text(600, 200, pixels, size, 3, NULL, 0, out, sizeof out, &len) == BLOOD_SCREEN_OK);
        for (uint64_t at = 0; at < len;) {
            const int32_t *head = (const int32_t *)(out + at);
            strncat(all, (const char *)out + at + 28, (size_t)head[5]);
            strcat(all, " ");
            // The second line's first word: where it was drawn, give or take the font's margins.
            if (head[5] == 5 && memcmp(out + at + 28, "Total", 5) == 0) {
                placed = head[1] >= 97 && head[1] <= 104 && head[2] >= 107 && head[2] <= 118 && head[3] > 20 && head[3] < 45 && head[4] > 6 && head[4] < 20;
            }
            at += 28 + ((uint64_t)head[5] + 3) / 4 * 4;
        }
        bool right = strcmp(all, "Save changes to document? Total 1,284.50 due December ") == 0;
        if (!right) printf("      read: %s\n", all);
        CHECK(i == 0 ? "dark on light is right" : "light on dark is right", right);
        CHECK("words are where they were drawn", placed);
        CHECK("a small buffer is refused, with the size", blood_screen_read_text(600, 200, pixels, size, 3, NULL, 0, out, 10, &needed) == BLOOD_SCREEN_SIZE_CHANGED && needed == len);
        CHECK("an unknown language is reported", blood_screen_read_text(600, 200, pixels, size, 1, (const uint8_t *)"tlh", 3, out, sizeof out, &needed) == BLOOD_SCREEN_NO_LANGUAGE
            && blood_screen_read_text(600, 200, pixels, size, 1, (const uint8_t *)"not a tag", 9, out, sizeof out, &needed) == BLOOD_SCREEN_NO_LANGUAGE);
        CHECK("wrong sizes refused", blood_screen_read_text(600, 200, pixels, size - 1, 1, NULL, 0, out, sizeof out, &needed) == BLOOD_SCREEN_INVALID
            && blood_screen_read_text(600, 200, pixels, size, 5, NULL, 0, out, sizeof out, &needed) == BLOOD_SCREEN_INVALID);
        free(pixels);
    }
    uint8_t blank[40 * 40 * 4] = {0}, dot[4] = {0};
    CHECK("no text in a blank picture", blood_screen_read_text(40, 40, blank, sizeof blank, 3, NULL, 0, out, sizeof out, &len) == BLOOD_SCREEN_OK && len == 0);
    int32_t tiny = blood_screen_read_text(1, 1, dot, sizeof dot, 1, NULL, 0, out, sizeof out, &len);
    printf("      one pixel: status %d\n", tiny);
    CHECK("one pixel is handled", tiny == BLOOD_SCREEN_OK && len == 0);
}

int main(int argc, char **argv) {
    const char *only = argc > 1 ? argv[1] : "";
    const struct { const char *name; void (*run)(void); } parts[] = {
        {"screen", check_screen}, {"windows", check_windows}, {"pointer", check_pointer},
        {"leaks", check_leaks}, {"stuck", check_stuck}, {"clipboard", check_clipboard}, {"text", check_text},
    };
    if (strcmp(only, "clipboard-child") == 0) return clipboard_check();
    setvbuf(stdout, NULL, _IONBF, 0);
    SetThreadDpiAwarenessContext(DPI_AWARENESS_CONTEXT_PER_MONITOR_AWARE_V2);
    WNDCLASSW kind = {.lpfnWndProc = window_proc, .hInstance = GetModuleHandleW(NULL), .lpszClassName = L"BloodScreenTest"};
    RegisterClassW(&kind);
    int ran = 0;
    for (size_t i = 0; i < sizeof parts / sizeof parts[0]; i++) {
        if (*only == 0 || strcmp(only, parts[i].name) == 0) { parts[i].run(); ran++; }
    }
    if (ran == 0) { printf("no part is called %s\n", only); return 2; }
    printf("%s: %d failed, %d skipped\n", *only != 0 ? only : "all", failures, skips);
    return failures > 0;
}
