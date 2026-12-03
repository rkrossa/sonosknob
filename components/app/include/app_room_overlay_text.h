#pragma once
// app_room_overlay_text — pure text the room overlay (app_room_overlay.h) draws: each row's
// second line, built from what sonos_player_t actually knows, and the no-input dismiss
// countdown read from app_nav's own clock. No ESP-IDF, no LVGL, no malloc —
// host-unit-testable (test/host/test_app_room_overlay_text.c).
#include <stdint.h>
#include <stddef.h>
#include "sonos_model.h"

// "Speaker · Playing" / "Speaker · Idle", or "Stereo pair · ..." for a bonded pair —
// app_room_icon_for decides the kind, so this never drifts from the row's own icon.
// Transport not yet known for `p`: just the kind, no " · ..." suffix.
void app_room_overlay_line2(const sonos_player_t *p, char *out, size_t cap);

// Whole seconds left before app_nav's no-input dismiss fires, given `elapsed_ms` (app_nav's
// room_ms) and `timeout_ms` (APP_NAV_ROOM_DISMISS_MS). Rounds up, so the first frame
// (elapsed_ms == 0) reads the full timeout and the last frame shown reads 1 — never 0, never
// negative, regardless of how close elapsed_ms gets to or past timeout_ms.
uint32_t app_room_overlay_seconds_left(uint32_t elapsed_ms, uint32_t timeout_ms);

// "No selection? Now playing in <seconds>s" — the design's own abbreviation (not the word
// "second(s)"), so there is no singular/plural form to get wrong.
void app_room_overlay_dismiss_text(uint32_t seconds, char *out, size_t cap);

// "Pause <seconds>s to select <room_name>" — the dwell-commit line shown once a detent has
// moved the cursor (app_nav's room_turned), naming the room the cursor is on and the real
// APP_NAV_ROOM_COMMIT_MS timeout, never a hard-coded "2". No countdown: the window is too
// short to read a ticking number, so `commit_ms` is rendered once, static, rounded up to
// whole seconds the same way app_room_overlay_seconds_left() rounds.
void app_room_overlay_dwell_text(const char *room_name, uint32_t commit_ms, char *out,
                                  size_t cap);

// 0-100: how far through APP_NAV_ROOM_COMMIT_MS the dwell clock is, for the progress bar
// under the dwell line (docs/design/figma/08-speaker-picker-dial.png). Clamped at 100 once
// `elapsed_ms` reaches or passes `commit_ms`; 0 if `commit_ms` is 0 (never true in practice —
// just never a divide by zero).
uint32_t app_room_overlay_dwell_pct(uint32_t elapsed_ms, uint32_t commit_ms);
