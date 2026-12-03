// snap_blend.c — see snap_blend.h.
#include "snap_blend.h"

uint16_t snap_blend_pixel(uint16_t base_rgb565, uint8_t top_r, uint8_t top_g, uint8_t top_b,
                           uint8_t top_a) {
    uint8_t base_r5 = (base_rgb565 >> 11) & 0x1F;
    uint8_t base_g6 = (base_rgb565 >> 5) & 0x3F;
    uint8_t base_b5 = base_rgb565 & 0x1F;

    // Expand to 8 bit by bit replication so a round trip (alpha 0 or 255) is exact.
    uint8_t base_r8 = (uint8_t)((base_r5 << 3) | (base_r5 >> 2));
    uint8_t base_g8 = (uint8_t)((base_g6 << 2) | (base_g6 >> 4));
    uint8_t base_b8 = (uint8_t)((base_b5 << 3) | (base_b5 >> 2));

    uint16_t r8 = (uint16_t)((top_r * top_a + base_r8 * (255 - top_a) + 127) / 255);
    uint16_t g8 = (uint16_t)((top_g * top_a + base_g8 * (255 - top_a) + 127) / 255);
    uint16_t b8 = (uint16_t)((top_b * top_a + base_b8 * (255 - top_a) + 127) / 255);

    uint8_t r5 = (uint8_t)(r8 >> 3);
    uint8_t g6 = (uint8_t)(g8 >> 2);
    uint8_t b5 = (uint8_t)(b8 >> 3);
    return (uint16_t)((r5 << 11) | (g6 << 5) | b5);
}
