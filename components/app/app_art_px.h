#pragma once
// app_art_px — the three lines every art decoder would otherwise write for itself: packing a
// pixel into the panel's RGB565, mapping a thumbnail pixel back to its source pixel, and
// laying a source pixel over the row's background colour. Header-only and pure, so the JPEG
// path (per MCU, as TJpgDec streams) and the PNG path (per unfiltered row) share one rule
// rather than two that agree today.
#include <stdint.h>

static inline uint16_t app_art_rgb565(uint8_t r, uint8_t g, uint8_t b) {
    return (uint16_t)(((r & 0xF8) << 8) | ((g & 0xFC) << 3) | (b >> 3));
}

// Which source pixel thumbnail pixel `dst` reads: nearest neighbour, no interpolation. At
// 34x34 (APP_MUSIK_ART_DIM) against a few hundred source pixels, a box filter would cost a
// full-image pass to produce a difference no one can see at this size.
static inline uint32_t app_art_src_index(uint32_t dst, uint32_t dst_dim, uint32_t src_dim) {
    return dst * src_dim / dst_dim;
}

// `src` over `bg` at alpha `a`. A logo with a transparent border must land on the art box's own
// colour (app_screen_musik.c's KNOB_SKAAL), not on black, or every PNG grows a dark frame.
static inline uint8_t app_art_over(uint8_t src, uint8_t bg, uint8_t a) {
    return (uint8_t)(((uint32_t)src * a + (uint32_t)bg * (255u - a) + 127u) / 255u);
}
