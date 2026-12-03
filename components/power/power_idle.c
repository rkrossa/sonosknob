// power_idle.c — see power_idle.h. Pure: no ESP-IDF, no LVGL.
#include "power_idle.h"

power_idle_level_t power_idle_decide(uint32_t ms_since_input, bool on_cable,
                                      power_idle_level_t current_level) {
    (void)current_level;  // level is a function of (ms_since_input, on_cable) alone, never history
    uint32_t dim_at = on_cable ? POWER_IDLE_CABLE_DIM_MS : POWER_IDLE_BATTERY_DIM_MS;
    if (ms_since_input < dim_at) { return POWER_IDLE_LIT; }
    uint32_t dark_at = on_cable ? POWER_IDLE_CABLE_DARK_MS : POWER_IDLE_BATTERY_DARK_MS;
    return ms_since_input < dark_at ? POWER_IDLE_DIM : POWER_IDLE_DARK;
}

bool power_idle_swallows_input(power_idle_level_t level, bool on_cable,
                                power_idle_input_kind_t kind) {
    if (level != POWER_IDLE_DARK) { return false; }
    if (!on_cable) { return true; }  // battery: actual sleep — whichever input woke it
    return kind == POWER_IDLE_INPUT_TAP;  // cable: awake panel — a detent applies, a tap only lights it
}
