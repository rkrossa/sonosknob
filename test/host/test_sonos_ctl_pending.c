// Host unit tests for the worker queue's posting rules (components/sonos/sonos_ctl_pending.c):
// the per-room pending set that keeps an idempotent command from being queued twice, and the
// admission rule that reserves the last free slots for a person's own commands.
#include <stdio.h>
#include <string.h>
#include "unity.h"
#include "sonos_ctl_pending.h"

static sonos_pending_t set;

void setUp(void) { memset(&set, 0, sizeof(set)); }
void tearDown(void) {}

// ---- coalescing ---------------------------------------------------------

void test_first_mark_asks_the_caller_to_post(void) {
    TEST_ASSERT_TRUE(sonos_pending_mark(&set, "RINCON_A", 10));
}

// The bug: a 1 Hz refresh whose round trip takes longer than a second added one queue entry per
// second until the queue was full and every later command — including the owner's — was dropped.
void test_second_mark_while_queued_does_not_post(void) {
    sonos_pending_mark(&set, "RINCON_A", 10);
    TEST_ASSERT_FALSE(sonos_pending_mark(&set, "RINCON_A", 11));
    TEST_ASSERT_FALSE(sonos_pending_mark(&set, "RINCON_A", 12));
}

void test_take_returns_the_latest_marked_value(void) {
    sonos_pending_mark(&set, "RINCON_A", 10);
    sonos_pending_mark(&set, "RINCON_A", 11);
    sonos_pending_mark(&set, "RINCON_A", 12);
    TEST_ASSERT_EQUAL_UINT8(12, sonos_pending_take(&set, "RINCON_A"));
}

void test_take_clears_the_slot_so_the_next_mark_posts(void) {
    sonos_pending_mark(&set, "RINCON_A", 10);
    sonos_pending_take(&set, "RINCON_A");
    TEST_ASSERT_TRUE(sonos_pending_mark(&set, "RINCON_A", 11));
}

void test_take_of_an_unmarked_uuid_is_zero(void) {
    TEST_ASSERT_EQUAL_UINT8(0, sonos_pending_take(&set, "RINCON_NOBODY"));
}

void test_rooms_are_independent(void) {
    TEST_ASSERT_TRUE(sonos_pending_mark(&set, "RINCON_A", 10));
    TEST_ASSERT_TRUE(sonos_pending_mark(&set, "RINCON_B", 20));
    TEST_ASSERT_FALSE(sonos_pending_mark(&set, "RINCON_A", 11));
    TEST_ASSERT_EQUAL_UINT8(20, sonos_pending_take(&set, "RINCON_B"));
    TEST_ASSERT_EQUAL_UINT8(11, sonos_pending_take(&set, "RINCON_A"));
}

// More rooms than slots must not swallow a command: with nowhere to record the room, posting is
// the safe answer, exactly what the volume path did before this set existed.
void test_a_full_table_still_posts(void) {
    char uuid[SONOS_UUID_LEN];
    for (size_t i = 0; i < SONOS_MAX_PLAYERS; i++) {
        snprintf(uuid, sizeof(uuid), "RINCON_%02u", (unsigned)i);
        TEST_ASSERT_TRUE(sonos_pending_mark(&set, uuid, 1));
    }
    TEST_ASSERT_TRUE(sonos_pending_mark(&set, "RINCON_OVERFLOW", 1));
    TEST_ASSERT_TRUE(sonos_pending_mark(&set, "RINCON_OVERFLOW", 1));
}

// A mark whose post then fails must not leave the room marked: it would be pending forever,
// and no later turn or refresh for that room would ever be posted again — the knob dead for
// that room exactly as the queue-full bug left it.
void test_unmark_after_a_failed_post_lets_the_next_mark_post(void) {
    sonos_pending_mark(&set, "RINCON_A", 10);
    sonos_pending_unmark(&set, "RINCON_A");
    TEST_ASSERT_TRUE(sonos_pending_mark(&set, "RINCON_A", 11));
}

void test_unmark_of_an_unknown_uuid_is_harmless(void) {
    sonos_pending_unmark(&set, "RINCON_NOBODY");
    TEST_ASSERT_TRUE(sonos_pending_mark(&set, "RINCON_NOBODY", 1));
    TEST_ASSERT_FALSE(sonos_pending_mark(&set, "RINCON_NOBODY", 2));
}

// ---- admission ----------------------------------------------------------

void test_user_commands_are_user_intent(void) {
    TEST_ASSERT_TRUE(sonos_cmd_is_user_intent(CTL_CMD_SET_VOLUME));
    TEST_ASSERT_TRUE(sonos_cmd_is_user_intent(CTL_CMD_PLAY_ITEM));
    TEST_ASSERT_TRUE(sonos_cmd_is_user_intent(CTL_CMD_ADD_TO_QUEUE));
    TEST_ASSERT_TRUE(sonos_cmd_is_user_intent(CTL_CMD_PLAY_QUEUE_ITEM));
    TEST_ASSERT_TRUE(sonos_cmd_is_user_intent(CTL_CMD_REORDER_QUEUE_ITEM));
    TEST_ASSERT_TRUE(sonos_cmd_is_user_intent(CTL_CMD_PAUSE));
    TEST_ASSERT_TRUE(sonos_cmd_is_user_intent(CTL_CMD_RESUME));
    TEST_ASSERT_TRUE(sonos_cmd_is_user_intent(CTL_CMD_NEXT));
    TEST_ASSERT_TRUE(sonos_cmd_is_user_intent(CTL_CMD_PREV));
    TEST_ASSERT_TRUE(sonos_cmd_is_user_intent(CTL_CMD_JOIN));
    TEST_ASSERT_TRUE(sonos_cmd_is_user_intent(CTL_CMD_LEAVE));
}

void test_timer_driven_commands_are_housekeeping(void) {
    TEST_ASSERT_FALSE(sonos_cmd_is_user_intent(CTL_CMD_DISCOVER));
    TEST_ASSERT_FALSE(sonos_cmd_is_user_intent(CTL_CMD_REFRESH_PLAYER));
    TEST_ASSERT_FALSE(sonos_cmd_is_user_intent(CTL_CMD_BROWSE));
    TEST_ASSERT_FALSE(sonos_cmd_is_user_intent(CTL_CMD_DUMP_POSITION));
    TEST_ASSERT_FALSE(sonos_cmd_is_user_intent(CTL_CMD_DUMP_TOPOLOGY));
}

void test_housekeeping_is_refused_inside_the_reserve(void) {
    TEST_ASSERT_FALSE(sonos_cmd_admit(CTL_CMD_REFRESH_PLAYER, SONOS_CMD_QUEUE_RESERVE));
    TEST_ASSERT_FALSE(sonos_cmd_admit(CTL_CMD_DISCOVER, 1));
    TEST_ASSERT_FALSE(sonos_cmd_admit(CTL_CMD_BROWSE, 0));
}

void test_housekeeping_is_admitted_above_the_reserve(void) {
    TEST_ASSERT_TRUE(sonos_cmd_admit(CTL_CMD_REFRESH_PLAYER, SONOS_CMD_QUEUE_RESERVE + 1));
    TEST_ASSERT_TRUE(sonos_cmd_admit(CTL_CMD_DISCOVER, 16));
}

void test_user_intent_uses_the_reserve(void) {
    TEST_ASSERT_TRUE(sonos_cmd_admit(CTL_CMD_SET_VOLUME, 1));
    TEST_ASSERT_TRUE(sonos_cmd_admit(CTL_CMD_PAUSE, SONOS_CMD_QUEUE_RESERVE));
}

// Nothing fits in a queue with no free slot; the post itself would fail anyway, and the caller
// must get the same answer from the rule as it would from the queue.
void test_nothing_is_admitted_into_a_full_queue(void) {
    TEST_ASSERT_FALSE(sonos_cmd_admit(CTL_CMD_SET_VOLUME, 0));
    TEST_ASSERT_FALSE(sonos_cmd_admit(CTL_CMD_REFRESH_PLAYER, 0));
}

int main(void) {
    UNITY_BEGIN();
    RUN_TEST(test_first_mark_asks_the_caller_to_post);
    RUN_TEST(test_second_mark_while_queued_does_not_post);
    RUN_TEST(test_take_returns_the_latest_marked_value);
    RUN_TEST(test_take_clears_the_slot_so_the_next_mark_posts);
    RUN_TEST(test_take_of_an_unmarked_uuid_is_zero);
    RUN_TEST(test_rooms_are_independent);
    RUN_TEST(test_a_full_table_still_posts);
    RUN_TEST(test_unmark_after_a_failed_post_lets_the_next_mark_post);
    RUN_TEST(test_unmark_of_an_unknown_uuid_is_harmless);
    RUN_TEST(test_user_commands_are_user_intent);
    RUN_TEST(test_timer_driven_commands_are_housekeeping);
    RUN_TEST(test_housekeeping_is_refused_inside_the_reserve);
    RUN_TEST(test_housekeeping_is_admitted_above_the_reserve);
    RUN_TEST(test_user_intent_uses_the_reserve);
    RUN_TEST(test_nothing_is_admitted_into_a_full_queue);
    UNITY_END();
    return 0;
}
