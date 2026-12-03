// app_screen_volume.c — see app_screen_volume.h. Title/subtitle/back chevron geometry mirrors
// app_screen_group_rooms.c (same screen family, docs/design/figma/04-room-pair-volume.png
// measured at 360x360, one pixel per panel pixel): the whole-group row is fixed above a
// scrolling room list (app_list_scroll.h), same compression of a taller design row into a 70 px
// touch pitch that app_screen_group_rooms.c already documents.
#include "app_screen_volume.h"
#include "app_volume_rooms.h"
#include "app_list_scroll.h"
#include "app_icon.h"
#include "app_touch_feedback_apply.h"
#include "tokens.h"
#include "fonts.h"
#include <stdio.h>
#include <string.h>

#define TITLE_X 104
#define TITLE_Y  49
#define TITLE_W 160

#define SUBTITLE_X  65
#define SUBTITLE_Y  80
#define SUBTITLE_W 230

#define BACK_X 70  // measured: the design's own top-left "<", not mirrored (this door opens
#define BACK_Y 51  // and closes from the same place, unlike Group rooms' swipe pair)

#define CARD_W   250  // measured: x 55..305
#define CARD_X ((360 - CARD_W) / 2)
#define ROW_PITCH 70  // touch-floor pitch (CLAUDE.md), every row — see the file header

#define GROUP_ROW_TOP 104   // measured
#define GROUP_ROW_H    44   // measured
#define GROUP_MARGIN  ((ROW_PITCH - GROUP_ROW_H) / 2)

#define ROOM_LIST_TOP (GROUP_ROW_TOP + ROW_PITCH)
#define ROOM_ROW_H     60   // measured
#define ROOM_MARGIN   ((ROW_PITCH - ROOM_ROW_H) / 2)

#define BAR_INSET 12  // measured: the progress bar sits 12 px in from the card's own edges
#define BAR_H      3
#define BAR_Y     47  // measured, relative to a room row's own top

#define TURN_Y 301  // measured
#define TAP_Y  320  // measured
#define BOTTOM_TEXT_W 260

static lv_obj_t *s_title, *s_subtitle, *s_back, *s_turn, *s_tap;
static lv_obj_t *s_group_card, *s_group_name, *s_group_value;
static lv_obj_t *s_room_card[APP_SCREEN_VOLUME_VISIBLE];
static lv_obj_t *s_room_name[APP_SCREEN_VOLUME_VISIBLE];
static lv_obj_t *s_room_desc[APP_SCREEN_VOLUME_VISIBLE];
static lv_obj_t *s_room_value[APP_SCREEN_VOLUME_VISIBLE];
static lv_obj_t *s_room_bar_track[APP_SCREEN_VOLUME_VISIBLE];
static lv_obj_t *s_room_bar_fill[APP_SCREEN_VOLUME_VISIBLE];
static size_t s_row_slot[APP_SCREEN_VOLUME_VISIBLE];  // slot -> real room-list index, this redraw

static void (*s_on_back)(void);
static void (*s_on_tap_group)(void);
static void (*s_on_tap_room)(size_t slot);

static void fire_back(lv_event_t *e)  { (void)e; s_on_back(); }
static void fire_group(lv_event_t *e) { (void)e; s_on_tap_group(); }
static void fire_room(lv_event_t *e) {
    size_t slot = (size_t)(uintptr_t)lv_event_get_user_data(e);
    s_on_tap_room(s_row_slot[slot]);
}

static void style_bar(lv_obj_t *bar, int32_t w) {
    lv_obj_remove_style_all(bar);
    lv_obj_set_size(bar, w, BAR_H);
    lv_obj_set_style_radius(bar, BAR_H / 2, 0);
    lv_obj_set_style_bg_opa(bar, LV_OPA_COVER, 0);
}

static lv_obj_t *build_room_row(lv_obj_t *parent, size_t i) {
    lv_obj_t *card = lv_obj_create(parent);
    lv_obj_remove_style_all(card);
    lv_obj_set_size(card, CARD_W, ROOM_ROW_H);
    lv_obj_set_pos(card, CARD_X, ROOM_LIST_TOP + (int32_t)i * ROW_PITCH + ROOM_MARGIN);
    lv_obj_set_style_radius(card, 14, 0);
    lv_obj_set_style_bg_opa(card, LV_OPA_COVER, 0);
    lv_obj_set_style_border_width(card, 0, 0);
    lv_obj_set_clickable(card, true);
    lv_obj_set_ext_click_area(card, ROOM_MARGIN);  // ROOM_ROW_H + 2*ROOM_MARGIN == ROW_PITCH
    lv_obj_add_event_cb(card, fire_room, LV_EVENT_CLICKED, (void *)(uintptr_t)i);
    // 09-touch-feedback.png "Selected volume target": same RING whether or not this row is
    // already the target — a targeted row's own border/fill (KNOB_MESSING/KNOB_GLOD, set in
    // app_screen_volume_set()) looks the same held or not; an untargeted row gets the RING only
    // while held.
    app_touch_feedback_ring(card);

    lv_obj_t *name = lv_label_create(card);
    lv_obj_set_style_text_font(name, &font_inter_med_17, 0);
    lv_obj_set_style_text_color(name, lv_color_hex(KNOB_KRIDT), 0);
    lv_label_set_long_mode(name, LV_LABEL_LONG_DOT);
    lv_obj_set_width(name, CARD_W - 2 * BAR_INSET - 60);
    lv_obj_set_pos(name, BAR_INSET, 10);
    s_room_name[i] = name;

    lv_obj_t *desc = lv_label_create(card);
    lv_obj_set_style_text_font(desc, &font_inter_reg_11, 0);
    lv_obj_set_style_text_color(desc, lv_color_hex(KNOB_TAAGE_TURN), 0);
    lv_label_set_long_mode(desc, LV_LABEL_LONG_DOT);
    lv_obj_set_width(desc, CARD_W - 2 * BAR_INSET - 60);
    lv_obj_set_pos(desc, BAR_INSET, 32);
    s_room_desc[i] = desc;

    lv_obj_t *value = lv_label_create(card);
    lv_obj_set_style_text_font(value, &font_inter_med_23, 0);
    lv_obj_align(value, LV_ALIGN_TOP_RIGHT, -BAR_INSET, 6);
    s_room_value[i] = value;

    lv_obj_t *track = lv_obj_create(card);
    style_bar(track, CARD_W - 2 * BAR_INSET);
    lv_obj_set_style_bg_color(track, lv_color_hex(KNOB_ROEG), 0);
    lv_obj_set_pos(track, BAR_INSET, BAR_Y);
    s_room_bar_track[i] = track;

    lv_obj_t *fill = lv_obj_create(card);
    style_bar(fill, 0);
    lv_obj_set_pos(fill, BAR_INSET, BAR_Y);
    s_room_bar_fill[i] = fill;

    return card;
}

void app_screen_volume_build(lv_obj_t *parent, void (*on_back)(void),
                               void (*on_tap_group)(void),
                               void (*on_tap_room)(size_t slot)) {
    s_on_back = on_back;
    s_on_tap_group = on_tap_group;
    s_on_tap_room = on_tap_room;

    lv_obj_set_style_bg_color(parent, lv_color_hex(KNOB_SOD), 0);
    lv_obj_set_style_bg_opa(parent, LV_OPA_COVER, 0);

    s_title = lv_label_create(parent);
    lv_obj_set_style_text_font(s_title, &font_inter_sb_21, 0);
    lv_obj_set_style_text_color(s_title, lv_color_hex(KNOB_KRIDT), 0);
    lv_obj_set_style_text_align(s_title, LV_TEXT_ALIGN_CENTER, 0);
    lv_obj_set_width(s_title, TITLE_W);
    lv_obj_set_pos(s_title, TITLE_X, TITLE_Y);
    lv_label_set_text(s_title, "Volume");

    s_subtitle = lv_label_create(parent);
    lv_obj_set_style_text_font(s_subtitle, &font_inter_reg_11, 0);
    lv_obj_set_style_text_color(s_subtitle, lv_color_hex(KNOB_TAAGE_TURN), 0);
    lv_obj_set_style_text_align(s_subtitle, LV_TEXT_ALIGN_CENTER, 0);
    lv_label_set_long_mode(s_subtitle, LV_LABEL_LONG_DOT);
    lv_obj_set_width(s_subtitle, SUBTITLE_W);
    lv_obj_set_pos(s_subtitle, SUBTITLE_X, SUBTITLE_Y);

    s_group_card = lv_obj_create(parent);
    lv_obj_remove_style_all(s_group_card);
    lv_obj_set_size(s_group_card, CARD_W, GROUP_ROW_H);
    lv_obj_set_pos(s_group_card, CARD_X, GROUP_ROW_TOP + GROUP_MARGIN);
    lv_obj_set_style_radius(s_group_card, 14, 0);
    lv_obj_set_style_bg_opa(s_group_card, LV_OPA_COVER, 0);
    lv_obj_set_style_bg_color(s_group_card, lv_color_hex(KNOB_SKAAL), 0);
    lv_obj_set_style_border_width(s_group_card, 0, 0);
    lv_obj_set_clickable(s_group_card, true);
    lv_obj_set_ext_click_area(s_group_card, GROUP_MARGIN);
    lv_obj_add_event_cb(s_group_card, fire_group, LV_EVENT_CLICKED, NULL);
    app_touch_feedback_ring(s_group_card);  // same control family as the room rows below it

    s_group_name = lv_label_create(s_group_card);
    lv_obj_set_style_text_font(s_group_name, &font_inter_med_17, 0);
    lv_obj_set_style_text_color(s_group_name, lv_color_hex(KNOB_KRIDT), 0);
    lv_label_set_text(s_group_name, "Whole group");
    lv_obj_align(s_group_name, LV_ALIGN_LEFT_MID, BAR_INSET, 0);

    s_group_value = lv_label_create(s_group_card);
    lv_obj_set_style_text_font(s_group_value, &font_inter_med_23, 0);
    lv_obj_align(s_group_value, LV_ALIGN_RIGHT_MID, -BAR_INSET, 0);

    for (size_t i = 0; i < APP_SCREEN_VOLUME_VISIBLE; i++) s_room_card[i] = build_room_row(parent, i);

    s_turn = lv_label_create(parent);
    lv_obj_set_style_text_font(s_turn, &font_inter_med_8, 0);
    lv_obj_set_style_text_color(s_turn, lv_color_hex(KNOB_SOLBRAENDT), 0);
    lv_obj_set_style_text_letter_space(s_turn, 1, 0);
    lv_obj_set_style_text_align(s_turn, LV_TEXT_ALIGN_CENTER, 0);
    lv_label_set_long_mode(s_turn, LV_LABEL_LONG_DOT);
    lv_obj_set_width(s_turn, BOTTOM_TEXT_W);
    lv_obj_set_pos(s_turn, (360 - BOTTOM_TEXT_W) / 2, TURN_Y);

    s_tap = lv_label_create(parent);
    lv_obj_set_style_text_font(s_tap, &font_inter_reg_11, 0);
    lv_obj_set_style_text_color(s_tap, lv_color_hex(KNOB_TAAGE_TURN), 0);
    lv_obj_set_style_text_align(s_tap, LV_TEXT_ALIGN_CENTER, 0);
    lv_label_set_text(s_tap, "Tap a room or the whole group");
    lv_obj_set_width(s_tap, BOTTOM_TEXT_W);
    lv_obj_set_pos(s_tap, (360 - BOTTOM_TEXT_W) / 2, TAP_Y);

    s_back = lv_label_create(parent);
    lv_obj_set_style_text_font(s_back, &font_icons_24, 0);
    lv_obj_set_style_text_color(s_back, lv_color_hex(KNOB_TAAGE_TURN), 0);
    char glyph[4];
    app_icon_glyph(APP_ICON_CHEVRON_LEFT, glyph);
    lv_label_set_text(s_back, glyph);
    lv_obj_set_clickable(s_back, true);
    lv_obj_set_ext_click_area(s_back, 23);  // 20 px glyph box -> 70 px (CLAUDE.md)
    lv_obj_add_event_cb(s_back, fire_back, LV_EVENT_CLICKED, NULL);
    app_touch_feedback_round_label_at(s_back, BACK_X, BACK_Y, APP_TOUCH_FEEDBACK_ROUND_PAD);
}

// The subtitle names the group by its rooms, joined the way the design does ("Living room +
// Kitchen") — built here from the same names the rows show, rather than a second copy the
// caller would have to keep in step with them.
static void set_subtitle(const char *const *names, size_t count) {
    char buf[SUBTITLE_W];  // generous: a UI width bound, not a strict byte budget
    buf[0] = '\0';
    size_t len = 0;
    for (size_t i = 0; i < count; i++) {
        int n = snprintf(buf + len, sizeof(buf) - len, "%s%s", i ? " + " : "", names[i]);
        if (n < 0 || (size_t)n >= sizeof(buf) - len) break;
        len += (size_t)n;
    }
    lv_label_set_text(s_subtitle, buf);
}

void app_screen_volume_set(const char *const *names, const char *const *descriptors,
                             const uint8_t *volumes, size_t count, uint8_t group_volume,
                             bool target_is_group, size_t target_slot, const char *target_name) {
    set_subtitle(names, count);

    lv_obj_set_hidden(s_group_card, !app_volume_rooms_group_row_visible(count));

    bool group_targeted = target_is_group;
    lv_obj_set_style_border_width(s_group_card, group_targeted ? 2 : 0, 0);
    lv_obj_set_style_border_color(s_group_card, lv_color_hex(KNOB_MESSING), 0);
    lv_obj_set_style_border_opa(s_group_card, LV_OPA_COVER, 0);
    lv_obj_set_style_text_color(s_group_value, lv_color_hex(group_targeted ? KNOB_SOLBRAENDT : KNOB_TAAGE), 0);
    char buf[8];
    snprintf(buf, sizeof(buf), "%u", (unsigned)group_volume);
    lv_label_set_text(s_group_value, buf);

    size_t cursor = target_is_group ? 0 : target_slot;
    size_t offset = app_list_scroll_offset(cursor, count, APP_SCREEN_VOLUME_VISIBLE);

    for (size_t i = 0; i < APP_SCREEN_VOLUME_VISIBLE; i++) {
        size_t idx = offset + i;
        if (idx >= count) { lv_obj_set_hidden(s_room_card[i], true); continue; }
        lv_obj_set_hidden(s_room_card[i], false);
        s_row_slot[i] = idx;

        bool targeted = !target_is_group && idx == target_slot;
        lv_obj_set_style_bg_color(s_room_card[i], lv_color_hex(targeted ? KNOB_GLOD : KNOB_ROEG), 0);
        lv_obj_set_style_border_width(s_room_card[i], targeted ? 2 : 0, 0);
        lv_obj_set_style_border_color(s_room_card[i], lv_color_hex(KNOB_MESSING), 0);
        lv_obj_set_style_border_opa(s_room_card[i], LV_OPA_COVER, 0);

        lv_label_set_text(s_room_name[i], names[idx]);
        lv_label_set_text(s_room_desc[i], descriptors[idx]);

        uint32_t color = targeted ? KNOB_SOLBRAENDT : KNOB_TAAGE;
        lv_obj_set_style_text_color(s_room_value[i], lv_color_hex(color), 0);
        snprintf(buf, sizeof(buf), "%u", (unsigned)volumes[idx]);
        lv_label_set_text(s_room_value[i], buf);

        lv_obj_set_style_bg_color(s_room_bar_fill[i], lv_color_hex(color), 0);
        int32_t track_w = CARD_W - 2 * BAR_INSET;
        int32_t fill_w = (track_w * (int32_t)volumes[idx]) / 100;
        lv_obj_set_size(s_room_bar_fill[i], fill_w, BAR_H);
    }

    const char *who = target_is_group ? "THE WHOLE GROUP" : target_name;
    char turn_buf[48];
    snprintf(turn_buf, sizeof(turn_buf), "TURN TO ADJUST %s", who ? who : "");
    lv_label_set_text(s_turn, turn_buf);
}
