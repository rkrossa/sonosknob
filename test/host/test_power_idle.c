// Host unit tests for components/power/power_idle.c — the level decision across both power
// sources and every threshold, and the swallow rule.
#include "unity.h"
#include "power_idle.h"

void setUp(void) {}
void tearDown(void) {}

// ---- battery: dim after 15 s, dark 15 s later ----

void test_battery_lit_before_dim_threshold(void) {
    TEST_ASSERT_EQUAL(POWER_IDLE_LIT,
        power_idle_decide(POWER_IDLE_BATTERY_DIM_MS - 1, false, POWER_IDLE_LIT));
}

void test_battery_dim_at_threshold(void) {
    TEST_ASSERT_EQUAL(POWER_IDLE_DIM,
        power_idle_decide(POWER_IDLE_BATTERY_DIM_MS, false, POWER_IDLE_LIT));
}

void test_battery_still_dim_just_before_dark(void) {
    TEST_ASSERT_EQUAL(POWER_IDLE_DIM,
        power_idle_decide(POWER_IDLE_BATTERY_DARK_MS - 1, false, POWER_IDLE_DIM));
}

void test_battery_dark_at_threshold(void) {
    TEST_ASSERT_EQUAL(POWER_IDLE_DARK,
        power_idle_decide(POWER_IDLE_BATTERY_DARK_MS, false, POWER_IDLE_DIM));
}

void test_battery_dark_stays_dark_much_later(void) {
    TEST_ASSERT_EQUAL(POWER_IDLE_DARK,
        power_idle_decide(POWER_IDLE_BATTERY_DARK_MS * 10, false, POWER_IDLE_DARK));
}

// ---- cable: dim after 60 s, dark 60 s later (four times the battery's patience) ----

void test_cable_lit_before_dim_threshold(void) {
    TEST_ASSERT_EQUAL(POWER_IDLE_LIT,
        power_idle_decide(POWER_IDLE_CABLE_DIM_MS - 1, true, POWER_IDLE_LIT));
}

void test_cable_dim_at_threshold(void) {
    TEST_ASSERT_EQUAL(POWER_IDLE_DIM,
        power_idle_decide(POWER_IDLE_CABLE_DIM_MS, true, POWER_IDLE_LIT));
}

void test_cable_still_dim_just_before_dark(void) {
    TEST_ASSERT_EQUAL(POWER_IDLE_DIM,
        power_idle_decide(POWER_IDLE_CABLE_DARK_MS - 1, true, POWER_IDLE_DIM));
}

void test_cable_dark_at_threshold(void) {
    TEST_ASSERT_EQUAL(POWER_IDLE_DARK,
        power_idle_decide(POWER_IDLE_CABLE_DARK_MS, true, POWER_IDLE_DIM));
}

void test_cable_dark_stays_dark_much_later(void) {
    TEST_ASSERT_EQUAL(POWER_IDLE_DARK,
        power_idle_decide(POWER_IDLE_CABLE_DARK_MS * 10, true, POWER_IDLE_DARK));
}

void test_cable_dim_well_past_battery_dark_threshold(void) {
    // Four times the battery's patience is the whole point: past the point battery would be
    // DARK, the cable is still only DIM.
    TEST_ASSERT_EQUAL(POWER_IDLE_DIM,
        power_idle_decide(POWER_IDLE_CABLE_DIM_MS + 1, true, POWER_IDLE_DIM));
}

// ---- activity resets to LIT regardless of current level ----

void test_zero_elapsed_is_lit_even_from_dark(void) {
    TEST_ASSERT_EQUAL(POWER_IDLE_LIT, power_idle_decide(0, false, POWER_IDLE_DARK));
}

void test_zero_elapsed_is_lit_even_from_dim_on_cable(void) {
    TEST_ASSERT_EQUAL(POWER_IDLE_LIT, power_idle_decide(0, true, POWER_IDLE_DIM));
}

// ---- swallow: DARK is the only level that ever swallows. On battery it means the MCU is
// actually asleep, so whichever input woke it is swallowed, detent included. On the cable it is
// just a dark but awake panel, so the two inputs part company: a detent is reversible, visible
// and quiet and always applies; a tap commits something, so the first one after dark only lights
// the display — a second tap, now at LIT, applies normally (ordinary LIT-never-swallows below). ----

void test_lit_does_not_swallow_on_battery(void) {
    TEST_ASSERT_FALSE(power_idle_swallows_input(POWER_IDLE_LIT, false, POWER_IDLE_INPUT_DETENT));
    TEST_ASSERT_FALSE(power_idle_swallows_input(POWER_IDLE_LIT, false, POWER_IDLE_INPUT_TAP));
}

void test_dim_does_not_swallow_on_battery(void) {
    TEST_ASSERT_FALSE(power_idle_swallows_input(POWER_IDLE_DIM, false, POWER_IDLE_INPUT_DETENT));
    TEST_ASSERT_FALSE(power_idle_swallows_input(POWER_IDLE_DIM, false, POWER_IDLE_INPUT_TAP));
}

void test_dark_swallows_either_kind_on_battery(void) {
    // Actual sleep: whichever input woke it is swallowed, detent included.
    TEST_ASSERT_TRUE(power_idle_swallows_input(POWER_IDLE_DARK, false, POWER_IDLE_INPUT_DETENT));
    TEST_ASSERT_TRUE(power_idle_swallows_input(POWER_IDLE_DARK, false, POWER_IDLE_INPUT_TAP));
}

void test_lit_does_not_swallow_on_cable(void) {
    TEST_ASSERT_FALSE(power_idle_swallows_input(POWER_IDLE_LIT, true, POWER_IDLE_INPUT_DETENT));
    TEST_ASSERT_FALSE(power_idle_swallows_input(POWER_IDLE_LIT, true, POWER_IDLE_INPUT_TAP));
}

void test_dim_does_not_swallow_on_cable(void) {
    TEST_ASSERT_FALSE(power_idle_swallows_input(POWER_IDLE_DIM, true, POWER_IDLE_INPUT_DETENT));
    TEST_ASSERT_FALSE(power_idle_swallows_input(POWER_IDLE_DIM, true, POWER_IDLE_INPUT_TAP));
}

void test_dark_cable_detent_applies(void) {
    TEST_ASSERT_FALSE(power_idle_swallows_input(POWER_IDLE_DARK, true, POWER_IDLE_INPUT_DETENT));
}

void test_dark_cable_tap_only_lights(void) {
    TEST_ASSERT_TRUE(power_idle_swallows_input(POWER_IDLE_DARK, true, POWER_IDLE_INPUT_TAP));
}

void test_second_tap_once_lit_again_applies(void) {
    // The first tap's own side effect is the level leaving DARK (handled by power_idle_decide /
    // the sleep-side idle clock reset) — by the time a second tap arrives at LIT, this is just
    // the ordinary "LIT never swallows" rule.
    TEST_ASSERT_FALSE(power_idle_swallows_input(POWER_IDLE_LIT, true, POWER_IDLE_INPUT_TAP));
}

int main(void) {
    UNITY_BEGIN();
    RUN_TEST(test_battery_lit_before_dim_threshold);
    RUN_TEST(test_battery_dim_at_threshold);
    RUN_TEST(test_battery_still_dim_just_before_dark);
    RUN_TEST(test_battery_dark_at_threshold);
    RUN_TEST(test_battery_dark_stays_dark_much_later);
    RUN_TEST(test_cable_lit_before_dim_threshold);
    RUN_TEST(test_cable_dim_at_threshold);
    RUN_TEST(test_cable_still_dim_just_before_dark);
    RUN_TEST(test_cable_dark_at_threshold);
    RUN_TEST(test_cable_dark_stays_dark_much_later);
    RUN_TEST(test_cable_dim_well_past_battery_dark_threshold);
    RUN_TEST(test_zero_elapsed_is_lit_even_from_dark);
    RUN_TEST(test_zero_elapsed_is_lit_even_from_dim_on_cable);
    RUN_TEST(test_lit_does_not_swallow_on_battery);
    RUN_TEST(test_dim_does_not_swallow_on_battery);
    RUN_TEST(test_dark_swallows_either_kind_on_battery);
    RUN_TEST(test_lit_does_not_swallow_on_cable);
    RUN_TEST(test_dim_does_not_swallow_on_cable);
    RUN_TEST(test_dark_cable_detent_applies);
    RUN_TEST(test_dark_cable_tap_only_lights);
    RUN_TEST(test_second_tap_once_lit_again_applies);
    return UNITY_END();
}
