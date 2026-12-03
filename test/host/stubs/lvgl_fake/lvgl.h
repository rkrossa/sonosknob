#pragma once
// lvgl.h — a fake, host-only stand-in for the handful of LVGL object/label/text calls
// app_marquee_label.c makes. Not a general LVGL replacement: it exists so the binding's own
// logic (which text it measures, which buffer it refeeds) can be exercised under gcc + Unity,
// the same way every other pure/impure boundary in this repo is.
//
// The one behaviour this fake must get right, because the real bug lives in it: in real LVGL,
// lv_obj_update_layout() — the call this binding already makes to force a layout pass
// synchronously (see the "Proven on-device" comment in app_marquee_label.c) — runs
// lv_label_refr_text(), which for LV_LABEL_LONG_DOT cuts the "…" into the label's OWN text
// buffer in place when it overflows the box (lv_label_set_dots(); see
// managed_components/lvgl__lvgl/src/widgets/label/lv_label.c). lv_label_get_text() is a plain
// getter, same as the real one — it only ever returns whatever update_layout() last left in
// the buffer.
#include <stdint.h>
#include <stdbool.h>

typedef struct lv_obj_t lv_obj_t;

typedef struct {
    int32_t char_w;   // fake metric: every character this wide, no kerning/ligatures
    int32_t line_h;
} lv_font_t;

typedef uint32_t lv_color_t;
typedef int32_t lv_text_flag_t;

typedef struct {
    int32_t x;
    int32_t y;
} lv_point_t;

typedef enum {
    LV_LABEL_LONG_CLIP,
    LV_LABEL_LONG_DOT,
} lv_label_long_mode_t;

#define LV_COORD_MAX 0x7FFF
#define LV_TEXT_FLAG_NONE 0
#define LV_PART_MAIN 0
#define LV_TEXT_ALIGN_LEFT 1
#define LV_TEXT_ALIGN_CENTER 2
#define LV_ALIGN_TOP_LEFT 3

lv_obj_t *lv_obj_create(lv_obj_t *parent);
lv_obj_t *lv_label_create(lv_obj_t *parent);
void lv_obj_remove_style_all(lv_obj_t *obj);
void lv_obj_set_size(lv_obj_t *obj, int32_t w, int32_t h);
void lv_obj_set_width(lv_obj_t *obj, int32_t w);
void lv_obj_set_height(lv_obj_t *obj, int32_t h);
void lv_obj_set_align(lv_obj_t *obj, int32_t align);
void lv_obj_set_pos(lv_obj_t *obj, int32_t x, int32_t y);
void lv_obj_set_style_text_font(lv_obj_t *obj, const lv_font_t *font, uint32_t part);
void lv_obj_set_style_text_color(lv_obj_t *obj, lv_color_t color, uint32_t part);
void lv_obj_set_style_text_align(lv_obj_t *obj, int32_t align, uint32_t part);
void lv_obj_update_layout(lv_obj_t *obj);
int32_t lv_obj_get_content_width(lv_obj_t *obj);
int32_t lv_obj_get_style_text_letter_space(lv_obj_t *obj, uint32_t part);
lv_color_t lv_color_hex(uint32_t hex);
int32_t lv_font_get_line_height(const lv_font_t *font);

void lv_label_set_long_mode(lv_obj_t *obj, lv_label_long_mode_t mode);
void lv_label_set_text(lv_obj_t *obj, const char *text);
char *lv_label_get_text(lv_obj_t *obj);

void lv_text_get_size(lv_point_t *size_res, const char *text, const lv_font_t *font,
                       int32_t letter_space, int32_t line_space, int32_t max_width,
                       lv_text_flag_t flag);
