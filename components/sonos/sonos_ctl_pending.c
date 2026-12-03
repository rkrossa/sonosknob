// See sonos_ctl_pending.h.
#include <stdio.h>
#include <string.h>
#include "sonos_ctl_pending.h"

// Household-sized linear scan (<= SONOS_MAX_PLAYERS), never hot. NULL once every slot is taken.
static sonos_pending_slot_t *find_or_add(sonos_pending_t *set, const char *uuid) {
    for (size_t i = 0; i < set->count; i++) {
        if (0 == strcmp(set->slots[i].uuid, uuid)) { return &set->slots[i]; }
    }
    if (set->count >= SONOS_MAX_PLAYERS) { return NULL; }
    sonos_pending_slot_t *slot = &set->slots[set->count++];
    snprintf(slot->uuid, sizeof(slot->uuid), "%s", uuid);
    slot->value = 0;
    slot->queued = false;
    return slot;
}

bool sonos_pending_mark(sonos_pending_t *set, const char *uuid, uint8_t value) {
    sonos_pending_slot_t *slot = find_or_add(set, uuid);
    if (!slot) { return true; }  // nowhere to record it: post rather than swallow
    bool was_queued = slot->queued;
    slot->value = value;
    slot->queued = true;
    return !was_queued;
}

uint8_t sonos_pending_take(sonos_pending_t *set, const char *uuid) {
    for (size_t i = 0; i < set->count; i++) {
        if (0 == strcmp(set->slots[i].uuid, uuid)) {
            set->slots[i].queued = false;
            return set->slots[i].value;
        }
    }
    return 0;
}

void sonos_pending_unmark(sonos_pending_t *set, const char *uuid) {
    (void)sonos_pending_take(set, uuid);  // same clear; the value is of no interest here
}

bool sonos_cmd_is_user_intent(ctl_cmd_kind_t kind) {
    switch (kind) {
        // Posted by a timer or by a surface becoming current, never by a turn or a tap. The
        // dumps are testctl's, which is not the owner standing at the knob either.
        case CTL_CMD_DISCOVER:
        case CTL_CMD_REFRESH_PLAYER:
        case CTL_CMD_BROWSE:
        case CTL_CMD_DUMP_POSITION:
        case CTL_CMD_DUMP_TOPOLOGY:
            return false;
        default:
            return true;
    }
}

bool sonos_cmd_admit(ctl_cmd_kind_t kind, size_t spaces_available) {
    if (0 == spaces_available) { return false; }
    if (sonos_cmd_is_user_intent(kind)) { return true; }
    return spaces_available > SONOS_CMD_QUEUE_RESERVE;
}
