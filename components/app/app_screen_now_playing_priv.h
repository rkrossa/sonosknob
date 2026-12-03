#pragma once
// Private seam between app_screen_now_playing.c (display: arc, header, track, progress) and
// app_screen_now_playing_controls.c (transport, volume row, doors, empty state) — split only
// because the single file ran past the 300-line guideline; both halves are one screen and
// share its widgets freely. Not in app's public headers.
#include "lvgl.h"
#include <stdint.h>

#define TOUCH_FLOOR 70  // every touch target's hit area, even where the design draws smaller

extern lv_obj_t *s_arc, *s_sonos, *s_room, *s_chevron, *s_dot, *s_playing, *s_title, *s_artist;
extern lv_obj_t *s_bar_track, *s_bar_elapsed, *s_t_elapsed, *s_t_remaining, *s_disc, *s_disc_icon;
extern lv_obj_t *s_prev, *s_next, *s_vol_icon, *s_vol_num, *s_turn;
// Each door's whole touch target (icon + label are its children, so hiding it hides both —
// hiding just the label left the icon showing; see build_doors()).
extern lv_obj_t *s_music_door, *s_volumes_door;
extern lv_obj_t *s_empty_icon, *s_empty_title, *s_empty_demo, *s_empty_setup;
// Battery icon (README item 11, docs/design/figma/10-battery-icon.png), below TURN TO ADJUST —
// built in app_screen_now_playing_controls.c alongside it, updated from app_screen_now_
// playing_set() via app_screen_now_playing_update_battery().
extern lv_obj_t *s_batt_cell, *s_batt_seg[3], *s_batt_bolt;
extern void (*s_on_play_pause)(void), (*s_on_prev)(void), (*s_on_next)(void);
extern void (*s_on_room_toggle)(void), (*s_on_music_door)(void), (*s_on_volumes_door)(void);
extern void (*s_on_demo)(void), (*s_on_setup)(void);

// Grows a widget's hit area to TOUCH_FLOOR on each axis it is smaller than, without resizing
// what gets drawn.
void ensure_touch_floor(lv_obj_t *obj, int32_t w, int32_t h);
// A label whose CSS was "left:<center_x> -translate-x-1/2 width:<width> text-center".
void place_centered(lv_obj_t *label, int32_t center_x, int32_t top_y, int32_t width);
lv_obj_t *make_icon(lv_obj_t *parent, uint32_t codepoint, const lv_font_t *font, uint32_t color);

void build_transport(lv_obj_t *parent);
void build_volume_row(lv_obj_t *parent);
void build_doors(lv_obj_t *parent);
void build_empty_state(lv_obj_t *parent);

// Redraws the battery icon's segments/bolt from power_battery_level()/power_idle_sleep_on_
// cable() — called every app_screen_now_playing_set() refresh.
void app_screen_now_playing_update_battery(void);
