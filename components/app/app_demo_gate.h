#pragma once
// app_demo_gate — the pure decision behind every Demo offer's delay: whether to show it, given
// how long its own condition has held continuously. Two call sites (app_screen.c), each with
// its own instance of app_demo_gate_t and the same APP_DEMO_GATE_MS:
//   - Now Playing's empty-state Demo button (app_screen_now_playing_controls.c): "No speakers"
//     held this long — a first discovery sweep deserves a chance to find real rooms before the
//     knob offers a fake one.
//   - The provisioning screen's Demo offer (app_screen_provision.c): APP_SURFACE_PROVISION held
//     this long — someone setting the knob up properly sees the QR first.
// HOME's own "Set up" door (app_nav_home_qr_offer) does NOT read this gate — it offers the
// instant a discovery answer comes back empty, no wait of its own.
// Follows app_nav_tick's own clock convention: elapsed_ms per tick, accumulated in state, not an
// absolute timestamp. No ESP-IDF, no LVGL — host-unit-testable (test/host/test_app_demo_gate.c).
#include <stdint.h>
#include <stdbool.h>

#define APP_DEMO_GATE_MS 10000

typedef struct {
    uint32_t empty_ms;  // accumulated ms of unbroken emptiness; reset the instant a room shows
} app_demo_gate_t;

void app_demo_gate_init(app_demo_gate_t *g);

// Advance by `elapsed_ms` given whether the household is empty this tick. Returns whether the
// Demo button should show. A non-empty tick resets the accumulator, so a later empty spell
// needs the full APP_DEMO_GATE_MS again.
bool app_demo_gate_tick(app_demo_gate_t *g, bool empty, uint32_t elapsed_ms);
