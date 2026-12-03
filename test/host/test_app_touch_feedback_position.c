// Host unit test for components/app/app_touch_feedback_apply.c's round-label positioning.
//
// The bug this guards: the control's drawn origin (where the glyph actually ends up once LVGL
// lays it out) must equal the position its screen asked for — not the position a premature
// lv_obj_get_x()/lv_obj_get_y() read back before any layout pass. See lvgl_touch_fake/lvgl.h
// for how the fake reproduces that real-LVGL timing.
#include "unity.h"
#include "app_touch_feedback_apply.h"

void setUp(void) {}
void tearDown(void) {}

// A label set_pos'd at the screen's own BACK_X/BACK_Y (e.g. app_screen_musik.c's 70,51): after
// a layout pass, the glyph itself — not just the padded ring box — must sit at that exact
// point, never shifted by -pad as a stale read-back would leave it.
void test_round_label_at_keeps_glyph_on_design_position(void) {
    lv_obj_t *label = lv_label_create(NULL);
    app_touch_feedback_round_label_at(label, 70, 51, APP_TOUCH_FEEDBACK_ROUND_PAD);
    lv_obj_update_layout(label);
    TEST_ASSERT_EQUAL_INT32(70, lv_test_touch_glyph_x(label));
    TEST_ASSERT_EQUAL_INT32(51, lv_test_touch_glyph_y(label));
}

// Group rooms mirrors the x (360 - 70 - 20 = 270), its own constant — same guard, other side.
void test_round_label_at_keeps_mirrored_glyph_on_design_position(void) {
    lv_obj_t *label = lv_label_create(NULL);
    app_touch_feedback_round_label_at(label, 270, 51, APP_TOUCH_FEEDBACK_ROUND_PAD);
    lv_obj_update_layout(label);
    TEST_ASSERT_EQUAL_INT32(270, lv_test_touch_glyph_x(label));
    TEST_ASSERT_EQUAL_INT32(51, lv_test_touch_glyph_y(label));
}

// A label aligned to CENTER with an offset (dx=0, dy=150): the glyph's centre must land at
// panel-centre + offset, regardless of pad.
void test_round_label_centered_keeps_glyph_on_design_offset(void) {
    lv_obj_t *label = lv_label_create(NULL);
    app_touch_feedback_round_label_centered(label, 0, 150, APP_TOUCH_FEEDBACK_ROUND_PAD);
    lv_obj_update_layout(label);
    int32_t pad = APP_TOUCH_FEEDBACK_ROUND_PAD;
    int32_t box = 2 * pad;  // this fake's label has no intrinsic content size — see lvgl.h
    TEST_ASSERT_EQUAL_INT32(180 + 0 - box / 2 + pad, lv_test_touch_glyph_x(label));
    TEST_ASSERT_EQUAL_INT32(180 + 150 - box / 2 + pad, lv_test_touch_glyph_y(label));
}

int main(void) {
    UNITY_BEGIN();
    RUN_TEST(test_round_label_at_keeps_glyph_on_design_position);
    RUN_TEST(test_round_label_at_keeps_mirrored_glyph_on_design_position);
    RUN_TEST(test_round_label_centered_keeps_glyph_on_design_offset);
    return UNITY_END();
}
