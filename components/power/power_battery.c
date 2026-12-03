// power_battery.c — see power_battery.h. Pure: no ESP-IDF, no LVGL.
#include "power_battery.h"

power_battery_level_t power_battery_level(int mv, power_battery_level_t was_level) {
    if (mv > POWER_BATTERY_FULL_MV + POWER_BATTERY_HYSTERESIS_MV) { return POWER_BATTERY_FULL; }
    if (mv >= POWER_BATTERY_FULL_MV - POWER_BATTERY_HYSTERESIS_MV) { return was_level; }
    if (mv > POWER_BATTERY_MEDIUM_MV + POWER_BATTERY_HYSTERESIS_MV) { return POWER_BATTERY_MEDIUM; }
    if (mv >= POWER_BATTERY_MEDIUM_MV - POWER_BATTERY_HYSTERESIS_MV) { return was_level; }
    return POWER_BATTERY_LOW;
}
