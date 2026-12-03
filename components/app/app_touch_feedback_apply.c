// app_touch_feedback_apply.c — see app_touch_feedback_apply.h.
#include "app_touch_feedback_apply.h"
#include "tokens.h"

void app_touch_feedback_ring(lv_obj_t *obj) {
    lv_obj_set_style_border_width(obj, 2, LV_STATE_PRESSED);
    lv_obj_set_style_border_color(obj, lv_color_hex(KNOB_SOLBRAENDT), LV_STATE_PRESSED);
    lv_obj_set_style_border_opa(obj, LV_OPA_COVER, LV_STATE_PRESSED);
    lv_obj_set_style_bg_opa(obj, LV_OPA_COVER, LV_STATE_PRESSED);
    lv_obj_set_style_bg_color(obj, lv_color_hex(KNOB_GLOD), LV_STATE_PRESSED);
}

void app_touch_feedback_invert(lv_obj_t *obj, uint32_t color) {
    lv_obj_set_style_bg_color(obj, lv_color_hex(color), LV_STATE_PRESSED);
}

static void round_label_style(lv_obj_t *label, int32_t pad) {
    lv_obj_set_style_pad_all(label, pad, 0);
    lv_obj_set_style_radius(label, LV_RADIUS_CIRCLE, 0);
    app_touch_feedback_ring(label);
}

void app_touch_feedback_round_label_at(lv_obj_t *label, int32_t x, int32_t y, int32_t pad) {
    round_label_style(label, pad);
    lv_obj_set_pos(label, x - pad, y - pad);
}

void app_touch_feedback_round_label_centered(lv_obj_t *label, int32_t dx, int32_t dy, int32_t pad) {
    round_label_style(label, pad);
    lv_obj_align(label, LV_ALIGN_CENTER, dx, dy);
}
