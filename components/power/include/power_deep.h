#pragma once
// power_deep — the pure decision behind the battery-dark escalation: light sleep keeps RAM and
// wakes in milliseconds, deep sleep costs microamps instead of milliamps but costs a full boot.
// No ESP-IDF, no LVGL — host-tested in test/host/test_power_deep.c. The ESP-IDF side
// (components/power/power_idle_sleep.c) owns arming the timer wakeup and calling
// esp_deep_sleep_start(); this module only decides.
#include <stdint.h>
#include <stdbool.h>

// Continuously dark on battery for this long: deep sleep instead of the next light-sleep
// excursion. 10 minutes.
#define POWER_DEEP_SLEEP_AFTER_MS 600000u

typedef enum {
    POWER_DEEP_WAKE_GPIO = 0,  // knob or touch — ends the dark stretch, resets it
    POWER_DEEP_WAKE_TIMER,     // the armed timer wakeup — the only cause that can reach the threshold
} power_deep_wake_cause_t;

typedef struct {
    bool deep_sleep;    // true: esp_deep_sleep_start() now; false: re-arm light sleep and continue
    uint32_t dark_ms;   // continuous dark duration after this wake — carry into the next call
} power_deep_result_t;

// `dark_ms_before` is the continuous dark duration going into this excursion; `excursion_ms` is
// how long this one light-sleep excursion just held. A gpio wake always resets the stretch to
// zero and never goes deep, regardless of how long it had already been dark.
power_deep_result_t power_deep_decide(power_deep_wake_cause_t cause, uint32_t dark_ms_before,
                                       uint32_t excursion_ms);
