// Real sonos_ctl.h backend: every public entry point here only builds a
// command and posts it to the worker task's queue (sonos_ctl_task.c), or
// reads the published snapshot below. See sonos_ctl.h for the threading
// contract this file exists to satisfy, and sonos_ctl_priv.h for the pieces
// it is built from.
//
// Defines sonos_upnp_* (sonos_ctl_backend.h), one of the two backends sonos_ctl_mux.c forwards
// to at runtime — never called directly outside components/sonos.
#include <stdio.h>
#include <string.h>
#include <stdint.h>
#include "sonos_ctl.h"
#include "sonos_ctl_backend.h"
#include "sonos_ctl_pending.h"
#include "sonos_ctl_priv.h"
#include "sonos_ctl_pure.h"
#include "esp_attr.h"
#include "esp_log.h"
#include "freertos/FreeRTOS.h"
#include "freertos/semphr.h"

static const char *TAG = "sonos_ctl_upnp";

// Published snapshot: written only by the worker task (ctl_state_publish_*),
// read only by poll_*/the ip lookups. The mutex is held only across the
// memcpy on each side, never across I/O — the worker never blocks on it.
EXT_RAM_BSS_ATTR static sonos_player_t s_players[SONOS_MAX_PLAYERS];
static size_t s_player_count;
static bool s_players_pending;

EXT_RAM_BSS_ATTR static sonos_item_t s_items[SONOS_MAX_ITEMS];  // 25 KB: PSRAM, not .bss
static size_t s_item_count;
static sonos_list_t s_list_kind;
static bool s_list_pending;
static uint32_t s_list_start_index;
static uint32_t s_list_total_matches;
static uint32_t s_list_update_id;

static SemaphoreHandle_t s_lock;

// CTL_CMD_DUMP_POSITION's published result — see sonos_upnp_dump_position()/poll_dump_position().
EXT_RAM_BSS_ATTR static char s_dump_buf[CTL_DUMP_CAP];
static size_t s_dump_len;
static bool s_dump_ok;
static bool s_dump_pending;

// CTL_CMD_DUMP_TOPOLOGY's published result — independent slot from s_dump_buf above, see
// sonos_upnp_dump_topology()/poll_dump_topology().
EXT_RAM_BSS_ATTR static char s_topo_buf[CTL_DUMP_TOPO_CAP];
static size_t s_topo_len;
static bool s_topo_ok;
static bool s_topo_pending;

// uuid passed to the most recent sonos_upnp_refresh_player() call — see sonos_upnp_peek_selected().
// Guarded by s_lock like everything else published to the UI.
static char s_last_refresh_uuid[SONOS_UUID_LEN];

// At most one queue entry per room for each of the two idempotent kinds — one rule
// (sonos_ctl_pending.h), two sets, no second copy of the bookkeeping:
//  - SET_VOLUME: a fast knob turn would otherwise post one command per detent, and every
//    entry but the last carries a value nobody ever sees.
//  - REFRESH_PLAYER: app_screen posts one per second while HOME is up; when a refresh's SOAP
//    round trips take longer than a second, the unqueued version gained an entry per second
//    until the queue was full and the owner's own commands were the ones being dropped.
// Both are read fresh at dispatch (ctl_state_take_volume / ctl_state_clear_refresh), so a
// coalesced command does everything the entries it replaced would have done.
static sonos_pending_t s_pending_volume;
static sonos_pending_t s_pending_refresh;

// Both marks are made under s_lock and both undos take it the same way; one helper so the
// lock discipline is written once.
static void unmark(sonos_pending_t *set, const char *uuid) {
    xSemaphoreTake(s_lock, portMAX_DELAY);
    sonos_pending_unmark(set, uuid);
    xSemaphoreGive(s_lock);
}

void sonos_upnp_init(void) {
    if (s_lock) { return; }  // idempotent per sonos_ctl.h
    s_lock = xSemaphoreCreateMutex();
    if (!ctl_scratch_init()) {
        // Loud and inert rather than a worker task dereferencing NULL buffers:
        // every later call becomes a no-op and poll_* stays safe.
        ESP_LOGE(TAG, "scratch buffers unavailable — PSRAM exhausted; Sonos control disabled");
        return;
    }
    ctl_task_start();
}

void sonos_upnp_discover(void) {
    ctl_cmd_t cmd = { .kind = CTL_CMD_DISCOVER };
    ctl_task_post(&cmd);
}

void sonos_upnp_refresh_player(const char *uuid) {
    bool post;
    xSemaphoreTake(s_lock, portMAX_DELAY);
    snprintf(s_last_refresh_uuid, sizeof(s_last_refresh_uuid), "%s", uuid);
    post = sonos_pending_mark(&s_pending_refresh, uuid, 0);  // a refresh carries no value
    xSemaphoreGive(s_lock);
    // A refresh for this room is already queued and will read the room's live state when it
    // runs: a second one would do exactly what it does. See sonos_ctl_pending.h.
    if (!post) { return; }

    ctl_cmd_t cmd = { .kind = CTL_CMD_REFRESH_PLAYER };
    snprintf(cmd.uuid, sizeof(cmd.uuid), "%s", uuid);
    // A refused post leaves nothing in the queue to clear the mark, so clear it here or this
    // room is never refreshed again (sonos_ctl_pending.h's unmark note).
    if (!ctl_task_post(&cmd)) { unmark(&s_pending_refresh, uuid); }
}

bool sonos_upnp_poll_players(sonos_player_t *players, size_t cap, size_t *count) {
    bool fired = false;
    xSemaphoreTake(s_lock, portMAX_DELAY);
    if (s_players_pending) {
        size_t n = s_player_count < cap ? s_player_count : cap;
        memcpy(players, s_players, n * sizeof(sonos_player_t));
        *count = n;
        s_players_pending = false;
        fired = true;
    }
    xSemaphoreGive(s_lock);
    return fired;
}

bool sonos_upnp_peek_selected(sonos_player_t *out) {
    bool found = false;
    xSemaphoreTake(s_lock, portMAX_DELAY);
    if (s_last_refresh_uuid[0]) {
        for (size_t i = 0; i < s_player_count; i++) {
            if (0 == strcmp(s_players[i].uuid, s_last_refresh_uuid)) {
                *out = s_players[i];
                found = true;
                break;
            }
        }
    }
    xSemaphoreGive(s_lock);
    return found;
}

void sonos_upnp_dump_position(const char *uuid) {
    ctl_cmd_t cmd = { .kind = CTL_CMD_DUMP_POSITION };
    snprintf(cmd.uuid, sizeof(cmd.uuid), "%s", uuid);
    ctl_task_post(&cmd);
}

bool sonos_upnp_poll_dump_position(char *out, size_t cap, size_t *len, bool *ok) {
    bool fired = false;
    xSemaphoreTake(s_lock, portMAX_DELAY);
    if (s_dump_pending) {
        size_t n = s_dump_len < cap ? s_dump_len : (cap ? cap - 1 : 0);
        if (cap) { memcpy(out, s_dump_buf, n); out[n] = '\0'; }
        *len = n;
        *ok = s_dump_ok;
        s_dump_pending = false;
        fired = true;
    }
    xSemaphoreGive(s_lock);
    return fired;
}

void sonos_upnp_dump_topology(void) {
    ctl_cmd_t cmd = { .kind = CTL_CMD_DUMP_TOPOLOGY };
    ctl_task_post(&cmd);
}

bool sonos_upnp_poll_dump_topology(char *out, size_t cap, size_t *len, bool *ok) {
    bool fired = false;
    xSemaphoreTake(s_lock, portMAX_DELAY);
    if (s_topo_pending) {
        size_t n = s_topo_len < cap ? s_topo_len : (cap ? cap - 1 : 0);
        if (cap) { memcpy(out, s_topo_buf, n); out[n] = '\0'; }
        *len = n;
        *ok = s_topo_ok;
        s_topo_pending = false;
        fired = true;
    }
    xSemaphoreGive(s_lock);
    return fired;
}

void sonos_upnp_browse(sonos_list_t kind, const char *uuid) {
    sonos_upnp_browse_window(kind, uuid, 0);
}

void sonos_upnp_browse_window(sonos_list_t kind, const char *uuid, uint32_t start_index) {
    ctl_cmd_t cmd = { .kind = CTL_CMD_BROWSE, .list_kind = kind, .start_index = start_index };
    if (uuid) { snprintf(cmd.uuid, sizeof(cmd.uuid), "%s", uuid); }
    ctl_task_post(&cmd);
}

bool sonos_upnp_poll_list(sonos_item_t *items, size_t cap, size_t *count, sonos_list_t *kind) {
    uint32_t start_index, total_matches, update_id;
    return sonos_upnp_poll_list_window(items, cap, count, kind, &start_index, &total_matches,
                                        &update_id);
}

bool sonos_upnp_poll_list_window(sonos_item_t *items, size_t cap, size_t *count,
                                 sonos_list_t *kind, uint32_t *start_index,
                                 uint32_t *total_matches, uint32_t *update_id) {
    bool fired = false;
    xSemaphoreTake(s_lock, portMAX_DELAY);
    if (s_list_pending) {
        size_t n = s_item_count < cap ? s_item_count : cap;
        memcpy(items, s_items, n * sizeof(sonos_item_t));
        *count = n;
        *kind = s_list_kind;
        *start_index = s_list_start_index;
        *total_matches = s_list_total_matches;
        *update_id = s_list_update_id;
        s_list_pending = false;
        fired = true;
    }
    xSemaphoreGive(s_lock);
    return fired;
}

void sonos_upnp_set_volume(const char *uuid, uint8_t volume) {
    bool post;
    xSemaphoreTake(s_lock, portMAX_DELAY);
    post = sonos_pending_mark(&s_pending_volume, uuid, volume);
    xSemaphoreGive(s_lock);
    // A command for this room is already in the worker's queue: it will pick up the value
    // just stored above when it runs, so posting a second one would only flood the queue
    // for no gain (see ctl_state_take_volume()).
    if (!post) { return; }

    ctl_cmd_t cmd = { .kind = CTL_CMD_SET_VOLUME };
    snprintf(cmd.uuid, sizeof(cmd.uuid), "%s", uuid);
    // Same as the refresh path: a refused post must not leave this room marked, or every later
    // detent coalesces into a command that was never queued and the dial goes dead.
    if (!ctl_task_post(&cmd)) { unmark(&s_pending_volume, uuid); }
}

void sonos_upnp_play_item(const char *uuid, const sonos_item_t *item) {
    // Single pending slot: see sonos_ctl_priv.h's note on ctl_cmd_t. Written
    // before the post so the worker never sees a half-written item.
    if (!g_ctl_item_buf) { return; }
    xSemaphoreTake(s_lock, portMAX_DELAY);
    memcpy(g_ctl_item_buf, item, sizeof(*item));
    xSemaphoreGive(s_lock);

    ctl_cmd_t cmd = { .kind = CTL_CMD_PLAY_ITEM };
    snprintf(cmd.uuid, sizeof(cmd.uuid), "%s", uuid);
    ctl_task_post(&cmd);
}

void sonos_upnp_add_to_queue(const char *uuid, const sonos_item_t *item) {
    // Same single-slot hand-off as sonos_upnp_play_item above: written before the post so the
    // worker never sees a half-written item.
    if (!g_ctl_item_buf) { return; }
    xSemaphoreTake(s_lock, portMAX_DELAY);
    memcpy(g_ctl_item_buf, item, sizeof(*item));
    xSemaphoreGive(s_lock);

    ctl_cmd_t cmd = { .kind = CTL_CMD_ADD_TO_QUEUE };
    snprintf(cmd.uuid, sizeof(cmd.uuid), "%s", uuid);
    ctl_task_post(&cmd);
}

void sonos_upnp_play_queue_item(const char *uuid, uint32_t track_nr) {
    ctl_cmd_t cmd = { .kind = CTL_CMD_PLAY_QUEUE_ITEM, .track_nr = track_nr };
    snprintf(cmd.uuid, sizeof(cmd.uuid), "%s", uuid);
    ctl_task_post(&cmd);
}

void sonos_upnp_reorder_queue_item(const char *uuid, uint32_t starting_index,
                                    uint32_t insert_before, uint32_t update_id) {
    ctl_cmd_t cmd = {
        .kind = CTL_CMD_REORDER_QUEUE_ITEM,
        .reorder_starting_index = starting_index,
        .reorder_insert_before = insert_before,
        .reorder_update_id = update_id,
    };
    snprintf(cmd.uuid, sizeof(cmd.uuid), "%s", uuid);
    ctl_task_post(&cmd);
}

void sonos_upnp_pause(const char *uuid) {
    ctl_cmd_t cmd = { .kind = CTL_CMD_PAUSE };
    snprintf(cmd.uuid, sizeof(cmd.uuid), "%s", uuid);
    ctl_task_post(&cmd);
}

void sonos_upnp_resume(const char *uuid) {
    ctl_cmd_t cmd = { .kind = CTL_CMD_RESUME };
    snprintf(cmd.uuid, sizeof(cmd.uuid), "%s", uuid);
    ctl_task_post(&cmd);
}

void sonos_upnp_next(const char *uuid) {
    ctl_cmd_t cmd = { .kind = CTL_CMD_NEXT };
    snprintf(cmd.uuid, sizeof(cmd.uuid), "%s", uuid);
    ctl_task_post(&cmd);
}

void sonos_upnp_prev(const char *uuid) {
    ctl_cmd_t cmd = { .kind = CTL_CMD_PREV };
    snprintf(cmd.uuid, sizeof(cmd.uuid), "%s", uuid);
    ctl_task_post(&cmd);
}

void sonos_upnp_join(const char *uuid, const char *coordinator_uuid) {
    ctl_cmd_t cmd = { .kind = CTL_CMD_JOIN };
    snprintf(cmd.uuid, sizeof(cmd.uuid), "%s", uuid);
    snprintf(cmd.coordinator, sizeof(cmd.coordinator), "%s", coordinator_uuid);
    ctl_task_post(&cmd);
}

void sonos_upnp_leave(const char *uuid) {
    ctl_cmd_t cmd = { .kind = CTL_CMD_LEAVE };
    snprintf(cmd.uuid, sizeof(cmd.uuid), "%s", uuid);
    ctl_task_post(&cmd);
}

// ---- worker-task-side state access -------------------------------------
// Both publish and these lookups run only on the worker task (publish from
// ctl_discover_run/ctl_browse_run, lookups from ctl_action_*/ctl_group_*),
// strictly one command at a time, so no lock is needed between them — only
// against the cross-task poll_* above, which the lock does cover.

const char *ctl_state_player_ip(const char *uuid) {
    for (size_t i = 0; i < s_player_count; i++) {
        if (strcmp(s_players[i].uuid, uuid) == 0) { return s_players[i].ip; }
    }
    return NULL;
}

const char *ctl_state_coordinator_ip(const char *uuid) {
    return sonos_ctl_resolve_coordinator_ip(s_players, s_player_count, uuid);
}

const char *ctl_state_coordinator_uuid(const char *uuid) {
    return sonos_ctl_resolve_coordinator_uuid(s_players, s_player_count, uuid);
}

const char *ctl_state_transport_ip(const char *uuid) {
    return sonos_ctl_transport_ip(s_players, s_player_count, uuid);
}

const char *ctl_state_any_player_ip(void) {
    return s_player_count > 0 ? s_players[0].ip : NULL;
}

void ctl_state_publish_players(const sonos_player_t *players, size_t count) {
    size_t n = count < SONOS_MAX_PLAYERS ? count : SONOS_MAX_PLAYERS;
    xSemaphoreTake(s_lock, portMAX_DELAY);
    memcpy(s_players, players, n * sizeof(sonos_player_t));
    s_player_count = n;
    s_players_pending = true;
    xSemaphoreGive(s_lock);
}

// Worker-task-side read of one published player, for ctl_refresh_run's light path: a copy to
// refresh against its own ip, not a pointer into the snapshot poll_* also reads.
bool ctl_state_get_player(const char *uuid, sonos_player_t *out) {
    for (size_t i = 0; i < s_player_count; i++) {
        if (strcmp(s_players[i].uuid, uuid) == 0) { *out = s_players[i]; return true; }
    }
    return false;
}

// Merges one freshly-refreshed player back into the published snapshot, by uuid, leaving every
// other player and s_player_count untouched — the light path's equivalent of
// ctl_state_publish_players() for a single room instead of a whole sweep.
void ctl_state_update_player(const sonos_player_t *p) {
    xSemaphoreTake(s_lock, portMAX_DELAY);
    for (size_t i = 0; i < s_player_count; i++) {
        if (strcmp(s_players[i].uuid, p->uuid) == 0) {
            s_players[i] = *p;
            s_players_pending = true;
            break;
        }
    }
    xSemaphoreGive(s_lock);
}

// The pending-slot hand-off. The LVGL task may overwrite g_ctl_item_buf at
// any moment (last write wins, by design), so the worker takes a private copy
// under the same lock before it starts reading uri/meta out of it — otherwise
// a second tap could cut the string the SOAP builder is walking.
const sonos_item_t *ctl_state_take_item(void) {
    if (!g_ctl_item_buf || !g_ctl_item_work) { return NULL; }
    xSemaphoreTake(s_lock, portMAX_DELAY);
    memcpy(g_ctl_item_work, g_ctl_item_buf, sizeof(sonos_item_t));
    xSemaphoreGive(s_lock);
    return (const sonos_item_t *)g_ctl_item_work;
}

// Cross-task like poll_*/sonos_ctl_set_volume above (not the worker-only section this sits
// next to): the LVGL task can still be coalescing a later detent into the same slot while the
// worker reads it here, so both sides take s_lock.
uint8_t ctl_state_take_volume(const char *uuid) {
    xSemaphoreTake(s_lock, portMAX_DELAY);
    uint8_t volume = sonos_pending_take(&s_pending_volume, uuid);
    xSemaphoreGive(s_lock);
    return volume;
}

// Cleared before ctl_refresh_run's I/O, not after: a refresh asked for while this one is in
// flight then queues exactly one entry instead of being dropped, so the room's state is never
// more than one round trip behind what the screen last asked for.
void ctl_state_clear_refresh(const char *uuid) {
    xSemaphoreTake(s_lock, portMAX_DELAY);
    (void)sonos_pending_take(&s_pending_refresh, uuid);
    xSemaphoreGive(s_lock);
}

void ctl_state_publish_dump(const char *data, size_t len, bool ok) {
    size_t n = len < sizeof(s_dump_buf) - 1 ? len : sizeof(s_dump_buf) - 1;
    xSemaphoreTake(s_lock, portMAX_DELAY);
    if (n > 0) { memcpy(s_dump_buf, data, n); }
    s_dump_buf[n] = '\0';
    s_dump_len = n;
    s_dump_ok = ok;
    s_dump_pending = true;
    xSemaphoreGive(s_lock);
}

void ctl_state_publish_dump_topology(const char *data, size_t len, bool ok) {
    size_t n = len < sizeof(s_topo_buf) - 1 ? len : sizeof(s_topo_buf) - 1;
    xSemaphoreTake(s_lock, portMAX_DELAY);
    if (n > 0) { memcpy(s_topo_buf, data, n); }
    s_topo_buf[n] = '\0';
    s_topo_len = n;
    s_topo_ok = ok;
    s_topo_pending = true;
    xSemaphoreGive(s_lock);
}

void ctl_state_publish_list(sonos_list_t kind, const sonos_item_t *items, size_t count,
                             uint32_t start_index, uint32_t total_matches, uint32_t update_id) {
    size_t n = count < SONOS_MAX_ITEMS ? count : SONOS_MAX_ITEMS;
    xSemaphoreTake(s_lock, portMAX_DELAY);
    if (n > 0) { memcpy(s_items, items, n * sizeof(sonos_item_t)); }
    s_item_count = n;
    s_list_kind = kind;
    s_list_start_index = start_index;
    s_list_total_matches = total_matches;
    s_list_update_id = update_id;
    s_list_pending = true;
    xSemaphoreGive(s_lock);
}
