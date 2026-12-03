// Host unit tests for Now Playing's time labels (components/app/app_time_fmt.c): a dot, not a
// colon, and the right-hand label counting down with a leading minus.
#include "unity.h"
#include "app_time_fmt.h"

void setUp(void) {}
void tearDown(void) {}

void test_elapsed_uses_a_dot_not_a_colon(void) {
    char out[12];
    app_time_fmt_elapsed(102, out, sizeof(out));
    TEST_ASSERT_EQUAL_STRING("1.42", out);
}

void test_elapsed_pads_seconds(void) {
    char out[12];
    app_time_fmt_elapsed(65, out, sizeof(out));
    TEST_ASSERT_EQUAL_STRING("1.05", out);
}

void test_remaining_counts_down_with_a_leading_minus(void) {
    char out[12];
    app_time_fmt_remaining(102, 247, out, sizeof(out));  // 247 - 102 = 145 = 2:25
    TEST_ASSERT_EQUAL_STRING("-2.25", out);
}

void test_remaining_at_track_end_is_minus_zero(void) {
    char out[12];
    app_time_fmt_remaining(247, 247, out, sizeof(out));
    TEST_ASSERT_EQUAL_STRING("-0.00", out);
}

void test_remaining_clamps_rather_than_going_negative(void) {
    char out[12];
    app_time_fmt_remaining(300, 247, out, sizeof(out));  // a stale/overrun reading
    TEST_ASSERT_EQUAL_STRING("-0.00", out);
}

int main(void) {
    UNITY_BEGIN();
    RUN_TEST(test_elapsed_uses_a_dot_not_a_colon);
    RUN_TEST(test_elapsed_pads_seconds);
    RUN_TEST(test_remaining_counts_down_with_a_leading_minus);
    RUN_TEST(test_remaining_at_track_end_is_minus_zero);
    RUN_TEST(test_remaining_clamps_rather_than_going_negative);
    return UNITY_END();
}
