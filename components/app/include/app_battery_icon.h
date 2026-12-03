#pragma once
// app_battery_icon — pure decision behind Now Playing's battery glyph (README item 11,
// docs/design/figma/10-battery-icon.png): which of the three segments are lit, and whether the
// charge bolt shows, given power_battery_level()'s level and power_idle_sleep_on_cable()'s
// cable read. No ESP-IDF, no LVGL — host-tested in test/host/test_app_battery_icon.c.
#include <stdbool.h>
#include "power_battery.h"

typedef struct {
    int segments_lit;  // 1 (Low), 2 (Medium) or 3 (Full) — never a fourth, never zero
    bool bolt_shown;    // true exactly when on the cable
} app_battery_icon_state_t;

app_battery_icon_state_t app_battery_icon_state(power_battery_level_t level, bool on_cable);
