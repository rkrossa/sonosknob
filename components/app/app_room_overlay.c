// app_room_overlay.c — see app_room_overlay.h. Absolute pixel placement (relative to the
// sheet, not the panel) follows the Figma "speaker picker" frames (spec.md): same
// title/subtitle/close-X position and type, same row glyph+name+second-line layout, focus and
// selection drawn apart per 08-speaker-picker-dial.png, a peeking next-row sliver and a
// dwell-commit progress bar under the quiet line.
#include "app_room_overlay.h"
#include "app_room_overlay_text.h"
#include "app_list_scroll.h"
#include "app_room_icon.h"
#include "app_icon.h"
#include "app_touch_feedback_apply.h"
#include "app_nav.h"  // APP_NAV_ROOM_COMMIT_MS: the dwell bar's own fraction, read not duplicated
#include "tokens.h"
#include "fonts.h"
#include <stdint.h>

// Sheet bounding box: just the title+subtitle+rows+quiet line+bar, so a tap outside it (still
// on-screen) falls through to the backdrop behind it and dismisses, per app_room_overlay.h.
// Unchanged from the original frame's sheet: taller rows + tighter gaps (below) fill it
// without a shrink.
#define SHEET_X  48
#define SHEET_Y  85
#define SHEET_W 264
#define SHEET_H 219

#define TITLE_X  16
#define TITLE_Y   3
#define TITLE_W 190

#define SUBTITLE_X  16
#define SUBTITLE_Y  33
#define SUBTITLE_W 220

// Close X: design centres it near (286,104) panel-absolute, a 13x9 glyph; Inter has no
// dedicated close icon (the Material Symbols subset in font_icons_* was never generated with
// one — see scripts/gen-fonts.sh's ICON_RANGE), so this reuses "x" multiplication sign
// (U+00D7), already baked into every Inter face's Latin-1 range.
#define CLOSE_X (286 - SHEET_X)
#define CLOSE_Y (104 - SHEET_Y)
#define CLOSE_HIT_PAD 27  // ~16 px glyph -> 70 px hit area (CLAUDE.md)

// Rows: taller (60 px, was 44) and tighter-gapped (8 px, was 26) than the first cut, per the
// owner's "no dead grey area" pass — the sheet's own height is unchanged, this just spends it
// on content instead of a hole. Each row's tap target still clears the 70 px CLAUDE.md floor:
// CARD_HIT_PAD extends ext_click_area beyond the drawn card into (and slightly past) the
// tightened gap, so touch reliability does not cost anything the tighter visual gap took back.
#define CARD_W      240
#define CARD_H       60
#define ROW_GAP       8
#define ROW_PITCH   (CARD_H + ROW_GAP)  // one row's worth of drag distance (app_list_scroll.h)
#define CARD_HIT_PAD  5  // (70 - CARD_H) / 2: total hit height per row stays 70
#define CARD_X      ((SHEET_W - CARD_W) / 2)

// The rows live in their own clipped container between the fixed header (title/subtitle) and
// the fixed footer (quiet line/bar) — only this container's content ever moves, and only via
// app_list_scroll.h's window (see on_rows_pressing() below), never LVGL's own scrolling.
#define ROWS_Y       51
#define ROWS_H      (SHEET_H - ROWS_Y)
#define ROW0_CARD_Y   0  // relative to s_rows, which already sits at ROWS_Y

#define ROW_ICON_X   16
#define ROW_TEXT_X   50   // icon left + icon width + gap
#define ROW_NAME_Y   16
#define ROW_LINE2_Y  32
#define ROW_CHECK_W  24

// Quiet line (dismiss countdown or dwell-commit text) + its progress bar, under the last
// visible row. Bar track is always drawn (07's frame shows it empty before the first detent);
// the fill only grows once dwelling (08's frame).
#define DISMISS_Y  183
#define BAR_X       16
#define BAR_Y      195
#define BAR_W     (SHEET_W - 2 * BAR_X)
#define BAR_H        2

// The next room's card peeks under the last visible row, clipped by s_rows's own bottom edge
// (LVGL clips children to their parent's rect by default — no clip_corner needed, s_rows has
// no rounded corners of its own). Decorative only: not clickable, no ext_click_area, never
// counted as a row's hit area. Relative to s_rows, which sits at ROWS_Y: same absolute 199 px
// as before (ROWS_Y + PEEK_Y == 51 + 148).
#define PEEK_Y     148

static lv_obj_t *s_backdrop, *s_sheet, *s_rows, *s_title, *s_subtitle, *s_close, *s_quiet_line;
static lv_obj_t *s_bar_track, *s_bar_fill;
static lv_obj_t *s_card[APP_ROOM_OVERLAY_VISIBLE];
static lv_obj_t *s_icon[APP_ROOM_OVERLAY_VISIBLE];
static lv_obj_t *s_name[APP_ROOM_OVERLAY_VISIBLE];
static lv_obj_t *s_line2[APP_ROOM_OVERLAY_VISIBLE];
static lv_obj_t *s_check[APP_ROOM_OVERLAY_VISIBLE];
static size_t s_row_player[APP_ROOM_OVERLAY_VISIBLE];  // slot -> real player index, this redraw
static lv_obj_t *s_peek_card, *s_peek_icon, *s_peek_name, *s_peek_line2;
static void (*s_on_dismiss)(void);
static void (*s_on_commit_cursor)(void);
static void (*s_on_tap_row)(size_t player_index);
static void (*s_on_drag_step)(int dir);

// Drag state for s_rows: a touch drag moves app_nav's own cursor, one detent per ROW_PITCH of
// travel (app_list_scroll_drag_steps()), the same path a knob turn takes — never a second,
// LVGL-scroll copy of the window (CLAUDE.md). s_drag_steps_done is how many of those detents
// this press has already fired, so PRESSING only fires the remainder each time it runs.
static int32_t s_drag_start_y;
static int s_drag_steps_done;
static bool s_dragging;

static void fire_dismiss(lv_event_t *e) { (void)e; s_on_dismiss(); }
static void fire_commit_cursor(lv_event_t *e) { (void)e; s_on_commit_cursor(); }

static void fire_tap_row(lv_event_t *e) {
    size_t slot = (size_t)(uintptr_t)lv_event_get_user_data(e);
    s_on_tap_row(s_row_player[slot]);
}

static void on_rows_pressed(lv_event_t *e) {
    (void)e;
    lv_point_t p;
    lv_indev_get_point(lv_indev_active(), &p);
    s_drag_start_y = p.y;
    s_drag_steps_done = 0;
    s_dragging = false;
}

// Below this, a press is jitter, not a drag — LVGL's own default scroll_limit (lv_indev.c),
// kept here too since s_rows's native scrolling is off and can no longer make that call for us.
#define DRAG_JITTER_PX 10

// Fires one on_drag_step() per whole row the finger has crossed since the press started,
// exactly as if a knob detent had turned that many times — see app_list_scroll_drag_steps().
// Once the finger has moved past jitter, lv_indev_wait_release() swallows the rest of the
// touch so release never also fires a tap — a row's own, or fire_commit_cursor's — for
// whatever ends up under the finger (app_screen.c's on_gesture does the same for its swipe).
static void on_rows_pressing(lv_event_t *e) {
    (void)e;
    lv_indev_t *indev = lv_indev_active();
    lv_point_t p;
    lv_indev_get_point(indev, &p);
    int32_t delta = s_drag_start_y - p.y;  // finger up -> positive -> window moves forward

    int steps = app_list_scroll_drag_steps(delta, ROW_PITCH);
    int fire = steps - s_drag_steps_done;
    if (fire != 0) {
        int dir = (fire > 0) ? 1 : -1;
        for (int i = 0; i != fire; i += dir) s_on_drag_step(dir);
        s_drag_steps_done = steps;
    }

    if (!s_dragging && (delta > DRAG_JITTER_PX || delta < -DRAG_JITTER_PX)) {
        s_dragging = true;
        lv_indev_wait_release(indev);
    }
}

static void on_rows_released(lv_event_t *e) {
    (void)e;
    s_dragging = false;
    s_drag_steps_done = 0;
}

static int32_t row_card_y(size_t i) {
    return ROW0_CARD_Y + (int32_t)i * (CARD_H + ROW_GAP);
}

// Shared by the two tappable rows and the decorative peek card below them: icon + name +
// second line, same layout either way. Clickability is the caller's own (build_row() vs.
// build_peek_card()), not this helper's.
static void build_row_contents(lv_obj_t *card, lv_obj_t **icon, lv_obj_t **name,
                                 lv_obj_t **line2) {
    *icon = lv_label_create(card);
    lv_obj_set_style_text_font(*icon, &font_icons_24, 0);
    lv_obj_align(*icon, LV_ALIGN_LEFT_MID, ROW_ICON_X, 0);

    *name = lv_label_create(card);
    lv_obj_set_style_text_font(*name, &font_inter_med_15, 0);
    lv_label_set_long_mode(*name, LV_LABEL_LONG_DOT);
    lv_obj_set_width(*name, CARD_W - ROW_TEXT_X - ROW_CHECK_W - 24);
    lv_obj_set_pos(*name, ROW_TEXT_X, ROW_NAME_Y);

    *line2 = lv_label_create(card);
    lv_obj_set_style_text_font(*line2, &font_inter_reg_11, 0);
    lv_obj_set_style_text_color(*line2, lv_color_hex(KNOB_TAAGE_TURN), 0);
    lv_label_set_long_mode(*line2, LV_LABEL_LONG_DOT);
    lv_obj_set_width(*line2, CARD_W - ROW_TEXT_X - ROW_CHECK_W - 24);
    lv_obj_set_pos(*line2, ROW_TEXT_X, ROW_LINE2_Y);
}

static lv_obj_t *build_row(lv_obj_t *parent, size_t i) {
    lv_obj_t *card = lv_obj_create(parent);
    lv_obj_remove_style_all(card);
    lv_obj_set_size(card, CARD_W, CARD_H);
    lv_obj_set_pos(card, CARD_X, row_card_y(i));
    lv_obj_set_style_radius(card, 14, 0);
    lv_obj_set_style_bg_color(card, lv_color_hex(KNOB_GLOD), 0);
    lv_obj_set_style_border_color(card, lv_color_hex(KNOB_SOLBRAENDT), 0);
    lv_obj_set_style_border_opa(card, LV_OPA_COVER, 0);
    lv_obj_set_clickable(card, true);
    lv_obj_set_ext_click_area(card, CARD_HIT_PAD);
    lv_obj_add_event_cb(card, fire_tap_row, LV_EVENT_CLICKED, (void *)(uintptr_t)i);
    // A card is almost always the object LVGL's hit-test actually lands on (it covers nearly
    // all of s_rows), so the drag handlers registered on s_rows alone would rarely fire; every
    // card needs its own copy of the same three to see the drag start under it.
    lv_obj_add_event_cb(card, on_rows_pressed, LV_EVENT_PRESSED, NULL);
    lv_obj_add_event_cb(card, on_rows_pressing, LV_EVENT_PRESSING, NULL);
    lv_obj_add_event_cb(card, on_rows_released, LV_EVENT_RELEASED, NULL);
    lv_obj_add_event_cb(card, on_rows_released, LV_EVENT_PRESS_LOST, NULL);
    // 09-touch-feedback.png "Room checkbox row": same RING whether or not this row is already
    // selected (is_selected's own KNOB_GLOD/KNOB_SOLBRAENDT below look the same held or not).
    app_touch_feedback_ring(card);

    build_row_contents(card, &s_icon[i], &s_name[i], &s_line2[i]);

    lv_obj_t *check = lv_label_create(card);
    lv_obj_set_style_text_font(check, &font_icons_24, 0);
    lv_obj_set_style_text_color(check, lv_color_hex(KNOB_SOLBRAENDT), 0);
    lv_obj_align(check, LV_ALIGN_RIGHT_MID, -14, 0);
    char glyph[4];
    app_icon_glyph(APP_ICON_CHECK, glyph);
    lv_label_set_text(check, glyph);
    s_check[i] = check;

    return card;
}

static lv_obj_t *build_peek_card(lv_obj_t *parent) {
    lv_obj_t *card = lv_obj_create(parent);
    lv_obj_remove_style_all(card);
    lv_obj_set_size(card, CARD_W, CARD_H);
    lv_obj_set_pos(card, CARD_X, PEEK_Y);
    lv_obj_set_style_radius(card, 14, 0);
    lv_obj_set_style_bg_opa(card, LV_OPA_TRANSP, 0);
    lv_obj_set_style_border_width(card, 0, 0);
    lv_obj_set_clickable(card, false);  // decorative: no hit area, per app_room_overlay.h

    build_row_contents(card, &s_peek_icon, &s_peek_name, &s_peek_line2);
    lv_obj_set_style_text_color(s_peek_icon, lv_color_hex(KNOB_TAAGE_ARTIST), 0);
    lv_obj_set_style_text_color(s_peek_name, lv_color_hex(KNOB_KRIDT), 0);

    return card;
}

void app_room_overlay_build(void (*on_dismiss)(void), void (*on_commit_cursor)(void),
                             void (*on_tap_row)(size_t player_index),
                             void (*on_drag_step)(int dir)) {
    s_on_dismiss = on_dismiss;
    s_on_commit_cursor = on_commit_cursor;
    s_on_tap_row = on_tap_row;
    s_on_drag_step = on_drag_step;

    lv_obj_t *top = lv_layer_top();

    s_backdrop = lv_obj_create(top);
    lv_obj_remove_style_all(s_backdrop);
    lv_obj_set_size(s_backdrop, LV_PCT(100), LV_PCT(100));
    lv_obj_set_style_bg_color(s_backdrop, lv_color_hex(KNOB_SOD), 0);
    lv_obj_set_style_bg_opa(s_backdrop, LV_OPA_80, 0);
    lv_obj_set_clickable(s_backdrop, true);
    lv_obj_add_event_cb(s_backdrop, fire_dismiss, LV_EVENT_CLICKED, NULL);

    s_sheet = lv_obj_create(top);
    lv_obj_remove_style_all(s_sheet);
    lv_obj_set_scrollable(s_sheet, false);
    lv_obj_set_pos(s_sheet, SHEET_X, SHEET_Y);
    lv_obj_set_size(s_sheet, SHEET_W, SHEET_H);
    lv_obj_set_style_radius(s_sheet, 24, 0);
    lv_obj_set_style_bg_opa(s_sheet, LV_OPA_COVER, 0);
    lv_obj_set_style_bg_color(s_sheet, lv_color_hex(KNOB_SKAAL), 0);
    lv_obj_set_clickable(s_sheet, true);
    lv_obj_add_event_cb(s_sheet, fire_commit_cursor, LV_EVENT_CLICKED, NULL);

    s_title = lv_label_create(s_sheet);
    lv_obj_set_style_text_font(s_title, &font_inter_sb_21, 0);
    lv_obj_set_style_text_color(s_title, lv_color_hex(KNOB_KRIDT), 0);
    lv_obj_set_width(s_title, TITLE_W);
    lv_obj_set_pos(s_title, TITLE_X, TITLE_Y);
    lv_label_set_text(s_title, "Choose speaker");

    s_subtitle = lv_label_create(s_sheet);
    lv_obj_set_style_text_font(s_subtitle, &font_inter_reg_11, 0);
    lv_obj_set_style_text_color(s_subtitle, lv_color_hex(KNOB_TAAGE_TURN), 0);
    lv_obj_set_width(s_subtitle, SUBTITLE_W);
    lv_obj_set_pos(s_subtitle, SUBTITLE_X, SUBTITLE_Y);

    s_close = lv_label_create(s_sheet);
    lv_obj_set_style_text_font(s_close, &font_inter_med_15, 0);
    lv_obj_set_style_text_color(s_close, lv_color_hex(KNOB_TAAGE_ARTIST), 0);
    lv_obj_set_pos(s_close, CLOSE_X, CLOSE_Y);
    lv_label_set_text(s_close, "\xC3\x97");  // U+00D7, multiplication sign
    lv_obj_set_clickable(s_close, true);
    lv_obj_set_ext_click_area(s_close, CLOSE_HIT_PAD);
    lv_obj_add_event_cb(s_close, fire_dismiss, LV_EVENT_CLICKED, NULL);

    // Fixed header above, fixed footer (quiet line/bar) below: only s_rows's content ever
    // moves, and only by the drag handlers below driving app_nav's own cursor — never LVGL's
    // own scroll (hence no_scrollable here too). lv_obj_set_clickable() is what lets it see
    // PRESSED/PRESSING/RELEASED at all; a drag that never crosses a full row simply falls
    // through to fire_commit_cursor on release, same as any other tap inside the sheet.
    s_rows = lv_obj_create(s_sheet);
    lv_obj_remove_style_all(s_rows);
    lv_obj_set_scrollable(s_rows, false);
    lv_obj_set_pos(s_rows, 0, ROWS_Y);
    lv_obj_set_size(s_rows, SHEET_W, ROWS_H);
    lv_obj_set_clickable(s_rows, true);
    lv_obj_add_event_cb(s_rows, fire_commit_cursor, LV_EVENT_CLICKED, NULL);
    lv_obj_add_event_cb(s_rows, on_rows_pressed, LV_EVENT_PRESSED, NULL);
    lv_obj_add_event_cb(s_rows, on_rows_pressing, LV_EVENT_PRESSING, NULL);
    lv_obj_add_event_cb(s_rows, on_rows_released, LV_EVENT_RELEASED, NULL);
    lv_obj_add_event_cb(s_rows, on_rows_released, LV_EVENT_PRESS_LOST, NULL);

    for (size_t i = 0; i < APP_ROOM_OVERLAY_VISIBLE; i++) s_card[i] = build_row(s_rows, i);
    s_peek_card = build_peek_card(s_rows);

    s_quiet_line = lv_label_create(s_sheet);
    lv_obj_set_style_text_font(s_quiet_line, &font_inter_reg_10, 0);
    lv_obj_set_style_text_align(s_quiet_line, LV_TEXT_ALIGN_CENTER, 0);
    lv_obj_set_width(s_quiet_line, SHEET_W - 2 * TITLE_X);
    lv_obj_set_pos(s_quiet_line, TITLE_X, DISMISS_Y);

    s_bar_track = lv_obj_create(s_sheet);
    lv_obj_remove_style_all(s_bar_track);
    lv_obj_set_pos(s_bar_track, BAR_X, BAR_Y);
    lv_obj_set_size(s_bar_track, BAR_W, BAR_H);
    lv_obj_set_style_radius(s_bar_track, BAR_H / 2, 0);
    lv_obj_set_style_bg_opa(s_bar_track, LV_OPA_COVER, 0);
    lv_obj_set_style_bg_color(s_bar_track, lv_color_hex(KNOB_ROEG), 0);

    s_bar_fill = lv_obj_create(s_sheet);
    lv_obj_remove_style_all(s_bar_fill);
    lv_obj_set_pos(s_bar_fill, BAR_X, BAR_Y);
    lv_obj_set_size(s_bar_fill, 0, BAR_H);
    lv_obj_set_style_radius(s_bar_fill, BAR_H / 2, 0);
    lv_obj_set_style_bg_opa(s_bar_fill, LV_OPA_COVER, 0);
    lv_obj_set_style_bg_color(s_bar_fill, lv_color_hex(KNOB_SOLBRAENDT), 0);

    app_room_overlay_show(false);
}

void app_room_overlay_show(bool show) {
    lv_obj_set_hidden(s_backdrop, !show);
    lv_obj_set_hidden(s_sheet, !show);  // created after s_backdrop: already drawn on top of it
}

static void set_row_content(size_t slot, const sonos_player_t *p) {
    lv_label_set_text(s_name[slot], p->name);
    char line2[48];
    app_room_overlay_line2(p, line2, sizeof(line2));
    lv_label_set_text(s_line2[slot], line2);
    char glyph[4];
    app_icon_glyph(app_room_icon_for(p) == APP_ROOM_ICON_PAIR ? APP_ICON_SPEAKER_GROUP
                                                                : APP_ICON_SPEAKER,
                   glyph);
    lv_label_set_text(s_icon[slot], glyph);
}

void app_room_overlay_set(const sonos_player_t *const *players, size_t count, size_t cursor,
                           size_t selected, bool show_dismiss_hint, uint32_t dismiss_seconds_left,
                           uint32_t dwell_ms) {
    size_t offset = app_list_scroll_offset(cursor, count, APP_ROOM_OVERLAY_VISIBLE);
    bool room_turned = !show_dismiss_hint;

    lv_label_set_text(s_subtitle, room_turned ? "Turn to browse \xC2\xB7 pause 2s to select"
                                               : "Tap a speaker or turn the dial");

    for (size_t i = 0; i < APP_ROOM_OVERLAY_VISIBLE; i++) {
        size_t idx = offset + i;
        if (idx >= count) { lv_obj_set_hidden(s_card[i], true); continue; }
        lv_obj_set_hidden(s_card[i], false);
        s_row_player[i] = idx;
        set_row_content(i, players[idx]);

        bool is_selected = (idx == selected);
        bool focused = (idx == cursor);

        lv_obj_set_style_bg_opa(s_card[i], is_selected ? LV_OPA_COVER : LV_OPA_TRANSP, 0);
        lv_obj_set_style_border_width(s_card[i], focused ? 2 : 0, 0);

        lv_color_t icon_color =
            lv_color_hex((is_selected || focused) ? KNOB_SOLBRAENDT : KNOB_TAAGE_ARTIST);
        lv_obj_set_style_text_color(s_icon[i], icon_color, 0);
        lv_obj_set_style_text_color(s_name[i], lv_color_hex(focused ? KNOB_SOLBRAENDT : KNOB_KRIDT),
                                     0);
        lv_obj_set_hidden(s_check[i], !is_selected);
    }

    size_t peek_idx = offset + APP_ROOM_OVERLAY_VISIBLE;
    bool more_below = app_list_scroll_more_below(offset, count, APP_ROOM_OVERLAY_VISIBLE);
    lv_obj_set_hidden(s_peek_card, !more_below);
    if (more_below && peek_idx < count) {
        // Not set_row_content(): that addresses s_icon[]/s_name[]/s_line2[] by VISIBLE slot;
        // the peek has its own objects outside that array.
        lv_label_set_text(s_peek_name, players[peek_idx]->name);
        char line2[48];
        app_room_overlay_line2(players[peek_idx], line2, sizeof(line2));
        lv_label_set_text(s_peek_line2, line2);
        char glyph[4];
        app_icon_glyph(app_room_icon_for(players[peek_idx]) == APP_ROOM_ICON_PAIR
                            ? APP_ICON_SPEAKER_GROUP
                            : APP_ICON_SPEAKER,
                       glyph);
        lv_label_set_text(s_peek_icon, glyph);
    }

    if (show_dismiss_hint) {
        char text[48];
        app_room_overlay_dismiss_text(dismiss_seconds_left, text, sizeof(text));
        lv_label_set_text(s_quiet_line, text);
        lv_obj_set_style_text_color(s_quiet_line, lv_color_hex(KNOB_TAAGE_TURN), 0);
        lv_obj_set_size(s_bar_fill, 0, BAR_H);
    } else {
        const char *room_name = (cursor < count) ? players[cursor]->name : "";
        char text[48];
        app_room_overlay_dwell_text(room_name, APP_NAV_ROOM_COMMIT_MS, text, sizeof(text));
        lv_label_set_text(s_quiet_line, text);
        lv_obj_set_style_text_color(s_quiet_line, lv_color_hex(KNOB_SOLBRAENDT), 0);
        uint32_t pct = app_room_overlay_dwell_pct(dwell_ms, APP_NAV_ROOM_COMMIT_MS);
        lv_obj_set_size(s_bar_fill, (int32_t)(((uint32_t)BAR_W * pct) / 100), BAR_H);
    }
}

void app_room_overlay_set_demo_pressed(bool pressed) {
    if (lv_obj_is_hidden(s_sheet)) { return; }
    if (lv_obj_is_hidden(s_card[0])) { return; }
    if (pressed) { lv_obj_add_state(s_card[0], LV_STATE_PRESSED); }
    else { lv_obj_clear_state(s_card[0], LV_STATE_PRESSED); }
}
