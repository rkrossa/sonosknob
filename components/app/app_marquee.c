// app_marquee.c — see app_marquee.h. Pure: no ESP-IDF, no LVGL.
#include "app_marquee.h"

void app_marquee_init(app_marquee_t *m) {
    m->resting = false;
    m->phase_ms = 0;
}

// ms a full pass over `travel` px takes at APP_MARQUEE_SPEED_PX_PER_S.
static uint32_t pass_duration_ms(int32_t travel) {
    return (uint32_t)((int64_t)travel * 1000 / APP_MARQUEE_SPEED_PX_PER_S);
}

app_marquee_draw_t app_marquee_tick(app_marquee_t *m, int32_t text_w, int32_t box_w,
                                     uint32_t elapsed_ms, bool awake) {
    if (text_w <= box_w) {
        // Fits: left alone entirely, and ready to start a fresh lap from the beginning the
        // moment it later doesn't (a longer track title, say) rather than resuming mid-lap.
        app_marquee_init(m);
        return (app_marquee_draw_t){.mode = APP_MARQUEE_REST, .offset_x = 0, .fits = true};
    }

    if (awake) { m->phase_ms += elapsed_ms; }

    // One lap covers the whole round trip: left until the text clears the box entirely, then
    // back in from the right until it rests. total_span is that lap's length — text_w of exit
    // plus box_w of re-entry.
    int32_t total_span = text_w + box_w;
    uint32_t duration = pass_duration_ms(total_span);
    while (!m->resting && m->phase_ms > duration) {
        m->resting = true;
        m->phase_ms -= duration;
    }
    while (m->resting && m->phase_ms >= APP_MARQUEE_REST_MS) {
        m->resting = false;
        m->phase_ms -= APP_MARQUEE_REST_MS;
    }

    if (m->resting) {
        return (app_marquee_draw_t){.mode = APP_MARQUEE_REST, .offset_x = 0, .fits = false};
    }

    // e is how far into the lap we are. Exit (e <= text_w): the full string, offset counting
    // down from 0 to -text_w. Re-entry (e > text_w): the shortened, dotted form — the same one
    // REST shows — offset counting down from box_w to 0. The handover between the two, at
    // e == text_w, moves offset_x from -text_w to +box_w: a huge jump in the raw number, but
    // those two values are the same point mod total_span (they differ by exactly total_span)
    // and the text is offscreen on both sides of it — so nothing actually jumps, and it is
    // also the only moment the content may swap without it being seen. See
    // test_offset_never_jumps_more_than_one_ticks_travel_across_the_wrap and
    // test_handover_switches_content_while_box_is_empty.
    int32_t e = (int32_t)((int64_t)m->phase_ms * APP_MARQUEE_SPEED_PX_PER_S / 1000);
    if (e > total_span) { e = total_span; }
    if (e <= text_w) {
        return (app_marquee_draw_t){.mode = APP_MARQUEE_SCROLL_FULL, .offset_x = -e, .fits = false};
    }
    return (app_marquee_draw_t){
        .mode = APP_MARQUEE_SCROLL_SHORT, .offset_x = total_span - e, .fits = false};
}
