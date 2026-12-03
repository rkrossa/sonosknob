// Host unit tests for Now Playing's local progress-bar arithmetic (components/app/app_position.c).
#include "unity.h"
#include "app_position.h"

void setUp(void) {}
void tearDown(void) {}

void test_holds_still_when_not_playing(void) {
    app_position_t p;
    app_position_init(&p);
    app_position_sync(&p, "A Walk", 10, 300, false);
    app_position_tick(&p, 5000);
    TEST_ASSERT_EQUAL_UINT32(10, app_position_display_sec(&p));
}

void test_advances_while_playing(void) {
    app_position_t p;
    app_position_init(&p);
    app_position_sync(&p, "A Walk", 10, 300, true);
    app_position_tick(&p, 1000);
    TEST_ASSERT_EQUAL_UINT32(11, app_position_display_sec(&p));
}

void test_clamps_at_duration_and_waits_for_next_refresh(void) {
    app_position_t p;
    app_position_init(&p);
    app_position_sync(&p, "A Walk", 298, 300, true);
    app_position_tick(&p, 10000);  // would overrun by 8 s without the clamp
    TEST_ASSERT_EQUAL_UINT32(300, app_position_display_sec(&p));
    app_position_tick(&p, 5000);  // still clamped, not wrapping or erroring
    TEST_ASSERT_EQUAL_UINT32(300, app_position_display_sec(&p));
}

void test_track_change_resets_rather_than_eases_from_old_position(void) {
    app_position_t p;
    app_position_init(&p);
    app_position_sync(&p, "A Walk", 250, 300, true);
    app_position_tick(&p, 1000);  // displayed ~251, mid-track

    app_position_sync(&p, "Awake", 3, 200, true);  // next track, just started
    TEST_ASSERT_EQUAL_UINT32(3, app_position_display_sec(&p));  // not eased down from 251
}

void test_duration_change_alone_also_counts_as_a_track_change(void) {
    app_position_t p;
    app_position_init(&p);
    app_position_sync(&p, "A Walk", 250, 300, true);
    app_position_sync(&p, "A Walk", 5, 180, true);  // same title, different (remastered) cut
    TEST_ASSERT_EQUAL_UINT32(5, app_position_display_sec(&p));
}

// ── convergence: a small disagreement eases in, a big one (a seek) snaps ───────────────────

// Paused for these three: truth then stays fixed at whatever sync() just set (since_sync_ms
// only accumulates while playing), isolating the converge-vs-snap decision from the separate,
// already-tested fact that truth keeps moving while a track plays.

void test_small_gap_after_sync_converges_rather_than_jumping(void) {
    app_position_t p;
    app_position_init(&p);
    app_position_sync(&p, "A Walk", 100, 300, false);
    app_position_sync(&p, "A Walk", 102, 300, false);  // truth now 2 s ahead of displayed

    app_position_tick(&p, 100);  // one short tick: should not have fully arrived yet
    uint32_t after_one_tick = app_position_display_sec(&p);
    TEST_ASSERT_TRUE(after_one_tick >= 100 && after_one_tick < 102);

    app_position_tick(&p, 2000);  // give it time to finish converging
    TEST_ASSERT_EQUAL_UINT32(102, app_position_display_sec(&p));
}

void test_gap_at_the_snap_threshold_still_eases(void) {
    app_position_t p;
    app_position_init(&p);
    app_position_sync(&p, "A Walk", 100, 300, false);
    app_position_sync(&p, "A Walk", 100 + APP_POSITION_SNAP_MS / 1000, 300, false);
    app_position_tick(&p, 1);  // a single ms of easing, nowhere near enough to arrive
    TEST_ASSERT_NOT_EQUAL(100 + APP_POSITION_SNAP_MS / 1000, app_position_display_sec(&p));
}

void test_gap_past_the_snap_threshold_jumps_immediately(void) {
    app_position_t p;
    app_position_init(&p);
    app_position_sync(&p, "A Walk", 10, 300, false);
    app_position_sync(&p, "A Walk", 10 + APP_POSITION_SNAP_MS / 1000 + 1, 300, false);  // a seek
    app_position_tick(&p, 1);  // even a tiny tick shows the seek immediately
    TEST_ASSERT_EQUAL_UINT32(10 + APP_POSITION_SNAP_MS / 1000 + 1, app_position_display_sec(&p));
}

int main(void) {
    UNITY_BEGIN();
    RUN_TEST(test_holds_still_when_not_playing);
    RUN_TEST(test_advances_while_playing);
    RUN_TEST(test_clamps_at_duration_and_waits_for_next_refresh);
    RUN_TEST(test_track_change_resets_rather_than_eases_from_old_position);
    RUN_TEST(test_duration_change_alone_also_counts_as_a_track_change);
    RUN_TEST(test_small_gap_after_sync_converges_rather_than_jumping);
    RUN_TEST(test_gap_at_the_snap_threshold_still_eases);
    RUN_TEST(test_gap_past_the_snap_threshold_jumps_immediately);
    return UNITY_END();
}
