// Host unit tests for touch_activity_edge (components/ui/touch_activity.c).
// Pure C, no LVGL / ESP-IDF — the rising-edge detector behind ui.c's raw touch-indev poll.
#include "unity.h"
#include "touch_activity.h"

void setUp(void)    {}
void tearDown(void) {}

// ── held release: never an edge ────────────────────────────────────────────
void test_released_held_is_never_an_edge(void)
{
    bool was_pressed = false;
    for (int i = 0; i < 5; i++)
        TEST_ASSERT_FALSE(touch_activity_edge(false, &was_pressed));
}

// ── first press after release is the edge, exactly once ───────────────────
void test_press_after_release_is_one_edge(void)
{
    bool was_pressed = false;
    TEST_ASSERT_TRUE(touch_activity_edge(true, &was_pressed));
    TEST_ASSERT_FALSE(touch_activity_edge(true, &was_pressed));   // still held — no repeat
    TEST_ASSERT_FALSE(touch_activity_edge(true, &was_pressed));
}

// ── release then a second press is a second edge ───────────────────────────
void test_release_then_press_is_a_new_edge(void)
{
    bool was_pressed = false;
    TEST_ASSERT_TRUE(touch_activity_edge(true, &was_pressed));
    TEST_ASSERT_FALSE(touch_activity_edge(false, &was_pressed));
    TEST_ASSERT_TRUE(touch_activity_edge(true, &was_pressed));
}

// ── was_pressed starting true (mid-press at boot) does not fire a phantom edge ──
void test_starting_pressed_is_not_an_edge(void)
{
    bool was_pressed = true;
    TEST_ASSERT_FALSE(touch_activity_edge(true, &was_pressed));
}

int main(void)
{
    UNITY_BEGIN();
    RUN_TEST(test_released_held_is_never_an_edge);
    RUN_TEST(test_press_after_release_is_one_edge);
    RUN_TEST(test_release_then_press_is_a_new_edge);
    RUN_TEST(test_starting_pressed_is_not_an_edge);
    return UNITY_END();
}
