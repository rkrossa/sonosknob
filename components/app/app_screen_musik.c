// app_screen_musik.c — see app_screen_musik.h. Row/card geometry mirrors
// app_screen_group_rooms.c (same app_list_scroll.h windowing, 70 px hit floor); title text
// reuses app_marquee_label.h instead of a second scrolling mechanism.
#include "app_screen_musik.h"
#include "app_list_scroll.h"
#include "app_marquee_label.h"
#include "app_icon.h"
#include "app_touch_feedback_apply.h"
#include "tokens.h"
#include "fonts.h"
#include <stdio.h>

#define TITLE_X 101
#define TITLE_Y  49
#define TITLE_W 167

#define SUBTITLE_X  52
#define SUBTITLE_Y  80
#define SUBTITLE_W 256

#define ROW_TOP     104
#define ROW_PITCH    70  // hit-area floor, not the ~57 px the design draws a row at
#define CARD_W      256
#define CARD_H       54
#define CARD_X     ((360 - CARD_W) / 2)
#define CARD_MARGIN ((ROW_PITCH - CARD_H) / 2)

#define ART_D        34
#define ART_X        10  // inset from the card's left edge
#define TEXT_X      (ART_X + ART_D + 10)
#define TEXT_W      (CARD_W - TEXT_X - 34)  // leaves room for the play glyph on the right

#define FOOTER_X     58
#define FOOTER_Y    295
#define FOOTER_W    244

#define MORE_BELOW_Y 316

// Loading/empty message (app_list_load_state.h), centred over the row area it replaces when
// there is nothing to show — same vertical span the two rows occupy.
#define MESSAGE_Y (ROW_TOP + ROW_PITCH)
#define MESSAGE_W 280

// The design's "<" sits on the heading's own line, not at a corner: measured on
// docs/design/figma/03-browse-music.png (360x360, 1 px/panel px), its ink bbox is x:[77,84]
// y:[56,67], centre (80.5,61.5) — 20x20 glyph box centred there rounds to this top-left.
#define BACK_X 70
#define BACK_Y 51

static lv_obj_t *s_title, *s_subtitle, *s_back, *s_more_below, *s_message;
static lv_obj_t *s_card[APP_SCREEN_MUSIK_VISIBLE];
// Which visible slot (if any) is the cursor's own row, set each app_screen_musik_set() — what
// app_screen_musik_set_pressed() toggles LV_STATE_PRESSED on. SIZE_MAX: no row has the cursor
// (an empty list), so a screen-wide press has nothing to highlight.
static size_t s_cursor_slot = (size_t)-1;
static lv_obj_t *s_art[APP_SCREEN_MUSIK_VISIBLE];
static lv_obj_t *s_art_icon[APP_SCREEN_MUSIK_VISIBLE];   // music-note fallback glyph
static lv_obj_t *s_art_img[APP_SCREEN_MUSIK_VISIBLE];    // album art, shown instead when present
static lv_obj_t *s_line2[APP_SCREEN_MUSIK_VISIBLE];
static lv_obj_t *s_play[APP_SCREEN_MUSIK_VISIBLE];
static app_marquee_label_t s_title_m[APP_SCREEN_MUSIK_VISIBLE];
static lv_timer_t *s_marquee_timer;
static void (*s_on_back)(void);

static void fire_back(lv_event_t *e) { (void)e; s_on_back(); }

static void marquee_timer_cb(lv_timer_t *t) {
    (void)t;
    for (size_t i = 0; i < APP_SCREEN_MUSIK_VISIBLE; i++) {
        app_marquee_label_tick(&s_title_m[i], APP_MARQUEE_LABEL_TICK_MS, true);
    }
}

static lv_obj_t *build_row(lv_obj_t *parent, size_t i) {
    lv_obj_t *card = lv_obj_create(parent);
    lv_obj_remove_style_all(card);
    lv_obj_set_size(card, CARD_W, CARD_H);
    lv_obj_set_pos(card, CARD_X, ROW_TOP + (int32_t)i * ROW_PITCH + CARD_MARGIN);
    lv_obj_set_style_radius(card, 14, 0);
    lv_obj_set_style_bg_opa(card, LV_OPA_COVER, 0);
    lv_obj_set_style_bg_color(card, lv_color_hex(KNOB_ROEG), 0);
    // A tap commits the knob cursor wherever it fell (app_nav_tap), not whichever row was
    // physically touched — same pattern as app_screen_on_tap's other surfaces. RING still
    // applies: app_screen_musik_set_pressed() toggles LV_STATE_PRESSED by hand, on the
    // cursor's row, from the screen-wide press app_screen.c relays.
    lv_obj_set_clickable(card, false);
    app_touch_feedback_ring(card);

    lv_obj_t *art = lv_obj_create(card);
    lv_obj_remove_style_all(art);
    lv_obj_set_size(art, ART_D, ART_D);
    lv_obj_align(art, LV_ALIGN_LEFT_MID, ART_X, 0);
    lv_obj_set_style_radius(art, 8, 0);
    lv_obj_set_style_bg_opa(art, LV_OPA_COVER, 0);
    lv_obj_set_style_bg_color(art, lv_color_hex(KNOB_SKAAL), 0);
    lv_obj_set_style_border_width(art, 1, 0);
    lv_obj_set_style_border_color(art, lv_color_hex(KNOB_DIS), 0);
    lv_obj_set_style_clip_corner(art, true, 0);  // rounds the album art to match this box
    s_art[i] = art;

    lv_obj_t *art_icon = lv_label_create(art);
    lv_obj_set_style_text_font(art_icon, &font_icons_24, 0);
    lv_obj_set_style_text_color(art_icon, lv_color_hex(KNOB_DIS), 0);
    lv_obj_center(art_icon);
    char glyph[4];
    app_icon_glyph(APP_ICON_MUSIC_NOTE, glyph);
    lv_label_set_text(art_icon, glyph);
    s_art_icon[i] = art_icon;

    lv_obj_t *art_img = lv_image_create(art);
    lv_obj_set_size(art_img, ART_D, ART_D);
    lv_obj_center(art_img);
    lv_obj_set_hidden(art_img, true);  // app_screen_musik_set shows it once a row has real art
    s_art_img[i] = art_img;

    app_marquee_label_init(&s_title_m[i], card, &font_inter_med_13, KNOB_KRIDT, TEXT_W);
    lv_obj_align(s_title_m[i].box, LV_ALIGN_LEFT_MID, TEXT_X, -9);

    lv_obj_t *line2 = lv_label_create(card);
    lv_obj_set_style_text_font(line2, &font_inter_reg_10, 0);
    lv_obj_set_style_text_color(line2, lv_color_hex(KNOB_TAAGE_TURN), 0);
    lv_obj_align(line2, LV_ALIGN_LEFT_MID, TEXT_X, 10);
    s_line2[i] = line2;

    lv_obj_t *play = lv_label_create(card);
    lv_obj_set_style_text_font(play, &font_icons_24, 0);
    lv_obj_set_style_text_color(play, lv_color_hex(KNOB_SOLBRAENDT), 0);
    lv_obj_align(play, LV_ALIGN_RIGHT_MID, -14, 0);
    app_icon_glyph(APP_ICON_PLAY, glyph);
    lv_label_set_text(play, glyph);
    s_play[i] = play;

    return card;
}

void app_screen_musik_build(lv_obj_t *parent, void (*on_back)(void)) {
    s_on_back = on_back;

    lv_obj_set_style_bg_color(parent, lv_color_hex(KNOB_SOD), 0);
    lv_obj_set_style_bg_opa(parent, LV_OPA_COVER, 0);

    s_title = lv_label_create(parent);
    lv_obj_set_style_text_font(s_title, &font_inter_sb_21, 0);
    lv_obj_set_style_text_color(s_title, lv_color_hex(KNOB_KRIDT), 0);
    lv_obj_set_style_text_align(s_title, LV_TEXT_ALIGN_CENTER, 0);
    lv_obj_set_width(s_title, TITLE_W);
    lv_obj_set_pos(s_title, TITLE_X, TITLE_Y);

    s_subtitle = lv_label_create(parent);
    lv_obj_set_style_text_font(s_subtitle, &font_inter_reg_11, 0);
    lv_obj_set_style_text_color(s_subtitle, lv_color_hex(KNOB_TAAGE_TURN), 0);
    lv_obj_set_style_text_align(s_subtitle, LV_TEXT_ALIGN_CENTER, 0);
    lv_obj_set_width(s_subtitle, SUBTITLE_W);
    lv_obj_set_pos(s_subtitle, SUBTITLE_X, SUBTITLE_Y);
    lv_label_set_long_mode(s_subtitle, LV_LABEL_LONG_DOT);

    for (size_t i = 0; i < APP_SCREEN_MUSIK_VISIBLE; i++) s_card[i] = build_row(parent, i);

    s_message = lv_label_create(parent);
    lv_obj_set_style_text_font(s_message, &font_inter_reg_11, 0);
    lv_obj_set_style_text_color(s_message, lv_color_hex(KNOB_TAAGE_TURN), 0);
    lv_obj_set_style_text_align(s_message, LV_TEXT_ALIGN_CENTER, 0);
    lv_obj_set_width(s_message, MESSAGE_W);
    lv_obj_align(s_message, LV_ALIGN_TOP_MID, 0, MESSAGE_Y);
    lv_obj_set_hidden(s_message, true);

    lv_obj_t *footer = lv_label_create(parent);
    lv_obj_set_style_text_font(footer, &font_inter_med_9, 0);
    lv_obj_set_style_text_color(footer, lv_color_hex(KNOB_SOLBRAENDT), 0);
    lv_obj_set_style_text_letter_space(footer, 1, 0);  // spec tracking 0.3px rounds up to 1
    lv_obj_set_style_text_align(footer, LV_TEXT_ALIGN_CENTER, 0);
    lv_obj_set_width(footer, FOOTER_W);
    lv_obj_set_pos(footer, FOOTER_X, FOOTER_Y);
    lv_label_set_text(footer, "TURN TO BROWSE \xC2\xB7 TAP TO CHOOSE");

    s_more_below = lv_label_create(parent);
    lv_obj_set_style_text_font(s_more_below, &font_icons_24, 0);
    lv_obj_set_style_text_color(s_more_below, lv_color_hex(KNOB_TAAGE_TURN), 0);
    lv_obj_align(s_more_below, LV_ALIGN_TOP_MID, 0, MORE_BELOW_Y);
    char glyph[4];
    app_icon_glyph(APP_ICON_CHEVRON_DOWN, glyph);
    lv_label_set_text(s_more_below, glyph);

    s_back = lv_label_create(parent);
    lv_obj_set_style_text_font(s_back, &font_icons_24, 0);
    lv_obj_set_style_text_color(s_back, lv_color_hex(KNOB_TAAGE_TURN), 0);
    app_icon_glyph(APP_ICON_CHEVRON_LEFT, glyph);
    lv_label_set_text(s_back, glyph);
    lv_obj_set_clickable(s_back, true);
    lv_obj_set_ext_click_area(s_back, 23);  // 20 px glyph box -> 70 px (CLAUDE.md)
    lv_obj_add_event_cb(s_back, fire_back, LV_EVENT_CLICKED, NULL);
    app_touch_feedback_round_label_at(s_back, BACK_X, BACK_Y, APP_TOUCH_FEEDBACK_ROUND_PAD);

    s_marquee_timer = lv_timer_create(marquee_timer_cb, APP_MARQUEE_LABEL_TICK_MS, NULL);
}

void app_screen_musik_set(app_list_load_state_t state, const char *const *titles,
                           const bool *playable, const bool *is_favorite,
                           const lv_image_dsc_t *const *art, size_t count,
                           size_t cursor, const char *room_name) {
    // The heading names the cursor's own kind rather than deciding it again — the one place
    // that knows the favorites/playlists split is is_favorite[], not a second copy here.
    bool cursor_favorite = (cursor < count) ? is_favorite[cursor] : true;
    lv_label_set_text(s_title, cursor_favorite ? "Favorites" : "Playlists");

    char sub[64];
    snprintf(sub, sizeof(sub), "Play on %s", room_name ? room_name : "-");
    lv_label_set_text(s_subtitle, sub);

    bool rows_hidden = state != APP_LIST_POPULATED;
    lv_obj_set_hidden(s_message, !rows_hidden);
    if (rows_hidden) {
        const char *kind = cursor_favorite ? "favorites" : "playlists";
        char msg[48];
        if (state == APP_LIST_LOADING) {
            snprintf(msg, sizeof(msg), "Loading %s\xE2\x80\xA6", kind);
        } else {
            snprintf(msg, sizeof(msg), "No %s yet", kind);
        }
        lv_label_set_text(s_message, msg);
        for (size_t i = 0; i < APP_SCREEN_MUSIK_VISIBLE; i++) lv_obj_set_hidden(s_card[i], true);
        lv_obj_set_hidden(s_more_below, true);
        s_cursor_slot = (size_t)-1;
        return;
    }

    size_t offset = app_list_scroll_offset(cursor, count, APP_SCREEN_MUSIK_VISIBLE);
    s_cursor_slot = (count > 0 && cursor >= offset && cursor - offset < APP_SCREEN_MUSIK_VISIBLE)
                        ? cursor - offset
                        : (size_t)-1;

    for (size_t i = 0; i < APP_SCREEN_MUSIK_VISIBLE; i++) {
        size_t idx = offset + i;
        if (idx >= count) { lv_obj_set_hidden(s_card[i], true); continue; }
        lv_obj_set_hidden(s_card[i], false);

        bool can_play = playable[idx];
        const char *kind_line = is_favorite[idx] ? "Favorite" : "Playlist";
        app_marquee_label_set_text(&s_title_m[i], titles[idx]);
        lv_label_set_text(s_line2[i], can_play ? kind_line : "Can't play \xE2\x80\x94 no track info");

        const lv_image_dsc_t *row_art = art ? art[idx] : NULL;
        if (row_art) { lv_image_set_src(s_art_img[i], row_art); }
        lv_obj_set_hidden(s_art_img[i], row_art == NULL);
        lv_obj_set_hidden(s_art_icon[i], row_art != NULL);

        lv_opa_t row_opa = can_play ? LV_OPA_COVER : LV_OPA_50;
        lv_obj_set_style_opa(s_art[i], row_opa, 0);
        lv_obj_set_style_opa(s_title_m[i].box, row_opa, 0);
        lv_obj_set_style_opa(s_line2[i], row_opa, 0);
        lv_obj_set_style_opa(s_play[i], row_opa, 0);
        lv_obj_set_style_text_color(s_play[i],
            lv_color_hex(can_play ? KNOB_SOLBRAENDT : KNOB_DIS), 0);

        bool focused = (idx == cursor);
        lv_obj_set_style_border_width(s_card[i], focused ? 2 : 0, 0);
        lv_obj_set_style_border_color(s_card[i], lv_color_hex(KNOB_SOLBRAENDT), 0);
        lv_obj_set_style_border_opa(s_card[i], LV_OPA_COVER, 0);
    }

    lv_obj_set_hidden(s_more_below, !app_list_scroll_more_below(offset, count,
                                                                  APP_SCREEN_MUSIK_VISIBLE));
}

void app_screen_musik_set_marquee_active(bool active) {
    if (!s_marquee_timer) { return; }
    if (active) { lv_timer_resume(s_marquee_timer); } else { lv_timer_pause(s_marquee_timer); }
}

void app_screen_musik_set_pressed(bool pressed) {
    if (s_cursor_slot == (size_t)-1) { return; }
    if (pressed) { lv_obj_add_state(s_card[s_cursor_slot], LV_STATE_PRESSED); }
    else { lv_obj_clear_state(s_card[s_cursor_slot], LV_STATE_PRESSED); }
}
