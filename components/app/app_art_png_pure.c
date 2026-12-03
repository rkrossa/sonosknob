// app_art_png_pure.c — see app_art_png_pure.h. Chunk walk, filter undo, thumbnail. No
// allocation of its own: the caller owns both the scanline buffer (unfiltered in place) and
// the thumbnail it writes.
#include <string.h>
#include "app_art_png_pure.h"
#include "app_art_px.h"

#define PNG_SIG_LEN 8u
#define CHUNK_OVERHEAD 12u  // 4 length + 4 type + 4 crc

static const uint8_t k_sig[PNG_SIG_LEN] = { 0x89, 0x50, 0x4E, 0x47, 0x0D, 0x0A, 0x1A, 0x0A };

static uint32_t be32(const uint8_t *p) {
    return ((uint32_t)p[0] << 24) | ((uint32_t)p[1] << 16) | ((uint32_t)p[2] << 8) | p[3];
}

bool app_art_png_chunk_next(const uint8_t *data, size_t len, size_t *pos, app_art_png_chunk_t *out) {
    if (!data || !pos || !out) { return false; }
    if (*pos == 0) {
        if (len < PNG_SIG_LEN || memcmp(data, k_sig, PNG_SIG_LEN) != 0) { return false; }
        *pos = PNG_SIG_LEN;
    }
    if (*pos + CHUNK_OVERHEAD > len) { return false; }

    uint32_t clen = be32(data + *pos);
    if (clen > len - *pos - CHUNK_OVERHEAD) { return false; }  // runs past a cut-short fetch

    memcpy(out->type, data + *pos + 4, 4);
    out->type[4] = '\0';
    out->data = data + *pos + 8;
    out->len = clen;
    *pos += CHUNK_OVERHEAD + clen;
    return memcmp(out->type, "IEND", 4) != 0;
}

// --------------------------------------------------------------------- filter undo --

static uint8_t paeth(uint8_t a, uint8_t b, uint8_t c) {
    int p = (int)a + b - c;
    int pa = p > a ? p - a : a - p;
    int pb = p > b ? p - b : b - p;
    int pc = p > c ? p - c : c - p;
    if (pa <= pb && pa <= pc) { return a; }
    return pb <= pc ? b : c;
}

// Reconstructs one row in place (PNG spec 9.2). `row` and `prev` point at the pixel bytes, not
// at the filter byte; `prev` is NULL for the first row. `bpp` is bytes per pixel, the distance
// back to the pixel on the left.
static void unfilter_row(uint8_t *row, const uint8_t *prev, size_t n, size_t bpp, uint8_t filter) {
    for (size_t i = 0; i < n; i++) {
        uint8_t a = i >= bpp ? row[i - bpp] : 0;
        uint8_t b = prev ? prev[i] : 0;
        uint8_t c = (prev && i >= bpp) ? prev[i - bpp] : 0;
        switch (filter) {
            case 1: row[i] = (uint8_t)(row[i] + a); break;
            case 2: row[i] = (uint8_t)(row[i] + b); break;
            case 3: row[i] = (uint8_t)(row[i] + (((unsigned)a + b) >> 1)); break;
            case 4: row[i] = (uint8_t)(row[i] + paeth(a, b, c)); break;
            default: break;  // 0: the row is already itself
        }
    }
}

// --------------------------------------------------------------------- pixel reads --

typedef struct { uint8_t r, g, b, a; } rgba_t;

static rgba_t pixel_at(const uint8_t *row, size_t x, const app_art_png_info_t *info,
                       const uint8_t *palette, size_t palette_len) {
    rgba_t p = { 0, 0, 0, 255 };
    switch (info->color_type) {
        case 0: p.r = p.g = p.b = row[x]; break;
        case 4: p.r = p.g = p.b = row[x * 2]; p.a = row[x * 2 + 1]; break;
        case 2: p.r = row[x * 3]; p.g = row[x * 3 + 1]; p.b = row[x * 3 + 2]; break;
        case 6: p.r = row[x * 4]; p.g = row[x * 4 + 1]; p.b = row[x * 4 + 2]; p.a = row[x * 4 + 3];
            break;
        case 3: {
            size_t at = (size_t)row[x] * 3u;
            // An index past the palette is a corrupt image; show the background rather than
            // reading past the chunk.
            if (at + 2 >= palette_len) { p.a = 0; break; }
            p.r = palette[at]; p.g = palette[at + 1]; p.b = palette[at + 2];
            break;
        }
        default: break;
    }
    return p;
}

static uint32_t channels_of(uint8_t color_type) {
    switch (color_type) {
        case 2: return 3;
        case 4: return 2;
        case 6: return 4;
        default: return 1;  // grey and palette
    }
}

bool app_art_png_render(uint8_t *scanlines, size_t scanlines_len, const app_art_png_info_t *info,
                        const uint8_t *palette, size_t palette_len,
                        uint16_t *px, uint32_t dim, uint32_t bg_rgb) {
    if (!scanlines || !px || dim == 0 || !app_art_png_supported(info)) { return false; }
    if (info->color_type == 3 && (!palette || palette_len < 3)) { return false; }

    size_t bpp = channels_of(info->color_type);  // bit depth is 8: channels are bytes
    size_t row_bytes = (size_t)info->w * bpp;
    if (scanlines_len != (row_bytes + 1u) * info->h) { return false; }

    uint8_t *prev = NULL;
    for (uint32_t y = 0; y < info->h; y++) {
        uint8_t *line = scanlines + (size_t)y * (row_bytes + 1u);
        unfilter_row(line + 1, prev, row_bytes, bpp, line[0]);
        prev = line + 1;
    }

    uint8_t bg_r = (uint8_t)(bg_rgb >> 16), bg_g = (uint8_t)(bg_rgb >> 8), bg_b = (uint8_t)bg_rgb;
    for (uint32_t dy = 0; dy < dim; dy++) {
        uint32_t sy = app_art_src_index(dy, dim, info->h);
        const uint8_t *line = scanlines + (size_t)sy * (row_bytes + 1u) + 1u;
        for (uint32_t dx = 0; dx < dim; dx++) {
            uint32_t sx = app_art_src_index(dx, dim, info->w);
            rgba_t p = pixel_at(line, sx, info, palette, palette_len);
            px[dy * dim + dx] = app_art_rgb565(app_art_over(p.r, bg_r, p.a),
                                               app_art_over(p.g, bg_g, p.a),
                                               app_art_over(p.b, bg_b, p.a));
        }
    }
    return true;
}
