#pragma once
// app_screen_now_playing_empty_layout — every position/size constant Now Playing's empty state
// (app_screen_now_playing_controls.c's build_empty_state(), app_screen_now_playing.c's
// set_empty()) draws with, pulled out so the safe-circle guard (test/host/test_provision_safe_
// circle.c) reads the exact numbers the screen uses rather than a second, driftable copy.
//
// The layout itself is the original one (icon, "No speakers", the Demo pill 10 s later) —
// commit 8ade52c's own QR-offered variant (title pushed to the top, icon hidden, a 100 px QR
// squeezed in below it) is reverted: a 100 px code is well under the 160 px the full setup
// screen already treats as a measured compromise (app_screen_provision_layout.h's own
// PROVISION_QR_SIZE comment), so it is not a reliable scan at arm's length. HOME's empty state
// instead gets one more element, the "Set up" button (app_nav_home_qr_offer()) above the title,
// which leads to the full provisioning screen's own 160 px QR rather than drawing a second,
// smaller one here.
#define EMPTY_ICON_Y        (-55)
#define EMPTY_TITLE_Y        (-5)  // "No speakers"/"Waking up…" — never repositioned
#define EMPTY_SETUP_Y      (-100)  // "Set up" button, clear of the icon above and below it
#define EMPTY_DEMO_Y          55
