// app_art_format.c — see app_art_format.h. Bytes in, format and size out; nothing else knows
// what a PNG signature or an IHDR looks like.
#include <string.h>
#include "app_art_format.h"

// One row per format a decoder exists for. A new decoder (WebP: "RIFF....WEBP", so a prefix
// match is not enough and it gets its own check when it lands) adds a row here and a row in
// app_art_decode.c — never a second "is this a PNG" somewhere else.
static const struct {
    app_art_format_t format;
    uint8_t magic[8];
    size_t len;
} s_magic[] = {
    { APP_ART_FORMAT_JPEG, { 0xFF, 0xD8, 0xFF }, 3 },
    { APP_ART_FORMAT_PNG, { 0x89, 0x50, 0x4E, 0x47, 0x0D, 0x0A, 0x1A, 0x0A }, 8 },
};

app_art_format_t app_art_format_sniff(const uint8_t *data, size_t len) {
    if (!data) { return APP_ART_FORMAT_UNKNOWN; }
    for (size_t i = 0; i < sizeof(s_magic) / sizeof(s_magic[0]); i++) {
        if (len >= s_magic[i].len && memcmp(data, s_magic[i].magic, s_magic[i].len) == 0) {
            return s_magic[i].format;
        }
    }
    return APP_ART_FORMAT_UNKNOWN;
}

// Signature (8) + length (4) + type (4) + the 13 IHDR bytes.
#define PNG_IHDR_END 33u
#define PNG_IHDR_AT 16u  // where IHDR's own 13 bytes start

static uint32_t be32(const uint8_t *p) {
    return ((uint32_t)p[0] << 24) | ((uint32_t)p[1] << 16) | ((uint32_t)p[2] << 8) | p[3];
}

// Channels per pixel, and whether this colour type may carry this bit depth (PNG spec table
// 11.1). A pair outside the table means the body is corrupt or not what it claims, and no
// decoder should be handed it.
static bool channels_for(uint8_t color_type, uint8_t bit_depth, uint32_t *channels) {
    switch (color_type) {
        case 0: *channels = 1; return bit_depth == 1 || bit_depth == 2 || bit_depth == 4 ||
                                      bit_depth == 8 || bit_depth == 16;
        case 3: *channels = 1; return bit_depth == 1 || bit_depth == 2 || bit_depth == 4 ||
                                      bit_depth == 8;
        case 2: *channels = 3; return bit_depth == 8 || bit_depth == 16;
        case 4: *channels = 2; return bit_depth == 8 || bit_depth == 16;
        case 6: *channels = 4; return bit_depth == 8 || bit_depth == 16;
        default: return false;
    }
}

bool app_art_png_header(const uint8_t *data, size_t len, app_art_png_info_t *out) {
    if (!out || len < PNG_IHDR_END) { return false; }
    if (app_art_format_sniff(data, len) != APP_ART_FORMAT_PNG) { return false; }
    if (memcmp(data + 12, "IHDR", 4) != 0) { return false; }

    app_art_png_info_t info = {
        .w = be32(data + PNG_IHDR_AT),
        .h = be32(data + PNG_IHDR_AT + 4),
        .bit_depth = data[PNG_IHDR_AT + 8],
        .color_type = data[PNG_IHDR_AT + 9],
        .interlaced = data[PNG_IHDR_AT + 12] != 0,
    };
    if (info.w == 0 || info.h == 0) { return false; }
    if (info.w > APP_ART_PNG_MAX_SIDE || info.h > APP_ART_PNG_MAX_SIDE) { return false; }

    uint32_t channels;
    if (!channels_for(info.color_type, info.bit_depth, &channels)) { return false; }

    *out = info;
    return true;
}

size_t app_art_png_decode_bytes(const app_art_png_info_t *info) {
    uint32_t channels;
    if (!info || !channels_for(info->color_type, info->bit_depth, &channels)) { return 0; }

    size_t bits_per_px = (size_t)channels * info->bit_depth;
    size_t row = (((size_t)info->w * bits_per_px) + 7u) / 8u + 1u;  // + the row's filter byte
    return row * info->h;
}

bool app_art_png_supported(const app_art_png_info_t *info) {
    uint32_t channels;
    if (!info || !channels_for(info->color_type, info->bit_depth, &channels)) { return false; }
    return info->bit_depth == 8 && !info->interlaced;
}

bool app_art_png_within_budget(const app_art_png_info_t *info) {
    size_t bytes = app_art_png_decode_bytes(info);
    return bytes != 0 && bytes <= APP_ART_DECODE_BUDGET_BYTES;
}
