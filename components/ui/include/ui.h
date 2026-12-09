#pragma once
// ui — hardware bring-up for the round display: ST77916 over QSPI, CST816 touch on I2C0, LVGL via
// esp_lvgl_port (which owns the tick, the render task and the lock). Depends on: board (pins),
// esp_lcd, esp_lvgl_port. Everything that creates or touches an LVGL object from OUTSIDE the LVGL
// task (app code, timers you create elsewhere, network callbacks) must hold ui_lock() around it.
#include <stdbool.h>
#include <stdint.h>
#include "driver/i2c_master.h"

// Bring up panel, LVGL and touch. Call once from app_main before anything draws.
void ui_init(void);

// The I2C0 master bus the touch controller lives on. Other I2C peripherals on the same wires
// (the DRV2605L haptic driver) register against this handle. NULL before ui_init().
i2c_master_bus_handle_t ui_i2c_bus(void);

// Registers `cb` to fire once per touch press — the raw touch-indev reading going from released
// to pressed, independent of LVGL's object tree (so it fires even for a press that lands on
// nothing clickable, or on a clickable widget with no handler of its own — see
// touch_activity.h). Called from the LVGL task, lock already held, must not block: this is the
// device-level counterpart to knob_init's on_step, both feeding power_idle_sleep_notify_input()
// so any touch or detent counts as activity regardless of what the current screen does with it.
// Call once, after ui_init(). May be NULL (the default) to disable.
void ui_set_touch_activity_cb(void (*cb)(void));

// Take / release the LVGL lock. ui_lock returns false on timeout — then do NOT touch LVGL.
// LVGL event callbacks and lv_timer callbacks already run with the lock held: no lock there.
bool ui_lock(uint32_t timeout_ms);
void ui_unlock(void);

// Stop/restart LVGL's own tick timer and timer processing (esp_lvgl_port's 5 ms tick) — README
// item 5's light-sleep excursion: that tick is what caps esp_pm_configure's automatic light
// sleep at a few ms, which is why it is paused by hand instead. Call with the lock held.
void ui_suspend(void);
void ui_resume(void);

// README item 5's wake path: reruns the ST77916 reset/init/disp-on sequence and invalidates the
// whole screen, so a light-sleep wake restores the panel to what it showed before DARK instead
// of whatever the hardware came back up in. Call with the lock held, after ui_resume().
void ui_panel_resume(void);

// Turns the ST77916 scan off (esp_lcd_panel_disp_on_off false) and nothing else: no delay, safe
// to call under the LVGL lock. The cable-dark case — mains power, MCU stays awake — uses this
// alone: stopping the scan is the whole win, and there is no SLPIN settle to honour. ui_panel_sleep()
// below calls this too, so it is the one place the disp-off happens.
void ui_panel_off(void);

// ui_panel_off() plus the ST77916's own SLPIN (0x10). Still no delay and no lock juggling here —
// the caller (power_idle_sleep.c's enter_dark_and_sleep(), battery path only) does its settle
// delay after releasing the lock, right before esp_light_sleep_start(), where blocking is already
// legal. ui_panel_resume() undoes both ui_panel_off() and this: its reset/init/disp-on sequence is
// a superset of exiting SLPIN, so there is no separate wake path to write.
void ui_panel_sleep(void);
