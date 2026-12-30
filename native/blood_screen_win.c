// Windows backend: BitBlt for the screen, PrintWindow for a window that may be covered.
#ifndef _WIN32_WINNT
#define _WIN32_WINNT 0x0A00
#endif
#include <windows.h>
#include <dwmapi.h>
#include <shellscalingapi.h>
#include <stdbool.h>
#include <string.h>

#include "blood_screen.h"

#ifndef PW_RENDERFULLCONTENT
#define PW_RENDERFULLCONTENT 2
#endif

// Without this, Windows gives scaled coordinates to programs that didn't ask for real ones.
static DPI_AWARENESS_CONTEXT enter_pixels(void) {
    return SetThreadDpiAwarenessContext(DPI_AWARENESS_CONTEXT_PER_MONITOR_AWARE_V2);
}

static void leave_pixels(DPI_AWARENESS_CONTEXT previous) {
    if (previous != NULL) SetThreadDpiAwarenessContext(previous);
}

static BloodScreenRect from_rect(RECT r) {
    return (BloodScreenRect){r.left, r.top, r.right - r.left, r.bottom - r.top};
}

// While the computer is locked or asks for permission, another desktop is showing. Copying then can
// succeed with old or black pixels, so ask first.
static bool desktop_is_showing(void) {
    HDESK desk = OpenInputDesktop(0, FALSE, DESKTOP_READOBJECTS);
    if (desk == NULL) return false;
    wchar_t showing[128] = L"", ours[128] = L"";
    bool ok = GetUserObjectInformationW(desk, UOI_NAME, showing, sizeof showing, NULL)
        && GetUserObjectInformationW(GetThreadDesktop(GetCurrentThreadId()), UOI_NAME, ours, sizeof ours, NULL)
        && wcscmp(showing, ours) == 0;
    CloseDesktop(desk);
    return ok;
}

// ---- Monitors ---------------------------------------------------------------------------------

typedef struct MonitorList { BloodScreenMonitor *out; size_t cap; uint64_t count; } MonitorList;

static BOOL CALLBACK add_monitor(HMONITOR monitor, HDC dc, LPRECT area, LPARAM param) {
    (void)dc; (void)area;
    MonitorList *list = (MonitorList *)param;
    MONITORINFO info = {.cbSize = sizeof info};
    UINT dpi_x = 96, dpi_y = 96;
    if (!GetMonitorInfoW(monitor, &info)) return TRUE; // unplugged just now
    if (FAILED(GetDpiForMonitor(monitor, MDT_EFFECTIVE_DPI, &dpi_x, &dpi_y))) dpi_x = 96;
    BloodScreenMonitor found = {from_rect(info.rcMonitor), from_rect(info.rcWork), dpi_x * 100 / 96};
    size_t at = (size_t)list->count++;
    if (at < list->cap) list->out[at] = found;
    if ((info.dwFlags & MONITORINFOF_PRIMARY) && at > 0 && at < list->cap) {
        list->out[at] = list->out[0];
        list->out[0] = found;
    }
    return TRUE;
}

int32_t blood_screen_monitors(BloodScreenMonitor *out, size_t cap, uint64_t *count) {
    MonitorList list = {out, cap, 0};
    DPI_AWARENESS_CONTEXT previous = enter_pixels();
    EnumDisplayMonitors(NULL, NULL, add_monitor, (LPARAM)&list);
    leave_pixels(previous);
    *count = list.count;
    return list.count > 0 ? BLOOD_SCREEN_OK : BLOOD_SCREEN_BLOCKED;
}

int32_t blood_screen_pointer(BloodScreenRect *out) {
    POINT at;
    memset(out, 0, sizeof *out);
    DPI_AWARENESS_CONTEXT previous = enter_pixels();
    BOOL ok = GetCursorPos(&at);
    leave_pixels(previous);
    if (!ok) return BLOOD_SCREEN_BLOCKED;
    out->x = at.x;
    out->y = at.y;
    return BLOOD_SCREEN_OK;
}

// ---- Pictures ---------------------------------------------------------------------------------

// A picture in memory that Windows can draw on.
typedef struct Canvas { HDC dc; HBITMAP bitmap; HGDIOBJ old; uint8_t *bits; int width, height; } Canvas;

static bool canvas_open(Canvas *canvas, HDC like, int width, int height) {
    BITMAPINFO info;
    memset(&info, 0, sizeof info);
    memset(canvas, 0, sizeof *canvas);
    info.bmiHeader.biSize = sizeof info.bmiHeader;
    info.bmiHeader.biWidth = width;
    info.bmiHeader.biHeight = -height; // top row first
    info.bmiHeader.biPlanes = 1;
    info.bmiHeader.biBitCount = 32;
    canvas->width = width;
    canvas->height = height;
    canvas->dc = CreateCompatibleDC(like);
    if (canvas->dc == NULL) return false;
    void *bits = NULL;
    canvas->bitmap = CreateDIBSection(canvas->dc, &info, DIB_RGB_COLORS, &bits, NULL, 0);
    if (canvas->bitmap == NULL) {
        DeleteDC(canvas->dc);
        return false;
    }
    canvas->bits = bits;
    canvas->old = SelectObject(canvas->dc, canvas->bitmap);
    return true;
}

static void canvas_close(Canvas *canvas) {
    SelectObject(canvas->dc, canvas->old);
    DeleteObject(canvas->bitmap);
    DeleteDC(canvas->dc);
}

// Copies part of the canvas, turning Windows' blue-green-red into red-green-blue.
static void canvas_read(const Canvas *canvas, int left, int top, int width, int height, uint8_t *out) {
    GdiFlush();
    for (int y = 0; y < height; y++) {
        const uint8_t *from = canvas->bits + ((size_t)(top + y) * (size_t)canvas->width + (size_t)left) * 4;
        for (int x = 0; x < width; x++, from += 4, out += 4) {
            out[0] = from[2];
            out[1] = from[1];
            out[2] = from[0];
            out[3] = 255;
        }
    }
}

// Screen copies never include the pointer, so draw it. `left` and `top` are where the canvas starts.
static void draw_pointer(const Canvas *canvas, int left, int top) {
    CURSORINFO cursor = {.cbSize = sizeof cursor};
    ICONINFO icon;
    if (!GetCursorInfo(&cursor) || !(cursor.flags & CURSOR_SHOWING) || !GetIconInfo(cursor.hCursor, &icon)) return;
    DrawIconEx(canvas->dc, cursor.ptScreenPos.x - (int)icon.xHotspot - left, cursor.ptScreenPos.y - (int)icon.yHotspot - top,
        cursor.hCursor, 0, 0, 0, NULL, DI_NORMAL);
    if (icon.hbmMask != NULL) DeleteObject(icon.hbmMask);
    if (icon.hbmColor != NULL) DeleteObject(icon.hbmColor);
}

int32_t blood_screen_capture(int32_t x, int32_t y, int32_t width, int32_t height, uint32_t pointer, uint8_t *out, size_t len) {
    if (width <= 0 || height <= 0 || width > 65535 || height > 65535 || len != (size_t)width * (size_t)height * 4) return BLOOD_SCREEN_INVALID;
    if (!desktop_is_showing()) return BLOOD_SCREEN_BLOCKED;
    DPI_AWARENESS_CONTEXT previous = enter_pixels();
    int64_t left = GetSystemMetrics(SM_XVIRTUALSCREEN), top = GetSystemMetrics(SM_YVIRTUALSCREEN);
    int64_t right = left + GetSystemMetrics(SM_CXVIRTUALSCREEN), bottom = top + GetSystemMetrics(SM_CYVIRTUALSCREEN);
    int32_t status = BLOOD_SCREEN_OFF_SCREEN;
    if (x >= left && y >= top && (int64_t)x + width <= right && (int64_t)y + height <= bottom) {
        Canvas canvas;
        HDC screen = GetDC(NULL);
        status = BLOOD_SCREEN_NO_MEMORY;
        if (screen != NULL && canvas_open(&canvas, screen, width, height)) {
            status = BLOOD_SCREEN_BLOCKED;
            if (BitBlt(canvas.dc, 0, 0, width, height, screen, x, y, SRCCOPY)) {
                if (pointer) draw_pointer(&canvas, x, y);
                canvas_read(&canvas, 0, 0, width, height, out);
                status = BLOOD_SCREEN_OK;
            }
            canvas_close(&canvas);
        }
        if (screen != NULL) ReleaseDC(NULL, screen);
    }
    leave_pixels(previous);
    return status;
}

// ---- Windows ----------------------------------------------------------------------------------

// The same ids as the `input` package uses.
static HWND window_from_id(uint64_t id) { return (HWND)(uintptr_t)id; }

int32_t blood_screen_window_active(uint64_t *id) {
    *id = (uint64_t)(uintptr_t)GetForegroundWindow();
    return *id != 0 ? BLOOD_SCREEN_OK : BLOOD_SCREEN_NO_WINDOW;
}

typedef struct WindowList { uint64_t *ids; size_t cap; uint64_t count; } WindowList;

static BOOL CALLBACK add_window(HWND window, LPARAM param) {
    WindowList *list = (WindowList *)param;
    DWORD cloaked = 0;
    // Skip what the user can't see, such as suspended Store apps and other virtual desktops.
    if (!IsWindowVisible(window) || GetWindowTextLengthW(window) == 0) return TRUE;
    if (GetWindowLongPtrW(window, GWL_EXSTYLE) & WS_EX_TOOLWINDOW) return TRUE;
    if (SUCCEEDED(DwmGetWindowAttribute(window, DWMWA_CLOAKED, &cloaked, sizeof cloaked)) && cloaked != 0) return TRUE;
    if (list->count < list->cap) list->ids[list->count] = (uint64_t)(uintptr_t)window;
    list->count++;
    return TRUE;
}

int32_t blood_screen_window_list(uint64_t *ids, size_t cap, uint64_t *count) {
    WindowList list = {ids, cap, 0};
    EnumWindows(add_window, (LPARAM)&list);
    *count = list.count;
    return BLOOD_SCREEN_OK;
}

int32_t blood_screen_window_at(int32_t x, int32_t y, uint64_t *id) {
    DPI_AWARENESS_CONTEXT previous = enter_pixels();
    HWND window = WindowFromPoint((POINT){x, y});
    leave_pixels(previous);
    if (window != NULL) window = GetAncestor(window, GA_ROOT);
    *id = (uint64_t)(uintptr_t)window;
    return window != NULL ? BLOOD_SCREEN_OK : BLOOD_SCREEN_NO_WINDOW;
}

// `outer` includes the invisible border Windows adds around a window; `shown` is what people see.
static bool window_edges(HWND window, RECT *outer, RECT *shown) {
    if (!GetWindowRect(window, outer)) return false;
    if (FAILED(DwmGetWindowAttribute(window, DWMWA_EXTENDED_FRAME_BOUNDS, shown, sizeof *shown)) || IsRectEmpty(shown)) *shown = *outer;
    return true;
}

static bool is_protected(HWND window) {
    DWORD affinity = 0;
    return GetWindowDisplayAffinity(window, &affinity) && affinity != WDA_NONE;
}

int32_t blood_screen_window_info(uint64_t id, BloodScreenWindow *out) {
    HWND window = window_from_id(id);
    RECT outer, shown;
    memset(out, 0, sizeof *out);
    DPI_AWARENESS_CONTEXT previous = enter_pixels();
    bool ok = window_edges(window, &outer, &shown);
    leave_pixels(previous);
    if (!ok) return BLOOD_SCREEN_NO_WINDOW;
    out->area = from_rect(shown);
    if (IsIconic(window)) out->flags |= BLOOD_SCREEN_WINDOW_MINIMIZED;
    if (is_protected(window)) out->flags |= BLOOD_SCREEN_WINDOW_PROTECTED;
    HWND owner = GetAncestor(window, GA_ROOTOWNER);
    out->owner = owner != NULL ? (uint64_t)(uintptr_t)owner : id;
    return BLOOD_SCREEN_OK;
}

static int32_t give_text(const wchar_t *wide, int units, uint8_t *out, size_t cap, uint64_t *len) {
    char text[4096]; // 1024 UTF-16 units are at most 3072 bytes
    int bytes = units > 0 ? WideCharToMultiByte(CP_UTF8, 0, wide, units, text, sizeof text, NULL, NULL) : 0;
    *len = (uint64_t)bytes;
    memcpy(out, text, (size_t)bytes < cap ? (size_t)bytes : cap);
    return BLOOD_SCREEN_OK;
}

int32_t blood_screen_window_title(uint64_t id, uint8_t *out, size_t cap, uint64_t *len) {
    wchar_t wide[1024];
    *len = 0;
    if (!IsWindow(window_from_id(id))) return BLOOD_SCREEN_NO_WINDOW;
    return give_text(wide, GetWindowTextW(window_from_id(id), wide, 1024), out, cap, len);
}

int32_t blood_screen_window_program(uint64_t id, uint8_t *out, size_t cap, uint64_t *len) {
    wchar_t path[1024];
    DWORD pid = 0, units = 1024;
    *len = 0;
    if (GetWindowThreadProcessId(window_from_id(id), &pid) == 0) return BLOOD_SCREEN_NO_WINDOW;
    HANDLE process = OpenProcess(PROCESS_QUERY_LIMITED_INFORMATION, FALSE, pid);
    if (process == NULL) return BLOOD_SCREEN_OK; // a protected program: leave its name empty
    BOOL ok = QueryFullProcessImageNameW(process, 0, path, &units);
    CloseHandle(process);
    if (!ok) return BLOOD_SCREEN_OK;
    const wchar_t *name = wcsrchr(path, L'\\');
    name = name != NULL ? name + 1 : path;
    return give_text(name, (int)wcslen(name), out, cap, len);
}

static int32_t print_window(HWND window, uint32_t pointer, BloodScreenRect *area, uint8_t *out, size_t len) {
    RECT outer, shown;
    DWORD_PTR ignored;
    if (!window_edges(window, &outer, &shown)) return BLOOD_SCREEN_NO_WINDOW;
    if (IsIconic(window)) return BLOOD_SCREEN_MINIMIZED;
    if (is_protected(window)) return BLOOD_SCREEN_PROTECTED;
    IntersectRect(&shown, &shown, &outer);
    *area = from_rect(shown);
    if (area->width <= 0 || area->height <= 0 || area->width > 65535 || area->height > 65535) return BLOOD_SCREEN_OFF_SCREEN;
    if (len != (size_t)area->width * (size_t)area->height * 4) return BLOOD_SCREEN_SIZE_CHANGED;
    // PrintWindow waits for the program to answer, forever if it's stuck. See if it answers at all.
    if (!SendMessageTimeoutW(window, WM_NULL, 0, 0, SMTO_ABORTIFHUNG, 2000, &ignored)) {
        return IsWindow(window) ? BLOOD_SCREEN_NOT_RESPONDING : BLOOD_SCREEN_NO_WINDOW;
    }
    Canvas canvas;
    HDC screen = GetDC(NULL);
    int32_t status = BLOOD_SCREEN_NO_MEMORY;
    if (screen != NULL && canvas_open(&canvas, screen, outer.right - outer.left, outer.bottom - outer.top)) {
        status = BLOOD_SCREEN_BLOCKED;
        if (PrintWindow(window, canvas.dc, PW_RENDERFULLCONTENT)) {
            if (pointer) draw_pointer(&canvas, outer.left, outer.top);
            canvas_read(&canvas, shown.left - outer.left, shown.top - outer.top, area->width, area->height, out);
            status = BLOOD_SCREEN_OK;
        } else if (!IsWindow(window)) {
            status = BLOOD_SCREEN_NO_WINDOW;
        }
        canvas_close(&canvas);
    }
    if (screen != NULL) ReleaseDC(NULL, screen);
    return status;
}

int32_t blood_screen_window_capture(uint64_t id, uint32_t pointer, BloodScreenRect *area, uint8_t *out, size_t len) {
    memset(area, 0, sizeof *area);
    if (!desktop_is_showing()) return BLOOD_SCREEN_BLOCKED;
    DPI_AWARENESS_CONTEXT previous = enter_pixels();
    int32_t status = print_window(window_from_id(id), pointer, area, out, len);
    leave_pixels(previous);
    return status;
}

// ---- Clipboard --------------------------------------------------------------------------------

int32_t blood_screen_clipboard_write(uint32_t width, uint32_t height, const uint8_t *pixels, size_t len) {
    if (width == 0 || height == 0 || width > 65535 || height > 65535 || len != (size_t)width * height * 4 || len > INT32_MAX) return BLOOD_SCREEN_INVALID;
    HGLOBAL memory = GlobalAlloc(GMEM_MOVEABLE, sizeof(BITMAPINFOHEADER) + len);
    uint8_t *to = memory != NULL ? GlobalLock(memory) : NULL;
    if (to == NULL) {
        if (memory != NULL) GlobalFree(memory);
        return BLOOD_SCREEN_NO_MEMORY;
    }
    BITMAPINFOHEADER header;
    memset(&header, 0, sizeof header);
    header.biSize = sizeof header;
    header.biWidth = (LONG)width;
    header.biHeight = (LONG)height; // bottom row first: many programs can't paste the other order
    header.biPlanes = 1;
    header.biBitCount = 32;
    header.biSizeImage = (DWORD)len;
    memcpy(to, &header, sizeof header);
    to += sizeof header;
    for (uint32_t y = height; y-- > 0;) {
        const uint8_t *from = pixels + (size_t)y * width * 4;
        for (uint32_t x = 0; x < width; x++, from += 4, to += 4) {
            to[0] = from[2];
            to[1] = from[1];
            to[2] = from[0];
            to[3] = 0;
        }
    }
    GlobalUnlock(memory);
    // Setting data needs an owner window; a hidden one that lives just long enough will do.
    HWND owner = CreateWindowExW(0, L"STATIC", NULL, 0, 0, 0, 0, 0, HWND_MESSAGE, NULL, GetModuleHandleW(NULL), NULL);
    int32_t status = BLOOD_SCREEN_BLOCKED;
    bool open = false;
    // Other programs hold the clipboard for a moment at a time.
    for (int i = 0; owner != NULL && !open && i < 50; i++) {
        open = OpenClipboard(owner);
        if (!open) Sleep(10);
    }
    if (open) {
        if (EmptyClipboard() && SetClipboardData(CF_DIB, memory) != NULL) {
            memory = NULL; // Windows owns it now
            status = BLOOD_SCREEN_OK;
        }
        CloseClipboard();
    }
    if (owner != NULL) DestroyWindow(owner);
    if (memory != NULL) GlobalFree(memory);
    return status;
}
