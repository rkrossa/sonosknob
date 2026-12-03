// app_position.c — see app_position.h.
#include "app_position.h"
#include <string.h>

static uint32_t clamp_to_duration(uint32_t ms, uint32_t duration_ms) {
    if (duration_ms > 0 && ms > duration_ms) { return duration_ms; }
    return ms;
}

void app_position_init(app_position_t *p) {
    memset(p, 0, sizeof(*p));
}

void app_position_sync(app_position_t *p, const char *track_title, uint32_t elapsed_sec,
                        uint32_t duration_sec, bool playing) {
    uint32_t duration_ms = duration_sec * 1000u;
    uint32_t truth_ms = clamp_to_duration(elapsed_sec * 1000u, duration_ms);

    bool track_changed = !p->has_synced || duration_ms != p->duration_ms ||
                          0 != strncmp(track_title, p->track_title, SONOS_TRACK_TITLE_LEN);

    strncpy(p->track_title, track_title, SONOS_TRACK_TITLE_LEN - 1);
    p->track_title[SONOS_TRACK_TITLE_LEN - 1] = '\0';
    p->duration_ms = duration_ms;
    p->playing = playing;
    p->base_ms = truth_ms;
    p->since_sync_ms = 0;
    p->has_synced = true;

    if (track_changed) { p->displayed_ms = truth_ms; }  // nothing to ease from
}

void app_position_tick(app_position_t *p, uint32_t elapsed_ms) {
    if (p->playing) { p->since_sync_ms += elapsed_ms; }
    uint32_t truth_ms = clamp_to_duration(p->base_ms + p->since_sync_ms, p->duration_ms);

    uint32_t gap = truth_ms > p->displayed_ms ? truth_ms - p->displayed_ms
                                               : p->displayed_ms - truth_ms;
    if (gap > APP_POSITION_SNAP_MS) {
        p->displayed_ms = truth_ms;  // a seek: show it now, not over a few ticks
        return;
    }

    uint32_t max_step = elapsed_ms * APP_POSITION_EASE_RATE;
    if (truth_ms > p->displayed_ms) {
        uint32_t next = p->displayed_ms + max_step;
        p->displayed_ms = next > truth_ms ? truth_ms : next;
    } else if (truth_ms < p->displayed_ms) {
        uint32_t step = max_step > p->displayed_ms ? p->displayed_ms : max_step;
        uint32_t next = p->displayed_ms - step;
        p->displayed_ms = next < truth_ms ? truth_ms : next;
    }
}

uint32_t app_position_display_sec(const app_position_t *p) {
    return (p->displayed_ms + 500) / 1000;
}
