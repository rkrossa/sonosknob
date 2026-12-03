#pragma once
// app — boot wiring for the kitchen Sonos remote: HOME (Now Playing, the floor) and its own
// doors MUSIK/GROUP/QUEUE/VOLUME, knob to aim, tap to commit, a back arrow or idle to return.
// The decision logic lives in app_nav.h (pure, host-tested); the screens and the sonos_ctl.h
// side effects live in app_screen.h. Depends on ui, theme, haptic, sonos; nothing depends on
// app. Everything here runs on the LVGL task; sonos_ctl calls are fire-and-forget and safe
// from it.
#include <stdbool.h>
#include <stdint.h>
#include <stddef.h>

// Build the screens, wire knob + touch, start the sonos_ctl discovery + idle-tick timer. Call
// last in app_main.
void app_init(void);

// Test hooks (components/testctl): run the SAME handlers hardware input runs. Caller holds
// ui_lock(). Add one per new input; the console never reaches into this component's statics.
void app_inject_knob(int steps);           // sign = direction, |steps| detents
void app_inject_tap(void);                 // short tap: MUSIK commits a row
void app_inject_hold(void);                // long press: QUEUE grabs the cursor row to
                                            // reorder (a second hold cancels); no-op elsewhere
void app_inject_door_musik(void);          // Now Playing's Musik door
void app_inject_back(void);                // the back arrow (MUSIK/GROUP/QUEUE/VOLUME)
void app_inject_reset(void);               // boot state: HOME, empty model, idle clock 0
// Now Playing (HOME): the disc, prev/next, and the Music/Volumes stubs.
void app_inject_play_pause(void);
void app_inject_track_prev(void);
void app_inject_track_next(void);
void app_inject_stub(void);
void app_inject_demo(void);
// Provisioning's own Demo offer (app_screen_provision.h) — no touch coordinate to simulate, so
// this calls the same handler a tap on it fires, same as every other coordinate-less target
// below.
void app_inject_provision_demo(void);
// The room overlay (app_room_overlay.h): toggle opens/closes it from Now Playing's room name
// or chevron; dismiss is a backdrop tap outside the sheet; commit_cursor is a tap inside the
// sheet (also what testctl's generic "tap" does while the overlay is open); tap_row is a
// direct touch on that row.
void app_inject_room_toggle(void);
void app_inject_room_dismiss(void);
void app_inject_room_tap_row(size_t player_index);
// Group rooms (app_screen_group_rooms.h): door opens it from Now Playing (the hardware trigger
// is a swipe right, with no coordinate for testctl to inject); tap_row toggles one room
// directly; apply commits the draft and returns to HOME.
void app_inject_door_group(void);
void app_inject_group_tap_row(size_t player_index);
void app_inject_group_apply(void);
// The queue (app_screen_queue.h): opens it from Now Playing (the hardware trigger is a swipe
// left, with no coordinate for testctl to inject either).
void app_inject_door_queue(void);
// Volume (app_screen_volume.h): door opens it from Now Playing (its Volumes door, a real touch
// target, but testctl has no coordinate to tap it at either); tap_group/tap_room retarget which
// row the dial adjusts, same shape as Group rooms' tap_row above.
void app_inject_door_volume(void);
void app_inject_volume_tap_group(void);
void app_inject_volume_tap_room(size_t slot);
void app_state_line(char *buf, size_t cap); // "surface=home highlighted=Kitchen cursor=0 ..."

// Test-only (09-touch-feedback.png verification): hand-toggles LV_STATE_PRESSED on one round
// RING control (Now Playing's Prev button) and one row RING control (the room overlay's first
// row, a no-op if the overlay is closed), so scripts/testctl.py can snapshot the held look
// without a real touch. Nothing in normal navigation calls this.
void app_inject_touch_feedback_demo(bool pressed);
