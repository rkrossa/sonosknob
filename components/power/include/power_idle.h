#pragma once
// power_idle — the pure decision behind README item 5 (docs/superpowers/specs/
// 2026-11-19-idle-dim-sleep-design.md): which backlight level holds, given time since the last
// input and whether the cable is in, and whether an input arriving at the current level should
// be acted on or swallowed. No ESP-IDF, no LVGL — host-tested in test/host/test_power_idle.c.
// The ESP-IDF side (components/power/power_idle_sleep.c) owns the backlight percent, the timer
// pause/resume and esp_light_sleep_start(); this module only decides.
#include <stdint.h>
#include <stdbool.h>

typedef enum {
    POWER_IDLE_LIT = 0,  // BACKLIGHT_DEFAULT_PCT (100 %), fully live
    POWER_IDLE_DIM,      // POWER_IDLE_DIM_PCT (15 %), still fully live
    POWER_IDLE_DARK,     // 0 %; battery also light-sleeps here, cable stays awake — see
                         // power_idle_swallows_input
} power_idle_level_t;

#define POWER_IDLE_DIM_PCT 15u

#define POWER_IDLE_BATTERY_DIM_MS   15000u
#define POWER_IDLE_BATTERY_DARK_MS  (POWER_IDLE_BATTERY_DIM_MS + 15000u)   // 30 s total, battery
#define POWER_IDLE_CABLE_DIM_MS     60000u
#define POWER_IDLE_CABLE_DARK_MS    (POWER_IDLE_CABLE_DIM_MS + 60000u)     // 120 s total, cable —
                                                                            // the battery's patience x4

// Which level should hold now, given ms_since_input and whether the cable is in.
// `current_level` completes the step-function shape (level in, level out) but the answer never
// depends on it: the level is a pure function of elapsed time and power source, not of history,
// so a reset-to-zero input or a cable change takes effect on the very next call. The cable
// reaches DARK too (spec: "a dark panel is wanted on the cable too"), just four times slower.
power_idle_level_t power_idle_decide(uint32_t ms_since_input, bool on_cable,
                                      power_idle_level_t current_level);

typedef enum {
    POWER_IDLE_INPUT_DETENT = 0,  // reversible, visible, quiet — applies even from cable-dark
    POWER_IDLE_INPUT_TAP,         // commits (plays, picks a room) — swallowed on a first dark input
} power_idle_input_kind_t;

// True when this input at this level/power source/kind must only wake or light the display,
// never also act (set a volume, play). LIT and DIM never swallow. DARK means two different
// things: on battery it is the MCU actually asleep, so whichever input woke it is swallowed,
// detent included; on the cable it is a dark but awake panel, so the two inputs part company —
// a detent always applies (it is reversible, visible, quiet), a tap commits something and so only
// lights the display the first time (the second tap lands at LIT and applies normally).
bool power_idle_swallows_input(power_idle_level_t level, bool on_cable,
                                power_idle_input_kind_t kind);
