// Host unit tests for components/app/app_queue_text.c — the Queue screen's own subtitle
// (app_screen_queue.h's "Playing on %s"/"Paused on %s" line) and each row's second line.
#include <string.h>
#include "unity.h"
#include "app_queue_text.h"

void setUp(void) {}
void tearDown(void) {}

// ── subtitle ─────────────────────────────────────────────────────────────

void test_subtitle_loading_names_the_room(void) {
    char buf[64];
    app_queue_subtitle(APP_LIST_LOADING, true, "Kitchen", buf, sizeof(buf));
    TEST_ASSERT_EQUAL_STRING("Loading Kitchen's queue\xE2\x80\xA6", buf);
}

void test_subtitle_empty_names_the_room(void) {
    char buf[64];
    app_queue_subtitle(APP_LIST_EMPTY, true, "Kitchen", buf, sizeof(buf));
    TEST_ASSERT_EQUAL_STRING("Kitchen's queue is empty", buf);
}

void test_subtitle_populated_and_playing_says_playing(void) {
    char buf[64];
    app_queue_subtitle(APP_LIST_POPULATED, true, "Kitchen", buf, sizeof(buf));
    TEST_ASSERT_EQUAL_STRING("Playing on Kitchen", buf);
}

// The bug this guards: a paused room must not keep saying "Playing on" just because the queue
// itself loaded fine.
void test_subtitle_populated_and_paused_says_paused(void) {
    char buf[64];
    app_queue_subtitle(APP_LIST_POPULATED, false, "Kitchen", buf, sizeof(buf));
    TEST_ASSERT_EQUAL_STRING("Paused on Kitchen", buf);
}

void test_subtitle_no_room_name_falls_back_to_dash(void) {
    char buf[64];
    app_queue_subtitle(APP_LIST_POPULATED, true, NULL, buf, sizeof(buf));
    TEST_ASSERT_EQUAL_STRING("Playing on -", buf);
}

// ── row second line ──────────────────────────────────────────────────────

void test_row_subtitle_uses_artist_when_present(void) {
    TEST_ASSERT_EQUAL_STRING("David Bowie", app_queue_row_subtitle("David Bowie"));
}

// The owner's decision: say nothing at all rather than repeat the list's own kind ("Queue")
// down every row.
void test_row_subtitle_empty_artist_is_blank_not_queue(void) {
    TEST_ASSERT_EQUAL_STRING("", app_queue_row_subtitle(""));
}

int main(void) {
    UNITY_BEGIN();
    RUN_TEST(test_subtitle_loading_names_the_room);
    RUN_TEST(test_subtitle_empty_names_the_room);
    RUN_TEST(test_subtitle_populated_and_playing_says_playing);
    RUN_TEST(test_subtitle_populated_and_paused_says_paused);
    RUN_TEST(test_subtitle_no_room_name_falls_back_to_dash);
    RUN_TEST(test_row_subtitle_uses_artist_when_present);
    RUN_TEST(test_row_subtitle_empty_artist_is_blank_not_queue);
    return UNITY_END();
}
