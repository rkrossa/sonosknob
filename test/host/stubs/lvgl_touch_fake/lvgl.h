#pragma once
// lvgl.h — a fake, host-only stand-in for the handful of LVGL object/style calls
// app_touch_feedback_apply.c makes. Not a general LVGL replacement (see lvgl_fake/ for the
// marquee binding's own fake, which this one does not share — different bindings, different
// slices of LVGL).
//
// The one behaviour this fake must get right, because the real bug lived in it: in real LVGL
// (managed_components/lvgl__lvgl/src/core/lv_obj_pos.c), lv_obj_get_x()/lv_obj_get_y() read
// obj->coords, which lv_obj_set_pos()/lv_obj_align() mark dirty but do NOT recompute — only a
// layout pass (lv_obj_update_layout(), or the async layout timer) does. Before that pass,
// get_x()/get_y() return whatever coords last held (0 for a freshly created object). This fake
// mirrors that: set_pos/align only record what the caller asked for; get_x/get_y answer from
// obj->coords, which only lv_obj_update_layout() resolves.
#include <stdint.h>
#include <stdbool.h>

typedef struct lv_obj_t lv_obj_t;
typedef uint32_t lv_color_t;

#define LV_STATE_PRESSED 1
#define LV_OPA_COVER 255
#define LV_RADIUS_CIRCLE 0x7FFF
#define LV_ALIGN_CENTER 9

// Fixed panel size for this fake's CENTER-alignment math — matches the real 360x360 glass
// (tokens.h's HUD_PANEL_DIA), not re-derived from it since this fake never includes tokens.h.
#define LV_TEST_PANEL_DIA 360

lv_obj_t *lv_label_create(lv_obj_t *parent);

void lv_obj_set_style_border_width(lv_obj_t *obj, int32_t w, uint32_t state);
void lv_obj_set_style_border_color(lv_obj_t *obj, lv_color_t color, uint32_t state);
void lv_obj_set_style_border_opa(lv_obj_t *obj, int32_t opa, uint32_t state);
void lv_obj_set_style_bg_opa(lv_obj_t *obj, int32_t opa, uint32_t state);
void lv_obj_set_style_bg_color(lv_obj_t *obj, lv_color_t color, uint32_t state);
void lv_obj_set_style_pad_all(lv_obj_t *obj, int32_t pad, uint32_t part);
void lv_obj_set_style_radius(lv_obj_t *obj, int32_t radius, uint32_t part);

void lv_obj_set_pos(lv_obj_t *obj, int32_t x, int32_t y);
void lv_obj_align(lv_obj_t *obj, int32_t align, int32_t dx, int32_t dy);

// Reads obj->coords — stale (0) until lv_obj_update_layout() runs. This is the real LVGL
// behaviour the bug depended on; see the file header.
int32_t lv_obj_get_x(lv_obj_t *obj);
int32_t lv_obj_get_y(lv_obj_t *obj);

lv_color_t lv_color_hex(uint32_t hex);

// Resolves whatever lv_obj_set_pos()/lv_obj_align() last recorded, plus the content box grown
// by pad, into obj->coords — the one thing a real layout pass does that this fake needs.
void lv_obj_update_layout(lv_obj_t *obj);

// Test-only: the glyph's own top-left, independent of how the padded box ended up positioned.
// A real glyph sits inset by `pad` inside its padded box on every side, so this is
// coords + pad — the thing the bug report calls "drawn origin".
int32_t lv_test_touch_glyph_x(lv_obj_t *obj);
int32_t lv_test_touch_glyph_y(lv_obj_t *obj);
