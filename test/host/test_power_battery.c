// Host unit tests for components/power/power_battery.c — the measured Low/Medium/Full split
// (README item 11), off the 2026-12-03 lit-display discharge run (thirds at 1907/1792 mV,
// power_battery.h) plus the hysteresis band each threshold carries.
#include "unity.h"
#include "power_battery.h"

void setUp(void) {}
void tearDown(void) {}

// ---- FULL threshold (1907 mV), band 1882-1932 ----

void test_above_full_band_is_full(void) {
    TEST_ASSERT_EQUAL(POWER_BATTERY_FULL, power_battery_level(1933, POWER_BATTERY_MEDIUM));
}

void test_below_full_band_is_medium(void) {
    TEST_ASSERT_EQUAL(POWER_BATTERY_MEDIUM, power_battery_level(1881, POWER_BATTERY_FULL));
}

void test_full_band_upper_edge_holds_previous_medium(void) {
    TEST_ASSERT_EQUAL(POWER_BATTERY_MEDIUM, power_battery_level(1932, POWER_BATTERY_MEDIUM));
}

void test_full_band_lower_edge_holds_previous_full(void) {
    TEST_ASSERT_EQUAL(POWER_BATTERY_FULL, power_battery_level(1882, POWER_BATTERY_FULL));
}

void test_full_band_middle_holds_previous_full(void) {
    TEST_ASSERT_EQUAL(POWER_BATTERY_FULL, power_battery_level(1907, POWER_BATTERY_FULL));
}

void test_full_band_middle_holds_previous_medium(void) {
    TEST_ASSERT_EQUAL(POWER_BATTERY_MEDIUM, power_battery_level(1907, POWER_BATTERY_MEDIUM));
}

// ---- MEDIUM threshold (1792 mV), band 1767-1817 ----

void test_above_medium_band_is_medium(void) {
    TEST_ASSERT_EQUAL(POWER_BATTERY_MEDIUM, power_battery_level(1818, POWER_BATTERY_LOW));
}

void test_below_medium_band_is_low(void) {
    TEST_ASSERT_EQUAL(POWER_BATTERY_LOW, power_battery_level(1766, POWER_BATTERY_MEDIUM));
}

void test_medium_band_upper_edge_holds_previous_low(void) {
    TEST_ASSERT_EQUAL(POWER_BATTERY_LOW, power_battery_level(1817, POWER_BATTERY_LOW));
}

void test_medium_band_lower_edge_holds_previous_medium(void) {
    TEST_ASSERT_EQUAL(POWER_BATTERY_MEDIUM, power_battery_level(1767, POWER_BATTERY_MEDIUM));
}

void test_medium_band_middle_holds_previous_medium(void) {
    TEST_ASSERT_EQUAL(POWER_BATTERY_MEDIUM, power_battery_level(1792, POWER_BATTERY_MEDIUM));
}

void test_medium_band_middle_holds_previous_low(void) {
    TEST_ASSERT_EQUAL(POWER_BATTERY_LOW, power_battery_level(1792, POWER_BATTERY_LOW));
}

// ---- Oscillation guard: +/-20 mV across a threshold (inside the 25 mV band) never flips ----

void test_oscillation_across_full_threshold_never_changes_answer(void) {
    power_battery_level_t level = POWER_BATTERY_FULL;
    level = power_battery_level(1907 + 20, level);
    TEST_ASSERT_EQUAL(POWER_BATTERY_FULL, level);
    level = power_battery_level(1907 - 20, level);
    TEST_ASSERT_EQUAL(POWER_BATTERY_FULL, level);
    level = power_battery_level(1907 + 20, level);
    TEST_ASSERT_EQUAL(POWER_BATTERY_FULL, level);
}

void test_oscillation_across_medium_threshold_never_changes_answer(void) {
    power_battery_level_t level = POWER_BATTERY_MEDIUM;
    level = power_battery_level(1792 + 20, level);
    TEST_ASSERT_EQUAL(POWER_BATTERY_MEDIUM, level);
    level = power_battery_level(1792 - 20, level);
    TEST_ASSERT_EQUAL(POWER_BATTERY_MEDIUM, level);
    level = power_battery_level(1792 + 20, level);
    TEST_ASSERT_EQUAL(POWER_BATTERY_MEDIUM, level);
}

int main(void) {
    UNITY_BEGIN();
    RUN_TEST(test_above_full_band_is_full);
    RUN_TEST(test_below_full_band_is_medium);
    RUN_TEST(test_full_band_upper_edge_holds_previous_medium);
    RUN_TEST(test_full_band_lower_edge_holds_previous_full);
    RUN_TEST(test_full_band_middle_holds_previous_full);
    RUN_TEST(test_full_band_middle_holds_previous_medium);
    RUN_TEST(test_above_medium_band_is_medium);
    RUN_TEST(test_below_medium_band_is_low);
    RUN_TEST(test_medium_band_upper_edge_holds_previous_low);
    RUN_TEST(test_medium_band_lower_edge_holds_previous_medium);
    RUN_TEST(test_medium_band_middle_holds_previous_medium);
    RUN_TEST(test_medium_band_middle_holds_previous_low);
    RUN_TEST(test_oscillation_across_full_threshold_never_changes_answer);
    RUN_TEST(test_oscillation_across_medium_threshold_never_changes_answer);
    return UNITY_END();
}
