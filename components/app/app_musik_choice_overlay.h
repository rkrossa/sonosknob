#pragma once
// app_musik_choice_overlay — MUSIK's play-now/add-to-queue sheet, opened by a tap on a browse
// row, drawn over MUSIK itself on lv_layer_top() (same modal pattern as app_room_overlay.h: the
// backdrop intercepts every touch and swipe while it is up). Smaller
// than the room overlay on purpose: one or two static rows, no scroll window, no drag — a
// binary choice, not a list. A stream (app_nav_item_queueable false) draws one row and a quiet
// line naming why the second option is missing, rather than a row that would do nothing.
//
// Three ways to close it, same as the room overlay: knob + a tap inside the sheet commits the
// cursor's option; a tap directly on a row commits that row; a tap on the dim backdrop outside
// the sheet closes it without committing either (app_screen.c wires the back affordance the
// same way).
// Private to components/app. Every function assumes the LVGL lock is held.
#include <stdbool.h>
#include "lvgl.h"
#include "app_nav.h"

// Build the backdrop/sheet/rows once on lv_layer_top(), hidden. `on_dismiss` fires on a
// backdrop tap (outside the sheet); `on_commit_cursor` on any other tap inside the sheet that
// isn't a specific row; `on_tap_row(choice)` on a row itself.
void app_musik_choice_overlay_build(void (*on_dismiss)(void), void (*on_commit_cursor)(void),
                                     void (*on_tap_row)(app_musik_choice_t choice));

// Show or hide the overlay (raised/lowered on lv_layer_top(), nothing to rebuild).
void app_musik_choice_overlay_show(bool show);

// Redraw for the cursor's own row: `item_title` names it, `queueable` says whether the second
// row (add to queue) draws at all, `cursor` highlights whichever option the dial is on.
void app_musik_choice_overlay_set(const char *item_title, bool queueable,
                                   app_musik_choice_t cursor);
