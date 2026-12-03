#pragma once
// app_position — Now Playing's progress bar, run locally between refreshes instead of
// jumping on every poll. Pure: no ESP-IDF, no LVGL, no malloc — host-tested in
// test/host/test_app_position.c.
//
// app_position_sync() feeds in what a refresh just read (the speaker's own elapsed/duration,
// whether it is playing, and the track identity); app_position_tick() advances the displayed
// value every UI tick. Between syncs, a PLAYING track's displayed position keeps moving on the
// device's own clock; a paused/stopped one holds still. A sync that disagrees with what is
// currently displayed by a little (normal drift) is absorbed smoothly over the next few ticks;
// a disagreement past APP_POSITION_SNAP_MS is a seek, not drift, and is shown immediately.
#include <stdbool.h>
#include <stdint.h>
#include "sonos_types.h"  // SONOS_TRACK_TITLE_LEN

// A gap this big between the displayed position and a fresh truth is a seek: snap rather than
// ease across it (easing a 90 s jump would read as the track crawling backwards or forwards).
#define APP_POSITION_SNAP_MS 5000

// How fast the displayed position is allowed to catch up to the truth while converging: 3x
// wall-clock speed, so a lagging display gains 2x real time net and closes a (sub-snap-
// threshold) gap within a couple of seconds rather than visibly jumping.
#define APP_POSITION_EASE_RATE 3

typedef struct {
    uint32_t displayed_ms;   // what app_position_display_sec() currently reports
    uint32_t base_ms;        // truth as of the last sync
    uint32_t since_sync_ms;  // wall time accumulated since that sync, only while playing
    uint32_t duration_ms;    // 0 == unknown/nothing loaded
    char track_title[SONOS_TRACK_TITLE_LEN];
    bool playing;
    bool has_synced;  // false until the first sync; see app_position_sync()
} app_position_t;

// Zeroed/stopped, nothing displayed yet.
void app_position_init(app_position_t *p);

// Feed in a refresh's reading. A track change (title or duration differs from what's tracked)
// resets the display to the new truth outright — there is no "old track's position" to ease
// from. Otherwise this only re-syncs the base/clock; app_position_tick() still owns the
// convergence toward it, which may take a few more ticks.
void app_position_sync(app_position_t *p, const char *track_title, uint32_t elapsed_sec,
                        uint32_t duration_sec, bool playing);

// Call once per UI tick with the elapsed real time (ms) since the last call. Advances the
// truth while playing (never past duration_ms), then moves the displayed value toward it —
// snapping on a seek-sized gap, easing otherwise.
void app_position_tick(app_position_t *p, uint32_t elapsed_ms);

// What to show right now, in whole seconds, rounded to the nearest.
uint32_t app_position_display_sec(const app_position_t *p);
