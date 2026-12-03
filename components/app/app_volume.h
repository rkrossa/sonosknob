#pragma once
// app_volume — Now Playing's volume ring/number, kept stable across a knob turn instead of
// flickering or jumping backwards when a poll started before the turn lands mid-turn. Pure:
// no ESP-IDF, no LVGL, no malloc — host-tested in test/host/test_app_volume.c.
//
// Call app_volume_knob() for each detent and app_volume_poll() for each fresh reading from the
// selected room; app_volume_display() is what to render. app_volume_reset() is the room-switch/
// first-reading case: adopt whatever that room's own volume currently is, no turn in progress.
#include <stdbool.h>
#include <stdint.h>

// How long after the last detent local input still owns the display: covers one SetVolume's
// round trip plus a poll already in flight when the turn began, so neither can land as a
// visible flicker or a backwards jump (see app_volume_poll()).
#define APP_VOLUME_GRACE_MS 600

typedef struct {
    uint8_t volume;           // what app_volume_display() reports
    uint8_t last_sent;        // the value of the most recent SetVolume this module issued, or
                               // adopted from a genuine phone change (app_volume_poll())
    bool turned;               // a detent has landed since the last app_volume_reset()
    uint32_t since_detent_ms;  // elapsed since that detent; see APP_VOLUME_GRACE_MS
} app_volume_t;

// Adopt `volume` outright with no turn in progress — the room-switch/first-reading case.
void app_volume_reset(app_volume_t *v, uint8_t volume);

// One knob detent: `new_volume` is the already-clamped value sonos_knob_volume() just
// computed. Marks the turn and restarts the grace clock.
void app_volume_knob(app_volume_t *v, uint8_t new_volume);

// Advance the grace clock. Call once per UI tick.
void app_volume_tick(app_volume_t *v, uint32_t elapsed_ms);

// A fresh reading for the selected room (e.g. from the next refresh). While a turn is within
// APP_VOLUME_GRACE_MS, every reading predates or echoes it and is discarded outright — local
// input owns the display, never eased toward. Afterwards: a reading equal to `last_sent` is
// the knob's own echo and is dropped; one that differs is the owner's phone, adopted
// immediately, and the dial continues from it (last_sent tracks the adoption too).
void app_volume_poll(app_volume_t *v, uint8_t polled_volume);

// What to show right now.
uint8_t app_volume_display(const app_volume_t *v);
