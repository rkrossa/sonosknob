#pragma once
// power_battery — the one place that answers the battery LEVEL (README item 11). Cable vs
// battery is real (power_cable.h, measured 2026-11-25); LEVEL is now measured too: a single
// continuous discharge run (2026-12-03, raw data drain-curve-2026-12-03.csv, 11569 records at
// 1 Hz), display lit the whole way — the only condition the icon is ever read under. 176
// minutes from 2027 mV to death at ~1340 mV, load constant so elapsed time is charge consumed.
// The thirds of capacity fall at 1907 mV and 1792 mV; noise within any 10-minute window was
// 34-60 mV peak-to-peak for the whole run (jumping to 271 mV only in the final window as the
// cell collapsed). These thresholds are valid under a lit display only.
// No ESP-IDF — host-tested in test/host/test_power_battery.c.

typedef enum {
    POWER_BATTERY_LOW = 0,
    POWER_BATTERY_MEDIUM,
    POWER_BATTERY_FULL,
} power_battery_level_t;

// Measured 2026-12-03: the thirds-of-capacity falls in the lit-display discharge curve above.
#define POWER_BATTERY_FULL_MV    1907
#define POWER_BATTERY_MEDIUM_MV  1792

// Wider than the filtered noise (34-60 mV), a fifth of the 115 mV gap between the two
// thresholds — shape matches power_cable.h's hysteresis, caller carries the previous answer.
#define POWER_BATTERY_HYSTERESIS_MV  25

// `mv` is a power_cable_median_mv()-filtered reading, the same filtering power_cable_on() uses.
// `was_level` is this function's own last answer, carried by the caller for hysteresis. Inside
// the band around a threshold, edges included, holds was_level.
power_battery_level_t power_battery_level(int mv, power_battery_level_t was_level);
