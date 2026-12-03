#pragma once
// app_art_decode — fetched art bytes in, the row's thumbnail out. The ONE place that picks a
// decoder, and it picks it from the image's own magic bytes (app_art_format.h), never from the
// server's Content-Type: a Sonos player, a radio CDN and a redirect in between can each be
// wrong about that, and the bytes cannot.
//
// Adding a format is adding a decoder: a new app_art_<fmt>.c with this same signature, a row in
// s_decoders (app_art_decode.c) and its magic in app_art_format.c. Nothing above this file —
// app_musik_art.c's worker, the cache, the rows — learns that a new format exists.
#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>

// Writes a `dim` x `dim` RGB565 thumbnail of `data[0..len)` into `px` (which the caller
// allocated in PSRAM). False when the body is a format no decoder here handles, when it is too
// big to decode within the budget, or when the decode itself fails — all three leave the row
// its fallback glyph. Runs on app_musik_art.c's worker task, never under the LVGL lock.
bool app_art_decode(const uint8_t *data, size_t len, uint16_t *px, uint32_t dim);

// The decoders themselves, one file each. Same contract as app_art_decode(), minus the choosing.
bool app_art_jpeg_decode(const uint8_t *data, size_t len, uint16_t *px, uint32_t dim);
bool app_art_png_decode(const uint8_t *data, size_t len, uint16_t *px, uint32_t dim);
