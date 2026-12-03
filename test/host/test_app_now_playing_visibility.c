// Host unit tests for components/app/app_now_playing_visibility.c.
#include "unity.h"
#include "app_now_playing_visibility.h"

void setUp(void) {}
void tearDown(void) {}

void test_no_rooms_hides_controls(void) {
    TEST_ASSERT_FALSE(app_now_playing_controls_visible(0));
}

void test_one_room_shows_controls(void) {
    TEST_ASSERT_TRUE(app_now_playing_controls_visible(1));
}

void test_several_rooms_shows_controls(void) {
    TEST_ASSERT_TRUE(app_now_playing_controls_visible(5));
}

void test_loading_while_waking_shows_waking_up(void) {
    TEST_ASSERT_EQUAL_STRING("Waking up…",
                              app_now_playing_empty_title(APP_LIST_LOADING, true));
}

void test_loading_on_cold_boot_shows_looking_for_speakers(void) {
    TEST_ASSERT_EQUAL_STRING("Looking for speakers",
                              app_now_playing_empty_title(APP_LIST_LOADING, false));
}

void test_empty_shows_no_speakers(void) {
    TEST_ASSERT_EQUAL_STRING("No speakers", app_now_playing_empty_title(APP_LIST_EMPTY, false));
}

void test_empty_while_waking_still_shows_no_speakers(void) {
    // Can't actually happen (waking forces LOADING until the refresh lands), but `waking` must
    // not override an answer that already came back empty.
    TEST_ASSERT_EQUAL_STRING("No speakers", app_now_playing_empty_title(APP_LIST_EMPTY, true));
}

int main(void) {
    UNITY_BEGIN();
    RUN_TEST(test_no_rooms_hides_controls);
    RUN_TEST(test_one_room_shows_controls);
    RUN_TEST(test_several_rooms_shows_controls);
    RUN_TEST(test_loading_while_waking_shows_waking_up);
    RUN_TEST(test_loading_on_cold_boot_shows_looking_for_speakers);
    RUN_TEST(test_empty_shows_no_speakers);
    RUN_TEST(test_empty_while_waking_still_shows_no_speakers);
    return UNITY_END();
}
