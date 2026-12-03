// sonos_room_persist.c — see sonos_room_persist.h. Pure: no ESP-IDF.
#define _POSIX_C_SOURCE 200809L  // strnlen
#include "sonos_room_persist.h"
#include "sonos_str.h"
#include <string.h>

static bool copy_uuid(char *dst, const char *src) {
    return sonos_copy_bounded(src, strnlen(src, SONOS_UUID_LEN), dst, SONOS_UUID_LEN);
}

void sonos_room_persist_init(sonos_room_persist_t *s, const char *stored_uuid) {
    memset(s, 0, sizeof(*s));
    if (stored_uuid && stored_uuid[0]) {
        s->has_stored = copy_uuid(s->stored_uuid, stored_uuid);
    }
    s->confirmed = !s->has_stored;
}

void sonos_room_persist_confirm(sonos_room_persist_t *s) {
    s->confirmed = true;
}

bool sonos_room_persist_tick(sonos_room_persist_t *s, const char *uuid, uint32_t now_ms,
                              char *out_uuid, size_t out_cap) {
    if (!uuid || !uuid[0]) { return false; }
    if (!s->confirmed) { return false; }  // self-picked fallback: "no answer yet", not a choice

    bool same_candidate = s->has_candidate && 0 == strcmp(s->candidate_uuid, uuid);
    if (!same_candidate) {
        if (!copy_uuid(s->candidate_uuid, uuid)) { return false; }  // corrupt uuid: refuse
        s->has_candidate = true;
        s->candidate_since_ms = now_ms;
    }

    if (s->has_stored && 0 == strcmp(s->stored_uuid, uuid)) { return false; }

    uint32_t held_ms = now_ms - s->candidate_since_ms;  // wraps the same way the clock does
    if (held_ms < SONOS_ROOM_PERSIST_DEBOUNCE_MS) { return false; }

    if (!copy_uuid(s->stored_uuid, uuid)) { return false; }
    s->has_stored = true;
    if (out_uuid && out_cap && !sonos_copy_bounded(uuid, strnlen(uuid, SONOS_UUID_LEN), out_uuid,
                                                    out_cap)) {
        return false;  // caller's buffer too small: refuse rather than hand back a truncation
    }
    return true;
}
