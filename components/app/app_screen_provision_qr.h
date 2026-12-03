#pragma once
// app_screen_provision_qr — the join QR + its two text lines (open address, WPA2 passphrase),
// factored out of app_screen_provision.c (its one caller) so a second one could offer the exact
// same QR rather than drawing a second copy, the way HOME's own empty state briefly did
// (commit 8ade52c, reverted — a 100 px code was not a reliable scan at arm's length; HOME's
// empty state instead gets a "Set up" button that leads here, app_nav_home_qr_offer).
//
// Private to components/app. Every function assumes the LVGL lock is held.
#include "lvgl.h"
#include <stdint.h>

// Builds the QR (sized `qr_size`, LV_ALIGN_CENTER dy `qr_dy`) + "Then open ..." (dy `addr_dy`)
// + "Password: ..." (dy `pass_dy`) as children of `parent`. Reads provision_get_password() and
// PROVISION_AP_SSID/PROVISION_AP_URL (provision.h) once, same as the single screen that used to
// build this — no second copy of the join string. Returns the group object so the caller can
// hide/show every element here as one unit with lv_obj_set_hidden().
lv_obj_t *app_screen_provision_qr_build(lv_obj_t *parent, int32_t qr_size, int32_t qr_dy,
                                         int32_t addr_dy, int32_t pass_dy);
