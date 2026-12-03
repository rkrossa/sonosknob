// app_screen_group_rooms.c — see app_screen_group_rooms.h. Layout mirrors app_room_overlay.c
// (same title/subtitle/card geometry, spec.md's "Group rooms" table), plus the Apply pill this
// screen adds and the back chevron mirrored to the top-right.
#include "app_screen_group_rooms.h"
#include "app_list_scroll.h"
#include "app_icon.h"
#include "app_touch_feedback_apply.h"
#include "tokens.h"
#include "fonts.h"
#include <stdint.h>
#include <stdio.h>

#define TOUCH_FLOOR 70  // CLAUDE.md's hit-area floor, even where the design draws smaller

#define TITLE_X 104
#define TITLE_Y  49
#define TITLE_W 160

#define SUBTITLE_X  65
#define SUBTITLE_Y  80
#define SUBTITLE_W 230

#define ROW_TOP    104
#define ROW_PITCH   70  // hit-area floor, not the ~55 px the design draws a row at
#define CARD_W     236
#define CARD_H      56
#define CARD_X    ((360 - CARD_W) / 2)
#define CARD_MARGIN ((ROW_PITCH - CARD_H) / 2)

#define MARKER_D    26

#define PILL_W     190
#define PILL_H      36
#define PILL_X    ((360 - PILL_W) / 2)
#define PILL_Y     268
#define PILL_PAD   ((TOUCH_FLOOR - PILL_H) / 2)

#define MORE_BELOW_Y 248  // between the last row (ends at ROW_TOP + 2*ROW_PITCH) and the pill

// Mirrors app_screen_musik.c's BACK_X/BACK_Y (measured on the design, see that file) to the
// right: this screen's own frame (docs/design/figma/02-group-rooms.png) draws the same "<" at
// the same left spot, not actually mirrored — the flip to the right is this app's own choice,
// matching the swipe direction that opens/closes this screen (see the header comment below).
#define BACK_X     (360 - 70 - 20)
#define BACK_Y      51

static lv_obj_t *s_title, *s_subtitle, *s_back, *s_pill, *s_pill_label, *s_more_below;
static lv_obj_t *s_card[APP_GROUP_ROOMS_VISIBLE];
static lv_obj_t *s_name[APP_GROUP_ROOMS_VISIBLE];
static lv_obj_t *s_marker[APP_GROUP_ROOMS_VISIBLE];
static lv_obj_t *s_check[APP_GROUP_ROOMS_VISIBLE];
static size_t s_row_player[APP_GROUP_ROOMS_VISIBLE];  // slot -> real player index, this redraw
static void (*s_on_back)(void);
static void (*s_on_apply)(void);
static void (*s_on_tap_row)(size_t player_index);

static void fire_back(lv_event_t *e)  { (void)e; s_on_back(); }
static void fire_apply(lv_event_t *e) { (void)e; s_on_apply(); }

static void fire_tap_row(lv_event_t *e) {
    size_t slot = (size_t)(uintptr_t)lv_event_get_user_data(e);
    s_on_tap_row(s_row_player[slot]);
}

static lv_obj_t *build_row(lv_obj_t *parent, size_t i) {
    lv_obj_t *card = lv_obj_create(parent);
    lv_obj_remove_style_all(card);
    lv_obj_set_size(card, CARD_W, CARD_H);
    lv_obj_set_pos(card, CARD_X, ROW_TOP + (int32_t)i * ROW_PITCH + CARD_MARGIN);
    lv_obj_set_style_radius(card, 14, 0);
    lv_obj_set_style_bg_opa(card, LV_OPA_COVER, 0);
    lv_obj_set_style_bg_color(card, lv_color_hex(KNOB_ROEG), 0);
    lv_obj_set_clickable(card, true);
    lv_obj_set_ext_click_area(card, CARD_MARGIN);  // CARD_H + 2*CARD_MARGIN == ROW_PITCH == 70 px
    lv_obj_add_event_cb(card, fire_tap_row, LV_EVENT_CLICKED, (void *)(uintptr_t)i);

    lv_obj_t *name = lv_label_create(card);
    lv_obj_set_style_text_font(name, &font_inter_med_15, 0);
    lv_obj_set_style_text_color(name, lv_color_hex(KNOB_KRIDT), 0);
    lv_label_set_long_mode(name, LV_LABEL_LONG_DOT);
    lv_obj_set_width(name, CARD_W - 18 - MARKER_D - 20);
    lv_obj_align(name, LV_ALIGN_LEFT_MID, 18, 0);
    s_name[i] = name;

    lv_obj_t *marker = lv_obj_create(card);
    lv_obj_remove_style_all(marker);
    lv_obj_set_size(marker, MARKER_D, MARKER_D);
    lv_obj_set_style_radius(marker, LV_RADIUS_CIRCLE, 0);
    lv_obj_align(marker, LV_ALIGN_RIGHT_MID, -14, 0);
    s_marker[i] = marker;

    lv_obj_t *check = lv_label_create(marker);
    lv_obj_set_style_text_font(check, &font_icons_24, 0);
    lv_obj_set_style_text_color(check, lv_color_hex(KNOB_SOD), 0);
    lv_obj_center(check);
    char glyph[4];
    app_icon_glyph(APP_ICON_CHECK, glyph);
    lv_label_set_text(check, glyph);
    s_check[i] = check;

    return card;
}

void app_screen_group_rooms_build(lv_obj_t *parent, void (*on_back)(void),
                                   void (*on_apply)(void),
                                   void (*on_tap_row)(size_t player_index)) {
    s_on_back = on_back;
    s_on_apply = on_apply;
    s_on_tap_row = on_tap_row;

    lv_obj_set_style_bg_color(parent, lv_color_hex(KNOB_SOD), 0);
    lv_obj_set_style_bg_opa(parent, LV_OPA_COVER, 0);

    s_title = lv_label_create(parent);
    lv_obj_set_style_text_font(s_title, &font_inter_sb_21, 0);
    lv_obj_set_style_text_color(s_title, lv_color_hex(KNOB_KRIDT), 0);
    lv_obj_set_style_text_align(s_title, LV_TEXT_ALIGN_CENTER, 0);
    lv_obj_set_width(s_title, TITLE_W);
    lv_obj_set_pos(s_title, TITLE_X, TITLE_Y);
    lv_label_set_text(s_title, "Group rooms");

    s_subtitle = lv_label_create(parent);
    lv_obj_set_style_text_font(s_subtitle, &font_inter_reg_11, 0);
    lv_obj_set_style_text_color(s_subtitle, lv_color_hex(KNOB_TAAGE_TURN), 0);
    lv_obj_set_style_text_align(s_subtitle, LV_TEXT_ALIGN_CENTER, 0);
    lv_obj_set_width(s_subtitle, SUBTITLE_W);
    lv_obj_set_pos(s_subtitle, SUBTITLE_X, SUBTITLE_Y);
    lv_label_set_text(s_subtitle, "Choose where music plays");

    for (size_t i = 0; i < APP_GROUP_ROOMS_VISIBLE; i++) s_card[i] = build_row(parent, i);

    // The same "more below" chevron idiom as app_screen_musik.c's own more-below marker
    // (app_list_scroll_more_below), reused rather than drawn a second time.
    s_more_below = lv_label_create(parent);
    lv_obj_set_style_text_font(s_more_below, &font_icons_24, 0);
    lv_obj_set_style_text_color(s_more_below, lv_color_hex(KNOB_TAAGE_TURN), 0);
    lv_obj_align(s_more_below, LV_ALIGN_TOP_MID, 0, MORE_BELOW_Y);
    {
        char glyph[4];
        app_icon_glyph(APP_ICON_CHEVRON_DOWN, glyph);
        lv_label_set_text(s_more_below, glyph);
    }

    s_pill = lv_obj_create(parent);
    lv_obj_remove_style_all(s_pill);
    lv_obj_set_size(s_pill, PILL_W, PILL_H);
    lv_obj_set_pos(s_pill, PILL_X, PILL_Y);
    lv_obj_set_style_radius(s_pill, PILL_H / 2, 0);
    lv_obj_set_style_bg_opa(s_pill, LV_OPA_COVER, 0);
    lv_obj_set_style_bg_color(s_pill, lv_color_hex(KNOB_MESSING), 0);
    lv_obj_set_clickable(s_pill, true);
    lv_obj_set_ext_click_area(s_pill, PILL_PAD);  // -> 70 px hit area
    lv_obj_add_event_cb(s_pill, fire_apply, LV_EVENT_CLICKED, NULL);
    // 09-touch-feedback.png "Apply group": the sheet's twelfth control, already solid brass at
    // rest — the same RING rule still applies, it just darkens the fill (KNOB_GLOD) rather than
    // visibly adding a ring against it.
    app_touch_feedback_ring(s_pill);

    s_pill_label = lv_label_create(s_pill);
    lv_obj_set_style_text_font(s_pill_label, &font_inter_sb_14, 0);
    lv_obj_set_style_text_color(s_pill_label, lv_color_hex(KNOB_SOD), 0);
    lv_obj_center(s_pill_label);

    // Mirrored from the design's top-left "<": this screen arrived from a right swipe on Now
    // Playing and leaves on a left swipe, so the way out points right (see the header).
    s_back = lv_label_create(parent);
    lv_obj_set_style_text_font(s_back, &font_icons_24, 0);
    lv_obj_set_style_text_color(s_back, lv_color_hex(KNOB_TAAGE_TURN), 0);
    char glyph[4];
    app_icon_glyph(APP_ICON_CHEVRON_RIGHT, glyph);
    lv_label_set_text(s_back, glyph);
    lv_obj_set_clickable(s_back, true);
    lv_obj_set_ext_click_area(s_back, 23);  // 20 px glyph box -> 70 px (CLAUDE.md)
    lv_obj_add_event_cb(s_back, fire_back, LV_EVENT_CLICKED, NULL);
    app_touch_feedback_round_label_at(s_back, BACK_X, BACK_Y, APP_TOUCH_FEEDBACK_ROUND_PAD);
}

void app_screen_group_rooms_set(const char *const *names, const bool *ticked, size_t count,
                                 size_t cursor, size_t live_count) {
    size_t offset = app_list_scroll_offset(cursor, count, APP_GROUP_ROOMS_VISIBLE);

    for (size_t i = 0; i < APP_GROUP_ROOMS_VISIBLE; i++) {
        size_t idx = offset + i;
        if (idx >= count) { lv_obj_set_hidden(s_card[i], true); continue; }
        lv_obj_set_hidden(s_card[i], false);
        s_row_player[i] = idx;

        lv_label_set_text(s_name[i], names[idx]);

        bool focused = (idx == cursor);
        lv_obj_set_style_border_width(s_card[i], focused ? 2 : 0, 0);
        lv_obj_set_style_border_color(s_card[i], lv_color_hex(KNOB_MESSING), 0);
        lv_obj_set_style_border_opa(s_card[i], LV_OPA_COVER, 0);

        bool in_group = ticked[idx];
        lv_obj_set_style_bg_opa(s_marker[i], in_group ? LV_OPA_COVER : LV_OPA_TRANSP, 0);
        lv_obj_set_style_bg_color(s_marker[i], lv_color_hex(KNOB_MESSING), 0);
        lv_obj_set_style_border_width(s_marker[i], in_group ? 0 : 1, 0);
        lv_obj_set_style_border_color(s_marker[i], lv_color_hex(KNOB_TAAGE_TURN), 0);
        lv_obj_set_style_border_opa(s_marker[i], LV_OPA_COVER, 0);
        lv_obj_set_hidden(s_check[i], !in_group);
    }

    char buf[32];
    snprintf(buf, sizeof(buf), "Apply - %u room%s", (unsigned)live_count, live_count == 1 ? "" : "s");
    lv_label_set_text(s_pill_label, buf);

    lv_obj_set_hidden(s_more_below,
                      !app_list_scroll_more_below(offset, count, APP_GROUP_ROOMS_VISIBLE));
}
