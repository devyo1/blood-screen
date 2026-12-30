// Reads text with Windows.Media.Ocr, which is part of Windows 10 and 11 and works offline.
#ifndef _WIN32_WINNT
#define _WIN32_WINNT 0x0A00
#endif
#define COBJMACROS
#define INITGUID
#include <windows.h>
#include <roapi.h>
#include <winstring.h>
#include <windows.globalization.h>
#include <windows.graphics.imaging.h>
#include <windows.media.ocr.h>
#include <windows.security.cryptography.h>
#include <stdbool.h>
#include <stdlib.h>
#include <string.h>

#include "blood_screen.h"

// Shorter names for what the Windows headers generate.
typedef __x_ABI_CWindows_CMedia_COcr_CIOcrEngineStatics EngineStatics;
typedef __x_ABI_CWindows_CMedia_COcr_CIOcrEngine Engine;
typedef __x_ABI_CWindows_CMedia_COcr_CIOcrResult Result;
typedef __x_ABI_CWindows_CMedia_COcr_CIOcrLine Line;
typedef __x_ABI_CWindows_CMedia_COcr_CIOcrWord Word;
typedef __FIVectorView_1_Windows__CMedia__COcr__COcrLine Lines;
typedef __FIVectorView_1_Windows__CMedia__COcr__COcrWord Words;
typedef __FIVectorView_1_Windows__CGlobalization__CLanguage Languages;
typedef __FIAsyncOperation_1_Windows__CMedia__COcr__COcrResult Reading;
typedef __x_ABI_CWindows_CGlobalization_CILanguage Language;
typedef __x_ABI_CWindows_CGlobalization_CILanguageFactory LanguageFactory;
typedef __x_ABI_CWindows_CGraphics_CImaging_CISoftwareBitmap Bitmap;
typedef __x_ABI_CWindows_CGraphics_CImaging_CISoftwareBitmapStatics BitmapStatics;
typedef __x_ABI_CWindows_CSecurity_CCryptography_CICryptographicBufferStatics BufferStatics;
typedef __x_ABI_CWindows_CStorage_CStreams_CIBuffer Buffer;

// The headers name these ids for C, but no library defines them.
static const IID ENGINE_STATICS = {0x5bffa85a, 0x3384, 0x3540, {0x99, 0x40, 0x69, 0x91, 0x20, 0xd4, 0x28, 0xa8}};
static const IID LANGUAGE_FACTORY = {0x9b0252ac, 0x0c27, 0x44f8, {0xb7, 0x92, 0x97, 0x93, 0xfb, 0x66, 0xc6, 0x3e}};
static const IID BUFFER_STATICS = {0x320b7e22, 0x3cb0, 0x4cdf, {0x86, 0x63, 0x1d, 0x28, 0x91, 0x00, 0x65, 0xeb}};
static const IID ASYNC_INFO = {0x00000036, 0, 0, {0xc0, 0, 0, 0, 0, 0, 0, 0x46}};
static const IID BITMAP_STATICS = {0xdf0385db, 0x672f, 0x4a9d, {0x80, 0x6e, 0xc2, 0x44, 0x2f, 0x34, 0x3e, 0x86}};

#define RELEASE(object) do { if ((object) != NULL) { (object)->lpVtbl->Release(object); (object) = NULL; } } while (0)

static HRESULT factory(const wchar_t *name, REFIID iid, void **out) {
    HSTRING_HEADER header;
    HSTRING text;
    HRESULT hr = WindowsCreateStringReference(name, (UINT32)wcslen(name), &header, &text);
    return FAILED(hr) ? hr : RoGetActivationFactory(text, iid, out);
}

static int32_t status_of(HRESULT hr) {
    if (hr == E_OUTOFMEMORY) return BLOOD_SCREEN_NO_MEMORY;
    if (hr == REGDB_E_CLASSNOTREG) return BLOOD_SCREEN_UNSUPPORTED; // removed from this Windows
    return HRESULT_FACILITY(hr) == FACILITY_WIN32 ? HRESULT_CODE(hr) : hr;
}

// Letters matter, colors don't: one gray byte a pixel is a quarter of the memory. Enlarging blends
// neighbors, since blocky letters read badly.
static uint8_t *gray_enlarged(const uint8_t *pixels, uint32_t width, uint32_t height, uint32_t scale) {
    size_t wide = (size_t)width * scale, high = (size_t)height * scale;
    uint8_t *gray = malloc((size_t)width * height);
    uint8_t *out = scale == 1 ? gray : malloc(wide * high);
    if (gray == NULL || out == NULL) {
        free(gray);
        if (scale != 1) free(out);
        return NULL;
    }
    for (size_t i = 0; i < (size_t)width * height; i++) {
        const uint8_t *p = pixels + i * 4;
        gray[i] = (uint8_t)((p[0] * 77u + p[1] * 150u + p[2] * 29u) >> 8);
    }
    if (scale == 1) return gray;
    int64_t parts = 2 * (int64_t)scale; // positions are counted in halves of an enlarged pixel
    for (size_t y = 0; y < high; y++) {
        int64_t sy = 2 * (int64_t)y + 1 - scale;
        if (sy < 0) sy = 0;
        size_t y0 = (size_t)(sy / parts), y1 = y0 + 1 < height ? y0 + 1 : y0;
        uint32_t fy = (uint32_t)(sy % parts);
        const uint8_t *a = gray + y0 * width, *b = gray + y1 * width;
        for (size_t x = 0; x < wide; x++) {
            int64_t sx = 2 * (int64_t)x + 1 - scale;
            if (sx < 0) sx = 0;
            size_t x0 = (size_t)(sx / parts), x1 = x0 + 1 < width ? x0 + 1 : x0;
            uint32_t fx = (uint32_t)(sx % parts), p = (uint32_t)parts;
            uint32_t top = a[x0] * (p - fx) + a[x1] * fx, bottom = b[x0] * (p - fx) + b[x1] * fx;
            out[y * wide + x] = (uint8_t)((top * (p - fy) + bottom * fy + p * p / 2) / (p * p));
        }
    }
    free(gray);
    return out;
}

static HRESULT make_bitmap(uint8_t *gray, uint32_t width, uint32_t height, Bitmap **bitmap) {
    BufferStatics *buffers = NULL;
    BitmapStatics *bitmaps = NULL;
    Buffer *buffer = NULL;
    HRESULT hr = factory(RuntimeClass_Windows_Security_Cryptography_CryptographicBuffer, &BUFFER_STATICS, (void **)&buffers);
    if (SUCCEEDED(hr)) hr = factory(RuntimeClass_Windows_Graphics_Imaging_SoftwareBitmap, &BITMAP_STATICS, (void **)&bitmaps);
    if (SUCCEEDED(hr)) hr = buffers->lpVtbl->CreateFromByteArray(buffers, width * height, gray, &buffer);
    if (SUCCEEDED(hr)) hr = bitmaps->lpVtbl->CreateCopyFromBuffer(bitmaps, buffer, BitmapPixelFormat_Gray8, (INT32)width, (INT32)height, bitmap);
    RELEASE(buffer);
    RELEASE(bitmaps);
    RELEASE(buffers);
    return hr;
}

// `*engine` stays NULL if Windows has no reader for the language.
static HRESULT make_engine(EngineStatics *engines, const uint8_t *tag, size_t tag_len, Engine **engine) {
    if (tag_len == 0) return engines->lpVtbl->TryCreateFromUserProfileLanguages(engines, engine);
    wchar_t wide[64];
    int units = tag_len < 64 ? MultiByteToWideChar(CP_UTF8, MB_ERR_INVALID_CHARS, (const char *)tag, (int)tag_len, wide, 63) : 0;
    if (units <= 0) return S_OK;
    wide[units] = 0;
    LanguageFactory *languages = NULL;
    Language *language = NULL;
    HSTRING text = NULL;
    HRESULT hr = factory(RuntimeClass_Windows_Globalization_Language, &LANGUAGE_FACTORY, (void **)&languages);
    if (SUCCEEDED(hr)) hr = WindowsCreateString(wide, (UINT32)units, &text);
    // An unknown tag fails here, which means the same to the caller as one without a reader.
    if (SUCCEEDED(hr) && SUCCEEDED(languages->lpVtbl->CreateLanguage(languages, text, &language))) {
        hr = engines->lpVtbl->TryCreateFromLanguage(engines, language, engine);
    }
    WindowsDeleteString(text);
    RELEASE(language);
    RELEASE(languages);
    return hr;
}

static HRESULT wait_for(Reading *reading, Result **result) {
    IAsyncInfo *info = NULL;
    AsyncStatus status = Started;
    HRESULT hr = reading->lpVtbl->QueryInterface(reading, &ASYNC_INFO, (void **)&info);
    ULONGLONG end = GetTickCount64() + 60000;
    while (SUCCEEDED(hr) && SUCCEEDED(hr = info->lpVtbl->get_Status(info, &status)) && status == Started) {
        if (GetTickCount64() > end) {
            info->lpVtbl->Cancel(info);
            hr = HRESULT_FROM_WIN32(ERROR_TIMEOUT);
        } else {
            Sleep(2);
        }
    }
    if (SUCCEEDED(hr) && status != Completed) {
        HRESULT why = E_FAIL;
        info->lpVtbl->get_ErrorCode(info, &why);
        hr = FAILED(why) ? why : E_FAIL;
    }
    if (SUCCEEDED(hr)) hr = reading->lpVtbl->GetResults(reading, result);
    RELEASE(info);
    return hr;
}

typedef struct Output { uint8_t *out; size_t cap; uint64_t len; } Output;

// Counts everything, but writes only what fits.
static void put(Output *output, const void *bytes, size_t count) {
    if (output->len + count <= output->cap) memcpy(output->out + output->len, bytes, count);
    output->len += count;
}

static HRESULT put_word(Output *output, uint32_t line, Word *word, float scale) {
    __x_ABI_CWindows_CFoundation_CRect box;
    HSTRING text = NULL;
    HRESULT hr = word->lpVtbl->get_BoundingRect(word, &box);
    if (SUCCEEDED(hr)) hr = word->lpVtbl->get_Text(word, &text);
    if (SUCCEEDED(hr)) {
        UINT32 units = 0;
        const wchar_t *wide = WindowsGetStringRawBuffer(text, &units);
        char *utf8 = malloc((size_t)units * 3 + 1);
        if (utf8 == NULL) {
            hr = E_OUTOFMEMORY;
        } else {
            int bytes = units > 0 ? WideCharToMultiByte(CP_UTF8, 0, wide, (int)units, utf8, (int)units * 3, NULL, NULL) : 0;
            int32_t left = (int32_t)(box.X / scale), top = (int32_t)(box.Y / scale);
            int32_t right = (int32_t)((box.X + box.Width) / scale + 0.999f), bottom = (int32_t)((box.Y + box.Height) / scale + 0.999f);
            int32_t head[7] = {(int32_t)line, left, top, right - left, bottom - top, bytes, 0};
            put(output, head, sizeof head);
            put(output, utf8, (size_t)bytes);
            put(output, "\0\0\0", (4 - (size_t)bytes % 4) % 4);
            free(utf8);
        }
    }
    WindowsDeleteString(text);
    return hr;
}

static HRESULT put_result(Output *output, Result *result, float scale) {
    Lines *lines = NULL;
    UINT32 line_count = 0;
    HRESULT hr = result->lpVtbl->get_Lines(result, &lines);
    if (SUCCEEDED(hr)) hr = lines->lpVtbl->get_Size(lines, &line_count);
    for (UINT32 i = 0; SUCCEEDED(hr) && i < line_count; i++) {
        Line *line = NULL;
        Words *words = NULL;
        UINT32 word_count = 0;
        hr = lines->lpVtbl->GetAt(lines, i, &line);
        if (SUCCEEDED(hr)) hr = line->lpVtbl->get_Words(line, &words);
        if (SUCCEEDED(hr)) hr = words->lpVtbl->get_Size(words, &word_count);
        for (UINT32 j = 0; SUCCEEDED(hr) && j < word_count; j++) {
            Word *word = NULL;
            hr = words->lpVtbl->GetAt(words, j, &word);
            if (SUCCEEDED(hr)) hr = put_word(output, i, word, scale);
            RELEASE(word);
        }
        RELEASE(words);
        RELEASE(line);
    }
    RELEASE(lines);
    return hr;
}

int32_t blood_screen_read_text(uint32_t width, uint32_t height, const uint8_t *pixels, size_t pixels_len, uint32_t scale,
    const uint8_t *language, size_t language_len, uint8_t *out, size_t cap, uint64_t *len) {
    *len = 0;
    if (width == 0 || height == 0 || width > 65535 || height > 65535 || scale < 1 || scale > 4 || pixels_len != (size_t)width * height * 4) return BLOOD_SCREEN_INVALID;
    // Fails harmlessly if this thread already uses another mode.
    HRESULT started = RoInitialize(RO_INIT_MULTITHREADED);
    EngineStatics *engines = NULL;
    Engine *engine = NULL;
    Bitmap *bitmap = NULL;
    Reading *reading = NULL;
    Result *result = NULL;
    UINT32 most = 0;
    int32_t status = BLOOD_SCREEN_OK;
    HRESULT hr = factory(RuntimeClass_Windows_Media_Ocr_OcrEngine, &ENGINE_STATICS, (void **)&engines);
    if (SUCCEEDED(hr)) hr = engines->lpVtbl->get_MaxImageDimension(engines, &most);
    if (SUCCEEDED(hr)) hr = make_engine(engines, language, language_len, &engine);
    if (SUCCEEDED(hr) && engine == NULL) status = BLOOD_SCREEN_NO_LANGUAGE;
    else if (SUCCEEDED(hr) && (width * scale > most || height * scale > most)) status = BLOOD_SCREEN_INVALID;
    if (SUCCEEDED(hr) && status == BLOOD_SCREEN_OK) {
        uint8_t *gray = gray_enlarged(pixels, width, height, scale);
        hr = gray != NULL ? make_bitmap(gray, width * scale, height * scale, &bitmap) : E_OUTOFMEMORY;
        free(gray);
        if (SUCCEEDED(hr)) hr = engine->lpVtbl->RecognizeAsync(engine, bitmap, &reading);
        if (SUCCEEDED(hr)) hr = wait_for(reading, &result);
        if (SUCCEEDED(hr)) {
            Output output = {out, cap, 0};
            hr = put_result(&output, result, (float)scale);
            *len = output.len;
            if (SUCCEEDED(hr) && output.len > cap) status = BLOOD_SCREEN_SIZE_CHANGED;
        }
    }
    RELEASE(result);
    RELEASE(reading);
    RELEASE(bitmap);
    RELEASE(engine);
    RELEASE(engines);
    if (SUCCEEDED(started)) RoUninitialize();
    return FAILED(hr) ? status_of(hr) : status;
}

int32_t blood_screen_read_languages(uint8_t *out, size_t cap, uint64_t *len) {
    HRESULT started = RoInitialize(RO_INIT_MULTITHREADED);
    EngineStatics *engines = NULL;
    Languages *languages = NULL;
    UINT32 count = 0;
    Output output = {out, cap, 0};
    HRESULT hr = factory(RuntimeClass_Windows_Media_Ocr_OcrEngine, &ENGINE_STATICS, (void **)&engines);
    if (SUCCEEDED(hr)) hr = engines->lpVtbl->get_AvailableRecognizerLanguages(engines, &languages);
    if (SUCCEEDED(hr)) hr = languages->lpVtbl->get_Size(languages, &count);
    for (UINT32 i = 0; SUCCEEDED(hr) && i < count; i++) {
        Language *language = NULL;
        HSTRING tag = NULL;
        hr = languages->lpVtbl->GetAt(languages, i, &language);
        if (SUCCEEDED(hr)) hr = language->lpVtbl->get_LanguageTag(language, &tag);
        if (SUCCEEDED(hr)) {
            char text[256];
            UINT32 units = 0;
            const wchar_t *wide = WindowsGetStringRawBuffer(tag, &units);
            int bytes = units > 0 && units < 80 ? WideCharToMultiByte(CP_UTF8, 0, wide, (int)units, text, sizeof text, NULL, NULL) : 0;
            if (output.len > 0) put(&output, " ", 1);
            put(&output, text, (size_t)bytes);
        }
        WindowsDeleteString(tag);
        RELEASE(language);
    }
    RELEASE(languages);
    RELEASE(engines);
    if (SUCCEEDED(started)) RoUninitialize();
    *len = output.len;
    if (FAILED(hr)) return status_of(hr);
    return output.len > cap ? BLOOD_SCREEN_SIZE_CHANGED : BLOOD_SCREEN_OK;
}
