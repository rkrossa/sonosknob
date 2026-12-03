#pragma once
// knob — rotary knob driver. The knob is NOT a quadrature encoder: two detector switches to GND,
// one LOW pulse on exactly one channel per detent, and WHICH channel encodes direction. A 3 ms
// esp_timer poll feeds the pure knob_decode.c state machine; steps are delivered to your callback
// from the LVGL task (lock already held, so you may touch LVGL objects directly inside it).
// Depends on: board (BOARD_KNOB_A/B, BOARD_KNOB_DIRECTION), esp_timer, driver/gpio, lvgl.

// Start polling. `on_step` is called once per detent with dir = +1 (clockwise) or -1, on the LVGL
// task. Call after ui_init(). Pass NULL to just count (see knob_take_steps).
void knob_init(void (*on_step)(int dir));

// Atomically read-and-clear the detents accumulated since the last call (positive = CW).
// Only needed when no callback was given.
int knob_take_steps(void);

// Stop/restart the 3 ms poll timer — README item 5's light-sleep excursion: GPIO wake takes
// over detecting a turn while the CPU is asleep, so the polling FSM must not also be running.
// knob_resume() starts from a clean decoder state and an empty accumulator, so a detent mid-
// turn when sleep began is lost, not replayed as a stale step on the next poll.
void knob_pause(void);
void knob_resume(void);
