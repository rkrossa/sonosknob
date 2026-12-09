#pragma once
// backlight — LEDC PWM on BOARD_LCD_BL. The pin has a pull-down, so the panel is dark until
// backlight_init() runs; init it right after ui_init() or you will think the display is broken.
// Depends on: board, driver/ledc. Safe to call from any task.
#include <stdint.h>

// Never fully black: a readable floor, also useful as the idle-dim level.
#define BACKLIGHT_MIN_PCT 10u

// The level backlight_init() drives and power_idle_sleep.c restores on leaving DARK — the one
// place 100 % lives, so README item 5's LIT level never has to repeat the number.
#define BACKLIGHT_DEFAULT_PCT 100u

// Configure LEDC (20 kHz, 10-bit) and drive the default 100 %.
void backlight_init(void);

// Set brightness 0-100 %; clamped to BACKLIGHT_MIN_PCT..100.
void backlight_set_percent(uint8_t pct);

// Reconfigures LEDC (same as backlight_init()) before driving `pct` — power_idle_sleep.c's wake
// path, since light sleep resets the LEDC registers backlight_set_percent() alone cannot restore.
void backlight_resume(uint8_t pct);
