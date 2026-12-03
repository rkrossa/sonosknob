#pragma once
// app_touch_feedback_apply — LVGL half of app_touch_feedback.h: applies the sheet's rule
// (09-touch-feedback.png) to a real widget. Not host-tested; nothing pure is left to assert
// once these are LVGL style calls (app_touch_feedback.c's variant table is the tested part).
#include "lvgl.h"

// RING style (round glyph or row/card, per app_touch_feedback_variant): while LV_STATE_PRESSED,
// a brass ring (KNOB_SOLBRAENDT, measured off the sheet) and the same warm-dimmed fill rows
// already use for "selected" (KNOB_GLOD) — never a second fill colour for the same meaning.
// `obj`'s own radius/size is untouched; only border + bg are conditioned on PRESSED, so a
// control that is already selected/focused (its own border/fill at state DEFAULT) looks the
// same whether or not it is also being held.
void app_touch_feedback_ring(lv_obj_t *obj);

// INVERT style (the transport disc only): `obj`'s bg_color while LV_STATE_PRESSED, factored
// from app_screen_now_playing_controls.c's own precedent so any other disc-like control could
// share it without a second copy of the pattern.
void app_touch_feedback_invert(lv_obj_t *obj, uint32_t color);

// Every "Back" chevron is a bare icon label (lv_label_create, no background box of its own),
// so RING has nothing to draw against until padding + a circular radius give it one — always
// present, invisible at rest (0 border, transparent bg). One shared pad so every back button's
// ring is the same size, not sized per screen.
#define APP_TOUCH_FEEDBACK_ROUND_PAD 14

// For a label the screen placed with lv_obj_set_pos(label, x, y) at its own design constant
// (BACK_X/BACK_Y). `x`,`y` must be that same constant — never read back from the label with
// lv_obj_get_x()/lv_obj_get_y(), which return 0 until a layout pass has run. Padding grows the
// box outward from its top-left, so this re-sets the position to x - pad, y - pad: the box
// grows but the glyph itself stays exactly at x,y.
void app_touch_feedback_round_label_at(lv_obj_t *label, int32_t x, int32_t y, int32_t pad);

// For a label the screen placed with lv_obj_align(label, LV_ALIGN_CENTER, dx, dy). Padding
// grows the box symmetrically about its centre, so the glyph never moves; this just re-applies
// the same alignment after the pad is set, so LVGL re-centres the now-larger box.
void app_touch_feedback_round_label_centered(lv_obj_t *label, int32_t dx, int32_t dy, int32_t pad);
