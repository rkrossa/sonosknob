// Host unit tests for the shared selection-tracking rule (components/sonos/sonos_selection.c).
// Pure C, no ESP-IDF, no LVGL. Both the HOME ring (room selection) and the browse list (row
// selection) go through sonos_selection_track; this is the one place its behaviour is proven.
#include "unity.h"
#include "sonos_selection.h"

void setUp(void) {}
void tearDown(void) {}

#define ID_CAP 8

void test_track_keeps_selection_when_reload_is_identical(void) {
    const char *old_list[] = {"A", "B", "C"};
    const char *new_list[] = {"A", "B", "C"};
    size_t r = sonos_selection_track(true, old_list[1], 1, new_list, 3, ID_CAP);
    TEST_ASSERT_EQUAL_UINT(1, r);
}

void test_track_follows_id_when_list_grows_and_reorders(void) {
    const char *new_list[] = {"X", "A", "B", "C"};  // "B" used to be at index 1, now at 2
    size_t r = sonos_selection_track(true, "B", 1, new_list, 4, ID_CAP);
    TEST_ASSERT_EQUAL_UINT(2, r);
}

void test_track_clamps_when_selection_vanishes_from_a_shorter_list(void) {
    const char *new_list[] = {"A", "B"};  // "C" (old index 2) is gone
    size_t r = sonos_selection_track(true, "C", 2, new_list, 2, ID_CAP);
    TEST_ASSERT_EQUAL_UINT(1, r);  // last valid row, not out of bounds, not a jump to the top
}

void test_track_starts_at_top_for_a_genuinely_fresh_list(void) {
    const char *new_list[] = {"A", "B", "C"};
    size_t r = sonos_selection_track(false, "stale", 5, new_list, 3, ID_CAP);
    TEST_ASSERT_EQUAL_UINT(0, r);
}

void test_track_returns_zero_when_new_list_is_empty(void) {
    size_t r = sonos_selection_track(true, "A", 0, NULL, 0, ID_CAP);
    TEST_ASSERT_EQUAL_UINT(0, r);
}

int main(void) {
    UNITY_BEGIN();
    RUN_TEST(test_track_keeps_selection_when_reload_is_identical);
    RUN_TEST(test_track_follows_id_when_list_grows_and_reorders);
    RUN_TEST(test_track_clamps_when_selection_vanishes_from_a_shorter_list);
    RUN_TEST(test_track_starts_at_top_for_a_genuinely_fresh_list);
    RUN_TEST(test_track_returns_zero_when_new_list_is_empty);
    return UNITY_END();
}
