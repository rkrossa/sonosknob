#pragma once
// app_now_playing_visibility — the pure decision behind Now Playing's empty state
// (app_screen_now_playing.c's set_empty()): which controls are live, given how many rooms are
// currently known. Doors, chevron and transport promise actions a room must exist to perform,
// so they have no reason to show before the first successful discovery, or if the household
// empties out mid-session. No ESP-IDF, no LVGL — host-unit-testable
// (test/host/test_app_now_playing_visibility.c).
#include <stddef.h>
#include <stdbool.h>
#include "app_list_load_state.h"

// True once at least one room is known. Now Playing's room name/chevron, doors and transport
// controls all key off this same answer — one decision, not one per widget.
bool app_now_playing_controls_visible(size_t player_count);

// Empty state's title text. Three cases, not two: LOADING while `waking` is a post-wake refresh
// still outstanding (docs/superpowers/specs/2026-11-19-idle-dim-sleep-design.md, "Waking — what
// the screen says") — the model is still in RAM and the device has been on a Sonos system all
// along, so "Waking up…" is right. LOADING while !waking is a cold boot's first sweep, which has
// not answered yet either way — it would be wrong to claim "No speakers" (that is the look's
// result, not its start) or "Waking up…" (nothing was asleep), so it says what it is actually
// doing: "Looking for speakers". EMPTY is an answer that landed and held nothing, on either path
// — `waking` cannot be true here in practice (waking forces LOADING until the refresh lands) but
// takes no precedence over a landed answer regardless. POPULATED never reaches here
// (app_now_playing_controls_visible already hides the empty state once a room exists).
const char *app_now_playing_empty_title(app_list_load_state_t state, bool waking);
