// Host unit tests for components/sonos/sonos_room_persist.c — the debounce/compare behind
// README item 8 (remember the room across a repower).
#include "unity.h"
#include "sonos_room_persist.h"
#include <string.h>

void setUp(void) {}
void tearDown(void) {}

#define T30S SONOS_ROOM_PERSIST_DEBOUNCE_MS

void test_unchanged_under_30s_does_not_write(void) {
    sonos_room_persist_t s;
    sonos_room_persist_init(&s, NULL);
    char out[SONOS_UUID_LEN];
    TEST_ASSERT_FALSE(sonos_room_persist_tick(&s, "RINCON_A", 0, out, sizeof(out)));
    TEST_ASSERT_FALSE(sonos_room_persist_tick(&s, "RINCON_A", 29999, out, sizeof(out)));
}

void test_unchanged_past_30s_writes_once_and_not_again(void) {
    sonos_room_persist_t s;
    sonos_room_persist_init(&s, NULL);
    char out[SONOS_UUID_LEN];
    TEST_ASSERT_FALSE(sonos_room_persist_tick(&s, "RINCON_A", 0, out, sizeof(out)));
    TEST_ASSERT_TRUE(sonos_room_persist_tick(&s, "RINCON_A", T30S, out, sizeof(out)));
    TEST_ASSERT_EQUAL_STRING("RINCON_A", out);
    // Still unchanged, well past the debounce: must not write a second time.
    TEST_ASSERT_FALSE(sonos_room_persist_tick(&s, "RINCON_A", T30S + 60000, out, sizeof(out)));
}

void test_change_inside_window_restarts_clock(void) {
    sonos_room_persist_t s;
    sonos_room_persist_init(&s, NULL);
    char out[SONOS_UUID_LEN];
    TEST_ASSERT_FALSE(sonos_room_persist_tick(&s, "RINCON_A", 0, out, sizeof(out)));
    TEST_ASSERT_FALSE(sonos_room_persist_tick(&s, "RINCON_A", 20000, out, sizeof(out)));
    // Switched rooms at 20s — the 30s clock must restart from here, not fire at the old 30s mark.
    TEST_ASSERT_FALSE(sonos_room_persist_tick(&s, "RINCON_B", 20000, out, sizeof(out)));
    TEST_ASSERT_FALSE(sonos_room_persist_tick(&s, "RINCON_B", 20000 + T30S - 1, out, sizeof(out)));
    TEST_ASSERT_TRUE(sonos_room_persist_tick(&s, "RINCON_B", 20000 + T30S, out, sizeof(out)));
    TEST_ASSERT_EQUAL_STRING("RINCON_B", out);
}

void test_selection_equal_to_stored_never_writes(void) {
    sonos_room_persist_t s;
    sonos_room_persist_init(&s, "RINCON_A");
    char out[SONOS_UUID_LEN];
    TEST_ASSERT_FALSE(sonos_room_persist_tick(&s, "RINCON_A", 0, out, sizeof(out)));
    TEST_ASSERT_FALSE(sonos_room_persist_tick(&s, "RINCON_A", T30S, out, sizeof(out)));
    TEST_ASSERT_FALSE(sonos_room_persist_tick(&s, "RINCON_A", T30S * 10, out, sizeof(out)));
}

void test_nothing_selected_is_a_no_op(void) {
    sonos_room_persist_t s;
    sonos_room_persist_init(&s, NULL);
    char out[SONOS_UUID_LEN];
    TEST_ASSERT_FALSE(sonos_room_persist_tick(&s, NULL, 0, out, sizeof(out)));
    TEST_ASSERT_FALSE(sonos_room_persist_tick(&s, "", T30S, out, sizeof(out)));
}

// README item 8's actual defect: discovery is slow, reselect's one shot lands on index 0
// (RINCON_BATH, sorts first by name) before the stored room (RINCON_KITCHEN) has answered SSDP.
// That fallback must never get written back over the stored uuid, no matter how long it holds.
void test_unconfirmed_fallback_never_overwrites_stored(void) {
    sonos_room_persist_t s;
    sonos_room_persist_init(&s, "RINCON_KITCHEN");
    char out[SONOS_UUID_LEN];
    TEST_ASSERT_FALSE(sonos_room_persist_tick(&s, "RINCON_BATH", 0, out, sizeof(out)));
    TEST_ASSERT_FALSE(sonos_room_persist_tick(&s, "RINCON_BATH", T30S, out, sizeof(out)));
    TEST_ASSERT_FALSE(sonos_room_persist_tick(&s, "RINCON_BATH", T30S * 100, out, sizeof(out)));
}

// Reselect matching the stored uuid against the roster confirms the selection; the stored value
// itself must still never be re-written (same uuid), but a genuine later change still writes
// after the debounce.
void test_confirmed_by_reselect_match_then_real_change_writes(void) {
    sonos_room_persist_t s;
    sonos_room_persist_init(&s, "RINCON_KITCHEN");
    sonos_room_persist_confirm(&s);  // reselect found Kitchen in the roster
    char out[SONOS_UUID_LEN];
    TEST_ASSERT_FALSE(sonos_room_persist_tick(&s, "RINCON_KITCHEN", 0, out, sizeof(out)));
    TEST_ASSERT_FALSE(sonos_room_persist_tick(&s, "RINCON_KITCHEN", T30S * 10, out, sizeof(out)));
    TEST_ASSERT_FALSE(sonos_room_persist_tick(&s, "RINCON_BATH", T30S * 10, out, sizeof(out)));
    TEST_ASSERT_TRUE(
        sonos_room_persist_tick(&s, "RINCON_BATH", T30S * 10 + T30S, out, sizeof(out)));
    TEST_ASSERT_EQUAL_STRING("RINCON_BATH", out);
}

// The user picking a room explicitly (app_nav_room_select) is itself a real choice, even while
// reselect never matched the stored uuid — it must still write after the debounce, once, and
// not again.
void test_user_selection_confirms_and_writes_once(void) {
    sonos_room_persist_t s;
    sonos_room_persist_init(&s, "RINCON_KITCHEN");
    char out[SONOS_UUID_LEN];
    TEST_ASSERT_FALSE(sonos_room_persist_tick(&s, "RINCON_BATH", 0, out, sizeof(out)));
    TEST_ASSERT_FALSE(sonos_room_persist_tick(&s, "RINCON_BATH", T30S, out, sizeof(out)));
    sonos_room_persist_confirm(&s);  // owner tapped a room on the overlay
    TEST_ASSERT_FALSE(sonos_room_persist_tick(&s, "RINCON_BATH", T30S, out, sizeof(out)));
    TEST_ASSERT_TRUE(sonos_room_persist_tick(&s, "RINCON_BATH", T30S + T30S, out, sizeof(out)));
    TEST_ASSERT_EQUAL_STRING("RINCON_BATH", out);
    TEST_ASSERT_FALSE(
        sonos_room_persist_tick(&s, "RINCON_BATH", T30S + T30S + T30S, out, sizeof(out)));
}

int main(void) {
    UNITY_BEGIN();
    RUN_TEST(test_unchanged_under_30s_does_not_write);
    RUN_TEST(test_unchanged_past_30s_writes_once_and_not_again);
    RUN_TEST(test_change_inside_window_restarts_clock);
    RUN_TEST(test_selection_equal_to_stored_never_writes);
    RUN_TEST(test_nothing_selected_is_a_no_op);
    RUN_TEST(test_unconfirmed_fallback_never_overwrites_stored);
    RUN_TEST(test_confirmed_by_reselect_match_then_real_change_writes);
    RUN_TEST(test_user_selection_confirms_and_writes_once);
    return UNITY_END();
}
