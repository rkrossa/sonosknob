#pragma once
// What the posting side of the worker queue is allowed to put in it. Pure: no ESP-IDF, no
// FreeRTOS — the rules live here and are host-tested (test/host/test_sonos_ctl_pending.c),
// while sonos_ctl_upnp.c and sonos_ctl_task.c only hold the lock and call the queue.
//
// Two rules:
//  1. Coalescing. A command that is idempotent per room (SET_VOLUME, REFRESH_PLAYER) needs at
//     most one entry in the queue per uuid: the worker reads the current value at dispatch, so
//     a second entry would do what the first already does. The pending set below is that
//     bookkeeping, one copy shared by both kinds.
//  2. Admission. Housekeeping (discover/refresh/browse) is posted on a timer and the user's own
//     commands are not; when the queue is nearly full, housekeeping stands aside so a turn or a
//     tap still fits.

#include <stdbool.h>
#include <stdint.h>
#include "sonos_ctl_priv.h"
#include "sonos_types.h"

// One slot per room: the latest value asked for, and whether a command carrying it is already
// in the worker's queue.
typedef struct {
    char uuid[SONOS_UUID_LEN];
    uint8_t value;
    bool queued;
} sonos_pending_slot_t;

typedef struct {
    sonos_pending_slot_t slots[SONOS_MAX_PLAYERS];
    size_t count;
} sonos_pending_t;

// Records `value` as what `uuid` now wants. True when the caller must post a command, false
// when one is already queued for `uuid` and will read this value at dispatch.
// Fails open: with no slot left (more uuids than SONOS_MAX_PLAYERS) it returns true, so a
// command is posted rather than silently swallowed.
bool sonos_pending_mark(sonos_pending_t *set, const char *uuid, uint8_t value);

// Dispatch side: the latest value recorded for `uuid`, with its slot cleared so the next mark
// posts again. 0 when nothing is pending for `uuid`.
uint8_t sonos_pending_take(sonos_pending_t *set, const char *uuid);

// Undoes a mark whose command was never posted (the queue refused it). Without this the room
// stays marked with nothing queued to clear it, and every later command for that room is
// coalesced into a command that does not exist.
void sonos_pending_unmark(sonos_pending_t *set, const char *uuid);

// True for the kinds that carry a person's instruction, false for the ones a timer posts.
bool sonos_cmd_is_user_intent(ctl_cmd_kind_t kind);

// Free slots kept for user intent. Housekeeping is refused while the queue is down to this
// many, so a backlog of timer work can never be the reason a turn or a tap is dropped.
#define SONOS_CMD_QUEUE_RESERVE 4

// Whether `kind` may be posted with `spaces_available` free slots in the worker queue.
bool sonos_cmd_admit(ctl_cmd_kind_t kind, size_t spaces_available);
