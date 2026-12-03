// sonos_ctl_demo.c — fake backend behind sonos_ctl.h so the UI can run with no household to
// talk to. The household itself (sonos_demo_world.h) is pure and host-tested; this file just
// gives it a clock (sonos_demo_tick, called from app_screen_on_tick) and adapts it to
// sonos_ctl_backend.h's edge-triggered poll contract. Defines sonos_demo_* (sonos_ctl_backend.h);
// sonos_ctl_mux.c forwards to it once sonos_ctl_demo_enable() is called, instead of this file
// being selected at build time.
#include "sonos_ctl.h"
#include "sonos_ctl_backend.h"
#include "sonos_demo_world.h"
#include <stdio.h>
#include <string.h>

static sonos_demo_world_t s_world;
static sonos_item_t       s_favorites[2];
static bool               s_players_pending;
static bool               s_list_pending;
static sonos_list_t       s_list_kind;
static uint32_t           s_list_start_index;
static char               s_last_refresh_uuid[SONOS_UUID_LEN];  // see sonos_demo_peek_selected()

void sonos_demo_init(void) {
    sonos_demo_world_init(&s_world);

    memset(s_favorites, 0, sizeof(s_favorites));
    strncpy(s_favorites[0].id, "FV:2/1", SONOS_ID_LEN - 1);
    strncpy(s_favorites[0].title, "Morning Jazz", SONOS_TITLE_LEN - 1);
    strncpy(s_favorites[1].id, "FV:2/2", SONOS_ID_LEN - 1);
    strncpy(s_favorites[1].title, "Evening Rock", SONOS_TITLE_LEN - 1);

    s_last_refresh_uuid[0] = '\0';
    s_players_pending = true;  // deliver the household on the very first poll
    s_list_pending = false;
}

// The UI's own ~200 ms LVGL tick (app_screen_on_tick), so the household's progress bars move
// in real time without waiting on the (much rarer) refresh/discover cadence a real backend
// would need. A no-op on the upnp backend; see sonos_ctl_mux.c.
void sonos_demo_tick(uint32_t elapsed_ms) {
    sonos_demo_world_tick(&s_world, elapsed_ms);
    s_players_pending = true;
}

void sonos_demo_discover(void) { s_players_pending = true; }

void sonos_demo_refresh_player(const char *uuid) {
    snprintf(s_last_refresh_uuid, sizeof(s_last_refresh_uuid), "%s", uuid);
    s_players_pending = true;
}

bool sonos_demo_poll_players(sonos_player_t *players, size_t cap, size_t *count) {
    if (!s_players_pending) return false;
    s_players_pending = false;
    size_t n = cap < SONOS_DEMO_ROOM_COUNT ? cap : SONOS_DEMO_ROOM_COUNT;
    for (size_t i = 0; i < n; i++) sonos_demo_world_player(&s_world, i, &players[i]);
    *count = n;
    return true;
}

bool sonos_demo_peek_selected(sonos_player_t *out) {
    if (!s_last_refresh_uuid[0]) return false;
    int i = sonos_demo_world_find(&s_world, s_last_refresh_uuid);
    if (i < 0) return false;
    sonos_demo_world_player(&s_world, (size_t)i, out);
    return true;
}

static bool        s_dump_pending;
static const char *s_dump_canned =
    "<TrackMetaData>&lt;DIDL-Lite&gt;&lt;item&gt;&lt;dc:title&gt;Stub Track&lt;/dc:title&gt;"
    "&lt;dc:creator&gt;Stub Artist&lt;/dc:creator&gt;&lt;/item&gt;&lt;/DIDL-Lite&gt;</TrackMetaData>";

void sonos_demo_dump_position(const char *uuid) { (void)uuid; s_dump_pending = true; }

bool sonos_demo_poll_dump_position(char *out, size_t cap, size_t *len, bool *ok) {
    if (!s_dump_pending) return false;
    s_dump_pending = false;
    size_t n = strlen(s_dump_canned);
    if (n >= cap) { n = cap ? cap - 1 : 0; }
    if (cap) { memcpy(out, s_dump_canned, n); out[n] = '\0'; }
    *len = n;
    *ok = true;
    return true;
}

static bool        s_topo_pending;
static const char *s_topo_canned =
    "<ZoneGroupState>&lt;ZoneGroups&gt;&lt;ZoneGroup Coordinator=\"RINCON_DEMO01\" ID=\"RINCON_DEMO01:1\"&gt;"
    "&lt;ZoneGroupMember UUID=\"RINCON_DEMO01\" Location=\"http://192.0.2.1:1400/xml/device_description.xml\" "
    "ZoneName=\"Demo Room\"/&gt;&lt;/ZoneGroup&gt;&lt;/ZoneGroups&gt;</ZoneGroupState>";

void sonos_demo_dump_topology(void) { s_topo_pending = true; }

bool sonos_demo_poll_dump_topology(char *out, size_t cap, size_t *len, bool *ok) {
    if (!s_topo_pending) return false;
    s_topo_pending = false;
    size_t n = strlen(s_topo_canned);
    if (n >= cap) { n = cap ? cap - 1 : 0; }
    if (cap) { memcpy(out, s_topo_canned, n); out[n] = '\0'; }
    *len = n;
    *ok = true;
    return true;
}

void sonos_demo_browse(sonos_list_t kind, const char *uuid) {
    sonos_demo_browse_window(kind, uuid, 0);
}

void sonos_demo_browse_window(sonos_list_t kind, const char *uuid, uint32_t start_index) {
    (void)uuid;  // the fake household has one fixed list regardless of room
    s_list_kind = kind;
    s_list_start_index = start_index;
    s_list_pending = true;
}

bool sonos_demo_poll_list(sonos_item_t *items, size_t cap, size_t *count, sonos_list_t *kind) {
    uint32_t start_index, total_matches, update_id;
    return sonos_demo_poll_list_window(items, cap, count, kind, &start_index, &total_matches,
                                        &update_id);
}

bool sonos_demo_poll_list_window(sonos_item_t *items, size_t cap, size_t *count,
                                  sonos_list_t *kind, uint32_t *start_index,
                                  uint32_t *total_matches, uint32_t *update_id) {
    if (!s_list_pending) return false;
    s_list_pending = false;
    *kind = s_list_kind;
    *start_index = s_list_start_index;
    *total_matches = 2;  // the fixed two-entry fake list: never more to page.
    *update_id = 1;       // fixed: the fake household's queue never actually reorders
    // Playlists reuses the same two fake entries; a real backend browses a different tree.
    size_t n = cap < 2 ? cap : 2;
    memcpy(items, s_favorites, n * sizeof(sonos_item_t));
    *count = n;
    return true;
}

void sonos_demo_set_volume(const char *uuid, uint8_t volume) {
    int i = sonos_demo_world_find(&s_world, uuid);
    if (i < 0) return;
    sonos_demo_world_set_volume(&s_world, (size_t)i, volume);
    s_players_pending = true;
}

void sonos_demo_play_item(const char *uuid, const sonos_item_t *item) {
    (void)item;
    int i = sonos_demo_world_find(&s_world, uuid);
    if (i < 0) return;
    sonos_demo_world_play_item(&s_world, (size_t)i);
    s_players_pending = true;
}

void sonos_demo_add_to_queue(const char *uuid, const sonos_item_t *item) {
    // The fake household has no real queue to enqueue onto; satisfies the interface only, like
    // sonos_demo_reorder_queue_item below.
    (void)uuid; (void)item;
}

void sonos_demo_play_queue_item(const char *uuid, uint32_t track_nr) {
    (void)track_nr;  // the fake household has no real queue position to seek to
    int i = sonos_demo_world_find(&s_world, uuid);
    if (i < 0) return;
    sonos_demo_world_play_item(&s_world, (size_t)i);
    s_players_pending = true;
}

void sonos_demo_reorder_queue_item(const char *uuid, uint32_t starting_index,
                                    uint32_t insert_before, uint32_t update_id) {
    // The fake household has no real queue to reorder; satisfies the interface only.
    (void)uuid; (void)starting_index; (void)insert_before; (void)update_id;
}

void sonos_demo_pause(const char *uuid) {
    int i = sonos_demo_world_find(&s_world, uuid);
    if (i < 0) return;
    sonos_demo_world_pause(&s_world, (size_t)i);
    s_players_pending = true;
}

void sonos_demo_resume(const char *uuid) {
    int i = sonos_demo_world_find(&s_world, uuid);
    if (i < 0) return;
    sonos_demo_world_resume(&s_world, (size_t)i);
    s_players_pending = true;
}

void sonos_demo_next(const char *uuid) {
    int i = sonos_demo_world_find(&s_world, uuid);
    if (i < 0) return;
    sonos_demo_world_next(&s_world, (size_t)i);
    s_players_pending = true;
}

void sonos_demo_prev(const char *uuid) {
    int i = sonos_demo_world_find(&s_world, uuid);
    if (i < 0) return;
    sonos_demo_world_prev(&s_world, (size_t)i);
    s_players_pending = true;
}

void sonos_demo_join(const char *uuid, const char *coordinator_uuid) {
    int i = sonos_demo_world_find(&s_world, uuid);
    int c = sonos_demo_world_find(&s_world, coordinator_uuid);
    if (i < 0 || c < 0) return;
    sonos_demo_world_join(&s_world, (size_t)i, (size_t)c);
    s_players_pending = true;
}

void sonos_demo_leave(const char *uuid) {
    int i = sonos_demo_world_find(&s_world, uuid);
    if (i < 0) return;
    sonos_demo_world_leave(&s_world, (size_t)i);
    s_players_pending = true;
}
