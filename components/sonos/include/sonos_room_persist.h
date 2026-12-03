#pragma once
// sonos_room_persist — the flash-wear budget behind "remember the room across a repower"
// (README item 8). The selection lives in RAM and changes freely while the knob turns; a write
// is due only once the current uuid has held steady for SONOS_ROOM_PERSIST_DEBOUNCE_MS AND
// differs from what is already stored. One compare decides both — item 5's sleep path will
// call sonos_room_persist_tick the same way, so a selection can never be written twice. No
// ESP-IDF — host-testable in isolation (test/host/test_sonos_room_persist.c). The ESP-IDF side
// (components/sonos/sonos_ctl_task.c or app_screen.c) owns the actual NVS read/write and the
// post-discovery re-select; this module only decides when and what to write.

#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>
#include "sonos_types.h"

#define SONOS_ROOM_PERSIST_DEBOUNCE_MS 30000u

typedef struct {
    char stored_uuid[SONOS_UUID_LEN];     // mirrors what the caller has last written to NVS
    bool has_stored;
    char candidate_uuid[SONOS_UUID_LEN];  // uuid seen since candidate_since_ms
    bool has_candidate;
    uint32_t candidate_since_ms;
    // False only while something is stored and nothing has yet proven the current selection is
    // a real choice rather than a value the firmware picked for lack of anything better (the
    // fallback-to-index-0 a post-discovery reselect lands on when the stored uuid hasn't
    // appeared in the roster yet) — see sonos_room_persist_confirm().
    bool confirmed;
} sonos_room_persist_t;

// `stored_uuid` is whatever the caller read from NVS at boot (NULL/empty when there was none).
// Nothing stored means nothing to protect, so the selection starts out confirmed; something
// stored means it starts out unconfirmed until sonos_room_persist_confirm() says otherwise.
void sonos_room_persist_init(sonos_room_persist_t *s, const char *stored_uuid);

// Marks the selection a real choice: call once the post-discovery reselect matches the stored
// uuid against the roster, or the user picks a room explicitly (app_nav_room_select). Idempotent
// and latches forever — a later empty or unmatched roster must never un-confirm a choice already
// earned. Until this is called (when something was stored at init), sonos_room_persist_tick()
// never writes, no matter how long the uuid holds steady: a selection the firmware picked for
// itself for lack of anything better is "no answer yet", not a choice.
void sonos_room_persist_confirm(sonos_room_persist_t *s);

// One tick: `uuid` is the currently-selected room (NULL/empty when nothing is selected — a
// no-op), `now_ms` a monotonic clock reading (e.g. esp_timer_get_time() / 1000). Returns true
// and copies `uuid` into out_uuid[out_cap] when a write is due now; the caller must then persist
// it (this call already updates the internal "stored" mirror to match, so it never asks for the
// same write twice). Returns false — no write — when `uuid` already matches what is stored, or
// when it does but has not yet held for SONOS_ROOM_PERSIST_DEBOUNCE_MS; a uuid that changes
// restarts that wait from `now_ms`.
bool sonos_room_persist_tick(sonos_room_persist_t *s, const char *uuid, uint32_t now_ms,
                              char *out_uuid, size_t out_cap);
