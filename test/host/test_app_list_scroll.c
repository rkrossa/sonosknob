// Host unit tests for components/app/app_list_scroll.c — cursor clamp + window offset.
#include "unity.h"
#include "app_list_scroll.h"

void setUp(void) {}
void tearDown(void) {}

// ── cursor: hard stop at both ends, no wrap ────────────────────────────────

void test_cursor_moves_within_range(void) {
    TEST_ASSERT_EQUAL_UINT(1, app_list_scroll_cursor(0, +1, 3));
    TEST_ASSERT_EQUAL_UINT(0, app_list_scroll_cursor(1, -1, 3));
}

void test_cursor_clamps_at_top_three_rooms(void) {
    TEST_ASSERT_EQUAL_UINT(0, app_list_scroll_cursor(0, -1, 3));
}

void test_cursor_clamps_at_bottom_three_rooms(void) {
    TEST_ASSERT_EQUAL_UINT(2, app_list_scroll_cursor(2, +1, 3));
}

void test_cursor_on_single_room_never_moves(void) {
    TEST_ASSERT_EQUAL_UINT(0, app_list_scroll_cursor(0, +1, 1));
    TEST_ASSERT_EQUAL_UINT(0, app_list_scroll_cursor(0, -1, 1));
}

void test_cursor_clamps_at_bottom_of_eight(void) {
    TEST_ASSERT_EQUAL_UINT(7, app_list_scroll_cursor(7, +1, 8));
}

void test_cursor_on_empty_list_is_zero(void) {
    TEST_ASSERT_EQUAL_UINT(0, app_list_scroll_cursor(0, +1, 0));
}

// ── offset: the window follows the cursor, minimal scroll, never past an end ──

void test_offset_three_rooms_fits_whole_window(void) {
    // Household of three, three visible: the window never moves off zero.
    TEST_ASSERT_EQUAL_UINT(0, app_list_scroll_offset(0, 3, 3));
    TEST_ASSERT_EQUAL_UINT(0, app_list_scroll_offset(1, 3, 3));
    TEST_ASSERT_EQUAL_UINT(0, app_list_scroll_offset(2, 3, 3));
}

void test_offset_one_room_is_zero(void) {
    TEST_ASSERT_EQUAL_UINT(0, app_list_scroll_offset(0, 1, 3));
}

void test_offset_eight_rooms_scrolls_minimally(void) {
    TEST_ASSERT_EQUAL_UINT(0, app_list_scroll_offset(0, 8, 3));
    TEST_ASSERT_EQUAL_UINT(0, app_list_scroll_offset(1, 8, 3));
    TEST_ASSERT_EQUAL_UINT(0, app_list_scroll_offset(2, 8, 3));  // last row of the first page
    TEST_ASSERT_EQUAL_UINT(1, app_list_scroll_offset(3, 8, 3));  // one past it: scroll by one
    TEST_ASSERT_EQUAL_UINT(2, app_list_scroll_offset(4, 8, 3));
    TEST_ASSERT_EQUAL_UINT(5, app_list_scroll_offset(7, 8, 3));  // last room: window never past the end
}

void test_offset_never_exceeds_count_minus_visible(void) {
    TEST_ASSERT_EQUAL_UINT(5, app_list_scroll_offset(7, 8, 3));
}

void test_offset_zero_visible_is_zero(void) {
    TEST_ASSERT_EQUAL_UINT(0, app_list_scroll_offset(0, 8, 0));
}

// ── more_above/more_below: the scroll affordance, driven by the real offset/count/visible ──

void test_affordance_no_scrolling_needed(void) {
    // Household of three, three visible: the window never moves, nothing above or below.
    size_t offset = app_list_scroll_offset(1, 3, 3);
    TEST_ASSERT_FALSE(app_list_scroll_more_above(offset));
    TEST_ASSERT_FALSE(app_list_scroll_more_below(offset, 3, 3));
}

void test_affordance_five_rooms_at_top(void) {
    size_t offset = app_list_scroll_offset(0, 5, 2);
    TEST_ASSERT_FALSE(app_list_scroll_more_above(offset));
    TEST_ASSERT_TRUE(app_list_scroll_more_below(offset, 5, 2));
}

void test_affordance_five_rooms_scrolled_one_row(void) {
    size_t offset = app_list_scroll_offset(2, 5, 2);
    TEST_ASSERT_TRUE(app_list_scroll_more_above(offset));
    TEST_ASSERT_TRUE(app_list_scroll_more_below(offset, 5, 2));
}

void test_affordance_five_rooms_at_end(void) {
    size_t offset = app_list_scroll_offset(4, 5, 2);
    TEST_ASSERT_TRUE(app_list_scroll_more_above(offset));
    TEST_ASSERT_FALSE(app_list_scroll_more_below(offset, 5, 2));
}

void test_affordance_scrolled_to_the_middle_of_eight(void) {
    size_t offset = app_list_scroll_offset(4, 8, 3);
    TEST_ASSERT_TRUE(app_list_scroll_more_above(offset));
    TEST_ASSERT_TRUE(app_list_scroll_more_below(offset, 8, 3));
}

void test_affordance_boundary_count_equals_visible(void) {
    // Exactly as long as the window: neither indicator, regardless of cursor.
    size_t offset = app_list_scroll_offset(2, 3, 3);
    TEST_ASSERT_FALSE(app_list_scroll_more_above(offset));
    TEST_ASSERT_FALSE(app_list_scroll_more_below(offset, 3, 3));
}

// ── drag_steps: a touch drag's distance, in whole rows — the same unit a detent moves ──

void test_drag_steps_under_one_row_is_zero(void) {
    TEST_ASSERT_EQUAL_INT(0, app_list_scroll_drag_steps(0, 68));
    TEST_ASSERT_EQUAL_INT(0, app_list_scroll_drag_steps(67, 68));
    TEST_ASSERT_EQUAL_INT(0, app_list_scroll_drag_steps(-67, 68));
}

void test_drag_steps_one_row_is_one(void) {
    TEST_ASSERT_EQUAL_INT(1, app_list_scroll_drag_steps(68, 68));
    TEST_ASSERT_EQUAL_INT(-1, app_list_scroll_drag_steps(-68, 68));
}

void test_drag_steps_truncates_toward_zero_mid_row(void) {
    TEST_ASSERT_EQUAL_INT(1, app_list_scroll_drag_steps(135, 68));
    TEST_ASSERT_EQUAL_INT(2, app_list_scroll_drag_steps(136, 68));
    TEST_ASSERT_EQUAL_INT(-1, app_list_scroll_drag_steps(-135, 68));
}

void test_drag_steps_zero_row_height_never_divides(void) {
    TEST_ASSERT_EQUAL_INT(0, app_list_scroll_drag_steps(68, 0));
}

// ── fetch_order: visible window first, then the rest in plain list order ──

void test_fetch_order_no_window_is_plain_order(void) {
    // visible == 0: no screen window (e.g. a screen other than Musik is current) — the
    // discovery/wake sweep trigger, per README item 9.
    size_t out[5];
    TEST_ASSERT_EQUAL_UINT(5, app_list_scroll_fetch_order(5, 0, 0, out, 5));
    size_t want[] = {0, 1, 2, 3, 4};
    TEST_ASSERT_EQUAL_UINT32_ARRAY(want, out, 5);
}

void test_fetch_order_window_at_top_is_already_plain_order(void) {
    size_t out[5];
    TEST_ASSERT_EQUAL_UINT(5, app_list_scroll_fetch_order(5, 0, 2, out, 5));
    size_t want[] = {0, 1, 2, 3, 4};
    TEST_ASSERT_EQUAL_UINT32_ARRAY(want, out, 5);
}

void test_fetch_order_scrolled_window_comes_first(void) {
    // Scrolled to offset 2 of 5, 2 visible: rows 2,3 (on screen) must precede the backlog
    // (0,1,4), which stays in plain order.
    size_t out[5];
    TEST_ASSERT_EQUAL_UINT(5, app_list_scroll_fetch_order(5, 2, 2, out, 5));
    size_t want[] = {2, 3, 0, 1, 4};
    TEST_ASSERT_EQUAL_UINT32_ARRAY(want, out, 5);
}

void test_fetch_order_truncates_to_cap(void) {
    size_t out[3];
    TEST_ASSERT_EQUAL_UINT(3, app_list_scroll_fetch_order(5, 2, 2, out, 3));
    size_t want[] = {2, 3, 0};
    TEST_ASSERT_EQUAL_UINT32_ARRAY(want, out, 3);
}

void test_fetch_order_window_past_the_end_clamps(void) {
    // offset + visible > count never happens from app_list_scroll_offset's own output, but
    // fetch_order must not read past count regardless.
    size_t out[4];
    TEST_ASSERT_EQUAL_UINT(4, app_list_scroll_fetch_order(4, 3, 3, out, 4));
    size_t want[] = {3, 0, 1, 2};
    TEST_ASSERT_EQUAL_UINT32_ARRAY(want, out, 4);
}

// ── row_visible: the window check Musik and Queue both use to gate art lookups ──

void test_row_visible_inside_window(void) {
    TEST_ASSERT_TRUE(app_list_scroll_row_visible(2, 2, 3));
    TEST_ASSERT_TRUE(app_list_scroll_row_visible(4, 2, 3));
}

void test_row_visible_before_window(void) {
    TEST_ASSERT_FALSE(app_list_scroll_row_visible(1, 2, 3));
}

void test_row_visible_after_window(void) {
    TEST_ASSERT_FALSE(app_list_scroll_row_visible(5, 2, 3));
}

int main(void) {
    UNITY_BEGIN();
    RUN_TEST(test_cursor_moves_within_range);
    RUN_TEST(test_cursor_clamps_at_top_three_rooms);
    RUN_TEST(test_cursor_clamps_at_bottom_three_rooms);
    RUN_TEST(test_cursor_on_single_room_never_moves);
    RUN_TEST(test_cursor_clamps_at_bottom_of_eight);
    RUN_TEST(test_cursor_on_empty_list_is_zero);
    RUN_TEST(test_offset_three_rooms_fits_whole_window);
    RUN_TEST(test_offset_one_room_is_zero);
    RUN_TEST(test_offset_eight_rooms_scrolls_minimally);
    RUN_TEST(test_offset_never_exceeds_count_minus_visible);
    RUN_TEST(test_offset_zero_visible_is_zero);
    RUN_TEST(test_affordance_no_scrolling_needed);
    RUN_TEST(test_affordance_five_rooms_at_top);
    RUN_TEST(test_affordance_five_rooms_scrolled_one_row);
    RUN_TEST(test_affordance_five_rooms_at_end);
    RUN_TEST(test_affordance_scrolled_to_the_middle_of_eight);
    RUN_TEST(test_affordance_boundary_count_equals_visible);
    RUN_TEST(test_drag_steps_under_one_row_is_zero);
    RUN_TEST(test_drag_steps_one_row_is_one);
    RUN_TEST(test_drag_steps_truncates_toward_zero_mid_row);
    RUN_TEST(test_drag_steps_zero_row_height_never_divides);
    RUN_TEST(test_fetch_order_no_window_is_plain_order);
    RUN_TEST(test_fetch_order_window_at_top_is_already_plain_order);
    RUN_TEST(test_fetch_order_scrolled_window_comes_first);
    RUN_TEST(test_fetch_order_truncates_to_cap);
    RUN_TEST(test_fetch_order_window_past_the_end_clamps);
    RUN_TEST(test_row_visible_inside_window);
    RUN_TEST(test_row_visible_before_window);
    RUN_TEST(test_row_visible_after_window);
    return UNITY_END();
}
