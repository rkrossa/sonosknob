#pragma once
// touch_activity — pure rising-edge detector behind ui.c's "any touch counts as activity" poll.
// A click only reaches app_screen's gate_input() when a press *and* release both land on a
// widget that wired itself up for it (the provisioning screen's full-size s_qr_group child is
// clickable but has no handler and doesn't bubble, so a touch there dies silently — see
// components/app/app_screen_provision.c). This module lets ui.c notice the touch controller
// itself going from released to pressed, with no LVGL object tree involved at all, so it can
// feed the idle clock regardless of what (if anything) the touch lands on.
#include <stdbool.h>

// True exactly on the sample where `pressed` is true and `*was_pressed` was false; updates
// `*was_pressed` to `pressed` either way. One state cell per caller — ui.c owns the only one.
bool touch_activity_edge(bool pressed, bool *was_pressed);
