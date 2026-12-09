// Host unit tests for components/power/power_deep.c — the battery-dark escalation from light
// sleep to deep sleep.
#include "unity.h"
#include "power_deep.h"

void setUp(void) {}
void tearDown(void) {}

void test_gpio_wake_never_goes_deep(void) {
    power_deep_result_t r = power_deep_decide(POWER_DEEP_WAKE_GPIO,
                                               POWER_DEEP_SLEEP_AFTER_MS * 10, 5000);
    TEST_ASSERT_FALSE(r.deep_sleep);
}

void test_gpio_wake_resets_dark_stretch(void) {
    power_deep_result_t r = power_deep_decide(POWER_DEEP_WAKE_GPIO,
                                               POWER_DEEP_SLEEP_AFTER_MS - 1, 5000);
    TEST_ASSERT_EQUAL_UINT32(0, r.dark_ms);
}

void test_timer_wake_below_threshold_stays_light(void) {
    power_deep_result_t r = power_deep_decide(POWER_DEEP_WAKE_TIMER, 0,
                                               POWER_DEEP_SLEEP_AFTER_MS - 1);
    TEST_ASSERT_FALSE(r.deep_sleep);
    TEST_ASSERT_EQUAL_UINT32(POWER_DEEP_SLEEP_AFTER_MS - 1, r.dark_ms);
}

void test_timer_wake_at_threshold_goes_deep(void) {
    power_deep_result_t r = power_deep_decide(POWER_DEEP_WAKE_TIMER, 0,
                                               POWER_DEEP_SLEEP_AFTER_MS);
    TEST_ASSERT_TRUE(r.deep_sleep);
    TEST_ASSERT_EQUAL_UINT32(POWER_DEEP_SLEEP_AFTER_MS, r.dark_ms);
}

void test_timer_wake_accumulates_across_excursions(void) {
    power_deep_result_t r = power_deep_decide(POWER_DEEP_WAKE_TIMER,
                                               POWER_DEEP_SLEEP_AFTER_MS - 100, 100);
    TEST_ASSERT_TRUE(r.deep_sleep);
    TEST_ASSERT_EQUAL_UINT32(POWER_DEEP_SLEEP_AFTER_MS, r.dark_ms);
}

void test_timer_wake_well_past_threshold_still_goes_deep(void) {
    power_deep_result_t r = power_deep_decide(POWER_DEEP_WAKE_TIMER,
                                               POWER_DEEP_SLEEP_AFTER_MS * 2, 5000);
    TEST_ASSERT_TRUE(r.deep_sleep);
}

int main(void) {
    UNITY_BEGIN();
    RUN_TEST(test_gpio_wake_never_goes_deep);
    RUN_TEST(test_gpio_wake_resets_dark_stretch);
    RUN_TEST(test_timer_wake_below_threshold_stays_light);
    RUN_TEST(test_timer_wake_at_threshold_goes_deep);
    RUN_TEST(test_timer_wake_accumulates_across_excursions);
    RUN_TEST(test_timer_wake_well_past_threshold_still_goes_deep);
    return UNITY_END();
}
