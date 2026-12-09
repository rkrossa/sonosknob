// power_idle_sleep.c — see power_idle_sleep.h. ESP-IDF side of README item 5: drives
// power_idle_decide()/power_cable_on() off board_power's ADC and performs the transition.
#include "power_idle_sleep.h"
#include "power_deep.h"
#include "board.h"
#include "board_power.h"
#ifdef CONFIG_KNOB_POWER_DRAIN_RIG
#include "power_drain.h"
#include "power_drain_log.h"
#endif
#include "backlight.h"
#include "ui.h"
#include "knob.h"
#include "driver/gpio.h"
#include "esp_sleep.h"
#include "esp_timer.h"
#include "esp_log.h"
#include "freertos/FreeRTOS.h"
#include "freertos/task.h"

static const char *TAG = "power_idle";

// ST77916 SLPIN settle (same figure as the init table's SLPOUT, see ui.c). Blocking here is free:
// the LVGL lock is already released and the chip is about to light-sleep anyway.
#define LCD_SLPIN_SETTLE_MS   120

static power_idle_level_t     s_level = POWER_IDLE_LIT;
static uint32_t                s_ms_since_input;
static bool                    s_on_cable = true;   // power_cable_on()'s own last answer
static int                     s_last_mv;
static power_cable_override_t  s_override = POWER_CABLE_OVERRIDE_AUTO;
static bool                    s_wake_swallow_pending;
static void                  (*s_on_enter_dark)(void);
static int                     s_last_median_mv;  // power_idle_sleep_mv()'s own answer
static uint32_t                s_dark_ms;         // continuous-dark accumulator, power_deep's input
static bool                    s_deep_wake_pending;      // logged once, a few ticks after boot
static uint32_t                s_deep_wake_log_delay_ms;

// A deep-sleep reboot's USB re-enumeration costs the host a few seconds to reattach — logging
// the wake cause at boot is invisible from outside, so it waits this long and prints from the
// tick instead. The only place the deep-sleep path is observable at all once it has happened.
#define DEEP_WAKE_LOG_DELAY_MS 3000u

// power_cable_on()'s own rolling window: a single board_power_read_mv() call can lie (spec Open
// item 1), so the mv fed to power_cable_on() is the median of the last few ticks' readings, not
// the latest one alone.
static int    s_mv_window[POWER_CABLE_MEDIAN_SAMPLES];
static size_t s_mv_window_count;
static size_t s_mv_window_next;

void power_idle_sleep_init(void (*on_enter_dark)(void))
{
    s_on_enter_dark = on_enter_dark;
    s_level = POWER_IDLE_LIT;
    s_ms_since_input = 0;
    s_mv_window_count = 0;
    s_mv_window_next = 0;
#ifdef CONFIG_KNOB_POWER_DRAIN_RIG
    power_drain_log_init();
#endif
    if (board_power_read_mv(&s_last_mv)) {
        s_mv_window[0] = s_last_mv;
        s_mv_window_count = 1;
        s_mv_window_next = 1;
        s_on_cable = power_cable_on(s_last_mv, s_on_cable, s_override);
        s_last_median_mv = s_last_mv;
    }
}

void power_idle_sleep_notify_input(void)
{
    s_ms_since_input = 0;
}

void power_idle_sleep_notify_touch_press(void)
{
    // A press that begins while the cable-dark panel is awake-but-off will light it on the
    // next tick, before this same finger lifts — so the eventual click must still be swallowed
    // even though the level it reads back by then is already LIT. Same one-shot latch/consumer
    // as the battery-wake path (power_idle_sleep_consume_wake_swallow), a second producer for
    // the no-excursion cable case: see power_idle_sleep.h.
    if (s_level == POWER_IDLE_DARK) { s_wake_swallow_pending = true; }
    s_ms_since_input = 0;
}

bool power_idle_sleep_consume_wake_swallow(void)
{
    if (!s_wake_swallow_pending) { return false; }
    s_wake_swallow_pending = false;
    return true;
}

void power_idle_sleep_notify_deep_wake(void)
{
    s_wake_swallow_pending = true;
    s_deep_wake_pending = true;
    s_deep_wake_log_delay_ms = 0;
}

power_idle_level_t power_idle_sleep_level(void) { return s_level; }

bool power_idle_sleep_on_cable(void) { return s_on_cable; }

int power_idle_sleep_mv(void) { return s_last_median_mv; }

void power_idle_sleep_cable_override(power_cable_override_t mode) { s_override = mode; }

// Both knob pins and the touch INT rest HIGH on their pull-ups (board_jc3636k518c.h), so every
// wake trigger here is level LOW — measured on the board, spec Open item 3.
static void arm_wake_sources(void)
{
    esp_sleep_enable_gpio_wakeup();
    gpio_wakeup_enable(BOARD_KNOB_A, GPIO_INTR_LOW_LEVEL);
    gpio_wakeup_enable(BOARD_KNOB_B, GPIO_INTR_LOW_LEVEL);
    gpio_wakeup_enable(BOARD_TOUCH_INT, GPIO_INTR_LOW_LEVEL);
}

static void disarm_wake_sources(void)
{
    gpio_wakeup_disable(BOARD_KNOB_A);
    gpio_wakeup_disable(BOARD_KNOB_B);
    gpio_wakeup_disable(BOARD_TOUCH_INT);
}

// Deep sleep has no gpio_wakeup_enable — EXT1 is the RTC-domain equivalent, same three pins,
// same ANY_LOW (all three rest high on their pull-ups, spec Open item 3). GPIO 7/8/9 are all
// RTC-capable on the S3 (SOC_RTCIO_PIN_COUNT 22 covers GPIO0-21, rtc_io_channel.h confirms 7/8/9
// each have a channel), so esp_sleep_enable_ext1_wakeup_io never fails here.
static void arm_deep_wake_sources(void)
{
    uint64_t mask = (1ULL << BOARD_KNOB_A) | (1ULL << BOARD_KNOB_B) | (1ULL << BOARD_TOUCH_INT);
    esp_sleep_enable_ext1_wakeup_io(mask, ESP_EXT1_WAKEUP_ANY_LOW);
}

static power_deep_wake_cause_t wake_cause(void)
{
    return esp_sleep_get_wakeup_cause() == ESP_SLEEP_WAKEUP_TIMER
        ? POWER_DEEP_WAKE_TIMER : POWER_DEEP_WAKE_GPIO;
}

// Blocks for the whole excursion. Called with the LVGL lock held (app_screen_on_tick runs as an
// lv_timer callback); releases it before esp_light_sleep_start() and reacquires it before
// returning, so nothing ever blocks while holding it (ui_lock/ui_unlock wrap a recursive mutex —
// see components/ui/ui.c — so an extra release/reacquire pair from inside the callback is sound).
//
// Loops internally: alongside the gpio wake sources, every light-sleep call also arms a timer
// for the remaining time to POWER_DEEP_SLEEP_AFTER_MS. A timer wake that has not yet reached the
// threshold is not a real wake — nothing in the UI stirs, the loop just re-arms and goes back to
// sleep with the accumulator (power_deep_decide) carried forward. A timer wake that reaches the
// threshold calls esp_deep_sleep_start() instead (never returns — the board reboots). Only a
// genuine gpio wake exits the loop and falls through to the ordinary wake-up bookkeeping below.
static uint32_t enter_dark_and_sleep(void)
{
    if (s_on_enter_dark) { s_on_enter_dark(); }   // README item 8's NVS compare, one more time

    backlight_set_percent(0);
    ui_suspend();
    ui_panel_sleep();
    knob_pause();

    int64_t before_us = esp_timer_get_time();
    ui_unlock();
    vTaskDelay(pdMS_TO_TICKS(LCD_SLPIN_SETTLE_MS));   // ST77916 SLPIN settle, legal to block here

    s_dark_ms = 0;   // fresh excursion chain — power_idle already just transitioned into DARK
    power_deep_wake_cause_t cause;
    for (;;) {
        uint32_t remaining_ms = s_dark_ms < POWER_DEEP_SLEEP_AFTER_MS
            ? POWER_DEEP_SLEEP_AFTER_MS - s_dark_ms : 0;
        arm_wake_sources();
        esp_sleep_enable_timer_wakeup((uint64_t)remaining_ms * 1000ULL);

        int64_t excursion_before_us = esp_timer_get_time();
        esp_err_t err = esp_light_sleep_start();
        uint32_t excursion_ms = (uint32_t)((esp_timer_get_time() - excursion_before_us) / 1000);
        if (err != ESP_OK) { ESP_LOGW(TAG, "esp_light_sleep_start: %s", esp_err_to_name(err)); }
        disarm_wake_sources();

        cause = wake_cause();
        power_deep_result_t deep = power_deep_decide(cause, s_dark_ms, excursion_ms);
        s_dark_ms = deep.dark_ms;
        if (deep.deep_sleep) {
            ESP_LOGI(TAG, "dark %u ms — deep sleep", (unsigned)s_dark_ms);
            arm_deep_wake_sources();
            esp_deep_sleep_start();   // never returns
        }
        if (cause == POWER_DEEP_WAKE_GPIO) { break; }
    }
    uint32_t slept_ms = (uint32_t)((esp_timer_get_time() - before_us) / 1000);

    if (!ui_lock(1000)) {
        ESP_LOGE(TAG, "no LVGL lock after wake — screen will not update");
    }
    knob_resume();
    knob_take_steps();   // discard whatever woke it — a detent mid-turn is lost, not replayed
    ui_resume();
    ui_panel_resume();   // ST77916 + LEDC lost their register state under the CPU power-down
    backlight_resume(BACKLIGHT_DEFAULT_PCT);

    ESP_LOGI(TAG, "woke after %u ms", (unsigned)slept_ms);
    return slept_ms;
}

power_idle_sleep_result_t power_idle_sleep_tick(uint32_t elapsed_ms)
{
    if (s_deep_wake_pending) {
        s_deep_wake_log_delay_ms += elapsed_ms;
        if (s_deep_wake_log_delay_ms >= DEEP_WAKE_LOG_DELAY_MS) {
            ESP_LOGI(TAG, "booted from deep sleep: EXT1 wake (knob or touch)");
            s_deep_wake_pending = false;
        }
    }

    s_ms_since_input += elapsed_ms;

    int mv;
    if (board_power_read_mv(&mv)) {
        s_last_mv = mv;
        s_mv_window[s_mv_window_next] = mv;
        s_mv_window_next = (s_mv_window_next + 1) % POWER_CABLE_MEDIAN_SAMPLES;
        if (s_mv_window_count < POWER_CABLE_MEDIAN_SAMPLES) { s_mv_window_count++; }
    }
    int median_mv = s_mv_window_count > 0
        ? power_cable_median_mv(s_mv_window, s_mv_window_count) : s_last_mv;
    s_last_median_mv = median_mv;
    bool on_cable = power_cable_on(median_mv, s_on_cable, s_override);
    if (on_cable != s_on_cable) {
        s_ms_since_input = 0;   // a change of power source counts as activity
    }
    s_on_cable = on_cable;
#ifdef CONFIG_KNOB_POWER_DRAIN_RIG
    power_drain_log_tick(median_mv, (uint32_t)(esp_timer_get_time() / 1000), s_on_cable,
                          elapsed_ms);
#endif

    power_idle_level_t next = power_idle_decide(s_ms_since_input, s_on_cable, s_level);

#ifdef CONFIG_KNOB_POWER_DRAIN_RIG
    // An armed discharge run on battery outranks every idle threshold: nobody is there to touch
    // the knob, and a dim or a sleep excursion would measure a different device than the one the
    // owner is deciding the design around. The rule itself is power_drain_inhibit_idle()'s,
    // host-tested; this is only where it is applied. On the cable, armed or not, idling stands.
    if (power_drain_inhibit_idle(power_drain_log_armed(), s_on_cable)) { next = POWER_IDLE_LIT; }
#endif

    power_idle_sleep_result_t result = {0};
    if (next == s_level) { return result; }

    if (next == POWER_IDLE_DARK && !s_on_cable) {
        result.slept_ms = enter_dark_and_sleep();
        result.just_woke = true;
        s_wake_swallow_pending = true;
        s_ms_since_input = 0;
        s_level = POWER_IDLE_LIT;   // "the panel comes back to full at the same time"
        return result;
    }

    if (next == POWER_IDLE_DARK) {
        // Cable: dark panel, MCU stays awake — no sleep excursion, nothing to swallow. "The
        // first detent sets the volume and lights the panel, exactly as it does from dim." Mains
        // power means no SLPIN settle to honour, so just stop the scan (ui_panel_off()), not the
        // full ui_panel_sleep().
        backlight_set_percent(0);
        ui_panel_off();
        s_level = next;
        return result;
    }

    if (s_level == POWER_IDLE_DARK) { ui_panel_resume(); }   // leaving cable-dark: undo ui_panel_off()
    backlight_set_percent(next == POWER_IDLE_DIM ? POWER_IDLE_DIM_PCT : BACKLIGHT_DEFAULT_PCT);
    s_level = next;
    return result;
}
