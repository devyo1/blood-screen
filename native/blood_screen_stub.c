// For systems without a backend: every call says so.
#include "blood_screen.h"

int32_t blood_screen_monitors(BloodScreenMonitor *out, size_t cap, uint64_t *count) { (void)out; (void)cap; *count = 0; return BLOOD_SCREEN_UNSUPPORTED; }
int32_t blood_screen_pointer(BloodScreenRect *out) { (void)out; return BLOOD_SCREEN_UNSUPPORTED; }
int32_t blood_screen_capture(int32_t x, int32_t y, int32_t width, int32_t height, uint32_t pointer, uint8_t *out, size_t len) {
    (void)x; (void)y; (void)width; (void)height; (void)pointer; (void)out; (void)len;
    return BLOOD_SCREEN_UNSUPPORTED;
}
int32_t blood_screen_window_active(uint64_t *id) { *id = 0; return BLOOD_SCREEN_UNSUPPORTED; }
int32_t blood_screen_window_list(uint64_t *ids, size_t cap, uint64_t *count) { (void)ids; (void)cap; *count = 0; return BLOOD_SCREEN_UNSUPPORTED; }
int32_t blood_screen_window_at(int32_t x, int32_t y, uint64_t *id) { (void)x; (void)y; *id = 0; return BLOOD_SCREEN_UNSUPPORTED; }
int32_t blood_screen_window_info(uint64_t id, BloodScreenWindow *out) { (void)id; (void)out; return BLOOD_SCREEN_UNSUPPORTED; }
int32_t blood_screen_window_title(uint64_t id, uint8_t *out, size_t cap, uint64_t *len) { (void)id; (void)out; (void)cap; *len = 0; return BLOOD_SCREEN_UNSUPPORTED; }
int32_t blood_screen_window_program(uint64_t id, uint8_t *out, size_t cap, uint64_t *len) { (void)id; (void)out; (void)cap; *len = 0; return BLOOD_SCREEN_UNSUPPORTED; }
int32_t blood_screen_window_capture(uint64_t id, uint32_t pointer, BloodScreenRect *area, uint8_t *out, size_t len) {
    (void)id; (void)pointer; (void)area; (void)out; (void)len;
    return BLOOD_SCREEN_UNSUPPORTED;
}
int32_t blood_screen_read_text(uint32_t width, uint32_t height, const uint8_t *pixels, size_t pixels_len, uint32_t scale,
    const uint8_t *language, size_t language_len, uint8_t *out, size_t cap, uint64_t *len) {
    (void)width; (void)height; (void)pixels; (void)pixels_len; (void)scale; (void)language; (void)language_len; (void)out; (void)cap;
    *len = 0;
    return BLOOD_SCREEN_UNSUPPORTED;
}
int32_t blood_screen_read_languages(uint8_t *out, size_t cap, uint64_t *len) { (void)out; (void)cap; *len = 0; return BLOOD_SCREEN_UNSUPPORTED; }
int32_t blood_screen_clipboard_write(uint32_t width, uint32_t height, const uint8_t *pixels, size_t len) {
    (void)width; (void)height; (void)pixels; (void)len;
    return BLOOD_SCREEN_UNSUPPORTED;
}
