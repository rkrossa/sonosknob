// Host unit tests for components/app/app_touch_feedback.c's pure part: which of the sheet's
// three styles (docs/design/figma/09-touch-feedback.png) each named control gets. One rule per
// control, never a fourth style.
#include "unity.h"
#include "app_touch_feedback.h"

void setUp(void) {}
void tearDown(void) {}

// The transport disc is the one control that inverts solid, not ring+fill — see
// app_screen_now_playing_controls.c:54, the precedent this module factors.
void test_disc_is_invert(void) {
    TEST_ASSERT_EQUAL(APP_TOUCH_INVERT, app_touch_feedback_variant(APP_TOUCH_CTRL_DISC));
}

// Round glyph controls: previous, next, back, music shortcut, volume shortcut.
void test_round_glyph_controls_are_ring(void) {
    TEST_ASSERT_EQUAL(APP_TOUCH_RING, app_touch_feedback_variant(APP_TOUCH_CTRL_PREV));
    TEST_ASSERT_EQUAL(APP_TOUCH_RING, app_touch_feedback_variant(APP_TOUCH_CTRL_NEXT));
    TEST_ASSERT_EQUAL(APP_TOUCH_RING, app_touch_feedback_variant(APP_TOUCH_CTRL_BACK));
    TEST_ASSERT_EQUAL(APP_TOUCH_RING, app_touch_feedback_variant(APP_TOUCH_CTRL_MUSIC_SHORTCUT));
    TEST_ASSERT_EQUAL(APP_TOUCH_RING, app_touch_feedback_variant(APP_TOUCH_CTRL_VOLUME_SHORTCUT));
}

// Row/card controls: room checkbox row, music service row, play-music row, room selector,
// selected volume target, apply group (the sheet's twelfth control — already brass at rest,
// same rule, not a fourth style).
void test_row_card_controls_are_ring(void) {
    TEST_ASSERT_EQUAL(APP_TOUCH_RING, app_touch_feedback_variant(APP_TOUCH_CTRL_ROOM_CHECKBOX_ROW));
    TEST_ASSERT_EQUAL(APP_TOUCH_RING, app_touch_feedback_variant(APP_TOUCH_CTRL_MUSIC_SERVICE_ROW));
    TEST_ASSERT_EQUAL(APP_TOUCH_RING, app_touch_feedback_variant(APP_TOUCH_CTRL_PLAY_MUSIC_ROW));
    TEST_ASSERT_EQUAL(APP_TOUCH_RING, app_touch_feedback_variant(APP_TOUCH_CTRL_ROOM_SELECTOR));
    TEST_ASSERT_EQUAL(APP_TOUCH_RING,
                       app_touch_feedback_variant(APP_TOUCH_CTRL_SELECTED_VOLUME_TARGET));
    TEST_ASSERT_EQUAL(APP_TOUCH_RING, app_touch_feedback_variant(APP_TOUCH_CTRL_APPLY_GROUP));
}

// Every control up to COUNT resolves to one of the three known styles — never an unmapped
// (accidentally fourth) style. Guards against a control added to the enum but not the switch.
void test_every_control_has_exactly_one_known_variant(void) {
    for (int i = 0; i < APP_TOUCH_CTRL_COUNT; i++) {
        app_touch_variant_t v = app_touch_feedback_variant((app_touch_control_t)i);
        TEST_ASSERT_TRUE(v == APP_TOUCH_RING || v == APP_TOUCH_INVERT);
    }
}

int main(void) {
    UNITY_BEGIN();
    RUN_TEST(test_disc_is_invert);
    RUN_TEST(test_round_glyph_controls_are_ring);
    RUN_TEST(test_row_card_controls_are_ring);
    RUN_TEST(test_every_control_has_exactly_one_known_variant);
    return UNITY_END();
}
