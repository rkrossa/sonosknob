// power_deep.c — see power_deep.h. Pure: no ESP-IDF, no LVGL.
#include "power_deep.h"

power_deep_result_t power_deep_decide(power_deep_wake_cause_t cause, uint32_t dark_ms_before,
                                       uint32_t excursion_ms) {
    if (cause == POWER_DEEP_WAKE_GPIO) {
        power_deep_result_t r = { .deep_sleep = false, .dark_ms = 0 };
        return r;
    }
    uint32_t dark_ms = dark_ms_before + excursion_ms;
    power_deep_result_t r = { .deep_sleep = dark_ms >= POWER_DEEP_SLEEP_AFTER_MS,
                               .dark_ms = dark_ms };
    return r;
}
