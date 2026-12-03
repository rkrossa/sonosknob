// Host test for the provisioning screen's layout against the 170 px safe circle (CLAUDE.md,
// HUD_SAFE_DIA/2 — components/theme/include/tokens.h). Unlike scripts/check-safe-circle.sh
// (which only checks the BACK_X/BACK_Y back-glyph box every screen defines), this reads
// EVERY element app_screen_provision.c positions by a known constant — heading, QR, address
// line, password line, Demo pill — and the REAL font_muli_20/font_muli_12 advance widths (via
// test/host/stubs/font_metrics, which reads the actual compiled glyph tables those two fonts
// ship, not an approximated char width), because a text label's width is the one thing a
// shell lint parsing #defines could never get right.
//
// What this does NOT cover: anything a screen positions from a runtime value rather than a
// constant (e.g. a list row whose y comes from a scroll offset). Only an on-device walk of the
// built LVGL object tree could catch that; see the report for why this repo doesn't have one
// yet.
#include "unity.h"
#include "safe_circle.h"
#include "tokens.h"
#include "font_metrics.h"
#include "app_screen_provision_layout.h"
#include "app_screen_now_playing_empty_layout.h"
#include "app_demo_button_dims.h"
#include "provision.h"
#include "provision_join_pure.h"
#include <stdio.h>
#include <string.h>

extern const lv_font_t font_muli_20;
extern const lv_font_t font_muli_16;
extern const lv_font_t font_muli_12;
extern const lv_font_t font_muli_30;

#define SAFE_RADIUS (HUD_SAFE_DIA / 2)

void setUp(void) {}
void tearDown(void) {}

// provision_pw_pure.c's own ALPHABET (digits 2-9, A-Z minus I/L/O — see provision_pw_pure.h):
// the real password is a runtime value, so the password line's guard uses the widest
// character in this alphabet PROVISION_PW_LEN times over, a worst case no real password can
// exceed. The length assertion below catches this drifting from provision_pw_pure.c unnoticed.
#define PW_ALPHABET "23456789ABCDEFGHJKMNPQRSTUVWXYZ"

static int32_t widest_char_width(const lv_font_t *font, const char *alphabet) {
    int32_t widest = 0;
    for (const char *p = alphabet; *p; p++) {
        char one[2] = {*p, 0};
        int32_t w = font_metrics_text_width(font, one, 0);
        TEST_ASSERT_TRUE(w > 0);
        if (w > widest) widest = w;
    }
    return widest;
}

static void check_label(const char *name, int32_t dy, int32_t text_w, int32_t line_h) {
    int32_t dist = safe_circle_worst_corner_dist(0, dy, text_w, line_h);
    printf("  %-16s dy=%-5d w=%-4d h=%-3d -> %3dpx from centre (radius %dpx)\n",
           name, dy, text_w, line_h, dist, SAFE_RADIUS);
    TEST_ASSERT_LESS_OR_EQUAL(SAFE_RADIUS, dist);
}

void test_heading_fits_the_safe_circle(void) {
    int32_t w = font_metrics_text_width(&font_muli_20, PROVISION_HEAD_TEXT, 0);
    TEST_ASSERT_TRUE(w > 0);
    check_label("heading", PROVISION_HEAD_Y, w, font_muli_20.line_height);
}

void test_qr_fits_the_safe_circle(void) {
    int32_t dist = safe_circle_worst_corner_dist(0, PROVISION_QR_DY, PROVISION_QR_SIZE,
                                                  PROVISION_QR_SIZE);
    printf("  %-16s dy=%-5d w=%-4d h=%-3d -> %3dpx from centre (radius %dpx)\n",
           "qr", PROVISION_QR_DY, PROVISION_QR_SIZE, PROVISION_QR_SIZE, dist, SAFE_RADIUS);
    TEST_ASSERT_LESS_OR_EQUAL(SAFE_RADIUS, dist);
}

void test_address_line_fits_the_safe_circle(void) {
    char addr[80];
    snprintf(addr, sizeof(addr), PROVISION_ADDR_FMT, PROVISION_AP_URL);
    int32_t w = font_metrics_text_width(&font_muli_12, addr, 0);
    TEST_ASSERT_TRUE(w > 0);
    check_label("address", PROVISION_ADDR_Y, w, font_muli_12.line_height);
}

void test_password_line_worst_case_fits_the_safe_circle(void) {
    TEST_ASSERT_EQUAL(31, (int)strlen(PW_ALPHABET));
    int32_t widest = widest_char_width(&font_muli_12, PW_ALPHABET);
    int32_t prefix_w = font_metrics_text_width(&font_muli_12, "Password: ", 0);
    int32_t w = prefix_w + widest * PROVISION_PW_LEN;
    check_label("password(worst)", PROVISION_PASS_Y, w, font_muli_12.line_height);
}

void test_demo_pill_fits_the_safe_circle(void) {
    check_label("demo pill", PROVISION_DEMO_Y, APP_DEMO_BUTTON_W, APP_DEMO_BUTTON_H);
}

// ── Join-in-progress state line (provision_join_pure.h), replacing the QR group ──────────────

// Every headline provision_join_headline() can ever return (a fixed, known-in-advance
// vocabulary) — the widest of them, not a runtime value, is what the safe-circle check needs.
static const char *const JOIN_HEADLINES[] = {
    PROVISION_JOIN_TEXT_JOINING,
    PROVISION_JOIN_TEXT_JOINED,
    PROVISION_JOIN_TEXT_WRONG_PASSWORD,
    PROVISION_JOIN_TEXT_NOT_FOUND,
    PROVISION_JOIN_TEXT_UNKNOWN,
};
#define JOIN_HEADLINES_COUNT (sizeof(JOIN_HEADLINES) / sizeof(JOIN_HEADLINES[0]))

void test_join_headline_worst_case_fits_the_safe_circle(void) {
    int32_t widest = 0;
    const char *widest_text = "";
    for (size_t i = 0; i < JOIN_HEADLINES_COUNT; i++) {
        int32_t w = font_metrics_text_width(&font_muli_20, JOIN_HEADLINES[i], 0);
        TEST_ASSERT_TRUE(w > 0);
        if (w > widest) { widest = w; widest_text = JOIN_HEADLINES[i]; }
    }
    printf("  widest join headline: \"%s\" (%dpx)\n", widest_text, widest);
    check_label("join headline", PROVISION_JOIN_LINE1_Y, widest, font_muli_20.line_height);
}

// The ssid line's box is a fixed width (LV_LABEL_LONG_DOT truncates whatever network name
// doesn't fit it), so the safe-circle check is against that constant directly, not a runtime
// ssid — see app_screen_provision_layout.h.
void test_join_ssid_box_fits_the_safe_circle(void) {
    check_label("join ssid box", PROVISION_JOIN_SSID_Y, PROVISION_JOIN_SSID_BOX_W,
                font_muli_16.line_height);
}

// ── Now Playing's empty state: every title app_now_playing_empty_title() can return ─────────

// "Waking up…" has a non-Latin-1 character (U+2026) the host stub's font_metrics_text_width
// doesn't resolve (it only walks the ASCII FORMAT0_TINY range each font_muli_*.c encodes), so
// it is measured on the board instead (see report) rather than faked here.
static const char *const EMPTY_TITLES[] = {
    "No speakers",
    "Looking for speakers",
};
#define EMPTY_TITLES_COUNT (sizeof(EMPTY_TITLES) / sizeof(EMPTY_TITLES[0]))

void test_empty_title_fits_the_safe_circle(void) {
    for (size_t i = 0; i < EMPTY_TITLES_COUNT; i++) {
        int32_t w = font_metrics_text_width(&font_muli_30, EMPTY_TITLES[i], 0);
        TEST_ASSERT_TRUE(w > 0);
        check_label(EMPTY_TITLES[i], EMPTY_TITLE_Y, w, font_muli_30.line_height);
    }
}

// The "Set up" button is the same pill shape/size as the Demo button (APP_DEMO_BUTTON_W/H) —
// one dims header, not a second copy of the same two numbers.
void test_empty_setup_button_fits_the_safe_circle(void) {
    check_label("empty setup", EMPTY_SETUP_Y, APP_DEMO_BUTTON_W, APP_DEMO_BUTTON_H);
}

void test_empty_demo_pill_fits_the_safe_circle(void) {
    check_label("empty demo pill", EMPTY_DEMO_Y, APP_DEMO_BUTTON_W, APP_DEMO_BUTTON_H);
}

int main(void) {
    UNITY_BEGIN();
    printf("provisioning screen vs. the %dpx safe circle:\n", SAFE_RADIUS);
    RUN_TEST(test_heading_fits_the_safe_circle);
    RUN_TEST(test_qr_fits_the_safe_circle);
    RUN_TEST(test_address_line_fits_the_safe_circle);
    RUN_TEST(test_password_line_worst_case_fits_the_safe_circle);
    RUN_TEST(test_demo_pill_fits_the_safe_circle);
    RUN_TEST(test_join_headline_worst_case_fits_the_safe_circle);
    RUN_TEST(test_join_ssid_box_fits_the_safe_circle);
    printf("Now Playing empty state vs. the %dpx safe circle:\n", SAFE_RADIUS);
    RUN_TEST(test_empty_title_fits_the_safe_circle);
    RUN_TEST(test_empty_setup_button_fits_the_safe_circle);
    RUN_TEST(test_empty_demo_pill_fits_the_safe_circle);
    return UNITY_END();
}
