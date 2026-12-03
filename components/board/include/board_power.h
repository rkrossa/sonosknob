#pragma once
// System-rail sense on BOARD_BAT_ADC (board_jc3636k518c.h: "5V" / 2, not the cell). Measurement
// only — nothing here decides "USB" vs "battery"; the threshold is unknown and is what this
// exists to find. Owns the ADC unit/channel/calibration for that one pin.
#include <stdbool.h>
#include <stdint.h>
#include <stddef.h>
#include "sdkconfig.h"   // CONFIG_KNOB_POWER_DRAIN_RIG below — explicit, not relied on transitively

// Set up the ADC oneshot unit + channel for BOARD_BAT_ADC. Call once before board_power_read_mv().
bool board_power_init(void);

// One averaged reading (8 samples) in millivolts at the pin. False if the read failed.
bool board_power_read_mv(int *out_mv);

// Ring buffer of board_power_read_mv() samples, kept in RAM so the battery rail can be read back
// after the USB cable — which is what a live reading needs, and exactly what disappears while
// unplugged — goes back in. See docs/superpowers/specs/2026-11-19-idle-dim-sleep-design.md, Open
// item 1. Part of the measurement rig (CONFIG_KNOB_POWER_DRAIN_RIG, README item 11): not built
// into a shipped image.
#ifdef CONFIG_KNOB_POWER_DRAIN_RIG
#define BOARD_POWER_LOG_CAPACITY   300     // samples kept
#define BOARD_POWER_LOG_PERIOD_MS  30000   // 300 * 30 s = 2.5 hours of history

typedef struct {
    uint32_t uptime_ms;
    int mv;
} board_power_log_entry_t;

// Starts the periodic sampler (esp_timer). Call once, after board_power_init() succeeds.
void board_power_log_start(void);

// Copies the ring buffer out in chronological order (oldest first) into out[0..cap). Returns the
// number of entries copied — fewer than BOARD_POWER_LOG_CAPACITY until the buffer has filled once.
size_t board_power_log_dump(board_power_log_entry_t *out, size_t cap);
#endif
