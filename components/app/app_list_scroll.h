#pragma once
// app_list_scroll — pure cursor/window math for a vertically scrolled list whose rows need
// more hit area than the design draws them at, so fewer rows are visible at once than the
// render shows (components/app/app_room_overlay.c, the room selector). A list is not a ring:
// the cursor hard-stops at both ends, it never wraps. No ESP-IDF, no LVGL, no malloc —
// host-unit-testable (test/host/test_app_list_scroll.c).
#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>

// Move `cursor` by `step` detents, clamped to [0, count-1]. 0 when count == 0.
size_t app_list_scroll_cursor(size_t cursor, int step, size_t count);

// First visible row index of a `visible`-row window over `count` items, chosen so the window
// always contains `cursor`, scrolling the minimum amount needed and never past either end.
// 0 when count <= visible or visible == 0.
size_t app_list_scroll_offset(size_t cursor, size_t count, size_t visible);

// Whether a room exists above/below the current `offset` window — drives a scroll affordance
// (e.g. app_room_overlay.c's peeking row / chevron) without a second copy of the window
// position: the caller already has `offset` from app_list_scroll_offset() above.
bool app_list_scroll_more_above(size_t offset);
bool app_list_scroll_more_below(size_t offset, size_t count, size_t visible);

// A touch drag's vertical distance, in whole rows of `row_px` each, truncated toward zero —
// the same unit a knob detent moves the cursor by, so a drag can step app_list_scroll_cursor()
// directly instead of LVGL's own (second, independent) scrolling. 0 when row_px <= 0.
int app_list_scroll_drag_steps(int32_t delta_px, int32_t row_px);

// Row indices of `count` items in fetch-priority order: the `visible`-row window starting at
// `offset` first (in on-screen order), then every other row in plain list order — what the
// owner can already see always lands before backlog (components/app/app_musik_art.c's sweep,
// README item 9). `visible == 0` (no window, e.g. a screen other than Musik is current) is
// simply plain list order 0..count-1. Writes at most `cap` indices into `out`; returns how many
// (== count, unless count > cap).
size_t app_list_scroll_fetch_order(size_t count, size_t offset, size_t visible, size_t *out,
                                    size_t cap);

// Whether row `i` falls inside the `visible`-row window starting at `offset` — the one test
// behind "only a row actually on screen may draw its cached art" (app_screen.c's render_musik
// and render_queue, both windowed by this same app_list_scroll.h, each with its own visible
// count and cursor). One definition, shared rather than recomputed per screen.
bool app_list_scroll_row_visible(size_t i, size_t offset, size_t visible);
