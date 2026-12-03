// Host unit test for the transport glyph mapping (components/app/app_icon.c). Guards against
// the glyph naming the current state instead of the action a tap performs: PAUSE while
// playing, PLAY while paused/stopped. See app_icon.h.
#include "unity.h"
#include "app_icon.h"

void setUp(void) {}
void tearDown(void) {}

void test_glyph_is_pause_while_playing(void) {
    TEST_ASSERT_EQUAL_UINT32(APP_ICON_PAUSE, app_icon_transport_glyph(true));
}

void test_glyph_is_play_while_paused(void) {
    TEST_ASSERT_EQUAL_UINT32(APP_ICON_PLAY, app_icon_transport_glyph(false));
}

int main(void) {
    UNITY_BEGIN();
    RUN_TEST(test_glyph_is_pause_while_playing);
    RUN_TEST(test_glyph_is_play_while_paused);
    return UNITY_END();
}
