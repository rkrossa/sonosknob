#pragma once
// app_screen_provision — the knob's own setup screen (README item 4). Reached two ways: the two
// mandatory reasons (no credentials at all, or a join that keeps failing — provision_init()'s
// own triggers), through app_nav's splash-style surface machinery (APP_SURFACE_PROVISION,
// app_nav_provision_sync); or voluntarily, a plain door from HOME's own empty state
// (app_nav_door_provision, the "Set up" button) for moving to a different network without a
// computer. Not drawn over whatever screen was already up either way.
//
// QR only: the join QR code, the words to say what happens next, and (small print, under
// those) the WPA2 passphrase the QR itself carries, for anyone who would rather type it. Every
// network in a household worth provisioning is locked, so a dial pick could only ever end in
// "use your phone" — not a mode worth having. The QR is never drawn before the AP it points at
// is real (provision_is_active()) — while a start is still in flight (provision_is_starting(),
// provision.h), a plain "Starting…" takes its place instead. Two more things are touchable: the
// Demo offer, which app_screen_provision_set_demo_offer() shows once app_demo_gate.h says the
// screen has been up long enough; and the back chevron, which tears the AP down
// (provision_stop()) and leaves — the owner's own "the person leaves that screen (back out, or
// into demo)" wording for when commissioning is over without a join.
//
// Private to components/app. Every function assumes the LVGL lock is held.
#include "lvgl.h"
#include "provision_join_pure.h"
#include <stdbool.h>
#include <stddef.h>

// Build the QR group (showing), the "Starting…" placeholder (hidden), the Demo offer (hidden)
// and the back chevron on `parent`, once. The AP's SSID and address are compile-time constants
// (provision.h), so unlike every other screen there is no "set" for the QR half. `on_demo` fires
// on a tap of the Demo offer — the same entry point Now Playing's empty-state Demo button calls
// (app_screen_on_demo and friends); this screen owns no second copy of what tapping it does.
// `on_back` fires on a tap of the back chevron.
void app_screen_provision_build(lv_obj_t *parent, void (*on_demo)(void), void (*on_back)(void));

// Show/hide the Demo offer — app_screen.c's own app_demo_gate_t decides, ticked once per call
// to app_screen_on_tick() against how long this surface has been current.
void app_screen_provision_set_demo_offer(bool show);

// Resets the Demo offer to hidden — called when the surface becomes current again
// (app_nav_provision_sync or app_nav_door_provision), so a join that failed and reopened the AP,
// or a fresh voluntary visit, both start back at the QR alone, same as before the offer first
// appeared.
void app_screen_provision_reset(void);

// Redraws for the current state. Call every tick while this surface is current, with whatever
// provision_get_join_status() currently reads and provision_is_starting() (provision.h).
// `starting` decides between the "Starting…" placeholder and the real QR — the QR must never be
// scannable before the AP it points at is real — UNLESS a join is showing (provision_join_
// showing(st)), which always wins: that AP came down on purpose (the join attempt, commit
// 8a23b3b), not because it merely isn't up yet.
void app_screen_provision_tick(const provision_join_status_t *st, bool starting);
