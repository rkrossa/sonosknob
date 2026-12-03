// app_musik_choice_overlay.c — see app_musik_choice_overlay.h. Geometry follows
// app_room_overlay.c's sheet conventions (same backdrop/sheet colours and row card shape) at a
// smaller size: two static rows, never a scroll window.
#include "app_musik_choice_overlay.h"
#include "app_icon.h"
#include "tokens.h"
#include "fonts.h"
#include <stdint.h>

#define SHEET_X  48
#define SHEET_Y  96
#define SHEET_W 264
#define SHEET_H 196

#define TITLE_X  16
#define TITLE_Y  16
#define TITLE_W (SHEET_W - 2 * TITLE_X)

#define CARD_W      240
#define CARD_H       60
#define ROW_GAP       8
#define CARD_X      ((SHEET_W - CARD_W) / 2)
#define ROW0_Y       52
#define ROW1_Y      (ROW0_Y + CARD_H + ROW_GAP)
#define CARD_HIT_PAD  5  // (70 - CARD_H) / 2: total hit height per row stays 70 (CLAUDE.md)

#define ROW_ICON_X   16
#define ROW_LABEL_X  50
#define QUIET_Y     (ROW0_Y + CARD_H + 14)  // when only one row draws, in the second row's place
#define QUIET_W     (SHEET_W - 2 * TITLE_X)

static lv_obj_t *s_backdrop, *s_sheet, *s_title, *s_quiet_line;
static lv_obj_t *s_card[APP_MUSIK_CHOICE_COUNT];
static lv_obj_t *s_icon[APP_MUSIK_CHOICE_COUNT];
static lv_obj_t *s_label[APP_MUSIK_CHOICE_COUNT];
static void (*s_on_dismiss)(void);
static void (*s_on_commit_cursor)(void);
static void (*s_on_tap_row)(app_musik_choice_t choice);

static void fire_dismiss(lv_event_t *e) { (void)e; s_on_dismiss(); }
static void fire_commit_cursor(lv_event_t *e) { (void)e; s_on_commit_cursor(); }

static void fire_tap_row(lv_event_t *e) {
    app_musik_choice_t choice = (app_musik_choice_t)(uintptr_t)lv_event_get_user_data(e);
    s_on_tap_row(choice);
}

static lv_obj_t *build_row(lv_obj_t *parent, app_musik_choice_t choice, int32_t y,
                            uint32_t icon_cp, const char *label) {
    lv_obj_t *card = lv_obj_create(parent);
    lv_obj_remove_style_all(card);
    lv_obj_set_size(card, CARD_W, CARD_H);
    lv_obj_set_pos(card, CARD_X, y);
    lv_obj_set_style_radius(card, 14, 0);
    lv_obj_set_style_bg_color(card, lv_color_hex(KNOB_ROEG), 0);
    lv_obj_set_style_bg_opa(card, LV_OPA_COVER, 0);
    lv_obj_set_style_border_color(card, lv_color_hex(KNOB_SOLBRAENDT), 0);
    lv_obj_set_style_border_opa(card, LV_OPA_COVER, 0);
    lv_obj_set_clickable(card, true);
    lv_obj_set_ext_click_area(card, CARD_HIT_PAD);
    lv_obj_add_event_cb(card, fire_tap_row, LV_EVENT_CLICKED, (void *)(uintptr_t)choice);

    lv_obj_t *icon = lv_label_create(card);
    lv_obj_set_style_text_font(icon, &font_icons_24, 0);
    lv_obj_align(icon, LV_ALIGN_LEFT_MID, ROW_ICON_X, 0);
    char glyph[4];
    app_icon_glyph(icon_cp, glyph);
    lv_label_set_text(icon, glyph);
    s_icon[choice] = icon;

    lv_obj_t *name = lv_label_create(card);
    lv_obj_set_style_text_font(name, &font_inter_med_15, 0);
    lv_obj_align(name, LV_ALIGN_LEFT_MID, ROW_LABEL_X, 0);
    lv_label_set_text(name, label);
    s_label[choice] = name;

    return card;
}

void app_musik_choice_overlay_build(void (*on_dismiss)(void), void (*on_commit_cursor)(void),
                                     void (*on_tap_row)(app_musik_choice_t choice)) {
    s_on_dismiss = on_dismiss;
    s_on_commit_cursor = on_commit_cursor;
    s_on_tap_row = on_tap_row;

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
    lv_label_set_long_mode(s_title, LV_LABEL_LONG_DOT);
    lv_obj_set_width(s_title, TITLE_W);
    lv_obj_set_pos(s_title, TITLE_X, TITLE_Y);

    s_card[APP_MUSIK_CHOICE_PLAY_NOW] =
        build_row(s_sheet, APP_MUSIK_CHOICE_PLAY_NOW, ROW0_Y, APP_ICON_PLAY, "Play now");
    s_card[APP_MUSIK_CHOICE_ADD_TO_QUEUE] =
        build_row(s_sheet, APP_MUSIK_CHOICE_ADD_TO_QUEUE, ROW1_Y, APP_ICON_PLAYLIST,
                  "Add to queue");

    s_quiet_line = lv_label_create(s_sheet);
    lv_obj_set_style_text_font(s_quiet_line, &font_inter_reg_10, 0);
    lv_obj_set_style_text_color(s_quiet_line, lv_color_hex(KNOB_TAAGE_TURN), 0);
    lv_obj_set_style_text_align(s_quiet_line, LV_TEXT_ALIGN_CENTER, 0);
    lv_label_set_long_mode(s_quiet_line, LV_LABEL_LONG_WRAP);
    lv_obj_set_width(s_quiet_line, QUIET_W);
    lv_obj_set_pos(s_quiet_line, TITLE_X, QUIET_Y);

    app_musik_choice_overlay_show(false);
}

void app_musik_choice_overlay_show(bool show) {
    lv_obj_set_hidden(s_backdrop, !show);
    lv_obj_set_hidden(s_sheet, !show);
}

void app_musik_choice_overlay_set(const char *item_title, bool queueable,
                                   app_musik_choice_t cursor) {
    lv_label_set_text(s_title, item_title ? item_title : "");

    lv_obj_set_hidden(s_card[APP_MUSIK_CHOICE_ADD_TO_QUEUE], !queueable);
    lv_label_set_text(s_quiet_line,
                       queueable ? "" : "A live stream has no track list to add to a queue");

    for (size_t i = 0; i < APP_MUSIK_CHOICE_COUNT; i++) {
        if (i == APP_MUSIK_CHOICE_ADD_TO_QUEUE && !queueable) { continue; }
        bool focused = ((app_musik_choice_t)i == cursor);
        lv_obj_set_style_border_width(s_card[i], focused ? 2 : 0, 0);
        lv_color_t ink = lv_color_hex(focused ? KNOB_SOLBRAENDT : KNOB_KRIDT);
        lv_obj_set_style_text_color(s_label[i], ink, 0);
        lv_obj_set_style_text_color(s_icon[i], ink, 0);
    }
}
