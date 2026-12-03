#pragma once
// app_room_overlay — the room picker dropped over Now Playing by its room name/chevron, on
// LVGL's top layer (round-display-ux-navigation's "protected" modal pattern): Now Playing
// stays visible, dimmed, behind it. Styled per the Figma "speaker picker" frames (spec.md):
// title, a subtitle that names the current mode, a close X, one row per room (glyph + name +
// a quieter second line), and a quiet line under the rows that is either the no-input dismiss
// countdown or the dwell-commit line, never both. Single-select: no Apply, tap commits
// immediately.
//
// Focus and selection are drawn apart (docs/design/figma/08-speaker-picker-dial.png): the
// cursor's row (`cursor`) gets an amber border and amber name, no fill; the live room's row
// (`selected`) keeps the amber-dimmed fill and the amber check, no border once focus moves
// elsewhere; a row that is both gets all of it, the state before the first detent.
//
// APP_ROOM_OVERLAY_VISIBLE rows show at once (70 px hit area each, per CLAUDE.md, costs more
// than the design's ~47 px pitch); app_list_scroll.h scrolls the rest into view as the cursor
// moves, and the next room's card peeks, clipped, under the last visible row whenever one
// exists (app_list_scroll_more_below()) — purely decorative, no hit area of its own. Three
// ways to pick/close, all wired by app_screen.c: knob + a tap inside the sheet commits the
// cursor; a tap on a specific row commits that room directly; a tap on the dim backdrop
// outside the sheet or the close X dismisses with no change.
// Private to components/app. Every function assumes the LVGL lock is held.
#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>
#include "lvgl.h"
#include "sonos_model.h"

// Rows visible at once; see app_screen.c's render. The design draws 3 (spec.md), but each
// needs the 70 px hit-area floor (CLAUDE.md), and 3 of those plus the title/subtitle/quiet
// line do not fit this sheet's height on a 360 px panel — exactly the tension CLAUDE.md
// anticipated ("the design shows three, the device may only fit two"). 2 fits; every room
// past that is still reachable, just scrolled into view (app_list_scroll.h).
#define APP_ROOM_OVERLAY_VISIBLE 2

// Build the backdrop/sheet/rows once on lv_layer_top(), hidden. `on_dismiss` fires on a
// backdrop tap (outside the sheet) or the close X; `on_commit_cursor` on any other tap inside
// the sheet that isn't a specific row; `on_tap_row(player_index)` on a row itself.
// `on_drag_step(dir)` fires once per row's worth of vertical drag over the row area — +1/-1,
// the same unit and direction a knob detent passes to app_screen_on_knob() — so a touch drag
// moves app_nav's cursor/window exactly as the dial does, never a second LVGL-scroll notion of
// it (CLAUDE.md, "one source of truth").
void app_room_overlay_build(void (*on_dismiss)(void), void (*on_commit_cursor)(void),
                             void (*on_tap_row)(size_t player_index),
                             void (*on_drag_step)(int dir));

// Show or hide the overlay (raised/lowered on lv_layer_top(), nothing to rebuild).
void app_room_overlay_show(bool show);

// Redraw for `players[0..count)` (knob cursor at `cursor`, currently selected room at
// `selected` — both indices into `players`; this function does the scroll-window math itself
// via app_list_scroll.h). Each row's second line is built from `players[idx]` alone
// (app_room_overlay_text.h) — never a faked stereo pair.
//
// `show_dismiss_hint`/`dismiss_seconds_left` drive the quiet line under the rows: true only
// while app_nav's no-input dismiss clock is the one running (before the first detent — see
// app_nav.h), drawing the grey no-input countdown; `dismiss_seconds_left` is unused when
// false. Once a detent switches app_nav to its dwell-commit clock (show_dismiss_hint false)
// the same line instead reads "Pause <N>s to select <room>" in amber, naming `players[cursor]`,
// and `dwell_ms` (app_nav's room_ms, now counting since that detent) fills the amber progress
// bar beneath it — never a second copy of app_nav's clock, just read here.
void app_room_overlay_set(const sonos_player_t *const *players, size_t count, size_t cursor,
                           size_t selected, bool show_dismiss_hint, uint32_t dismiss_seconds_left,
                           uint32_t dwell_ms);

// Test-only: toggles LV_STATE_PRESSED on the first visible row by hand, so scripts/testctl.py
// can snapshot 09-touch-feedback.png's RING held look without a real touch — nothing in normal
// navigation calls this. See components/testctl/testctl.c's "presstest" command. A no-op if
// the overlay is hidden or that row has no player (app_room_overlay_set never ran).
void app_room_overlay_set_demo_pressed(bool pressed);
