// test_app_marquee.c — app_marquee.h's pure scroll decision: fit vs. overflow, one continuous
// lap (full text out past the left edge, shortened/dotted form back in from the right,
// settling at rest), the rest period (APP_MARQUEE_REST_MS), and the awake freeze.
#include "unity.h"
#include "app_marquee.h"

void setUp(void) {}
void tearDown(void) {}

// Duration of a full pass at APP_MARQUEE_SPEED_PX_PER_S, for a given px of travel.
static uint32_t pass_ms(int32_t travel) {
    return (uint32_t)((int64_t)travel * 1000 / APP_MARQUEE_SPEED_PX_PER_S);
}

static bool is_scrolling(app_marquee_mode_t mode) {
    return mode == APP_MARQUEE_SCROLL_FULL || mode == APP_MARQUEE_SCROLL_SHORT;
}

// Circular distance from `a` to `b` on a track of circumference `span`, in (-span/2, span/2].
// Two raw offsets that differ by an exact multiple of `span` are the same point on the lap —
// the text is offscreen on both sides of that "jump", so it isn't one.
static int32_t wrapped_delta(int32_t a, int32_t b, int32_t span) {
    int32_t d = (b - a) % span;
    if (d > span / 2) { d -= span; }
    if (d < -span / 2) { d += span; }
    return d;
}

void test_narrower_than_box_never_scrolls(void) {
    app_marquee_t m;
    app_marquee_init(&m);
    app_marquee_draw_t d = app_marquee_tick(&m, 100, 200, 0, true);
    TEST_ASSERT_EQUAL(APP_MARQUEE_REST, d.mode);
    TEST_ASSERT_EQUAL_INT32(0, d.offset_x);
    TEST_ASSERT_TRUE(d.fits);

    // Stays put over time too — never gets pulled into a lap just by ticking.
    d = app_marquee_tick(&m, 100, 200, 10000, true);
    TEST_ASSERT_EQUAL(APP_MARQUEE_REST, d.mode);
    TEST_ASSERT_EQUAL_INT32(0, d.offset_x);
    TEST_ASSERT_TRUE(d.fits);
}

void test_exactly_as_wide_as_box_never_scrolls(void) {
    app_marquee_t m;
    app_marquee_init(&m);
    app_marquee_draw_t d = app_marquee_tick(&m, 200, 200, 5000, true);
    TEST_ASSERT_EQUAL(APP_MARQUEE_REST, d.mode);
    TEST_ASSERT_EQUAL_INT32(0, d.offset_x);
    TEST_ASSERT_TRUE(d.fits);
}

// State 1: the start of the lap — exiting, full string, offset 0.
void test_start_of_lap_is_full_text_at_zero_offset(void) {
    app_marquee_t m;
    app_marquee_init(&m);
    app_marquee_draw_t d = app_marquee_tick(&m, 300, 200, 0, true);
    TEST_ASSERT_EQUAL(APP_MARQUEE_SCROLL_FULL, d.mode);
    TEST_ASSERT_EQUAL_INT32(0, d.offset_x);
    TEST_ASSERT_FALSE(d.fits);
}

// State 2: mid-exit — still the full string, offset proportional to elapsed time.
void test_mid_exit_is_full_text_with_proportional_offset(void) {
    app_marquee_t m;
    app_marquee_init(&m);
    int32_t text_w = 300;  // the full text width, not just the 100 px of overflow past the box
    uint32_t half = pass_ms(text_w) / 2;
    app_marquee_draw_t d = app_marquee_tick(&m, text_w, 200, half, true);
    TEST_ASSERT_EQUAL(APP_MARQUEE_SCROLL_FULL, d.mode);
    TEST_ASSERT_EQUAL_INT32(-(int32_t)(text_w / 2), d.offset_x);
}

// The last full-text frame: the box has nothing in it (the text's right edge, offset_x +
// text_w, has reached the box's left edge, 0) — this is the midpoint of the lap, not its end.
void test_text_fully_clears_box_mid_lap(void) {
    app_marquee_t m;
    app_marquee_init(&m);
    int32_t text_w = 300, box_w = 200;
    app_marquee_draw_t d = app_marquee_tick(&m, text_w, box_w, pass_ms(text_w), true);
    TEST_ASSERT_EQUAL(APP_MARQUEE_SCROLL_FULL, d.mode);
    TEST_ASSERT_EQUAL_INT32(0, d.offset_x + text_w);
}

// State 3: the handover — the very next sample switches to the shortened form while the box
// is still empty on both sides, which is exactly why the content can swap unseen here and
// nowhere else.
void test_handover_switches_content_while_box_is_empty(void) {
    app_marquee_t m;
    app_marquee_init(&m);
    int32_t text_w = 300, box_w = 200;
    app_marquee_draw_t last_full = app_marquee_tick(&m, text_w, box_w, pass_ms(text_w), true);
    TEST_ASSERT_EQUAL(APP_MARQUEE_SCROLL_FULL, last_full.mode);

    // +1 px worth of time: at this speed a single ms is sub-pixel and wouldn't move e at all.
    app_marquee_draw_t first_short = app_marquee_tick(&m, text_w, box_w, pass_ms(1), true);
    TEST_ASSERT_EQUAL(APP_MARQUEE_SCROLL_SHORT, first_short.mode);
    // Box empty on the "full" side (right edge at/past 0) and on the "short" side (left edge
    // at/past box_w) alike — nothing was on screen to see the form change.
    TEST_ASSERT_TRUE(last_full.offset_x + text_w <= 0);
    TEST_ASSERT_TRUE(first_short.offset_x >= box_w - 1);
}

// State 4: mid-re-entry — the shortened form, offset counting down from box_w toward 0.
void test_mid_reentry_is_short_text_counting_down_from_box_w(void) {
    app_marquee_t m;
    app_marquee_init(&m);
    int32_t text_w = 300, box_w = 200;
    int32_t total_span = text_w + box_w;
    // Halfway through the re-entry stretch (box_w px past the clear point).
    uint32_t e_ms = pass_ms(text_w + box_w / 2);
    app_marquee_draw_t d = app_marquee_tick(&m, text_w, box_w, e_ms, true);
    TEST_ASSERT_EQUAL(APP_MARQUEE_SCROLL_SHORT, d.mode);
    TEST_ASSERT_EQUAL_INT32(total_span - (text_w + box_w / 2), d.offset_x);
}

// State 5: rest — the shortened form, settled at offset 0.
void test_after_the_full_lap_it_rests_with_zero_offset(void) {
    app_marquee_t m;
    app_marquee_init(&m);
    int32_t text_w = 300, box_w = 200, total_span = text_w + box_w;
    app_marquee_tick(&m, text_w, box_w, pass_ms(total_span), true);  // land exactly at the end
    app_marquee_draw_t d = app_marquee_tick(&m, text_w, box_w, 1, true);  // one ms past it
    TEST_ASSERT_EQUAL(APP_MARQUEE_REST, d.mode);
    TEST_ASSERT_EQUAL_INT32(0, d.offset_x);
    TEST_ASSERT_FALSE(d.fits);
}

void test_rests_for_the_full_rest_period(void) {
    app_marquee_t m;
    app_marquee_init(&m);
    int32_t text_w = 300, box_w = 200, total_span = text_w + box_w;
    app_marquee_tick(&m, text_w, box_w, pass_ms(total_span), true);  // land exactly at the end
    app_marquee_tick(&m, text_w, box_w, 1, true);  // one ms past it: rest begins, 1 ms spent
    // One ms short of the full rest (APP_MARQUEE_REST_MS - 1 already spent, counting the ms
    // above): still resting.
    app_marquee_draw_t d = app_marquee_tick(&m, text_w, box_w, APP_MARQUEE_REST_MS - 2, true);
    TEST_ASSERT_EQUAL(APP_MARQUEE_REST, d.mode);
    TEST_ASSERT_EQUAL_INT32(0, d.offset_x);
}

void test_next_lap_begins_exactly_at_rest_boundary(void) {
    app_marquee_t m;
    app_marquee_init(&m);
    int32_t text_w = 300, box_w = 200, total_span = text_w + box_w;
    app_marquee_tick(&m, text_w, box_w, pass_ms(total_span), true);  // land exactly at the end
    app_marquee_tick(&m, text_w, box_w, 1, true);                    // rest begins
    app_marquee_draw_t d = app_marquee_tick(&m, text_w, box_w, APP_MARQUEE_REST_MS - 2, true);
    TEST_ASSERT_EQUAL(APP_MARQUEE_REST, d.mode);
    d = app_marquee_tick(&m, text_w, box_w, 1, true);  // crosses the boundary: a fresh lap
    TEST_ASSERT_EQUAL(APP_MARQUEE_SCROLL_FULL, d.mode);
    TEST_ASSERT_EQUAL_INT32(0, d.offset_x);
}

// Decision: the display being asleep freezes the clock outright rather than resetting or
// continuing to accrue time it isn't shown moving through — nothing happened on screen while
// asleep, so nothing should have happened to the lap either. Woken back up, it resumes from
// exactly where it was paused, not from the start.
void test_awake_false_mid_pass_freezes_then_resumes(void) {
    app_marquee_t m;
    app_marquee_init(&m);
    int32_t text_w = 300, box_w = 200;
    uint32_t half = pass_ms(text_w) / 2;
    app_marquee_draw_t d = app_marquee_tick(&m, text_w, box_w, half, true);
    TEST_ASSERT_EQUAL(APP_MARQUEE_SCROLL_FULL, d.mode);
    TEST_ASSERT_EQUAL_INT32(-(int32_t)(text_w / 2), d.offset_x);

    // Asleep for a long stretch: no movement, even though plenty of elapsed_ms is offered.
    d = app_marquee_tick(&m, text_w, box_w, 60000, false);
    TEST_ASSERT_EQUAL(APP_MARQUEE_SCROLL_FULL, d.mode);
    TEST_ASSERT_EQUAL_INT32(-(int32_t)(text_w / 2), d.offset_x);

    // Awake again: resumes from the frozen point, not from 0 and not from where 60s would
    // otherwise have carried it.
    d = app_marquee_tick(&m, text_w, box_w, 0, true);
    TEST_ASSERT_EQUAL(APP_MARQUEE_SCROLL_FULL, d.mode);
    TEST_ASSERT_EQUAL_INT32(-(int32_t)(text_w / 2), d.offset_x);
}

// The guard against the behaviour this whole change is about: the text must never reverse or
// snap. Sampled every 10 ms across several full laps (including the "clear the box on the
// left" / "re-enter from the right" transition, which is a huge jump in the raw offset_x
// number but is the exact same point on the lap, mod total_span — text offscreen on both
// sides of it), the offset only ever moves a small, constant step in one direction — and that
// still holds now that the content (full vs. shortened) also changes at that exact point.
void test_offset_never_jumps_more_than_one_ticks_travel_across_the_wrap(void) {
    app_marquee_t m;
    app_marquee_init(&m);
    int32_t text_w = 300, box_w = 200;
    int32_t total_span = text_w + box_w;
    uint32_t tick_ms = 10;
    int32_t max_step = (int32_t)((int64_t)tick_ms * APP_MARQUEE_SPEED_PX_PER_S / 1000) + 2;

    app_marquee_draw_t prev = app_marquee_tick(&m, text_w, box_w, 0, true);
    for (int i = 0; i < 2000; i++) {  // several laps' worth of 10 ms ticks
        app_marquee_draw_t cur = app_marquee_tick(&m, text_w, box_w, tick_ms, true);
        if (is_scrolling(prev.mode) && is_scrolling(cur.mode)) {
            int32_t delta = wrapped_delta(prev.offset_x, cur.offset_x, total_span);
            TEST_ASSERT_TRUE(delta <= 0);           // always the same way around the lap
            TEST_ASSERT_TRUE(-delta <= max_step);   // never more than one tick's worth
        }
        prev = cur;
    }
}

int main(void) {
    UNITY_BEGIN();
    RUN_TEST(test_narrower_than_box_never_scrolls);
    RUN_TEST(test_exactly_as_wide_as_box_never_scrolls);
    RUN_TEST(test_start_of_lap_is_full_text_at_zero_offset);
    RUN_TEST(test_mid_exit_is_full_text_with_proportional_offset);
    RUN_TEST(test_text_fully_clears_box_mid_lap);
    RUN_TEST(test_handover_switches_content_while_box_is_empty);
    RUN_TEST(test_mid_reentry_is_short_text_counting_down_from_box_w);
    RUN_TEST(test_after_the_full_lap_it_rests_with_zero_offset);
    RUN_TEST(test_rests_for_the_full_rest_period);
    RUN_TEST(test_next_lap_begins_exactly_at_rest_boundary);
    RUN_TEST(test_awake_false_mid_pass_freezes_then_resumes);
    RUN_TEST(test_offset_never_jumps_more_than_one_ticks_travel_across_the_wrap);
    return UNITY_END();
}
