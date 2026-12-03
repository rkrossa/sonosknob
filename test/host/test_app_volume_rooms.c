// Host unit tests for components/app/app_volume_rooms.c — the Volume screen's room list and
// turn arithmetic. See app_volume_rooms.h.
#include <string.h>
#include "unity.h"
#include "app_volume_rooms.h"

void setUp(void) {}
void tearDown(void) {}

// A real-looking five-room household: Living room leads a group with Kitchen (a bonded pair,
// per the design); Bedroom, Office and Utility stand alone. Household (alphabetical, as
// sonos_model_refresh leaves it) order: Bedroom, Kitchen, Living room, Office, Utility.
static void make_household(sonos_player_t *p) {
    memset(p, 0, SONOS_MAX_PLAYERS * sizeof(*p));
    strncpy(p[0].uuid, "RINCON_BEDROOM", SONOS_UUID_LEN - 1);
    strncpy(p[0].coordinator, "RINCON_BEDROOM", SONOS_UUID_LEN - 1);
    p[0].volume = 55;

    strncpy(p[1].uuid, "RINCON_KITCHEN", SONOS_UUID_LEN - 1);
    strncpy(p[1].coordinator, "RINCON_LIVING", SONOS_UUID_LEN - 1);  // follows Living room
    p[1].volume = 24;

    strncpy(p[2].uuid, "RINCON_LIVING", SONOS_UUID_LEN - 1);
    strncpy(p[2].coordinator, "RINCON_LIVING", SONOS_UUID_LEN - 1);  // the coordinator
    p[2].volume = 32;

    strncpy(p[3].uuid, "RINCON_OFFICE", SONOS_UUID_LEN - 1);
    strncpy(p[3].coordinator, "RINCON_OFFICE", SONOS_UUID_LEN - 1);
    p[3].volume = 60;

    strncpy(p[4].uuid, "RINCON_UTILITY", SONOS_UUID_LEN - 1);
    strncpy(p[4].coordinator, "RINCON_UTILITY", SONOS_UUID_LEN - 1);
    p[4].volume = 45;
}

// ── which rooms the screen lists ────────────────────────────────────────────

void test_list_anchor_in_kitchen_lists_the_pair_only(void) {
    sonos_player_t p[SONOS_MAX_PLAYERS];
    make_household(p);
    size_t out[SONOS_MAX_PLAYERS];
    size_t n = app_volume_rooms_list(p, 5, 1 /* Kitchen */, out, SONOS_MAX_PLAYERS);
    TEST_ASSERT_EQUAL_UINT(2, n);
    TEST_ASSERT_EQUAL_UINT(1, out[0]);  // Kitchen, household order
    TEST_ASSERT_EQUAL_UINT(2, out[1]);  // Living room
}

// Before the first GetZoneGroupState lands, a player's coordinator is empty — unknown, not
// "follows the same nobody". Two such rooms are two groups, the same answer the Group rooms
// door gives, because both ask the one rule (sonos_group_uuid) instead of comparing the raw
// field themselves.
void test_list_rooms_with_no_group_state_yet_are_not_one_group(void) {
    sonos_player_t p[SONOS_MAX_PLAYERS];
    memset(p, 0, sizeof(p));
    strncpy(p[0].uuid, "RINCON_BEDROOM", SONOS_UUID_LEN - 1);
    strncpy(p[1].uuid, "RINCON_OFFICE", SONOS_UUID_LEN - 1);
    size_t out[SONOS_MAX_PLAYERS];
    size_t n = app_volume_rooms_list(p, 2, 0, out, SONOS_MAX_PLAYERS);
    TEST_ASSERT_EQUAL_UINT(1, n);
    TEST_ASSERT_EQUAL_UINT(0, out[0]);
}

void test_list_anchor_standalone_lists_itself_only(void) {
    sonos_player_t p[SONOS_MAX_PLAYERS];
    make_household(p);
    size_t out[SONOS_MAX_PLAYERS];
    size_t n = app_volume_rooms_list(p, 5, 0 /* Bedroom */, out, SONOS_MAX_PLAYERS);
    TEST_ASSERT_EQUAL_UINT(1, n);
    TEST_ASSERT_EQUAL_UINT(0, out[0]);
}

void test_list_out_of_range_anchor_is_empty(void) {
    sonos_player_t p[SONOS_MAX_PLAYERS];
    make_household(p);
    // Slot 5 is past player_count (5) but still inside the array — stamp it with a coordinator
    // that DOES match a real room, so a guard that forgot the bound (reading players[5] anyway)
    // would wrongly return Living room's group instead of catching the out-of-range anchor.
    strncpy(p[5].coordinator, "RINCON_LIVING", SONOS_UUID_LEN - 1);
    size_t out[SONOS_MAX_PLAYERS];
    TEST_ASSERT_EQUAL_UINT(0, app_volume_rooms_list(p, 5, 5, out, SONOS_MAX_PLAYERS));
}

void test_list_empty_household_is_empty(void) {
    sonos_player_t p[SONOS_MAX_PLAYERS];
    memset(p, 0, sizeof(p));
    size_t out[SONOS_MAX_PLAYERS];
    TEST_ASSERT_EQUAL_UINT(0, app_volume_rooms_list(p, 0, 0, out, SONOS_MAX_PLAYERS));
}

// ── which slot is the coordinator (the whole-group row's own number) ───────

void test_coordinator_slot_is_living_room(void) {
    sonos_player_t p[SONOS_MAX_PLAYERS];
    make_household(p);
    size_t out[SONOS_MAX_PLAYERS];
    size_t n = app_volume_rooms_list(p, 5, 1, out, SONOS_MAX_PLAYERS);
    size_t slot = app_volume_rooms_coordinator_slot(p, out, n);
    TEST_ASSERT_EQUAL_UINT(1, slot);  // out[1] == 2 == Living room
}

void test_coordinator_slot_standalone_is_itself(void) {
    sonos_player_t p[SONOS_MAX_PLAYERS];
    make_household(p);
    size_t out[SONOS_MAX_PLAYERS];
    size_t n = app_volume_rooms_list(p, 5, 3, out, SONOS_MAX_PLAYERS);  // Office
    size_t slot = app_volume_rooms_coordinator_slot(p, out, n);
    TEST_ASSERT_EQUAL_UINT(0, slot);
}

// ── what a turn commits ─────────────────────────────────────────────────────

void test_turn_single_room_changes_only_target(void) {
    uint8_t current[2] = { 32, 24 };  // Living room, Kitchen
    uint8_t out[2];
    app_volume_rooms_turn(current, out, 2, false, 1, +5);
    TEST_ASSERT_EQUAL_UINT8(32, out[0]);
    TEST_ASSERT_EQUAL_UINT8(29, out[1]);
}

void test_turn_single_room_clamps_at_ceiling(void) {
    uint8_t current[2] = { 32, 98 };
    uint8_t out[2];
    app_volume_rooms_turn(current, out, 2, false, 1, +20);
    TEST_ASSERT_EQUAL_UINT8(32, out[0]);
    TEST_ASSERT_EQUAL_UINT8(100, out[1]);
}

void test_turn_group_moves_every_room_the_same_amount(void) {
    uint8_t current[2] = { 32, 24 };
    uint8_t out[2];
    app_volume_rooms_turn(current, out, 2, true, 0, +5);
    TEST_ASSERT_EQUAL_UINT8(37, out[0]);
    TEST_ASSERT_EQUAL_UINT8(29, out[1]);
}

// The group row's whole promise: a member already near a bound stops there while the others
// keep moving by the full step — every member holds its own position relative to the rest,
// never snapped to a single shared number.
void test_turn_group_clamps_each_room_independently(void) {
    uint8_t current[2] = { 98, 24 };
    uint8_t out[2];
    app_volume_rooms_turn(current, out, 2, true, 0, +5);
    TEST_ASSERT_EQUAL_UINT8(100, out[0]);  // saturates
    TEST_ASSERT_EQUAL_UINT8(29, out[1]);   // still gets the full step
}

void test_turn_group_clamps_at_floor(void) {
    uint8_t current[2] = { 2, 24 };
    uint8_t out[2];
    app_volume_rooms_turn(current, out, 2, true, 0, -10);
    TEST_ASSERT_EQUAL_UINT8(0, out[0]);
    TEST_ASSERT_EQUAL_UINT8(14, out[1]);
}

// ── whether the whole-group row is drawn at all ─────────────────────────────

// A group of one is not a group: the row above the room list cannot do anything the room row
// itself does not, so it must not be drawn.
void test_group_row_hidden_for_a_standalone_room(void) {
    TEST_ASSERT_FALSE(app_volume_rooms_group_row_visible(1));
}

void test_group_row_shown_once_a_room_actually_plays_with_others(void) {
    TEST_ASSERT_TRUE(app_volume_rooms_group_row_visible(2));
}

int main(void) {
    UNITY_BEGIN();
    RUN_TEST(test_group_row_hidden_for_a_standalone_room);
    RUN_TEST(test_group_row_shown_once_a_room_actually_plays_with_others);
    RUN_TEST(test_list_anchor_in_kitchen_lists_the_pair_only);
    RUN_TEST(test_list_rooms_with_no_group_state_yet_are_not_one_group);
    RUN_TEST(test_list_anchor_standalone_lists_itself_only);
    RUN_TEST(test_list_out_of_range_anchor_is_empty);
    RUN_TEST(test_list_empty_household_is_empty);
    RUN_TEST(test_coordinator_slot_is_living_room);
    RUN_TEST(test_coordinator_slot_standalone_is_itself);
    RUN_TEST(test_turn_single_room_changes_only_target);
    RUN_TEST(test_turn_single_room_clamps_at_ceiling);
    RUN_TEST(test_turn_group_moves_every_room_the_same_amount);
    RUN_TEST(test_turn_group_clamps_each_room_independently);
    RUN_TEST(test_turn_group_clamps_at_floor);
    return UNITY_END();
}
