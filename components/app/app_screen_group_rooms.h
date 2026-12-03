#pragma once
// app_screen_group_rooms — Group rooms (docs/design/figma/02-group-rooms.png, spec.md's
// "Group rooms" table): one row per room, a cursor the knob moves or a touch lands on
// directly, a filled amber check when that room is ticked into the group, and an
// "Apply · N rooms" pill at the bottom that commits (app_nav_group_rooms_apply). Reached by a
// swipe right on Now Playing, so it arrived from the left — its back chevron is therefore
// mirrored to the right (top-right, pointing right: the way out, via a left swipe), not a
// copy of the design's top-left "<". Same row/card language as app_room_overlay.c, as a full
// screen instead of a modal: 70 px of hit area per row (CLAUDE.md) fits fewer rows than the
// design draws, so app_list_scroll.h scrolls the rest into view.
// Private to components/app. Every function assumes the LVGL lock is held.
#include <stddef.h>
#include <stdbool.h>
#include "lvgl.h"

#define APP_GROUP_ROOMS_VISIBLE 2  // rows visible at once; see app_screen.c's render

// Build title/subtitle/rows/Apply pill/back chevron once on `parent` (a fresh lv_screen).
// `on_back` fires on the chevron; `on_apply` on the pill; `on_tap_row(player_index)` on a row.
void app_screen_group_rooms_build(lv_obj_t *parent, void (*on_back)(void),
                                   void (*on_apply)(void),
                                   void (*on_tap_row)(size_t player_index));

// Redraw for `names[0..count)`, `ticked[i]` per room, knob cursor at `cursor`, and the live
// room count the pill shows (app_nav_group_rooms_count).
void app_screen_group_rooms_set(const char *const *names, const bool *ticked, size_t count,
                                 size_t cursor, size_t live_count);
