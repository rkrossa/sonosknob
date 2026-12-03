// test_app_marquee_label.c — app_marquee_label.c's binding to the pure app_marquee.h decision.
// Built against test/host/stubs/lvgl_fake, a fake LVGL that reproduces the one behaviour that
// matters here: LV_LABEL_LONG_DOT writes the "…" cut into the label's own text buffer, so a
// read of it stops being the full string the instant the shortened form has been applied — see
// lvgl_fake.c.
#include "unity.h"
#include "app_marquee_label.h"
#include <string.h>

void setUp(void) {}
void tearDown(void) {}

static const lv_font_t s_font = {.char_w = 5, .line_h = 20};

// 30 'A's at 5 px/char: text_w 150, box_w 100 -> doesn't fit; total_span 250 px at 40 px/s ==
// 6250 ms for one full lap (out past the left edge, back in from the right).
static const char *s_title = "AAAAAAAAAAAAAAAAAAAAAAAAAAAAAA";

static void drive_into_rest(app_marquee_label_t *m) {
    app_marquee_label_init(m, NULL, &s_font, 0, 100);
    app_marquee_label_set_text(m, s_title);
    app_marquee_label_tick(m, 6251, true);  // one full lap plus 1 ms: lands at rest
    TEST_ASSERT_TRUE(m->marquee.resting);
}

// The reported defect: the rest never happens — the shortened form slides in and scrolling
// starts again immediately. Root cause: once SHORT/REST applies LV_LABEL_LONG_DOT, reading
// the label's own text back (what the old code measured) returns the dotted, box-width form,
// which always "fits" its own box — so the very next tick sees fits == true and resets the
// lap, dropping the rest timer back to zero before it ever counted the 5-8 s hold.
void test_rest_holds_instead_of_restarting_the_lap(void) {
    app_marquee_label_t m;
    drive_into_rest(&m);
    uint32_t phase_at_rest_start = m.marquee.phase_ms;

    app_marquee_label_tick(&m, 50, true);  // next animation frame, well under the 8 s hold

    TEST_ASSERT_TRUE(m.marquee.resting);
    TEST_ASSERT_TRUE(m.marquee.phase_ms >= phase_at_rest_start);
}

// Step 6 of the owner's spec: the rest ends by swapping the shortened form back to the full
// text. The label's own buffer holds the dotted form at rest (apply_short's doing, correct);
// the next lap's FULL phase must put the full string back in it, not scroll the leftover dots.
void test_next_lap_scrolls_the_full_text_again(void) {
    app_marquee_label_t m;
    drive_into_rest(&m);
    TEST_ASSERT_NOT_NULL(strstr(lv_label_get_text(m.label), "..."));

    // Cross the full 8 s rest boundary into the start of the next lap.
    app_marquee_label_tick(&m, APP_MARQUEE_REST_MS, true);

    TEST_ASSERT_EQUAL_STRING(s_title, lv_label_get_text(m.label));
}

// A freshly created LVGL label shows its own placeholder ("Text" — see lvgl_fake.c's
// lv_label_create) until init clears it. init() must leave the label showing nothing, not that
// stray default, so a screen built with nothing loaded yet shows a blank line rather than
// LVGL's own word for "nothing set".
void test_init_clears_lvgl_default_text(void) {
    app_marquee_label_t m;
    app_marquee_label_init(&m, NULL, &s_font, 0, 100);
    TEST_ASSERT_EQUAL_STRING("", lv_label_get_text(m.label));
}

int main(void) {
    UNITY_BEGIN();
    RUN_TEST(test_rest_holds_instead_of_restarting_the_lap);
    RUN_TEST(test_next_lap_scrolls_the_full_text_again);
    RUN_TEST(test_init_clears_lvgl_default_text);
    return UNITY_END();
}
