#pragma once
// app_volume_rooms — the pure decision behind the Volume screen
// (docs/design/figma/04-room-pair-volume.png): which rooms it lists (the selected room's own
// group, not the household — the design's own subtitle names the group, e.g. "Living room +
// Kitchen") and what one knob turn commits to a room row or the whole-group row. Echo/grace
// timing (a poll landing a moment after a turn) is not re-decided here: app_volume.h's existing
// turn/echo rule already covers that for one room, and the caller (components/app/app_screen.c)
// runs one instance of it per listed room — this module only decides which rooms appear and
// what a turn computes, so that rule is never duplicated. No ESP-IDF, no LVGL, no malloc —
// host-unit-testable (test/host/test_app_volume_rooms.c).
#include "sonos_model.h"

// Household indices of `anchor`'s own group — every room sharing anchor's own coordinator uuid,
// household order, `anchor` itself always included (even when it leads no one else) — written
// into `out[0..return value)`. `cap` is out's capacity; SONOS_MAX_PLAYERS is always enough. 0
// when anchor >= player_count.
size_t app_volume_rooms_list(const sonos_player_t *players, size_t player_count, size_t anchor,
                              size_t *out, size_t cap);

// Which slot of a list app_volume_rooms_list() built is the group's coordinator (the room whose
// own uuid equals its own coordinator field) — the whole-group row's own displayed number per
// the design: the group row tracks the coordinator's level, not an average of the members'.
// SIZE_MAX if none of `indices` is a coordinator (cannot happen for a list this module built).
size_t app_volume_rooms_coordinator_slot(const sonos_player_t *players, const size_t *indices,
                                           size_t count);

// One knob step. `current[0..room_count)` are the listed rooms' volumes, same order
// app_volume_rooms_list() returned. `is_group` moves every room by `delta`, each clamped to
// 0..100 on its own — the whole-group row's promise: every member moves by the same amount and
// keeps its own position relative to the others, rather than every member converging on one
// number the way a single shared fader would. Otherwise (not is_group) only `current[target]`
// moves. Writes the result into `out[0..room_count)`; `out` may alias `current`.
void app_volume_rooms_turn(const uint8_t *current, uint8_t *out, size_t room_count, bool is_group,
                            size_t target, int delta);

// Whether the Volume screen's "Whole group" row should be drawn at all: a group of one room is
// not a group, and that row would do nothing the room's own row below it does not.
bool app_volume_rooms_group_row_visible(size_t room_count);
