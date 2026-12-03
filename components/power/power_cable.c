// power_cable.c — see power_cable.h. Pure: no ESP-IDF, no LVGL.
#include "power_cable.h"
#include <string.h>

bool power_cable_on(int mv, bool was_on_cable, power_cable_override_t override) {
    if (override == POWER_CABLE_OVERRIDE_ON)  { return true; }
    if (override == POWER_CABLE_OVERRIDE_OFF) { return false; }
    if (mv > POWER_CABLE_THRESHOLD_MV + POWER_CABLE_HYSTERESIS_MV) { return true; }
    if (mv < POWER_CABLE_THRESHOLD_MV - POWER_CABLE_HYSTERESIS_MV) { return false; }
    return was_on_cable;  // inside the 140 mV band (edges included): hold the previous answer
}

int power_cable_median_mv(const int *samples, size_t count) {
    int sorted[count > 0 ? count : 1];
    memcpy(sorted, samples, count * sizeof(int));
    // count is always small (power_idle_sleep.c's rolling window) — insertion sort is plenty.
    for (size_t i = 1; i < count; i++) {
        int v = sorted[i];
        size_t j = i;
        while (j > 0 && sorted[j - 1] > v) { sorted[j] = sorted[j - 1]; j--; }
        sorted[j] = v;
    }
    return sorted[count / 2];
}
