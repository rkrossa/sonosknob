#pragma once
// app_screen_now_playing — screen 1 of the owner's Figma file (1ASRt04NAaRBXAZ79MAQo7, node
// 2:125 "Now playing", pressed state 3:1047): the floor. SONOS wordmark, room name + a
// downward chevron that opens the room overlay (app_room_overlay.h, a modal dropdown over
// this screen, not a navigation chevron to another one), a playing/paused dot, track title +
// artist, a progress bar with elapsed/duration, prev/play-pause/next, and a bottom row (Music
// door, volume number, Volumes door) under "TURN TO ADJUST". The knob adjusts volume on this
// screen — except while the room overlay is up, when app_nav.h routes it there instead.
// Private to components/app. Every function assumes the LVGL lock is held.
#include <stdbool.h>
#include <stddef.h>
#include "lvgl.h"
#include "app_list_load_state.h"

// What one redraw needs. `room`/`playing` NULL/false render the empty state (no player
// selected yet, e.g. before the first discovery sweep completes).
typedef struct {
    size_t player_count;      // 0 -> empty state: no doors, no chevron, no transport (see
                               // app_now_playing_visibility.h); the room name/chevron, doors
                               // and transport all key off this one count, not off `room`.
    bool demo_offer;          // empty state only: show the Demo button (app_demo_gate.h) —
                               // true once the empty state (looking or no speakers, either one)
                               // has held for a full APP_DEMO_GATE_MS
    bool setup_offer;         // empty state only: show the "Set up" button
                               // (app_nav_home_qr_offer(), app_nav.h) — true from the cold
                               // boot's first sweep through an empty answer, false only while
                               // waking. Tapping it is a plain door to the full provisioning
                               // screen (app_nav_door_provision); it does nothing to the AP by
                               // itself — see app_screen_provision.c
    app_list_load_state_t empty_state;  // empty state only: app_list_load_state.h's loading/
                               // empty split applied to the player list, further split by
                               // `waking` below (app_now_playing_empty_title())
    bool waking;               // empty state only: app_screen.c's s_waking — tells LOADING's
                               // two causes apart ("Waking up…" for a post-wake refresh still
                               // outstanding, "Looking for speakers" for a cold boot's first
                               // sweep)
    bool demo_active;         // sonos_ctl_demo_active(): the fake household is live — shows the
                               // quiet "Demo" marker so nobody mistakes it for real speakers
    const char *room;
    bool playing;
    const char *track_title;  // "" when nothing is loaded
    const char *track_artist;
    uint32_t elapsed_sec;
    uint32_t duration_sec;  // 0 -> progress bar reads empty, not divide-by-zero
    uint8_t volume;         // 0..100
} app_now_playing_t;

// Build once on `parent` (a fresh lv_screen). Callbacks fire on their respective touch target;
// none of them do I/O here (components/app/app_screen.c owns that, per sonos_ctl.h).
// `on_demo` fires when the empty state's Demo button (app_demo_gate.h) is tapped. `on_setup`
// fires when the empty state's "Set up" button is tapped (app_nav_door_provision).
void app_screen_now_playing_build(lv_obj_t *parent, void (*on_play_pause)(void),
                                   void (*on_prev)(void), void (*on_next)(void),
                                   void (*on_room_toggle)(void), void (*on_music_door)(void),
                                   void (*on_volumes_door)(void), void (*on_demo)(void),
                                   void (*on_setup)(void));

// Redraw for the current state. Call whenever the selected player's data changes.
void app_screen_now_playing_set(const app_now_playing_t *s);

// The title/artist marquee (app_marquee_label.h) runs on its own LVGL timer (app_marquee_
// label.h's APP_MARQUEE_LABEL_TICK_MS), not app_screen_on_tick's ~200 ms — that cadence steps
// visibly at the marquee's scroll speed instead of sliding. Pause it whenever this screen
// isn't the one actually on glass (app_screen.c calls this whenever the surface or the room
// overlay's open/closed state changes): the room overlay covers Now Playing, and any other
// surface replaces it outright, in both cases with nothing to see move. The future idle
// state machine's "awake" (app_marquee.h; docs/superpowers/specs/2026-11-19-idle-dim-sleep-
// design.md) plugs in inside the timer callback itself (app_screen_now_playing.c), as a
// query alongside this visibility check, replacing the literal `true` it passes today.
void app_screen_now_playing_set_marquee_active(bool active);

// Test-only: toggles LV_STATE_PRESSED on the Prev button by hand, so scripts/testctl.py can
// snapshot 09-touch-feedback.png's RING held look without a real touch — nothing in normal
// navigation calls this. See components/testctl/testctl.c's "presstest" command.
void app_screen_now_playing_set_demo_pressed(bool pressed);
