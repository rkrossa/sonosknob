#pragma once
// app_group_rooms — the pure decision behind the Group rooms screen's Apply pill
// (app_screen_group_rooms.h, docs/design/figma/02-group-rooms.png, spec.md's "Group rooms"
// table). Two things only: what one room's checkbox change turns into (join/leave/nothing —
// sonos_model.h's sonos_join()/sonos_leave() already decide the rest, including leave-then-join
// when a room follows a different coordinator; this module never repeats that rule), and the
// live room count the pill shows, given the anchor (Now Playing's room, always playing, never
// a row the owner can untick) plus everyone else's tick. No ESP-IDF, no LVGL, no malloc —
// host-unit-testable (test/host/test_app_group_rooms.c).
#include <stdbool.h>
#include <stddef.h>

typedef enum {
    APP_GROUP_ACTION_NONE = 0,  // tick matches what the room already does: nothing to send
    APP_GROUP_ACTION_JOIN,      // newly ticked: sonos_join() the room to the anchor's group
    APP_GROUP_ACTION_LEAVE,     // newly unticked: sonos_leave() the room
} app_group_action_t;

// `was_joined` is the room's membership when the screen opened; `ticked` is its current
// checkbox. The anchor row itself is never passed here — see app_screen_group_rooms.h.
app_group_action_t app_group_room_action(bool was_joined, bool ticked);

// How many rooms will play together if `ticked[0..count)` commits as-is: the anchor (always
// playing, so it is not itself a bit in `ticked`) plus every other ticked room. `anchor` is
// skipped even if `ticked[anchor]` happens to be set, so a caller that stores the anchor's own
// (always-true) tick in the same array never double-counts it.
size_t app_group_rooms_count(const bool *ticked, size_t count, size_t anchor);
