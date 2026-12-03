// Host unit tests for the demo household's state machine (components/sonos/sonos_demo_world.c).
#include "unity.h"
#include "sonos_demo_world.h"
#include <string.h>

void setUp(void) {}
void tearDown(void) {}

static int room_named(sonos_demo_world_t *w, const char *name) {
    for (size_t i = 0; i < SONOS_DEMO_ROOM_COUNT; i++) {
        if (0 == strcmp(w->rooms[i].name, name)) return (int)i;
    }
    return -1;
}

void test_progress_advances_while_playing(void) {
    sonos_demo_world_t w;
    sonos_demo_world_init(&w);
    int office = room_named(&w, "Office");
    TEST_ASSERT_TRUE(office >= 0);

    sonos_player_t before, after;
    sonos_demo_world_player(&w, (size_t)office, &before);
    sonos_demo_world_tick(&w, 2000);
    sonos_demo_world_player(&w, (size_t)office, &after);

    TEST_ASSERT_EQUAL_UINT32(before.elapsed_sec + 2, after.elapsed_sec);
}

void test_progress_freezes_while_paused(void) {
    sonos_demo_world_t w;
    sonos_demo_world_init(&w);
    int bedroom = room_named(&w, "Bedroom");
    TEST_ASSERT_TRUE(bedroom >= 0);

    sonos_player_t before, after;
    sonos_demo_world_player(&w, (size_t)bedroom, &before);
    TEST_ASSERT_FALSE(before.playing);  // fixture starts this room paused
    sonos_demo_world_tick(&w, 5000);
    sonos_demo_world_player(&w, (size_t)bedroom, &after);

    TEST_ASSERT_EQUAL_UINT32(before.elapsed_sec, after.elapsed_sec);
}

void test_track_runs_past_duration_rolls_to_next_queue_entry(void) {
    sonos_demo_world_t w;
    sonos_demo_world_init(&w);
    int living = room_named(&w, "Living Room");
    TEST_ASSERT_TRUE(living >= 0);

    sonos_player_t first;
    sonos_demo_world_player(&w, (size_t)living, &first);
    uint32_t remaining_ms = (first.duration_sec - first.elapsed_sec) * 1000u + 500u;
    sonos_demo_world_tick(&w, remaining_ms);

    sonos_player_t second;
    sonos_demo_world_player(&w, (size_t)living, &second);
    TEST_ASSERT_NOT_EQUAL(0, strcmp(first.track_title, second.track_title));
    TEST_ASSERT_TRUE(second.elapsed_sec < second.duration_sec);
}

void test_next_and_prev_wrap_at_both_ends(void) {
    sonos_demo_world_t w;
    sonos_demo_world_init(&w);
    int kitchen = room_named(&w, "Kitchen");
    TEST_ASSERT_TRUE(kitchen >= 0);

    sonos_player_t p0, p1, p2, p3;
    sonos_demo_world_player(&w, (size_t)kitchen, &p0);  // track 0 (3-track queue)

    sonos_demo_world_prev(&w, (size_t)kitchen);  // wraps backward off the start
    sonos_demo_world_player(&w, (size_t)kitchen, &p1);
    TEST_ASSERT_EQUAL_STRING("Søstrene sejler mod nordøst forbi bækken til den stille å",
                             p1.track_title);

    sonos_demo_world_next(&w, (size_t)kitchen);  // back to track 0
    sonos_demo_world_player(&w, (size_t)kitchen, &p2);
    TEST_ASSERT_EQUAL_STRING(p0.track_title, p2.track_title);

    sonos_demo_world_next(&w, (size_t)kitchen);
    sonos_demo_world_next(&w, (size_t)kitchen);
    sonos_demo_world_next(&w, (size_t)kitchen);  // wraps forward past the end, back to track 0
    sonos_demo_world_player(&w, (size_t)kitchen, &p3);
    TEST_ASSERT_EQUAL_STRING(p0.track_title, p3.track_title);
}

void test_join_makes_a_room_report_the_coordinators_track(void) {
    sonos_demo_world_t w;
    sonos_demo_world_init(&w);
    int bedroom = room_named(&w, "Bedroom");
    int office = room_named(&w, "Office");
    TEST_ASSERT_TRUE(bedroom >= 0 && office >= 0);

    sonos_player_t coordinator_before;
    sonos_demo_world_player(&w, (size_t)office, &coordinator_before);

    sonos_demo_world_join(&w, (size_t)bedroom, (size_t)office);

    sonos_player_t follower;
    sonos_demo_world_player(&w, (size_t)bedroom, &follower);
    TEST_ASSERT_EQUAL_STRING(coordinator_before.track_title, follower.track_title);
    TEST_ASSERT_EQUAL(coordinator_before.playing, follower.playing);
    TEST_ASSERT_EQUAL_STRING(coordinator_before.uuid, follower.coordinator);
}

void test_leave_restores_the_rooms_own_track(void) {
    sonos_demo_world_t w;
    sonos_demo_world_init(&w);
    int bedroom = room_named(&w, "Bedroom");
    int office = room_named(&w, "Office");
    TEST_ASSERT_TRUE(bedroom >= 0 && office >= 0);

    sonos_player_t own_before;
    sonos_demo_world_player(&w, (size_t)bedroom, &own_before);

    sonos_demo_world_join(&w, (size_t)bedroom, (size_t)office);
    sonos_demo_world_leave(&w, (size_t)bedroom);

    sonos_player_t after;
    sonos_demo_world_player(&w, (size_t)bedroom, &after);
    TEST_ASSERT_EQUAL_STRING(own_before.track_title, after.track_title);
    TEST_ASSERT_EQUAL(own_before.playing, after.playing);
    TEST_ASSERT_EQUAL_STRING(after.uuid, after.coordinator);  // standing alone again
}

int main(void) {
    UNITY_BEGIN();
    RUN_TEST(test_progress_advances_while_playing);
    RUN_TEST(test_progress_freezes_while_paused);
    RUN_TEST(test_track_runs_past_duration_rolls_to_next_queue_entry);
    RUN_TEST(test_next_and_prev_wrap_at_both_ends);
    RUN_TEST(test_join_makes_a_room_report_the_coordinators_track);
    RUN_TEST(test_leave_restores_the_rooms_own_track);
    return UNITY_END();
}
