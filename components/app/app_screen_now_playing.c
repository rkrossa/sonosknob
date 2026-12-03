// app_screen_now_playing.c — see app_screen_now_playing.h for the contract and
// app_screen_now_playing_priv.h for the split with _controls.c. Absolute pixel placement
// matches the Figma frame 1:1 (360x360, top-left origin): every offset below is the figma
// left/top value, so this file is the thing to re-diff against a new export, not a derived
// layout. Owns: the volume ring, header (SONOS/room/chevron/playing dot), track title/artist,
// progress bar, and the one _set() that redraws everything (both halves' widgets).
#include "app_screen_now_playing.h"
#include "app_screen_now_playing_priv.h"
#include "app_now_playing_visibility.h"
#include "power_idle_sleep.h"
#include "app_icon.h"
#include "app_touch_feedback_apply.h"
#include "app_time_fmt.h"
#include "app_marquee_label.h"
#include "tokens.h"
#include "fonts.h"
#include <stdio.h>

#define ARC_D 338  // volume ring, just inside the 340 px safe circle
#define BAR_X  72
#define BAR_Y 180
#define BAR_W 216
#define BAR_H   3

// Room selector's own touch target: one pill bounding both the room name (place_centered(171,
// 50,160) -> x:[91,251]) and the chevron (align 249,52, ~20 px glyph -> right edge 269), padded
// 8 px — 09-touch-feedback.png's "Room selector" is one control, not two separately-clickable
// labels that happen to sit side by side.
#define ROOM_ROW_X   83
#define ROOM_ROW_Y   42
#define ROOM_ROW_W  194
#define ROOM_ROW_H   38

lv_obj_t *s_arc, *s_sonos, *s_room, *s_chevron, *s_dot, *s_playing, *s_title, *s_artist;
lv_obj_t *s_bar_track, *s_bar_elapsed, *s_t_elapsed, *s_t_remaining, *s_disc, *s_disc_icon;
lv_obj_t *s_prev, *s_next, *s_vol_icon, *s_vol_num, *s_turn;
lv_obj_t *s_music_door, *s_volumes_door;
lv_obj_t *s_empty_icon, *s_empty_title, *s_empty_demo, *s_empty_setup;
static lv_obj_t *s_demo_badge;
void (*s_on_play_pause)(void), (*s_on_prev)(void), (*s_on_next)(void);
void (*s_on_room_toggle)(void), (*s_on_music_door)(void), (*s_on_volumes_door)(void);
void (*s_on_demo)(void), (*s_on_setup)(void);

static lv_timer_t *s_marquee_timer;
static void marquee_timer_cb(lv_timer_t *t);

void ensure_touch_floor(lv_obj_t *obj, int32_t w, int32_t h) {
    int32_t pad = 0;
    if (w < TOUCH_FLOOR) pad = (TOUCH_FLOOR - w + 1) / 2;
    if (h < TOUCH_FLOOR) { int32_t p2 = (TOUCH_FLOOR - h + 1) / 2; if (p2 > pad) pad = p2; }
    if (pad > 0) lv_obj_set_ext_click_area(obj, pad);
}

void place_centered(lv_obj_t *label, int32_t center_x, int32_t top_y, int32_t width) {
    lv_obj_set_width(label, width);
    lv_obj_set_style_text_align(label, LV_TEXT_ALIGN_CENTER, 0);
    lv_obj_align(label, LV_ALIGN_TOP_LEFT, center_x - width / 2, top_y);
}

lv_obj_t *make_icon(lv_obj_t *parent, uint32_t codepoint, const lv_font_t *font, uint32_t color) {
    lv_obj_t *l = lv_label_create(parent);
    lv_obj_set_style_text_font(l, font, 0);
    lv_obj_set_style_text_color(l, lv_color_hex(color), 0);
    char glyph[4];
    app_icon_glyph(codepoint, glyph);
    lv_label_set_text(l, glyph);
    return l;
}

static void fire_room_toggle(lv_event_t *e) { (void)e; s_on_room_toggle(); }

static void build_volume_arc(lv_obj_t *parent) {
    s_arc = lv_arc_create(parent);
    lv_obj_set_size(s_arc, ARC_D, ARC_D);
    lv_obj_center(s_arc);
    // Leaves a ~34 deg gap centred at 6 o'clock, matching the Figma ring's bottom break.
    lv_arc_set_rotation(s_arc, 107);
    lv_arc_set_bg_angles(s_arc, 0, 326);
    lv_arc_set_range(s_arc, 0, 100);
    lv_obj_remove_style(s_arc, NULL, LV_PART_KNOB);
    lv_obj_set_style_arc_width(s_arc, 4, LV_PART_MAIN);
    lv_obj_set_style_arc_width(s_arc, 4, LV_PART_INDICATOR);
    lv_obj_set_style_arc_color(s_arc, lv_color_hex(KNOB_ROEG), LV_PART_MAIN);
    lv_obj_set_style_arc_color(s_arc, lv_color_hex(KNOB_MESSING), LV_PART_INDICATOR);
    lv_obj_set_clickable(s_arc, false);
}

static void build_header(lv_obj_t *parent) {
    s_sonos = lv_label_create(parent);
    lv_obj_set_style_text_font(s_sonos, &font_inter_sb_11, 0);
    lv_obj_set_style_text_color(s_sonos, lv_color_hex(KNOB_TAAGE_SONOS), 0);
    lv_obj_set_style_text_letter_space(s_sonos, 3, 0);
    lv_label_set_text(s_sonos, "SONOS");
    place_centered(s_sonos, 180, 27, 110);

    // Both the room name and the chevron open the room overlay (app_room_overlay.h), wired
    // through app_nav_room_toggle — a dropdown over Now Playing, not a separate screen, so the
    // glyph is a downward chevron (expand_more), not one pointing right. The hit target and the
    // 09-touch-feedback.png RING are one shared object (s_room_row) drawn under both labels —
    // neither label is itself clickable, so a touch anywhere over either falls through to it.
    lv_obj_t *room_row = lv_obj_create(parent);
    lv_obj_remove_style_all(room_row);
    lv_obj_set_size(room_row, ROOM_ROW_W, ROOM_ROW_H);
    lv_obj_set_pos(room_row, ROOM_ROW_X, ROOM_ROW_Y);
    lv_obj_set_style_radius(room_row, ROOM_ROW_H / 2, 0);
    lv_obj_set_clickable(room_row, true);
    ensure_touch_floor(room_row, ROOM_ROW_W, ROOM_ROW_H);
    lv_obj_add_event_cb(room_row, fire_room_toggle, LV_EVENT_CLICKED, NULL);
    app_touch_feedback_ring(room_row);

    s_room = lv_label_create(parent);
    lv_obj_set_style_text_font(s_room, &font_inter_med_17, 0);
    lv_obj_set_style_text_color(s_room, lv_color_hex(KNOB_KRIDT), 0);
    lv_label_set_long_mode(s_room, LV_LABEL_LONG_DOT);
    place_centered(s_room, 171, 50, 160);

    s_chevron = make_icon(parent, APP_ICON_CHEVRON_DOWN, &font_icons_24, KNOB_TAAGE);
    lv_obj_align(s_chevron, LV_ALIGN_TOP_LEFT, 249, 52);

    s_dot = lv_obj_create(parent);
    lv_obj_remove_style_all(s_dot);
    lv_obj_set_size(s_dot, 4, 4);
    lv_obj_set_style_radius(s_dot, LV_RADIUS_CIRCLE, 0);
    lv_obj_set_style_bg_opa(s_dot, LV_OPA_COVER, 0);
    lv_obj_align(s_dot, LV_ALIGN_TOP_LEFT, 134, 84);

    s_playing = lv_label_create(parent);
    lv_obj_set_style_text_font(s_playing, &font_inter_med_10, 0);
    lv_obj_set_style_text_color(s_playing, lv_color_hex(KNOB_TAAGE_PLAYING), 0);
    // Spec tracking is 1.5px; LVGL letter_space is whole pixels, so this rounds to 2.
    lv_obj_set_style_text_letter_space(s_playing, 2, 0);
    place_centered(s_playing, 185, 79, 80);

    // Quiet, permanent marker that the fake demo household is live, not real speakers (sonos_
    // ctl_demo_active()) — same row as PLAYING, clear of the room/chevron row above and the
    // track title below, well inside the 340 px safe circle. Hidden by default; app_screen_
    // now_playing_set() shows it only while demo mode is on.
    s_demo_badge = lv_label_create(parent);
    lv_obj_set_style_text_font(s_demo_badge, &font_inter_med_8, 0);
    lv_obj_set_style_text_color(s_demo_badge, lv_color_hex(KNOB_TAAGE), 0);
    lv_label_set_text(s_demo_badge, "Demo");
    lv_obj_align(s_demo_badge, LV_ALIGN_TOP_LEFT, 236, 80);
    lv_obj_set_hidden(s_demo_badge, true);
}

// Both widths are the boxes the Figma frame gives the title/artist lines; the marquee only
// moves within them (app_marquee_label.h) — nothing here grows a second copy of that mechanism
// for the artist line, it just points at the same one with its own font/width.
static app_marquee_label_t s_title_m, s_artist_m;

static void build_track(lv_obj_t *parent) {
    app_marquee_label_init(&s_title_m, parent, &font_inter_sb_30, KNOB_KRIDT, 260);
    place_centered(s_title_m.box, 180, 105, 260);
    s_title = s_title_m.box;

    app_marquee_label_init(&s_artist_m, parent, &font_inter_reg_15, KNOB_TAAGE_ARTIST, 230);
    place_centered(s_artist_m.box, 180, 144, 230);
    s_artist = s_artist_m.box;
}

static lv_obj_t *make_bar(lv_obj_t *parent, uint32_t color) {
    lv_obj_t *b = lv_obj_create(parent);
    lv_obj_remove_style_all(b);
    lv_obj_set_style_radius(b, 2, 0);
    lv_obj_set_style_bg_color(b, lv_color_hex(color), 0);
    lv_obj_set_style_bg_opa(b, LV_OPA_COVER, 0);
    lv_obj_set_size(b, BAR_W, BAR_H);
    lv_obj_align(b, LV_ALIGN_TOP_LEFT, BAR_X, BAR_Y);
    return b;
}

static lv_obj_t *make_time_label(lv_obj_t *parent, int32_t x, lv_text_align_t align) {
    lv_obj_t *l = lv_label_create(parent);
    lv_obj_set_style_text_font(l, &font_inter_reg_10, 0);
    lv_obj_set_style_text_color(l, lv_color_hex(KNOB_TAAGE), 0);
    lv_obj_set_width(l, 50);
    lv_obj_set_style_text_align(l, align, 0);
    lv_obj_align(l, LV_ALIGN_TOP_LEFT, x, 190);
    return l;
}

static void build_progress(lv_obj_t *parent) {
    s_bar_track = make_bar(parent, KNOB_ROEG);
    s_bar_elapsed = make_bar(parent, KNOB_KALK);
    s_t_elapsed = make_time_label(parent, BAR_X, LV_TEXT_ALIGN_LEFT);
    s_t_remaining = make_time_label(parent, BAR_X + BAR_W - 50, LV_TEXT_ALIGN_RIGHT);
}

void app_screen_now_playing_build(lv_obj_t *parent, void (*on_play_pause)(void),
                                   void (*on_prev)(void), void (*on_next)(void),
                                   void (*on_room_toggle)(void), void (*on_music_door)(void),
                                   void (*on_volumes_door)(void), void (*on_demo)(void),
                                   void (*on_setup)(void)) {
    s_on_play_pause = on_play_pause;
    s_on_prev = on_prev;
    s_on_next = on_next;
    s_on_room_toggle = on_room_toggle;
    s_on_music_door = on_music_door;
    s_on_volumes_door = on_volumes_door;
    s_on_demo = on_demo;
    s_on_setup = on_setup;

    lv_obj_set_style_bg_color(parent, lv_color_hex(KNOB_SOD), 0);
    lv_obj_set_style_bg_opa(parent, LV_OPA_COVER, 0);

    build_volume_arc(parent);
    build_header(parent);
    build_track(parent);
    build_progress(parent);
    build_transport(parent);
    build_volume_row(parent);
    build_doors(parent);
    build_empty_state(parent);

    s_marquee_timer = lv_timer_create(marquee_timer_cb, APP_MARQUEE_LABEL_TICK_MS, NULL);
}

// Doors/chevron/transport promise actions a room must exist to perform (app_now_playing_
// visibility.h); a background discovery finishing or the household emptying out just flips
// this directly, no fade — see app_screen_now_playing.h.
//
// `setup_offer` (app_nav_home_qr_offer): the "Set up" button, same spot whether or not it is
// showing — icon and title never move for it (that was 8ade52c's own invented layout, reverted).
static void set_empty(bool empty, bool demo_offer, bool setup_offer, app_list_load_state_t state,
                       bool waking) {
    lv_obj_set_hidden(s_empty_icon, !empty);
    lv_obj_set_hidden(s_empty_title, !empty);
    if (empty) { lv_label_set_text(s_empty_title, app_now_playing_empty_title(state, waking)); }
    lv_obj_set_hidden(s_empty_setup, !(empty && setup_offer));
    lv_obj_set_hidden(s_empty_demo, !(empty && demo_offer));
    if (empty) { lv_obj_set_hidden(s_demo_badge, true); }
    lv_obj_t *rest[] = {
        s_arc, s_sonos, s_room, s_chevron, s_dot, s_playing, s_title, s_artist,
        s_bar_track, s_bar_elapsed, s_t_elapsed, s_t_remaining, s_disc, s_prev, s_next,
        s_vol_icon, s_vol_num, s_turn, s_music_door, s_volumes_door,
        s_batt_cell, s_batt_seg[0], s_batt_seg[1], s_batt_seg[2], s_batt_bolt,
    };
    for (size_t i = 0; i < sizeof(rest) / sizeof(rest[0]); i++) lv_obj_set_hidden(rest[i], empty);
}

void app_screen_now_playing_set(const app_now_playing_t *s) {
    if (!app_now_playing_controls_visible(s->player_count)) {
        set_empty(true, s->demo_offer, s->setup_offer, s->empty_state, s->waking);
        return;
    }
    set_empty(false, false, false, APP_LIST_POPULATED, false);
    lv_obj_set_hidden(s_demo_badge, !s->demo_active);

    lv_label_set_text(s_room, s->room);
    lv_label_set_text(s_playing, s->playing ? "PLAYING" : "PAUSED");
    lv_obj_set_style_bg_color(s_dot, lv_color_hex(s->playing ? KNOB_MESSING : KNOB_TAAGE), 0);

    // Nothing loaded shows a blank line, not a dash standing in for a title no one gave us —
    // same call as the artist line below, no substitute text either side.
    app_marquee_label_set_text(&s_title_m, s->track_title);
    app_marquee_label_set_text(&s_artist_m, s->track_artist);

    char glyph[4];
    app_icon_glyph(app_icon_transport_glyph(s->playing), glyph);
    lv_label_set_text(s_disc_icon, glyph);

    char buf[12];
    app_time_fmt_elapsed(s->elapsed_sec, buf, sizeof(buf));
    lv_label_set_text(s_t_elapsed, buf);
    app_time_fmt_remaining(s->elapsed_sec, s->duration_sec, buf, sizeof(buf));
    lv_label_set_text(s_t_remaining, buf);

    uint32_t fill_w = BAR_W;
    if (s->duration_sec > 0) {
        uint32_t elapsed = s->elapsed_sec > s->duration_sec ? s->duration_sec : s->elapsed_sec;
        fill_w = (uint32_t)((uint64_t)BAR_W * elapsed / s->duration_sec);
    }
    lv_obj_set_width(s_bar_elapsed, (int32_t)fill_w);

    lv_arc_set_value(s_arc, s->volume);
    snprintf(buf, sizeof(buf), "%u", (unsigned)s->volume);
    lv_label_set_text(s_vol_num, buf);

    app_screen_now_playing_update_battery();
}

static void marquee_timer_cb(lv_timer_t *t) {
    (void)t;
    // DIM keeps the marquee moving — "the knob stays live and behaves exactly as it does lit"
    // (idle-dim-sleep spec). This timer never actually ticks while DARK: that level stops the
    // LVGL tick itself, so the `awake` input only ever matters for the moment of the freeze.
    bool awake = power_idle_sleep_level() != POWER_IDLE_DARK;
    app_marquee_label_tick(&s_title_m, APP_MARQUEE_LABEL_TICK_MS, awake);
    app_marquee_label_tick(&s_artist_m, APP_MARQUEE_LABEL_TICK_MS, awake);
}

void app_screen_now_playing_set_marquee_active(bool active) {
    if (!s_marquee_timer) { return; }
    if (active) { lv_timer_resume(s_marquee_timer); } else { lv_timer_pause(s_marquee_timer); }
}
