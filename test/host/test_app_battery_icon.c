// Host unit tests for components/app/app_battery_icon.c — which of the six states
// (docs/design/figma/10-battery-icon.png) is drawn, given a level and a cable state.
#include "unity.h"
#include "app_battery_icon.h"

void setUp(void) {}
void tearDown(void) {}

void test_low_detached(void) {
    app_battery_icon_state_t s = app_battery_icon_state(POWER_BATTERY_LOW, false);
    TEST_ASSERT_EQUAL(1, s.segments_lit);
    TEST_ASSERT_FALSE(s.bolt_shown);
}

void test_low_attached(void) {
    app_battery_icon_state_t s = app_battery_icon_state(POWER_BATTERY_LOW, true);
    TEST_ASSERT_EQUAL(1, s.segments_lit);
    TEST_ASSERT_TRUE(s.bolt_shown);
}

void test_medium_detached(void) {
    app_battery_icon_state_t s = app_battery_icon_state(POWER_BATTERY_MEDIUM, false);
    TEST_ASSERT_EQUAL(2, s.segments_lit);
    TEST_ASSERT_FALSE(s.bolt_shown);
}

void test_medium_attached(void) {
    app_battery_icon_state_t s = app_battery_icon_state(POWER_BATTERY_MEDIUM, true);
    TEST_ASSERT_EQUAL(2, s.segments_lit);
    TEST_ASSERT_TRUE(s.bolt_shown);
}

void test_full_detached(void) {
    app_battery_icon_state_t s = app_battery_icon_state(POWER_BATTERY_FULL, false);
    TEST_ASSERT_EQUAL(3, s.segments_lit);
    TEST_ASSERT_FALSE(s.bolt_shown);
}

void test_full_attached(void) {
    app_battery_icon_state_t s = app_battery_icon_state(POWER_BATTERY_FULL, true);
    TEST_ASSERT_EQUAL(3, s.segments_lit);
    TEST_ASSERT_TRUE(s.bolt_shown);
}

int main(void) {
    UNITY_BEGIN();
    RUN_TEST(test_low_detached);
    RUN_TEST(test_low_attached);
    RUN_TEST(test_medium_detached);
    RUN_TEST(test_medium_attached);
    RUN_TEST(test_full_detached);
    RUN_TEST(test_full_attached);
    return UNITY_END();
}
