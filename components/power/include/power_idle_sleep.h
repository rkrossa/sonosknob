#pragma once
// power_idle_sleep — the ESP-IDF side of README item 5 (docs/superpowers/specs/
// 2026-11-19-idle-dim-sleep-design.md "Sleeping"): drives power_idle_decide() off board_power's
// ADC reading and its own ms-since-input clock, and performs the transition — backlight
// percent, pausing the knob/LVGL timers, and the light-sleep excursion for DARK. Manual
// esp_light_sleep_start(), not esp_pm_configure's automatic light sleep: the LVGL tick (5 ms)
// and the knob poll (3 ms) both cap an automatic sleep window at a few ms, which is why those
// two timers are paused by hand around an explicit dark state instead. Depends on board (pins),
// ui (backlight, LVGL pause/resume), esp_timer, esp_hw_support (esp_sleep), esp_driver_gpio.
#include <stdint.h>
#include <stdbool.h>
#include "power_idle.h"
#include "power_cable.h"

typedef struct {
    bool just_woke;      // left DARK this call — show "Waking up…" until the next refresh lands
    uint32_t slept_ms;   // how long the excursion held the CPU asleep; 0 when just_woke is false
} power_idle_sleep_result_t;

// Call once after ui_init() + backlight_init() + knob_init(). `on_enter_dark` fires synchronously
// right before the backlight goes to 0 and the timers stop — the one hook the sleep path needs
// into app state that outlives it (README item 8's NVS debounce: "the item 5 compare runs on
// the way into sleep", sonos_room_persist_tick). May be NULL.
void power_idle_sleep_init(void (*on_enter_dark)(void));

// Call from every real input entry point (components/app/app_screen.c's app_screen_on_* — the
// single choke point knob/touch and testctl injection both already funnel through) before
// deciding whether to act on it: resets the ms-since-input clock and consumes the one-shot
// "this is the input that woke it" latch power_idle_sleep_consume_wake_swallow() reports.
void power_idle_sleep_notify_input(void);

// The device-level counterpart, for ui_set_touch_activity_cb(): any touch press, whether or not
// it lands on a widget that calls power_idle_sleep_notify_input() of its own. Resets the clock
// like that call does, and additionally — if the level is still DARK at this instant (the
// cable-dark, no-excursion case) — arms the same one-shot wake-swallow latch
// power_idle_sleep_consume_wake_swallow() reports, so a click landing later on the same lifted
// finger is still swallowed even though the panel has lit in between.
void power_idle_sleep_notify_touch_press(void);

// One-shot: true exactly once per wake, the first time anything asks after DARK is left. Lets
// "the first touch or detent wakes and does nothing else" hold regardless of whether the
// dispatch that wakes the screen lands before or after the transition back to LIT completes.
bool power_idle_sleep_consume_wake_swallow(void);

// Call once at boot, before the first real input, when esp_sleep_get_wakeup_cause() reports
// ESP_SLEEP_WAKEUP_EXT1 — a deep-sleep boot caused by the same knob/touch pins light sleep
// wakes on. Arms the same one-shot latch power_idle_sleep_consume_wake_swallow() reports, so
// the input that woke the board from deep sleep is swallowed exactly once, the same rule the
// light-sleep wake already has.
void power_idle_sleep_notify_deep_wake(void);

// Call once per ~200 ms app tick (components/app/app_screen.c's app_screen_on_tick), after this
// tick's input (if any) has already called power_idle_sleep_notify_input(). Blocks for the
// whole sleep excursion when it enters DARK — but never while holding the LVGL lock (see
// power_idle_sleep.c): it releases ui_lock() first and reacquires it before returning.
power_idle_sleep_result_t power_idle_sleep_tick(uint32_t elapsed_ms);

// Current level — for testctl's "power idle" readback and the bench verification.
power_idle_level_t power_idle_sleep_level(void);

// Current on-cable answer — power_cable_on()'s last call, for gate_input() (app_screen.c) to
// pick the right power_idle_input_kind_t swallow rule, and for testctl's "power cable auto"
// readback.
bool power_idle_sleep_on_cable(void);

// Last filtered (median) mv reading — power_battery.h's power_battery_level() input, and what
// power_drain_log_tick() is fed each tick.
int power_idle_sleep_mv(void);

// Bench override (testctl "power cable auto|on|off"): see power_cable.h.
void power_idle_sleep_cable_override(power_cable_override_t mode);
