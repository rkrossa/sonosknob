// Host unit tests for the haptic one-slot mailbox (haptic/haptic_slot.c). Pure C, no ESP-IDF.
// Pins the collapse rule: a burst of posts before the worker takes must yield exactly one
// take, carrying the latest effect, not a trail of queued clicks.
#include "unity.h"
#include "haptic_slot.h"

void setUp(void) {}
void tearDown(void) {}

void test_take_on_empty_returns_false(void) {
    haptic_slot_t s;
    haptic_slot_init(&s);
    uint8_t effect = 0xAA;
    TEST_ASSERT_FALSE(haptic_slot_take(&s, &effect));
    TEST_ASSERT_EQUAL_UINT8(0xAA, effect);  // untouched on empty
}

void test_post_then_take_returns_effect(void) {
    haptic_slot_t s;
    haptic_slot_init(&s);
    haptic_slot_post(&s, 1);
    uint8_t effect = 0;
    TEST_ASSERT_TRUE(haptic_slot_take(&s, &effect));
    TEST_ASSERT_EQUAL_UINT8(1, effect);
}

void test_take_drains_the_slot(void) {
    haptic_slot_t s;
    haptic_slot_init(&s);
    haptic_slot_post(&s, 1);
    uint8_t effect = 0;
    TEST_ASSERT_TRUE(haptic_slot_take(&s, &effect));
    // A second take with nothing newly posted finds the slot empty.
    TEST_ASSERT_FALSE(haptic_slot_take(&s, &effect));
}

void test_burst_of_posts_collapses_to_one_take_of_the_latest(void) {
    haptic_slot_t s;
    haptic_slot_init(&s);
    haptic_slot_post(&s, 1);
    haptic_slot_post(&s, 1);
    haptic_slot_post(&s, 1);
    uint8_t effect = 0;
    TEST_ASSERT_TRUE(haptic_slot_take(&s, &effect));
    TEST_ASSERT_EQUAL_UINT8(1, effect);
    // No trail: the three posts produced exactly one pending take.
    TEST_ASSERT_FALSE(haptic_slot_take(&s, &effect));
}

void test_post_overwrites_a_still_pending_value(void) {
    haptic_slot_t s;
    haptic_slot_init(&s);
    haptic_slot_post(&s, 1);
    haptic_slot_post(&s, 7);  // overwrite before any take happened
    uint8_t effect = 0;
    TEST_ASSERT_TRUE(haptic_slot_take(&s, &effect));
    TEST_ASSERT_EQUAL_UINT8(7, effect);
}

void test_post_take_post_take_cycle_repeats(void) {
    haptic_slot_t s;
    haptic_slot_init(&s);
    uint8_t effect = 0;
    haptic_slot_post(&s, 2);
    TEST_ASSERT_TRUE(haptic_slot_take(&s, &effect));
    TEST_ASSERT_EQUAL_UINT8(2, effect);
    haptic_slot_post(&s, 3);
    TEST_ASSERT_TRUE(haptic_slot_take(&s, &effect));
    TEST_ASSERT_EQUAL_UINT8(3, effect);
}

int main(void) {
    UNITY_BEGIN();
    RUN_TEST(test_take_on_empty_returns_false);
    RUN_TEST(test_post_then_take_returns_effect);
    RUN_TEST(test_take_drains_the_slot);
    RUN_TEST(test_burst_of_posts_collapses_to_one_take_of_the_latest);
    RUN_TEST(test_post_overwrites_a_still_pending_value);
    RUN_TEST(test_post_take_post_take_cycle_repeats);
    return UNITY_END();
}
