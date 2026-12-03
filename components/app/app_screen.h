#pragma once
// app_screen — top-level LVGL screen manager: HOME (Now Playing, the floor) and its own doors
// MUSIK/GROUP/QUEUE/VOLUME, each straight off HOME, back arrow or idle to return. Builds the
// lv_screen objects, wires knob/tap/door/back through app_nav (decision) and sonos_ctl
// (fire-and-forget side effects), and renders whatever app_nav decided. Every function assumes
// the LVGL lock is held — call app_screen_build() from inside ui_lock() in app_init, and call
// the rest only from LVGL callbacks/timers or a testctl inject hook (which takes the same lock
// before calling in).
#include <stddef.h>
#include "app_nav.h"

// Build every screen, wire knob/touch on each, and show HOME. Keeps a pointer to `nav`;
// the caller owns its lifetime (must outlive the UI).
void app_screen_build(app_nav_state_t *nav);

// Run one input through app_nav, fire the resulting intent(s) at sonos_ctl, click the haptic
// exactly once, and re-render the now-current surface.
void app_screen_on_knob(int dir);
void app_screen_on_tap(void);

// Now Playing's own touch targets (HOME's generic tap above is a no-op there).
void app_screen_on_play_pause(void);
void app_screen_on_track_prev(void);
void app_screen_on_track_next(void);
// Music door: the target screen doesn't exist yet.
void app_screen_on_stub(void);
// Empty state's Demo button (app_demo_gate.h).
void app_screen_on_demo(void);
// Provisioning's own Demo offer (app_screen_provision.h) — same fake household, one entry
// point, also tears the AP down so it actually reaches the glass.
void app_screen_on_provision_demo(void);
// Empty state's "Set up" button (app_nav_door_provision) — opens the provisioning screen and is
// what brings the AP up (provision_start()), never the button's mere appearance.
void app_screen_on_setup_door(void);
// The provisioning screen's own back chevron — tears the AP down and leaves, whichever of the
// three reasons (no credentials, a join that keeps failing, or the "Set up" door) brought it up.
void app_screen_on_provision_back(void);

// The same actions a finger can reach only by tapping Now Playing's Musik door or any screen's
// back arrow (app_nav_door_musik/back) — exposed so testctl can drive them without simulating a
// touch coordinate.
void app_screen_on_door_musik(void);
void app_screen_on_back(void);

// Group rooms (app_screen_group_rooms.h): opened by a swipe right on Now Playing (door_group),
// a tap on a specific row (tap_row), and committed by the Apply pill (apply) — executes
// whatever app_nav_group_rooms_apply() decided and returns to HOME.
void app_screen_on_door_group_rooms(void);
void app_screen_on_group_tap_row(size_t player_index);
void app_screen_on_group_apply(void);

// The queue (app_screen_queue.h): opened by a swipe left on Now Playing, the mirror image of
// Group rooms above.
void app_screen_on_door_queue(void);
// The hold-to-reorder gesture (app_screen_queue.h): grabs the cursor row, or — a second hold —
// cancels an in-progress drag.
void app_screen_on_queue_hold(void);

// Volume (app_screen_volume.h): opened by Now Playing's Volumes door. A tap on the whole-group
// row or a specific room row retargets which one the dial adjusts (app_nav_volume_tap_row);
// the dial itself (app_screen_on_knob) always adjusts, never steps a cursor, while this surface
// is current.
void app_screen_on_door_volume(void);
void app_screen_on_volume_tap_group(void);
void app_screen_on_volume_tap_room(size_t slot);

// The room overlay (Now Playing's room name/chevron; app_room_overlay.h) — modal, on top of
// whatever surface is current, not a surface of its own. Toggle opens it from HOME or closes
// it again ("the chevron again"); dismiss closes it from a backdrop tap outside the sheet, no
// selection change; commit_cursor closes it and selects room_cursor (knob+tap inside the
// sheet, and testctl's generic "tap" while the overlay is open); tap_row closes it and
// selects `player_index` directly (a touch on that specific row).
void app_screen_on_room_toggle(void);
void app_screen_on_room_dismiss(void);
void app_screen_on_room_commit_cursor(void);
void app_screen_on_room_tap_row(size_t player_index);

// The MUSIK choice sheet (play now/add to queue; app_musik_choice_overlay.h) — modal the same
// way, opened by a tap on a playable browse row (app_screen_on_tap itself, via app_nav_tap).
// dismiss closes it from a backdrop tap outside the sheet, committing neither option;
// tap_row closes it and commits `choice` directly (a touch on that specific row).
void app_screen_on_musik_choice_dismiss(void);
void app_screen_on_musik_choice_tap_row(app_musik_choice_t choice);

// Idle-timeout tick plus a sonos_ctl poll for fresh player/list data (call every ~200 ms).
void app_screen_on_tick(uint32_t elapsed_ms);

// "surface=<name> selected=<name|-> cursor=<n> room_open=<0|1> room_cursor=<n>" for the
// testctl console (app_state_line).
void app_screen_state_line(char *buf, size_t cap);

// Back to HOME with an empty model and a zeroed idle clock (app_inject_reset).
void app_screen_reset(void);
