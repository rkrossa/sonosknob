#pragma once
// app_time_fmt — Now Playing's progress-bar labels, Sonos-style: minutes.seconds with a dot,
// not a colon, and the right-hand label counting down to zero with a leading minus. Pure: no
// ESP-IDF, no LVGL, no malloc — host-tested in test/host/test_app_time_fmt.c.
#include <stddef.h>
#include <stdint.h>

// "M.SS": elapsed time since the track started, e.g. 102 s -> "1.42".
void app_time_fmt_elapsed(uint32_t seconds, char *out, size_t cap);

// "-M.SS": time left in the track, e.g. elapsed=102, duration=247 -> "-2.25". Clamped at
// "-0.00" rather than going negative if elapsed overruns duration (a stale reading).
void app_time_fmt_remaining(uint32_t elapsed_sec, uint32_t duration_sec, char *out, size_t cap);
