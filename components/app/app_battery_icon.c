// app_battery_icon.c — see include/app_battery_icon.h. Pure: no ESP-IDF, no LVGL.
#include "app_battery_icon.h"

app_battery_icon_state_t app_battery_icon_state(power_battery_level_t level, bool on_cable) {
    app_battery_icon_state_t s;
    s.segments_lit = level == POWER_BATTERY_LOW ? 1 : level == POWER_BATTERY_MEDIUM ? 2 : 3;
    s.bolt_shown = on_cable;
    return s;
}
