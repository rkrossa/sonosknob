// lvgl_touch_fake.c — see lvgl.h in this directory.
#include "lvgl.h"
#include <stdlib.h>

typedef enum { POS_NONE, POS_SET, POS_ALIGN } pos_kind_t;

struct lv_obj_t {
    int32_t pad;
    pos_kind_t kind;
    int32_t a, b;        // set_pos: x,y. align: dx,dy.
    bool laid_out;
    int32_t coords_x, coords_y;  // only valid once laid_out
};

lv_obj_t *lv_label_create(lv_obj_t *parent) {
    (void)parent;
    return calloc(1, sizeof(lv_obj_t));
}

void lv_obj_set_style_border_width(lv_obj_t *obj, int32_t w, uint32_t state) {
    (void)obj; (void)w; (void)state;
}
void lv_obj_set_style_border_color(lv_obj_t *obj, lv_color_t color, uint32_t state) {
    (void)obj; (void)color; (void)state;
}
void lv_obj_set_style_border_opa(lv_obj_t *obj, int32_t opa, uint32_t state) {
    (void)obj; (void)opa; (void)state;
}
void lv_obj_set_style_bg_opa(lv_obj_t *obj, int32_t opa, uint32_t state) {
    (void)obj; (void)opa; (void)state;
}
void lv_obj_set_style_bg_color(lv_obj_t *obj, lv_color_t color, uint32_t state) {
    (void)obj; (void)color; (void)state;
}

void lv_obj_set_style_pad_all(lv_obj_t *obj, int32_t pad, uint32_t part) {
    (void)part;
    obj->pad = pad;
}

void lv_obj_set_style_radius(lv_obj_t *obj, int32_t radius, uint32_t part) {
    (void)obj; (void)radius; (void)part;
}

void lv_obj_set_pos(lv_obj_t *obj, int32_t x, int32_t y) {
    obj->kind = POS_SET;
    obj->a = x;
    obj->b = y;
    obj->laid_out = false;  // real LVGL: coords stay stale until the next layout pass
}

void lv_obj_align(lv_obj_t *obj, int32_t align, int32_t dx, int32_t dy) {
    (void)align;  // this fake only ever sees LV_ALIGN_CENTER, as app_touch_feedback_apply.c uses
    obj->kind = POS_ALIGN;
    obj->a = dx;
    obj->b = dy;
    obj->laid_out = false;
}

int32_t lv_obj_get_x(lv_obj_t *obj) { return obj->laid_out ? obj->coords_x : 0; }
int32_t lv_obj_get_y(lv_obj_t *obj) { return obj->laid_out ? obj->coords_y : 0; }

lv_color_t lv_color_hex(uint32_t hex) { return hex; }

void lv_obj_update_layout(lv_obj_t *obj) {
    int32_t box = 2 * obj->pad;  // no intrinsic content size in this fake — see lvgl.h
    switch (obj->kind) {
        case POS_SET:
            obj->coords_x = obj->a;
            obj->coords_y = obj->b;
            break;
        case POS_ALIGN: {
            int32_t center = LV_TEST_PANEL_DIA / 2;
            obj->coords_x = center + obj->a - box / 2;
            obj->coords_y = center + obj->b - box / 2;
            break;
        }
        case POS_NONE:
            obj->coords_x = 0;
            obj->coords_y = 0;
            break;
    }
    obj->laid_out = true;
}

int32_t lv_test_touch_glyph_x(lv_obj_t *obj) {
    return (obj->laid_out ? obj->coords_x : 0) + obj->pad;
}
int32_t lv_test_touch_glyph_y(lv_obj_t *obj) {
    return (obj->laid_out ? obj->coords_y : 0) + obj->pad;
}
