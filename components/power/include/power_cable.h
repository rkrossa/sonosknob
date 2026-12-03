#pragma once
// power_cable — the one predicate deciding "on cable" vs "on battery" (README item 5 / spec Open
// item 1). Measured 2026-11-25 from a 300-sample unplug/replug run: battery medians 2010 mV
// (range 1969-2030 over 7.5 min), cable medians 2330 mV (range 2281-2350), a clean step at the
// replug. Threshold is the midpoint of that 320 mV gap; hysteresis keeps a knob sitting near it
// from oscillating between the 30 s and 120 s timings. When the real threshold changed, it
// belongs here and nowhere else, with the hysteresis `was_on_cable` already exists to carry.
// No ESP-IDF — host-tested in test/host/test_power_cable.c.
#include <stdbool.h>
#include <stddef.h>

// Bench override (testctl "power cable auto|on|off"): lets the battery timings in power_idle.h
// be driven and watched without physically unplugging. AUTO defers to the mv reading below.
typedef enum {
    POWER_CABLE_OVERRIDE_AUTO = 0,
    POWER_CABLE_OVERRIDE_ON,
    POWER_CABLE_OVERRIDE_OFF,
} power_cable_override_t;

#define POWER_CABLE_THRESHOLD_MV   2170  // midpoint of the measured 2010/2330 mV gap
#define POWER_CABLE_HYSTERESIS_MV  70     // edges at 2100 (battery holds) / 2240 (cable sets) —
                                           // both clear of the measured ranges by 60+ mV

// power_idle_sleep.c's rolling window size for power_cable_median_mv(): odd, so there's a
// unique middle value, and enough to survive one lying sample while staying inside a second at
// the ~200 ms app-tick rate power_idle_sleep_tick() runs at.
#define POWER_CABLE_MEDIAN_SAMPLES 5

// `mv` is a median-filtered board_power_read_mv() reading (see power_cable_median_mv below);
// `was_on_cable` is this function's own last answer, carried by the caller for hysteresis.
// Above POWER_CABLE_THRESHOLD_MV + HYSTERESIS: on cable. Below THRESHOLD - HYSTERESIS: on
// battery. Inside that 140 mV band, edges included: holds `was_on_cable` — this is the
// hysteresis.
bool power_cable_on(int mv, bool was_on_cable, power_cable_override_t override);

// Median of `count` raw board_power_read_mv() readings — the caller's own short rolling window
// of recent samples, not board_power's 10-minute diagnostic ring (spec Open item 1: "a single
// sample lies" — one 2010 mV reading turned up inside the plugged stretch of the measured run,
// one 1988 mV inside the unplugged one). Takes a copy and sorts it; count should be small.
int power_cable_median_mv(const int *samples, size_t count);
