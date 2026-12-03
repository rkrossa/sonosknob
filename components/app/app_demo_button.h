#pragma once
// app_demo_button — the one pill shape (CLAUDE.md: "Never copy a block of code; factor a
// helper. One rule, one place."), shared by every pill-style button this app draws: the "Demo"
// pill (Now Playing's empty state and the provisioning screen both offer entry to the fake
// household through this identical widget) and HOME's own "Set up" button
// (app_screen_now_playing_controls.c, app_nav_home_qr_offer) — same size, shape and touch-floor
// math, different label/callback. Built hidden; the caller's own gate decides when to show it.
#include "lvgl.h"
#include "app_demo_button_dims.h"

// `on_click` fires the one shared entry point for whatever this pill does (e.g. app_screen_on_
// demo) — never a second copy of what tapping it does.
lv_obj_t *app_pill_button_build(lv_obj_t *parent, int32_t y_offset, const char *text,
                                 lv_event_cb_t on_click);

// The Demo pill specifically: app_pill_button_build() labelled "Demo".
lv_obj_t *app_demo_button_build(lv_obj_t *parent, int32_t y_offset, lv_event_cb_t on_click);
