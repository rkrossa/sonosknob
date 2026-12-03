// app_art_png.c — the PNG decoder behind app_art_decode.h: the PSRAM buffers and the inflate,
// around app_art_png_pure.c's chunk walk, filter undo and thumbnail.
//
// A PNG is one zlib stream over the whole image, so unlike the JPEG path it cannot be consumed
// MCU by MCU — the image has to be unpacked before a single thumbnail pixel can be read. That
// is why this one asks app_art_format.h whether the source may be decoded at all BEFORE
// allocating anything: a refusal costs the row its fallback glyph, where an attempt would cost
// a multi-megabyte allocation on the worker task.
//
// Two allocations, both PSRAM, both freed before this returns: the inflated scanlines
// (app_art_png_decode_bytes, at most APP_ART_DECODE_BUDGET_BYTES) and tinfl's own ~10.5 KB
// state. The inflate itself is the ESP32-S3 ROM's miniz — already in silicon, so the whole PNG
// format costs this firmware no flash beyond the code in these two files.
#include <string.h>
#include "app_art_decode.h"
#include "app_art_format.h"
#include "app_art_png_pure.h"
#include "miniz.h"
#include "tokens.h"
#include "esp_heap_caps.h"
#include "esp_log.h"

static const char *TAG = "app_art_png";

// Inflates every IDAT in `data` into `scanlines`, and reports the PLTE chunk on the way past.
// True only when exactly `need` bytes came out — the header's own prediction, so a stream that
// ends early or runs long is a failure here rather than a half-drawn thumbnail.
static bool inflate_idat(const uint8_t *data, size_t len, uint8_t *scanlines, size_t need,
                         tinfl_decompressor *inf, const uint8_t **palette, size_t *palette_len) {
    tinfl_init(inf);
    size_t pos = 0, out_total = 0;
    app_art_png_chunk_t chunk;
    while (app_art_png_chunk_next(data, len, &pos, &chunk)) {
        if (memcmp(chunk.type, "PLTE", 4) == 0) {
            *palette = chunk.data;
            *palette_len = chunk.len;
            continue;
        }
        if (memcmp(chunk.type, "IDAT", 4) != 0) { continue; }

        size_t in_pos = 0;
        while (in_pos < chunk.len) {
            size_t in_bytes = chunk.len - in_pos;
            size_t out_bytes = need - out_total;
            // HAS_MORE_INPUT stays set for every chunk: the adler32 that would end the stream
            // may sit in a later IDAT, and "did it all come out" is the check that matters.
            tinfl_status st = tinfl_decompress(inf, chunk.data + in_pos, &in_bytes, scanlines,
                                               scanlines + out_total, &out_bytes,
                                               TINFL_FLAG_PARSE_ZLIB_HEADER |
                                               TINFL_FLAG_USING_NON_WRAPPING_OUTPUT_BUF |
                                               TINFL_FLAG_HAS_MORE_INPUT);
            in_pos += in_bytes;
            out_total += out_bytes;
            if (st == TINFL_STATUS_DONE) { return out_total == need; }
            if (st < TINFL_STATUS_DONE) {
                ESP_LOGW(TAG, "inflate failed: status=%d after %u B", (int)st, (unsigned)out_total);
                return false;
            }
            // No input taken and no output made: the stream wants room the header did not
            // predict. Stop rather than spin.
            if (in_bytes == 0 && out_bytes == 0) { return false; }
            if (st == TINFL_STATUS_NEEDS_MORE_INPUT) { break; }
        }
    }
    return out_total == need;
}

bool app_art_png_decode(const uint8_t *data, size_t len, uint16_t *px, uint32_t dim) {
    app_art_png_info_t info;
    if (!app_art_png_header(data, len, &info)) {
        ESP_LOGW(TAG, "decode: no usable IHDR in %u bytes", (unsigned)len);
        return false;
    }
    if (!app_art_png_supported(&info)) {
        ESP_LOGW(TAG, "decode: %ux%u, %u-bit colour type %u%s has no decoder here",
                 (unsigned)info.w, (unsigned)info.h, info.bit_depth, info.color_type,
                 info.interlaced ? ", interlaced" : "");
        return false;
    }
    size_t need = app_art_png_decode_bytes(&info);
    if (!app_art_png_within_budget(&info)) {
        ESP_LOGW(TAG, "decode: %ux%u would need %u B, over the %u B budget — fallback glyph",
                 (unsigned)info.w, (unsigned)info.h, (unsigned)need,
                 (unsigned)APP_ART_DECODE_BUDGET_BYTES);
        return false;
    }

    uint8_t *scanlines = heap_caps_malloc(need, MALLOC_CAP_SPIRAM);
    tinfl_decompressor *inf = heap_caps_malloc(sizeof(*inf), MALLOC_CAP_SPIRAM);
    if (!scanlines || !inf) {
        ESP_LOGE(TAG, "decode: no PSRAM for %u B of scanlines", (unsigned)need);
        heap_caps_free(scanlines);
        heap_caps_free(inf);
        return false;
    }

    const uint8_t *palette = NULL;
    size_t palette_len = 0;
    bool ok = inflate_idat(data, len, scanlines, need, inf, &palette, &palette_len);
    if (ok) {
        ok = app_art_png_render(scanlines, need, &info, palette, palette_len, px, dim, KNOB_SKAAL);
    }
    heap_caps_free(scanlines);
    heap_caps_free(inf);
    if (!ok) {
        ESP_LOGW(TAG, "decode: %ux%u png did not come out", (unsigned)info.w, (unsigned)info.h);
    }
    return ok;
}
