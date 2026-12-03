// app_demo_button.c — see app_demo_button.h.
#include "app_demo_button.h"
#include "tokens.h"
#include "fonts.h"

#define TOUCH_FLOOR 70  // CLAUDE.md's hit-area floor, even where the design draws smaller

lv_obj_t *app_pill_button_build(lv_obj_t *parent, int32_t y_offset, const char *text,
                                 lv_event_cb_t on_click) {
    lv_obj_t *btn = lv_obj_create(parent);
    lv_obj_remove_style_all(btn);
    lv_obj_set_size(btn, APP_DEMO_BUTTON_W, APP_DEMO_BUTTON_H);
    lv_obj_set_style_radius(btn, APP_DEMO_BUTTON_H / 2, 0);
    lv_obj_set_style_bg_opa(btn, LV_OPA_COVER, 0);
    lv_obj_set_style_bg_color(btn, lv_color_hex(KNOB_MESSING), 0);
    lv_obj_align(btn, LV_ALIGN_CENTER, 0, y_offset);
    lv_obj_set_clickable(btn, true);
    lv_obj_set_ext_click_area(btn, (TOUCH_FLOOR - APP_DEMO_BUTTON_H + 1) / 2);
    lv_obj_add_event_cb(btn, on_click, LV_EVENT_CLICKED, NULL);
    lv_obj_set_hidden(btn, true);

    lv_obj_t *label = lv_label_create(btn);
    lv_obj_set_style_text_font(label, &font_inter_sb_14, 0);
    lv_obj_set_style_text_color(label, lv_color_hex(KNOB_SOD), 0);
    lv_label_set_text(label, text);
    lv_obj_center(label);
    return btn;
}

lv_obj_t *app_demo_button_build(lv_obj_t *parent, int32_t y_offset, lv_event_cb_t on_click) {
    return app_pill_button_build(parent, y_offset, "Demo", on_click);
}
