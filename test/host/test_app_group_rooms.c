// Host unit tests for components/app/app_group_rooms.c — Apply's per-room decision and the
// live room count. See app_group_rooms.h.
#include "unity.h"
#include "app_group_rooms.h"

void setUp(void) {}
void tearDown(void) {}

// ── per-room action: tick vs. membership when the screen opened ──────────────

void test_action_unchanged_joined_is_none(void) {
    TEST_ASSERT_EQUAL(APP_GROUP_ACTION_NONE, app_group_room_action(true, true));
}

void test_action_unchanged_apart_is_none(void) {
    TEST_ASSERT_EQUAL(APP_GROUP_ACTION_NONE, app_group_room_action(false, false));
}

void test_action_newly_ticked_is_join(void) {
    TEST_ASSERT_EQUAL(APP_GROUP_ACTION_JOIN, app_group_room_action(false, true));
}

void test_action_newly_unticked_is_leave(void) {
    TEST_ASSERT_EQUAL(APP_GROUP_ACTION_LEAVE, app_group_room_action(true, false));
}

// ── live count: the anchor always plays, plus every other ticked room ───────

void test_count_anchor_alone(void) {
    bool ticked[3] = { false, false, false };
    TEST_ASSERT_EQUAL_UINT(1, app_group_rooms_count(ticked, 3, 0));
}

void test_count_anchor_plus_one(void) {
    bool ticked[3] = { false, true, false };
    TEST_ASSERT_EQUAL_UINT(2, app_group_rooms_count(ticked, 3, 0));
}

void test_count_everyone(void) {
    bool ticked[3] = { true, true, true };
    TEST_ASSERT_EQUAL_UINT(3, app_group_rooms_count(ticked, 3, 0));
}

void test_count_ignores_anchors_own_slot(void) {
    // Caller may store the anchor's own (always-true) tick in the array; its slot is skipped,
    // not added on top of the +1 the anchor already gets — only the other two ticked rooms do.
    bool ticked[3] = { true, true, true };  // anchor at index 1
    TEST_ASSERT_EQUAL_UINT(3, app_group_rooms_count(ticked, 3, 1));
}

void test_count_zero_other_rooms(void) {
    bool ticked[1] = { true };
    TEST_ASSERT_EQUAL_UINT(1, app_group_rooms_count(ticked, 1, 0));
}

int main(void) {
    UNITY_BEGIN();
    RUN_TEST(test_action_unchanged_joined_is_none);
    RUN_TEST(test_action_unchanged_apart_is_none);
    RUN_TEST(test_action_newly_ticked_is_join);
    RUN_TEST(test_action_newly_unticked_is_leave);
    RUN_TEST(test_count_anchor_alone);
    RUN_TEST(test_count_anchor_plus_one);
    RUN_TEST(test_count_everyone);
    RUN_TEST(test_count_ignores_anchors_own_slot);
    RUN_TEST(test_count_zero_other_rooms);
    return UNITY_END();
}
