#pragma once
// app_list_load_state — the one decision behind every list surface's "nothing to show" text:
// loading (no answer back yet), empty (an answer came back and held nothing), or populated.
// Only the middle one may say there is nothing there — a browse still in flight must say it is
// loading instead, the bug this exists to fix (the queue door and MUSIK's favorites/playlists
// both rendered blank while their first browse was still in flight).
//
// The caller owns the request/response bookkeeping: `loaded` is whether an answer has landed
// since the request currently outstanding on this surface was sent (false the moment the
// request goes out, true the moment its response lands, even if that response is empty — that
// landing is what ends "loading" for a genuinely empty list rather than spinning forever).
// `count` is the row count the last landed answer held; ignored while !loaded.
//
// Reused by: app_screen_musik.c (favorites/playlists), app_screen_queue.c (the room's own
// queue), and Now Playing's player list — docs/superpowers/specs/2026-11-19-idle-dim-sleep-
// design.md's "Waking up…" split consumes this same loading/empty decision rather than writing a
// second one, then further splits LOADING in two by a second, orthogonal flag (`waking`) to tell
// a post-wake refresh from a cold boot's first sweep apart — see app_now_playing_visibility.h.
// app_now_playing_visibility.h and app_demo_gate.h are different decisions (which controls show
// at all; how long emptiness must hold before offering Demo) and are not touched by this.
//
// No ESP-IDF, no LVGL, no malloc — host-unit-testable (test/host/test_app_list_load_state.c).
#include <stddef.h>
#include <stdbool.h>

typedef enum {
    APP_LIST_LOADING,    // no answer back yet since the current request was sent
    APP_LIST_EMPTY,      // an answer came back and it held nothing
    APP_LIST_POPULATED,  // an answer came back with at least one row
} app_list_load_state_t;

app_list_load_state_t app_list_load_state(bool loaded, size_t count);
