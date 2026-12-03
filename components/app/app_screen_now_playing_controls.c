// app_screen_now_playing_controls.c — the other half of app_screen_now_playing.c (split at
// 300 lines; see app_screen_now_playing_priv.h). Owns: the play/pause disc + its pressed
// state, prev/next, the volume icon+number, and the Music/Volumes doors.
#include "app_screen_now_playing_priv.h"
#include "app_screen_now_playing_empty_layout.h"
#include "app_demo_button.h"
#include "app_icon.h"
#include "app_battery_icon.h"
#include "power_battery.h"
#include "power_idle_sleep.h"
#include "app_touch_feedback_apply.h"
#include "tokens.h"
#include "fonts.h"

#define DISC_X 149
#define DISC_Y 213
#define DISC_D  62
#define SIDE_BTN_X_L  79
#define SIDE_BTN_X_R 233
#define SIDE_BTN_Y   220
#define SIDE_BTN_D    48
#define DOOR_Y 276
#define DOOR_W  48
#define DOOR_H  44
#define DOOR_X_L  77
#define DOOR_X_R 235

static void fire_play_pause(lv_event_t *e) { (void)e; s_on_play_pause(); }
static void fire_prev(lv_event_t *e)       { (void)e; s_on_prev(); }
static void fire_next(lv_event_t *e)       { (void)e; s_on_next(); }
static void fire_music(lv_event_t *e)      { (void)e; s_on_music_door(); }
static void fire_volumes(lv_event_t *e)    { (void)e; s_on_volumes_door(); }
static void fire_demo(lv_event_t *e)       { (void)e; s_on_demo(); }
static void fire_setup(lv_event_t *e)      { (void)e; s_on_setup(); }

static void build_battery(lv_obj_t *parent);

// The Prev button's own clickable box — s_prev (app_screen_now_playing_priv.h) is the icon
// label inside it (what the empty-state visibility list hides/shows), not the box RING is
// applied to. Kept only for app_screen_now_playing_set_demo_pressed() below.
static lv_obj_t *s_prev_box;

static lv_obj_t *build_side_button(lv_obj_t *parent, int32_t x, uint32_t codepoint,
                                    lv_event_cb_t on_click, lv_obj_t **out_box) {
    lv_obj_t *box = lv_obj_create(parent);
    lv_obj_remove_style_all(box);
    lv_obj_set_size(box, SIDE_BTN_D, SIDE_BTN_D);
    lv_obj_set_style_radius(box, LV_RADIUS_CIRCLE, 0);
    lv_obj_align(box, LV_ALIGN_TOP_LEFT, x, SIDE_BTN_Y);
    lv_obj_set_clickable(box, true);
    ensure_touch_floor(box, SIDE_BTN_D, SIDE_BTN_D);
    lv_obj_add_event_cb(box, on_click, LV_EVENT_CLICKED, NULL);
    // 09-touch-feedback.png "Previous/Next track": brass ring + translucent fill while held.
    app_touch_feedback_ring(box);
    if (out_box) *out_box = box;
    lv_obj_t *icon = make_icon(box, codepoint, &font_icons_24, KNOB_TAAGE);
    lv_obj_center(icon);
    return icon;
}

void build_transport(lv_obj_t *parent) {
    s_disc = lv_obj_create(parent);
    lv_obj_remove_style_all(s_disc);
    lv_obj_set_size(s_disc, DISC_D, DISC_D);
    lv_obj_set_style_radius(s_disc, LV_RADIUS_CIRCLE, 0);
    lv_obj_set_style_bg_color(s_disc, lv_color_hex(KNOB_KALK), 0);
    lv_obj_set_style_bg_opa(s_disc, LV_OPA_COVER, 0);
    // 3:1047 "Pause touch down": the disc fills amber the instant a finger is on it — the one
    // INVERT control (09-touch-feedback.png), every other control here is RING instead.
    app_touch_feedback_invert(s_disc, KNOB_MESSING);
    lv_obj_align(s_disc, LV_ALIGN_TOP_LEFT, DISC_X, DISC_Y);
    lv_obj_set_clickable(s_disc, true);
    ensure_touch_floor(s_disc, DISC_D, DISC_D);
    lv_obj_add_event_cb(s_disc, fire_play_pause, LV_EVENT_CLICKED, NULL);

    s_disc_icon = lv_label_create(s_disc);
    lv_obj_set_style_text_font(s_disc_icon, &font_icons_28, 0);
    lv_obj_set_style_text_color(s_disc_icon, lv_color_hex(KNOB_BROND), 0);
    lv_obj_center(s_disc_icon);

    s_prev = build_side_button(parent, SIDE_BTN_X_L, APP_ICON_PREV, fire_prev, &s_prev_box);
    s_next = build_side_button(parent, SIDE_BTN_X_R, APP_ICON_NEXT, fire_next, NULL);
}

void build_volume_row(lv_obj_t *parent) {
    s_vol_icon = make_icon(parent, APP_ICON_VOLUME, &font_icons_24, KNOB_MESSING);
    lv_obj_align(s_vol_icon, LV_ALIGN_TOP_LEFT, 145, 289);

    s_vol_num = lv_label_create(parent);
    lv_obj_set_style_text_font(s_vol_num, &font_inter_med_23, 0);
    lv_obj_set_style_text_color(s_vol_num, lv_color_hex(KNOB_SOLBRAENDT), 0);
    place_centered(s_vol_num, 189, 284, 42);

    s_turn = lv_label_create(parent);
    lv_obj_set_style_text_font(s_turn, &font_inter_med_8, 0);
    lv_obj_set_style_text_color(s_turn, lv_color_hex(KNOB_TAAGE_TURN), 0);
    // Spec tracking is 1.1px; LVGL letter_space is whole pixels, so this rounds to 1.
    lv_obj_set_style_text_letter_space(s_turn, 1, 0);
    lv_label_set_text(s_turn, "TURN TO ADJUST");
    // 317: the volume number's box ends at ~312, so 313 crowded it, and the sheet's 320 left
    // the battery below no room inside the safe circle. 317 + the font's 12 px line box ends
    // at 329, two clear pixels above BATT_Y.
    place_centered(s_turn, 180, 317, 140);

    build_battery(parent);
}

// ---- Battery icon (README item 11, docs/design/figma/10-battery-icon.png) — below TURN TO
// ADJUST. Geometry below is measured off the sheet 1:1 (cell 34x12, 3 segments 8x6 with 1 px
// gaps and 3 px padding, bolt 8 wide flush to the cell's full height, 4 px to its right), just
// translated to this screen's coordinates. The sheet's own 334 put the farthest corner
// (209,346) ~168.5 px from the panel centre: inside the 170 px safe radius by a pixel and a
// half, which is not margin on a round panel. 331 with the hint line raised to 317 keeps two
// clear pixels under the text, stays clear of the volume number above it, and puts the corner
// back at ~165 px. Watched on the display at 328, where it overlapped the hint, and at 313/328,
// where the hint met the volume. Not a touch target: no ensure_touch_floor.
#define BATT_CENTER_X   180
#define BATT_Y          331
#define BATT_CELL_W      34
#define BATT_CELL_H      12
#define BATT_CELL_X     (BATT_CENTER_X - BATT_CELL_W / 2)
#define BATT_SEG_W        8
#define BATT_SEG_H        6
#define BATT_SEG_GAP      1
#define BATT_SEG_PAD_L    3
#define BATT_SEG_PAD_T    3
#define BATT_BOLT_GAP     4
#define BATT_BOLT_W       8

lv_obj_t *s_batt_cell, *s_batt_seg[3], *s_batt_bolt;

// power_battery_level()'s own hysteresis hold — carried across calls, same shape as
// power_cable_on()'s was_on_cable. Starts FULL so a cold boot doesn't flash LOW before the
// first real reading settles.
static power_battery_level_t s_batt_level = POWER_BATTERY_FULL;

// Unfilled segments share the lit colour at ~16% opacity (measured off the sheet: an unfilled
// segment is the same hue as the cell's own level, just faded — not a separate neutral grey).
#define BATT_SEG_OPA_DIM 40

static void build_battery(lv_obj_t *parent) {
    s_batt_cell = lv_obj_create(parent);
    lv_obj_remove_style_all(s_batt_cell);
    lv_obj_set_size(s_batt_cell, BATT_CELL_W, BATT_CELL_H);
    lv_obj_set_style_radius(s_batt_cell, 2, 0);
    lv_obj_set_style_border_width(s_batt_cell, 1, 0);
    lv_obj_set_style_border_color(s_batt_cell, lv_color_hex(KNOB_TAAGE_TURN), 0);
    lv_obj_set_style_bg_opa(s_batt_cell, LV_OPA_TRANSP, 0);
    lv_obj_align(s_batt_cell, LV_ALIGN_TOP_LEFT, BATT_CELL_X, BATT_Y);

    for (int i = 0; i < 3; i++) {
        lv_obj_t *seg = lv_obj_create(parent);
        lv_obj_remove_style_all(seg);
        lv_obj_set_size(seg, BATT_SEG_W, BATT_SEG_H);
        lv_obj_set_style_radius(seg, 1, 0);
        lv_obj_set_style_bg_opa(seg, LV_OPA_COVER, 0);
        lv_obj_align(seg, LV_ALIGN_TOP_LEFT,
                     BATT_CELL_X + BATT_SEG_PAD_L + i * (BATT_SEG_W + BATT_SEG_GAP),
                     BATT_Y + BATT_SEG_PAD_T);
        s_batt_seg[i] = seg;
    }

    // A lightning-bolt zigzag, local coordinates 0..BATT_BOLT_W x 0..BATT_CELL_H — matches the
    // sheet's Attached-variant glyph. Hidden (not just transparent) when not on the cable.
    static const lv_point_precise_t bolt_pts[] = { {5, 0}, {1, 7}, {5, 7}, {3, 12} };
    s_batt_bolt = lv_line_create(parent);
    lv_line_set_points(s_batt_bolt, bolt_pts, 4);
    lv_obj_set_style_line_width(s_batt_bolt, 2, 0);
    lv_obj_set_style_line_rounded(s_batt_bolt, true, 0);
    lv_obj_set_pos(s_batt_bolt, BATT_CELL_X + BATT_CELL_W + BATT_BOLT_GAP, BATT_Y);
}

void app_screen_now_playing_update_battery(void) {
    s_batt_level = power_battery_level(power_idle_sleep_mv(), s_batt_level);
    power_battery_level_t level = s_batt_level;
    app_battery_icon_state_t st = app_battery_icon_state(level, power_idle_sleep_on_cable());

    uint32_t color = level == POWER_BATTERY_LOW ? KNOB_BATTERY_LOW
                    : level == POWER_BATTERY_MEDIUM ? KNOB_SOLBRAENDT : KNOB_BATTERY_FULL;

    for (int i = 0; i < 3; i++) {
        lv_obj_set_style_bg_color(s_batt_seg[i], lv_color_hex(color), 0);
        lv_obj_set_style_bg_opa(s_batt_seg[i], i < st.segments_lit ? LV_OPA_COVER : BATT_SEG_OPA_DIM, 0);
    }
    lv_obj_set_style_line_color(s_batt_bolt, lv_color_hex(color), 0);
    lv_obj_set_hidden(s_batt_bolt, !st.bolt_shown);
}

// Music/Volumes doors: identical shape (icon above a one-word label, inside a wider-than-tall
// touch target), differing only in glyph/label/callback/x — built once through this. Browse
// music's own screen doesn't exist yet, so its callback is still app_nav_stub (see
// app_screen.c); Volumes opens the real Volume screen (app_screen_volume.h,
// app_screen_on_door_volume).
// Returns the box (icon + label are its children), not the label — see priv.h.
static lv_obj_t *build_door(lv_obj_t *parent, int32_t x, uint32_t codepoint, const char *text,
                             lv_event_cb_t on_click) {
    lv_obj_t *box = lv_obj_create(parent);
    lv_obj_remove_style_all(box);
    lv_obj_set_size(box, DOOR_W, DOOR_H);
    lv_obj_set_style_radius(box, 12, 0);
    lv_obj_align(box, LV_ALIGN_TOP_LEFT, x, DOOR_Y);
    lv_obj_set_clickable(box, true);
    ensure_touch_floor(box, DOOR_W, DOOR_H);
    lv_obj_add_event_cb(box, on_click, LV_EVENT_CLICKED, NULL);
    // 09-touch-feedback.png "Music/Volume shortcut": same RING rule as the round transport
    // buttons, just on this door's own rounded-rect shape instead of a circle.
    app_touch_feedback_ring(box);

    lv_obj_t *icon = make_icon(box, codepoint, &font_icons_24, KNOB_TAAGE);
    lv_obj_align(icon, LV_ALIGN_TOP_LEFT, 14, 5);

    lv_obj_t *label = lv_label_create(box);
    lv_obj_set_style_text_font(label, &font_inter_reg_9, 0);
    lv_obj_set_style_text_color(label, lv_color_hex(KNOB_TAAGE_DOOR), 0);
    lv_label_set_text(label, text);
    place_centered(label, 24, 29, DOOR_W);
    return box;
}

void build_doors(lv_obj_t *parent) {
    s_music_door = build_door(parent, DOOR_X_L, APP_ICON_PLAYLIST, "Music", fire_music);
    s_volumes_door = build_door(parent, DOOR_X_R, APP_ICON_GRID, "Volumes", fire_volumes);
}

void app_screen_now_playing_set_demo_pressed(bool pressed) {
    if (!s_prev_box) { return; }
    if (pressed) { lv_obj_add_state(s_prev_box, LV_STATE_PRESSED); }
    else { lv_obj_clear_state(s_prev_box, LV_STATE_PRESSED); }
}

// The original layout: icon, title ("Looking for speakers"/"No speakers"/"Waking up…" —
// app_now_playing_empty_title()), the Demo pill 10 s later (commit 8ade52c's QR-offered variant
// — title pushed up, icon hidden, a 100 px QR squeezed in below it — is reverted; see
// app_screen_now_playing_empty_layout.h for why). The "Set up" button is the one new element,
// above the title at a fixed spot both the looking and no-speakers titles share — hidden until
// app_nav_home_qr_offer() says so — it leads to the full provisioning screen
// (app_nav_door_provision) rather than drawing a second, smaller QR here.
void build_empty_state(lv_obj_t *parent) {
    s_empty_icon = make_icon(parent, APP_ICON_WIFI_FIND, &font_icons_36_quiet, KNOB_TAAGE);
    lv_obj_align(s_empty_icon, LV_ALIGN_CENTER, 0, EMPTY_ICON_Y);

    s_empty_title = lv_label_create(parent);
    lv_obj_set_style_text_font(s_empty_title, &font_muli_30, 0);
    lv_obj_set_style_text_color(s_empty_title, lv_color_hex(KNOB_KALK), 0);
    lv_label_set_text(s_empty_title, "No speakers");
    lv_obj_align(s_empty_title, LV_ALIGN_CENTER, 0, EMPTY_TITLE_Y);

    // Hidden until app_nav_home_qr_offer() says so — set_empty() flips it with the rest. Tapping
    // it does nothing to the AP by itself (app_screen.c's door handler does, only once pressed).
    s_empty_setup = app_pill_button_build(parent, EMPTY_SETUP_Y, "Set up", fire_setup);

    // Hidden until app_demo_gate.h says the household has stayed empty long enough that a
    // first discovery sweep has had its chance — set_empty() flips it with the rest.
    s_empty_demo = app_demo_button_build(parent, EMPTY_DEMO_Y, fire_demo);
}
