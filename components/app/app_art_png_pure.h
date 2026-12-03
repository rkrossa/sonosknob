#pragma once
// app_art_png_pure — the arithmetic half of a PNG decode: walking the chunk list, undoing the
// per-row filters, and writing the thumbnail out of the result. Pure (no ESP-IDF, no LVGL) so
// every byte of it is host-tested; app_art_png.c supplies the PSRAM buffers and the inflate
// (ROM miniz) that sit between the two halves.
#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>
#include "app_art_format.h"

typedef struct {
    char type[5];        // "IHDR", "PLTE", "IDAT", "IEND", … NUL-terminated
    const uint8_t *data; // the chunk's payload inside the caller's buffer, not a copy
    size_t len;
} app_art_png_chunk_t;

// Walks the chunks of `data[0..len)`. `*pos` is the walk's own cursor: set it to 0 for the
// first call (the 8-byte signature is skipped there) and hand back the same variable after.
// False when the stream is finished (IEND reached) or cannot be trusted — a chunk header or
// payload running past `len`, which is what a truncated fetch looks like from in here.
//
// Chunk CRCs are not verified: the body arrived over TCP, and the only corruption that could
// survive that is corruption a CRC check would turn into the same fallback glyph a decode
// failure already produces.
bool app_art_png_chunk_next(const uint8_t *data, size_t len, size_t *pos, app_art_png_chunk_t *out);

// Turns inflated PNG scanlines into the `dim` x `dim` RGB565 thumbnail in `px`.
//
// `scanlines` is the raw inflate output — a filter byte then one packed row per image row — and
// is unfiltered IN PLACE, so the caller's buffer is modified and no second full-size frame is
// ever allocated. `palette`/`palette_len` are the PLTE chunk for a colour-type-3 image and may
// be NULL/0 otherwise. Transparent pixels are laid over `bg_rgb` (0xRRGGBB).
//
// False when `info` is not something app_art_png_supported() accepts, when `scanlines_len` is
// not exactly what `info` implies (the only sign from in here that the stream was short), or
// when a palette image arrived without a palette.
bool app_art_png_render(uint8_t *scanlines, size_t scanlines_len, const app_art_png_info_t *info,
                        const uint8_t *palette, size_t palette_len,
                        uint16_t *px, uint32_t dim, uint32_t bg_rgb);
