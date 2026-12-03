// app_room_overlay_text.c — see app_room_overlay_text.h.
#include "app_room_overlay_text.h"
#include "app_room_icon.h"
#include <stdio.h>

void app_room_overlay_line2(const sonos_player_t *p, char *out, size_t cap) {
    const char *kind = app_room_icon_for(p) == APP_ROOM_ICON_PAIR ? "Stereo pair" : "Speaker";
    if (!p->transport_known) {
        snprintf(out, cap, "%s", kind);
        return;
    }
    snprintf(out, cap, "%s · %s", kind, p->playing ? "Playing" : "Idle");
}

uint32_t app_room_overlay_seconds_left(uint32_t elapsed_ms, uint32_t timeout_ms) {
    uint32_t remaining_ms = timeout_ms > elapsed_ms ? timeout_ms - elapsed_ms : 0;
    uint32_t seconds = (remaining_ms + 999) / 1000;
    return seconds > 0 ? seconds : 1;
}

void app_room_overlay_dismiss_text(uint32_t seconds, char *out, size_t cap) {
    snprintf(out, cap, "No selection? Now playing in %us", (unsigned)seconds);
}

void app_room_overlay_dwell_text(const char *room_name, uint32_t commit_ms, char *out,
                                  size_t cap) {
    uint32_t seconds = (commit_ms + 999) / 1000;
    // snprintf truncates at `cap` and always null-terminates, so an abnormally long room name
    // (up to SONOS_NAME_LEN - 1) just cuts the C string short here; the label itself also
    // sets LV_LABEL_LONG_DOT (app_room_overlay.c), so the glass shows "…", never a clipped
    // half-glyph or a wrap onto a second line.
    snprintf(out, cap, "Pause %us to select %s", (unsigned)seconds, room_name);
}

uint32_t app_room_overlay_dwell_pct(uint32_t elapsed_ms, uint32_t commit_ms) {
    if (commit_ms == 0) { return 0; }
    if (elapsed_ms >= commit_ms) { return 100; }
    return (elapsed_ms * 100) / commit_ms;
}
