#pragma once
// lvgl.h — a fake, host-only stand-in for the one real thing the safe-circle guard needs: the
// ACTUAL compiled glyph tables inside components/ui/fonts/font_muli_*.c (real advance widths
// from the font the device draws, not an approximated char width). This is not a general LVGL
// replacement (see test/host/stubs/lvgl_fake for that): it replicates, field-for-field, the
// real LVGL 9 struct layouts those generated font files are built against
// (managed_components/lvgl__lvgl/include/lvgl/font/lv_font.h and lv_font_fmt_txt.h, the
// LV_FONT_FMT_TXT_LARGE == 0 / bitfield variant, which is this project's default — no
// CONFIG_LV_FONT_FMT_TXT_LARGE override exists in sdkconfig.defaults) so that compiling the
// unmodified font_muli_*.c files against this header instead produces a binary-compatible
// lv_font_t whose ->dsc the test/host/stubs/font_metrics/font_metrics.c reader can walk.
//
// Never grows into a real LVGL stand-in: font_muli_*.c files only need these type definitions
// (they just build static data tables plus one exported lv_font_t), so nothing else is here.
#include <stdint.h>
#include <stdbool.h>
#include <stddef.h>

#define LV_LVGL_H_INCLUDE_SIMPLE 1
#define LVGL_VERSION_MAJOR 9
#define LV_VERSION_CHECK(a, b, c) 1
#define LV_ATTRIBUTE_LARGE_CONST

typedef enum {
    LV_FONT_SUBPX_NONE,
    LV_FONT_SUBPX_HOR,
    LV_FONT_SUBPX_VER,
    LV_FONT_SUBPX_BOTH,
} lv_font_subpx_t;

typedef enum {
    LV_FONT_FMT_TXT_CMAP_FORMAT0_FULL,
    LV_FONT_FMT_TXT_CMAP_SPARSE_FULL,
    LV_FONT_FMT_TXT_CMAP_FORMAT0_TINY,
    LV_FONT_FMT_TXT_CMAP_SPARSE_TINY,
} lv_font_fmt_txt_cmap_type_t;

// lv_font.h's lv_font_glyph_dsc_t, lv_draw_buf_t — only ever referenced as pointer types by
// the structs below (font_muli_*.c never names their fields), so left opaque.
typedef struct lv_font_glyph_dsc_t lv_font_glyph_dsc_t;
typedef struct lv_draw_buf_t lv_draw_buf_t;

// lv_font_fmt_txt.h's lv_font_fmt_txt_glyph_dsc_t, LV_FONT_FMT_TXT_LARGE == 0 variant —
// field order/widths must match exactly: this is what gives adv_w its real, non-approximated
// value (8.4 fixed point, real_px = (adv_w + 8) >> 4, same rounding lv_font_fmt_txt.c uses).
typedef struct {
    uint32_t bitmap_index : 20;
    uint32_t adv_w : 12;
    uint8_t box_w;
    uint8_t box_h;
    int8_t ofs_x;
    int8_t ofs_y;
} lv_font_fmt_txt_glyph_dsc_t;

typedef struct {
    uint32_t range_start;
    uint16_t range_length;
    uint16_t glyph_id_start;
    const uint16_t *unicode_list;
    const void *glyph_id_ofs_list;
    uint16_t list_length;
    lv_font_fmt_txt_cmap_type_t type;
} lv_font_fmt_txt_cmap_t;

typedef struct {
    const void *glyph_ids;
    const int8_t *values;
    uint32_t pair_cnt : 30;
    uint32_t glyph_ids_size : 2;
} lv_font_fmt_txt_kern_pair_t;

typedef struct {
    const int8_t *class_pair_values;
    const uint8_t *left_class_mapping;
    const uint8_t *right_class_mapping;
    uint8_t left_class_cnt;
    uint8_t right_class_cnt;
} lv_font_fmt_txt_kern_classes_t;

typedef struct {
    const uint8_t *glyph_bitmap;
    const lv_font_fmt_txt_glyph_dsc_t *glyph_dsc;
    const lv_font_fmt_txt_cmap_t *cmaps;
    const void *kern_dsc;
    uint16_t kern_scale;
    uint16_t cmap_num;
    uint8_t bpp : 4;
    uint8_t kern_classes : 1;
    uint8_t bitmap_format : 2;
    bool are_glyphs_dynamic_loaded;
} lv_font_fmt_txt_dsc_t;

// lv_font.h's struct _lv_font_t — field order matters (it's aggregate-initialised
// positionally by name in font_muli_*.c, so order doesn't actually matter for those
// designated initialisers, but types/widths do for binary-identical layout).
typedef struct lv_font_t {
    const void *dsc;
    const struct lv_font_t *fallback;
    void *user_data;
    bool (*get_glyph_dsc)(const struct lv_font_t *font, lv_font_glyph_dsc_t *dsc_out,
                          uint32_t letter, uint32_t letter_next);
    const void *(*get_glyph_bitmap)(lv_font_glyph_dsc_t *g_dsc, lv_draw_buf_t *draw_buf);
    void (*release_glyph)(const struct lv_font_t *font, lv_font_glyph_dsc_t *g_dsc);
    int32_t line_height;
    int32_t base_line;
    int32_t cap_height;
    int32_t x_height;
    uint8_t subpx : 2;
    uint8_t kerning : 1;
    uint8_t static_bitmap : 1;
    int8_t underline_position;
    int8_t underline_thickness;
} lv_font_t;

// Only ever address-taken (never called) by font_muli_*.c's static initialisers — the real
// lookup this guard needs is font_metrics.c's own, driven off the real dsc tables.
bool lv_font_get_glyph_dsc_fmt_txt(const lv_font_t *font, lv_font_glyph_dsc_t *dsc_out,
                                   uint32_t letter, uint32_t letter_next);
const void *lv_font_get_bitmap_fmt_txt(lv_font_glyph_dsc_t *g_dsc, lv_draw_buf_t *draw_buf);
