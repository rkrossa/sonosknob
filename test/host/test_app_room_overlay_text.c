// Host unit tests for the room overlay's pure text (components/app/app_room_overlay_text.c):
// each row's second line, built only from what sonos_player_t knows, and the no-input
// dismiss countdown read from app_nav's own clock.
#include <string.h>
#include "unity.h"
#include "app_room_overlay_text.h"

void setUp(void) {}
void tearDown(void) {}

static sonos_player_t make_player(bool transport_known, bool playing) {
    sonos_player_t p;
    memset(&p, 0, sizeof(p));
    strncpy(p.name, "Kitchen", SONOS_NAME_LEN - 1);
    p.transport_known = transport_known;
    p.playing = playing;
    return p;
}

void test_line2_playing(void) {
    sonos_player_t p = make_player(true, true);
    char out[32];
    app_room_overlay_line2(&p, out, sizeof(out));
    TEST_ASSERT_EQUAL_STRING("Speaker · Playing", out);
}

void test_line2_idle(void) {
    sonos_player_t p = make_player(true, false);
    char out[32];
    app_room_overlay_line2(&p, out, sizeof(out));
    TEST_ASSERT_EQUAL_STRING("Speaker · Idle", out);
}

// Transport not yet read this cycle: no stale/faked state in the suffix.
void test_line2_transport_unknown(void) {
    sonos_player_t p = make_player(false, false);
    char out[32];
    app_room_overlay_line2(&p, out, sizeof(out));
    TEST_ASSERT_EQUAL_STRING("Speaker", out);
}

void test_seconds_left_first_frame_is_the_full_timeout(void) {
    TEST_ASSERT_EQUAL_UINT32(10, app_room_overlay_seconds_left(0, 10000));
}

void test_seconds_left_mid_countdown(void) {
    TEST_ASSERT_EQUAL_UINT32(2, app_room_overlay_seconds_left(8001, 10000));
}

// 1 ms of budget left still reads a whole second, not 0.
void test_seconds_left_last_whole_second_is_one_not_zero(void) {
    TEST_ASSERT_EQUAL_UINT32(1, app_room_overlay_seconds_left(9999, 10000));
}

// Exactly at (or past) the timeout: still never 0, never negative/wrapped.
void test_seconds_left_never_reaches_zero_at_the_boundary(void) {
    TEST_ASSERT_EQUAL_UINT32(1, app_room_overlay_seconds_left(10000, 10000));
    TEST_ASSERT_EQUAL_UINT32(1, app_room_overlay_seconds_left(11000, 10000));
}

void test_dismiss_text_ten(void) {
    char out[48];
    app_room_overlay_dismiss_text(10, out, sizeof(out));
    TEST_ASSERT_EQUAL_STRING("No selection? Now playing in 10s", out);
}

void test_dismiss_text_one(void) {
    char out[48];
    app_room_overlay_dismiss_text(1, out, sizeof(out));
    TEST_ASSERT_EQUAL_STRING("No selection? Now playing in 1s", out);
}

void test_dwell_text_names_the_room_and_the_real_timeout(void) {
    char out[48];
    app_room_overlay_dwell_text("Kitchen", 2000, out, sizeof(out));
    TEST_ASSERT_EQUAL_STRING("Pause 2s to select Kitchen", out);
}

// Not a literal "2": the constant is what drives the rendered number, rounded up.
void test_dwell_text_renders_the_constant_not_a_literal(void) {
    char out[48];
    app_room_overlay_dwell_text("Kitchen", 2500, out, sizeof(out));
    TEST_ASSERT_EQUAL_STRING("Pause 3s to select Kitchen", out);
}

// A room name long enough to overflow a small buffer: snprintf truncates and still
// null-terminates, never overruns `cap` (the label itself ellipsizes on the glass).
void test_dwell_text_truncates_a_long_room_name_without_overflow(void) {
    char out[24];
    app_room_overlay_dwell_text("Extremely Long Room Name That Overflows", 2000, out,
                               sizeof(out));
    TEST_ASSERT_EQUAL_UINT(sizeof(out) - 1, strlen(out));
    TEST_ASSERT_EQUAL_STRING("Pause 2s to select Extr", out);
}

void test_dwell_pct_zero_at_the_start(void) {
    TEST_ASSERT_EQUAL_UINT32(0, app_room_overlay_dwell_pct(0, 2000));
}

void test_dwell_pct_halfway(void) {
    TEST_ASSERT_EQUAL_UINT32(50, app_room_overlay_dwell_pct(1000, 2000));
}

void test_dwell_pct_clamps_at_100(void) {
    TEST_ASSERT_EQUAL_UINT32(100, app_room_overlay_dwell_pct(2000, 2000));
    TEST_ASSERT_EQUAL_UINT32(100, app_room_overlay_dwell_pct(5000, 2000));
}

int main(void) {
    UNITY_BEGIN();
    RUN_TEST(test_line2_playing);
    RUN_TEST(test_line2_idle);
    RUN_TEST(test_line2_transport_unknown);
    RUN_TEST(test_seconds_left_first_frame_is_the_full_timeout);
    RUN_TEST(test_seconds_left_mid_countdown);
    RUN_TEST(test_seconds_left_last_whole_second_is_one_not_zero);
    RUN_TEST(test_seconds_left_never_reaches_zero_at_the_boundary);
    RUN_TEST(test_dismiss_text_ten);
    RUN_TEST(test_dismiss_text_one);
    RUN_TEST(test_dwell_text_names_the_room_and_the_real_timeout);
    RUN_TEST(test_dwell_text_renders_the_constant_not_a_literal);
    RUN_TEST(test_dwell_text_truncates_a_long_room_name_without_overflow);
    RUN_TEST(test_dwell_pct_zero_at_the_start);
    RUN_TEST(test_dwell_pct_halfway);
    RUN_TEST(test_dwell_pct_clamps_at_100);
    return UNITY_END();
}
