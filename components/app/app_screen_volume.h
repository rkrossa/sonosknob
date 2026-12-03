#pragma once
// app_screen_volume — Volume (docs/design/figma/04-room-pair-volume.png): the selected room's
// own group, a whole-group row on top then one row per room, the row the dial currently
// targets marked, a back chevron top-left. The whole-group row only draws once the room
// actually plays with others (app_volume_rooms_group_row_visible) — a group of one can do
// nothing its own room row below it does not. Reached by Now Playing's Volumes door
// (app_screen_now_playing.h). Private to components/app. Every function assumes the LVGL lock
// is held.
#include <stdbool.h>
#include <stddef.h>
#include "lvgl.h"

#define APP_SCREEN_VOLUME_VISIBLE 2  // room rows visible at once; app_list_scroll.h scrolls more

// Build title/subtitle/whole-group row/room rows/back chevron once on `parent` (a fresh
// lv_screen). `on_back` fires on the chevron, `on_tap_group` on the whole-group row,
// `on_tap_room(slot)` on a room row (an index into whatever list app_screen_volume_set() was
// last given, not a household player index — the caller's own to translate).
void app_screen_volume_build(lv_obj_t *parent, void (*on_back)(void),
                               void (*on_tap_group)(void),
                               void (*on_tap_room)(size_t slot));

// Redraw. `names`/`descriptors`/`volumes` are the group's `count` rooms (app_volume_rooms_list's
// own order); `cursor` scrolls them the same way app_list_scroll.h windows every other row list
// here. `group_volume` is the whole-group row's own number (the coordinator's own level, per the
// design — see app_volume_rooms_coordinator_slot). `target_is_group`/`target_slot` says which
// row is currently marked as what the dial adjusts; `target_name` names it for the "TURN TO
// ADJUST …" line (NULL when `target_is_group`, meaning the group itself).
void app_screen_volume_set(const char *const *names, const char *const *descriptors,
                             const uint8_t *volumes, size_t count, uint8_t group_volume,
                             bool target_is_group, size_t target_slot, const char *target_name);
