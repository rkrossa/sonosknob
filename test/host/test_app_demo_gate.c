// Host unit tests for components/app/app_demo_gate.c.
#include "unity.h"
#include "app_demo_gate.h"

void setUp(void) {}
void tearDown(void) {}

void test_hidden_at_zero_seconds(void) {
    app_demo_gate_t g;
    app_demo_gate_init(&g);
    TEST_ASSERT_FALSE(app_demo_gate_tick(&g, true, 0));
}

void test_hidden_at_nine_point_nine_seconds(void) {
    app_demo_gate_t g;
    app_demo_gate_init(&g);
    TEST_ASSERT_FALSE(app_demo_gate_tick(&g, true, 9900));
}

void test_shown_at_ten_seconds(void) {
    app_demo_gate_t g;
    app_demo_gate_init(&g);
    TEST_ASSERT_TRUE(app_demo_gate_tick(&g, true, 10000));
}

void test_shown_after_ten_seconds(void) {
    app_demo_gate_t g;
    app_demo_gate_init(&g);
    app_demo_gate_tick(&g, true, 9000);
    TEST_ASSERT_TRUE(app_demo_gate_tick(&g, true, 5000));
}

// A room appears, the button hides at once; if the household empties again later, the clock
// restarts rather than picking up where it left off.
void test_resets_when_a_room_appears_then_empties_again(void) {
    app_demo_gate_t g;
    app_demo_gate_init(&g);
    TEST_ASSERT_TRUE(app_demo_gate_tick(&g, true, 10000));
    TEST_ASSERT_FALSE(app_demo_gate_tick(&g, false, 500));
    TEST_ASSERT_FALSE(app_demo_gate_tick(&g, true, 9900));
    TEST_ASSERT_TRUE(app_demo_gate_tick(&g, true, 100));
}

int main(void) {
    UNITY_BEGIN();
    RUN_TEST(test_hidden_at_zero_seconds);
    RUN_TEST(test_hidden_at_nine_point_nine_seconds);
    RUN_TEST(test_shown_at_ten_seconds);
    RUN_TEST(test_shown_after_ten_seconds);
    RUN_TEST(test_resets_when_a_room_appears_then_empties_again);
    return UNITY_END();
}
