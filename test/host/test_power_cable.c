// Host unit tests for components/power/power_cable.c — spec Open item 1, now measured:
// battery medians 2010 mV (range 1969-2030), cable medians 2330 mV (range 2281-2350), threshold
// 2170 mV with hysteresis at 2100/2240. Fixtures below are the real numbers from the owner's
// unplug/replug run, including the two samples that lied (2010 mV mid-plugged, 1988 mV
// mid-unplugged).
#include "unity.h"
#include "power_cable.h"

void setUp(void) {}
void tearDown(void) {}

// ---- median: the rolling window's own filter against a single lying sample ----

void test_median_of_five_clean_battery_samples(void) {
    int samples[] = {2010, 1995, 2020, 1980, 2005};
    TEST_ASSERT_EQUAL_INT(2005, power_cable_median_mv(samples, 5));
}

void test_median_of_five_clean_cable_samples(void) {
    int samples[] = {2330, 2320, 2340, 2300, 2335};
    TEST_ASSERT_EQUAL_INT(2330, power_cable_median_mv(samples, 5));
}

void test_median_shrugs_off_lying_sample_inside_plugged_stretch(void) {
    // Real run: a 2010 mV reading (battery-range) turned up while genuinely plugged in. Four
    // genuine cable readings around it still carry the median to the cable side.
    int samples[] = {2330, 2320, 2010, 2340, 2335};
    TEST_ASSERT_EQUAL_INT(2330, power_cable_median_mv(samples, 5));
}

void test_median_shrugs_off_lying_sample_inside_unplugged_stretch(void) {
    // Real run: a 1988 mV reading turned up while genuinely unplugged, among battery-range
    // neighbours.
    int samples[] = {2005, 1995, 1988, 1969, 2010};
    TEST_ASSERT_EQUAL_INT(1995, power_cable_median_mv(samples, 5));
}

// ---- threshold + hysteresis: the filtered mv against the measured 2170 mV midpoint ----

void test_battery_median_reads_on_battery(void) {
    TEST_ASSERT_FALSE(power_cable_on(2010, false, POWER_CABLE_OVERRIDE_AUTO));
}

void test_cable_median_reads_on_cable(void) {
    TEST_ASSERT_TRUE(power_cable_on(2330, true, POWER_CABLE_OVERRIDE_AUTO));
}

void test_battery_range_extremes_stay_on_battery(void) {
    TEST_ASSERT_FALSE(power_cable_on(1969, false, POWER_CABLE_OVERRIDE_AUTO));
    TEST_ASSERT_FALSE(power_cable_on(2030, false, POWER_CABLE_OVERRIDE_AUTO));
}

void test_cable_range_extremes_stay_on_cable(void) {
    TEST_ASSERT_TRUE(power_cable_on(2281, true, POWER_CABLE_OVERRIDE_AUTO));
    TEST_ASSERT_TRUE(power_cable_on(2350, true, POWER_CABLE_OVERRIDE_AUTO));
}

void test_above_upper_edge_sets_cable_even_coming_from_battery(void) {
    TEST_ASSERT_TRUE(power_cable_on(2241, false, POWER_CABLE_OVERRIDE_AUTO));
}

void test_below_lower_edge_sets_battery_even_coming_from_cable(void) {
    TEST_ASSERT_FALSE(power_cable_on(2099, true, POWER_CABLE_OVERRIDE_AUTO));
}

void test_inside_band_holds_previous_answer_on_cable(void) {
    // 2170 mV sits exactly on the threshold, inside the 2100-2240 hysteresis band.
    TEST_ASSERT_TRUE(power_cable_on(2170, true, POWER_CABLE_OVERRIDE_AUTO));
}

void test_inside_band_holds_previous_answer_on_battery(void) {
    TEST_ASSERT_FALSE(power_cable_on(2170, false, POWER_CABLE_OVERRIDE_AUTO));
}

void test_band_edges_are_held_not_switched(void) {
    // The edges themselves (2100, 2240) are still inside the band — only strictly beyond them
    // switches.
    TEST_ASSERT_TRUE(power_cable_on(2100, true, POWER_CABLE_OVERRIDE_AUTO));
    TEST_ASSERT_FALSE(power_cable_on(2240, false, POWER_CABLE_OVERRIDE_AUTO));
}

// ---- override still wins ----

void test_override_on_forces_cable(void) {
    TEST_ASSERT_TRUE(power_cable_on(0, false, POWER_CABLE_OVERRIDE_ON));
}

void test_override_off_forces_battery(void) {
    TEST_ASSERT_FALSE(power_cable_on(2350, true, POWER_CABLE_OVERRIDE_OFF));
}

int main(void) {
    UNITY_BEGIN();
    RUN_TEST(test_median_of_five_clean_battery_samples);
    RUN_TEST(test_median_of_five_clean_cable_samples);
    RUN_TEST(test_median_shrugs_off_lying_sample_inside_plugged_stretch);
    RUN_TEST(test_median_shrugs_off_lying_sample_inside_unplugged_stretch);
    RUN_TEST(test_battery_median_reads_on_battery);
    RUN_TEST(test_cable_median_reads_on_cable);
    RUN_TEST(test_battery_range_extremes_stay_on_battery);
    RUN_TEST(test_cable_range_extremes_stay_on_cable);
    RUN_TEST(test_above_upper_edge_sets_cable_even_coming_from_battery);
    RUN_TEST(test_below_lower_edge_sets_battery_even_coming_from_cable);
    RUN_TEST(test_inside_band_holds_previous_answer_on_cable);
    RUN_TEST(test_inside_band_holds_previous_answer_on_battery);
    RUN_TEST(test_band_edges_are_held_not_switched);
    RUN_TEST(test_override_on_forces_cable);
    RUN_TEST(test_override_off_forces_battery);
    return UNITY_END();
}
