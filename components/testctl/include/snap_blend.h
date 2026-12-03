#pragma once
// snap_blend — pure per-pixel alpha compositing for the "snap" command (testctl.c): the room
// overlay draws on lv_layer_top(), so a snapshot of the screen alone misses it. This blends one
// ARGB8888 top-layer pixel over one RGB565 screen pixel, the way the panel's glass shows it.
// No ESP-IDF, no LVGL types: host-unit-testable (test/host/test_snap_blend.c).
#include <stdint.h>

// top_r/g/b/top_a are the straight (non-premultiplied) 8-bit channels of one ARGB8888 pixel.
// top_a == 0 returns base_rgb565 unchanged; top_a == 255 returns top_r/g/b packed to RGB565.
uint16_t snap_blend_pixel(uint16_t base_rgb565, uint8_t top_r, uint8_t top_g, uint8_t top_b,
                           uint8_t top_a);
