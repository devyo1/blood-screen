// C ABI between the `screen` Blood package and the operating system.
#ifndef BLOOD_SCREEN_H
#define BLOOD_SCREEN_H

#include <stddef.h>
#include <stdint.h>

// Status codes. A positive value is a Win32 error code.
enum {
    BLOOD_SCREEN_OK = 0,
    BLOOD_SCREEN_UNSUPPORTED = -1,
    BLOOD_SCREEN_INVALID = -2,
    BLOOD_SCREEN_BLOCKED = -3, // locked, a permission prompt, or no desktop
    BLOOD_SCREEN_OFF_SCREEN = -4,
    BLOOD_SCREEN_NO_WINDOW = -5,
    BLOOD_SCREEN_MINIMIZED = -6,
    BLOOD_SCREEN_PROTECTED = -7,
    BLOOD_SCREEN_NOT_RESPONDING = -8,
    BLOOD_SCREEN_NO_MEMORY = -9,
    BLOOD_SCREEN_SIZE_CHANGED = -10, // `len` doesn't fit the window; `area` has its size now
    BLOOD_SCREEN_NO_LANGUAGE = -11,  // Windows can't read this language
};

// All coordinates are physical pixels, whatever scaling mode the calling program runs in.
typedef struct BloodScreenRect {
    int32_t x;
    int32_t y;
    int32_t width;
    int32_t height;
} BloodScreenRect;

typedef struct BloodScreenMonitor {
    BloodScreenRect area;
    BloodScreenRect usable; // free of taskbars
    uint32_t scale_percent;
} BloodScreenMonitor;

#define BLOOD_SCREEN_WINDOW_MINIMIZED 1u
#define BLOOD_SCREEN_WINDOW_PROTECTED 2u

typedef struct BloodScreenWindow {
    BloodScreenRect area; // the visible edges
    uint32_t flags;
    uint64_t owner; // the main window a dialog belongs to, or the window itself
} BloodScreenWindow;

// Main monitor first. `count` is how many there are, even if more than `cap`.
int32_t blood_screen_monitors(BloodScreenMonitor *out, size_t cap, uint64_t *count);
// Only `x` and `y` are set.
int32_t blood_screen_pointer(BloodScreenRect *out);

// Pictures are four bytes a pixel, top row first: red, green, blue and 255.
// `len` must be exactly width * height * 4. The area must be inside the desktop's rectangle.
int32_t blood_screen_capture(int32_t x, int32_t y, int32_t width, int32_t height, uint32_t pointer, uint8_t *out, size_t len);

int32_t blood_screen_window_active(uint64_t *id);
// Front to back. `count` is how many there are, even if more than `cap`.
int32_t blood_screen_window_list(uint64_t *ids, size_t cap, uint64_t *count);
// The top-level window that a click here would reach, menus included.
int32_t blood_screen_window_at(int32_t x, int32_t y, uint64_t *id);
int32_t blood_screen_window_info(uint64_t id, BloodScreenWindow *out);
// `len` is the text's whole length; only what fits in `cap` is written.
int32_t blood_screen_window_title(uint64_t id, uint8_t *out, size_t cap, uint64_t *len);
int32_t blood_screen_window_program(uint64_t id, uint8_t *out, size_t cap, uint64_t *len);
// The window itself, even where others cover it. `area` is always set to where it is; if `len`
// isn't exactly right for that size, nothing is written and the status is SIZE_CHANGED.
int32_t blood_screen_window_capture(uint64_t id, uint32_t pointer, BloodScreenRect *area, uint8_t *out, size_t len);

// Reads the text in a picture, on this computer. `scale` from 1 to 4 enlarges it first, which helps
// with small letters. `language` is a tag like "en-US", or empty for the user's own languages.
//
// Each word becomes seven 32-bit numbers and then its text in UTF-8, padded to a multiple of four:
// line, x, y, width, height, how many bytes of text, 0. `len` is the size of all of it; if that is
// more than `cap`, nothing is written and the status is SIZE_CHANGED.
int32_t blood_screen_read_text(uint32_t width, uint32_t height, const uint8_t *pixels, size_t pixels_len, uint32_t scale,
    const uint8_t *language, size_t language_len, uint8_t *out, size_t cap, uint64_t *len);
// The tags of the languages that can be read, separated by spaces.
int32_t blood_screen_read_languages(uint8_t *out, size_t cap, uint64_t *len);

int32_t blood_screen_clipboard_write(uint32_t width, uint32_t height, const uint8_t *pixels, size_t len);

#endif
