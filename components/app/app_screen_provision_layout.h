#pragma once
// app_screen_provision_layout — every position/size constant app_screen_provision.c draws with,
// pulled out so the safe-circle guard (test/host/test_provision_safe_circle.c) reads the exact
// numbers the screen uses rather than a second, driftable copy of them.
//
// Every value here was chosen together against the 170 px safe radius (HUD_SAFE_DIA/2,
// components/theme/include/tokens.h), using the real font_muli_20/font_muli_12 advance widths
// (test/host/stubs/font_metrics), not guessed. Changing one without re-running
// scripts/test.sh's safe-circle suite risks pushing a neighbour back out.
#define PROVISION_HEAD_TEXT "Scan to set up the knob"  // font_muli_20
#define PROVISION_ADDR_FMT  "Then open %s"             // + PROVISION_AP_URL, font_muli_12
#define PROVISION_PASS_FMT  "Password: %s"             // + provision_get_password(), font_muli_12

#define PROVISION_HEAD_Y   (-110)
// Shown in the heading's own place while provision_is_starting() is true and provision_is_
// active() is not yet (app_screen_provision_tick's `ap_up`) — the AP/server bring-up
// (warm scan + softAP + httpd) takes a few seconds, and the QR must never be drawn before the
// AP it points at is real.
#define PROVISION_STARTING_TEXT "Starting…"  // font_muli_20, same spot as PROVISION_HEAD_TEXT
#define PROVISION_QR_SIZE  160     // shrunk from 220 — the only way every line still fits (see
                                   // app_screen_provision.c's own comment for the scan-distance
                                   // cost this buys)
#define PROVISION_QR_DY    (-14)
#define PROVISION_ADDR_Y   77      // "Then open ..."
#define PROVISION_PASS_Y   95      // WPA2 passphrase, small print
#define PROVISION_DEMO_Y   128     // below both lines, 4 px clear of the password line above it

// The join-in-progress state line (app_screen_provision.c), replacing the QR+heading+address+
// password group for as long as provision_join_showing() says there's something to show —
// nobody needs to scan while a join is in flight, and the two groups never fight the Demo pill
// for room since only one of the two is ever visible. Two labels: LINE1 (font_muli_20) is the
// fixed-vocabulary headline (provision_join_headline() — "Joining...", "Joined", or the failure
// reason); SSID (font_muli_16) is the network name below it. SSID_BOX_W is the one place its
// width is decided — LVGL's own LV_LABEL_LONG_DOT mode truncates whatever network name doesn't
// fit it, so the safe-circle guard checks this constant directly rather than a runtime ssid.
#define PROVISION_JOIN_LINE1_Y    (-10)
#define PROVISION_JOIN_SSID_Y     22
#define PROVISION_JOIN_SSID_BOX_W 280
