// app_screen_queue.c — see app_screen_queue.h. Row/card geometry mirrors app_screen_musik.c
// (same card/art/title layout, same top-left back chevron position/direction — this screen is
// reached by a swipe left on Now Playing, the mirror of Group rooms' swipe right/top-right
// chevron, app_screen_group_rooms.c), minus the play glyph and dim/"Can't play" row state: every
// queue row is already playable (it is a track already in the room's own queue), so there is no
// refusal state to render.
#include "app_screen_queue.h"
#include "app_queue_text.h"
#include "app_list_scroll.h"
#include "app_marquee_label.h"
#include "app_icon.h"
#include "app_touch_feedback_apply.h"
#include "tokens.h"
#include "fonts.h"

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
#define TEXT_W      (CARD_W - TEXT_X - 20)  // no play glyph on this screen; just a quiet margin

#define MORE_BELOW_Y 316

// Mirrors app_screen_musik.c's own top-left chevron: measured on the design the same way, and
// the correct exit for a screen reached by a swipe left (the owner's mirrored-chevron rule).
#define BACK_X 70
#define BACK_Y 51

static lv_obj_t *s_title, *s_subtitle, *s_back, *s_more_below;
static lv_obj_t *s_card[APP_SCREEN_QUEUE_VISIBLE];
static lv_obj_t *s_art[APP_SCREEN_QUEUE_VISIBLE];
static lv_obj_t *s_art_icon[APP_SCREEN_QUEUE_VISIBLE];  // music-note fallback glyph
static lv_obj_t *s_art_img[APP_SCREEN_QUEUE_VISIBLE];   // album art, shown instead when present
static lv_obj_t *s_line2[APP_SCREEN_QUEUE_VISIBLE];
static app_marquee_label_t s_title_m[APP_SCREEN_QUEUE_VISIBLE];
static lv_timer_t *s_marquee_timer;
static void (*s_on_back)(void);

static void fire_back(lv_event_t *e) { (void)e; s_on_back(); }

static void marquee_timer_cb(lv_timer_t *t) {
    (void)t;
    for (size_t i = 0; i < APP_SCREEN_QUEUE_VISIBLE; i++) {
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
    // physically touched — same pattern as app_screen_musik.c's rows.
    lv_obj_set_clickable(card, false);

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
    lv_obj_set_hidden(art_img, true);  // app_screen_queue_set shows it once a row has real art
    s_art_img[i] = art_img;

    app_marquee_label_init(&s_title_m[i], card, &font_inter_med_13, KNOB_KRIDT, TEXT_W);
    lv_obj_align(s_title_m[i].box, LV_ALIGN_LEFT_MID, TEXT_X, -9);

    lv_obj_t *line2 = lv_label_create(card);
    lv_obj_set_style_text_font(line2, &font_inter_reg_10, 0);
    lv_obj_set_style_text_color(line2, lv_color_hex(KNOB_TAAGE_TURN), 0);
    lv_obj_align(line2, LV_ALIGN_LEFT_MID, TEXT_X, 10);
    s_line2[i] = line2;

    return card;
}

void app_screen_queue_build(lv_obj_t *parent, void (*on_back)(void)) {
    s_on_back = on_back;

    lv_obj_set_style_bg_color(parent, lv_color_hex(KNOB_SOD), 0);
    lv_obj_set_style_bg_opa(parent, LV_OPA_COVER, 0);

    s_title = lv_label_create(parent);
    lv_obj_set_style_text_font(s_title, &font_inter_sb_21, 0);
    lv_obj_set_style_text_color(s_title, lv_color_hex(KNOB_KRIDT), 0);
    lv_obj_set_style_text_align(s_title, LV_TEXT_ALIGN_CENTER, 0);
    lv_obj_set_width(s_title, TITLE_W);
    lv_obj_set_pos(s_title, TITLE_X, TITLE_Y);
    lv_label_set_text(s_title, "Queue");  // the one kind on this screen; no heading to compute

    s_subtitle = lv_label_create(parent);
    lv_obj_set_style_text_font(s_subtitle, &font_inter_reg_11, 0);
    lv_obj_set_style_text_color(s_subtitle, lv_color_hex(KNOB_TAAGE_TURN), 0);
    lv_obj_set_style_text_align(s_subtitle, LV_TEXT_ALIGN_CENTER, 0);
    lv_obj_set_width(s_subtitle, SUBTITLE_W);
    lv_obj_set_pos(s_subtitle, SUBTITLE_X, SUBTITLE_Y);
    lv_label_set_long_mode(s_subtitle, LV_LABEL_LONG_DOT);

    for (size_t i = 0; i < APP_SCREEN_QUEUE_VISIBLE; i++) s_card[i] = build_row(parent, i);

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

void app_screen_queue_set(app_list_load_state_t state, const char *const *titles,
                           const char *const *second_lines,
                           const lv_image_dsc_t *const *art, size_t count, size_t cursor,
                           const char *room_name, bool playing, bool held) {
    char sub[64];
    app_queue_subtitle(state, playing, room_name, sub, sizeof(sub));
    lv_label_set_text(s_subtitle, sub);

    // Rows draw only once the current answer has actually landed (POPULATED): while LOADING,
    // `count`/`titles`/`second_lines` may still be the previous room's stale window (the model
    // array is overwritten only when a fresh browse lands), and showing that under a "Loading…"
    // subtitle would say two different things about the same screen at once.
    if (state != APP_LIST_POPULATED) { count = 0; }

    size_t offset = app_list_scroll_offset(cursor, count, APP_SCREEN_QUEUE_VISIBLE);

    for (size_t i = 0; i < APP_SCREEN_QUEUE_VISIBLE; i++) {
        size_t idx = offset + i;
        if (idx >= count) { lv_obj_set_hidden(s_card[i], true); continue; }
        lv_obj_set_hidden(s_card[i], false);

        app_marquee_label_set_text(&s_title_m[i], titles[idx]);
        lv_label_set_text(s_line2[i], second_lines[idx]);

        const lv_image_dsc_t *row_art = art ? art[idx] : NULL;
        if (row_art) { lv_image_set_src(s_art_img[i], row_art); }
        lv_obj_set_hidden(s_art_img[i], row_art == NULL);
        lv_obj_set_hidden(s_art_icon[i], row_art != NULL);

        bool focused = (idx == cursor);
        bool grabbed = focused && held;
        lv_obj_set_style_border_width(s_card[i], focused ? 2 : 0, 0);
        lv_obj_set_style_border_color(s_card[i], lv_color_hex(KNOB_SOLBRAENDT), 0);
        lv_obj_set_style_border_opa(s_card[i], LV_OPA_COVER, 0);
        // Grabbed looks grabbed: the same amber-dimmed fill the room overlay uses for its own
        // selected row (KNOB_GLOD), not just a border a still row could also have.
        lv_obj_set_style_bg_color(s_card[i],
                                   lv_color_hex(grabbed ? KNOB_GLOD : KNOB_ROEG), 0);
    }

    lv_obj_set_hidden(s_more_below, !app_list_scroll_more_below(offset, count,
                                                                  APP_SCREEN_QUEUE_VISIBLE));
}

void app_screen_queue_set_marquee_active(bool active) {
    if (!s_marquee_timer) { return; }
    if (active) { lv_timer_resume(s_marquee_timer); } else { lv_timer_pause(s_marquee_timer); }
}
