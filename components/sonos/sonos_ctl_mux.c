// sonos_ctl_mux.c — defines the public sonos_ctl.h surface and forwards every call to one of
// two backends (sonos_ctl_backend.h) on a single static switch. Default is the real UPnP
// backend; sonos_ctl_demo_enable() flips it to the fake one for the rest of the session. See
// sonos_ctl.h for why that switch is one-way.
#include "sonos_ctl.h"
#include "sonos_ctl_backend.h"

static bool s_demo;

void sonos_ctl_demo_enable(void) {
    s_demo = true;
    sonos_demo_init();
}

void sonos_ctl_demo_tick(uint32_t elapsed_ms) {
    if (s_demo) sonos_demo_tick(elapsed_ms);
}

bool sonos_ctl_demo_active(void) {
    return s_demo;
}

void sonos_ctl_init(void) {
    if (s_demo) { sonos_demo_init(); return; }
    sonos_upnp_init();
}

void sonos_ctl_discover(void) {
    if (s_demo) { sonos_demo_discover(); return; }
    sonos_upnp_discover();
}

void sonos_ctl_refresh_player(const char *uuid) {
    if (s_demo) { sonos_demo_refresh_player(uuid); return; }
    sonos_upnp_refresh_player(uuid);
}

bool sonos_ctl_poll_players(sonos_player_t *players, size_t cap, size_t *count) {
    return s_demo ? sonos_demo_poll_players(players, cap, count)
                  : sonos_upnp_poll_players(players, cap, count);
}

bool sonos_ctl_peek_selected(sonos_player_t *out) {
    return s_demo ? sonos_demo_peek_selected(out) : sonos_upnp_peek_selected(out);
}

void sonos_ctl_dump_position(const char *uuid) {
    if (s_demo) { sonos_demo_dump_position(uuid); return; }
    sonos_upnp_dump_position(uuid);
}

bool sonos_ctl_poll_dump_position(char *out, size_t cap, size_t *len, bool *ok) {
    return s_demo ? sonos_demo_poll_dump_position(out, cap, len, ok)
                  : sonos_upnp_poll_dump_position(out, cap, len, ok);
}

void sonos_ctl_dump_topology(void) {
    if (s_demo) { sonos_demo_dump_topology(); return; }
    sonos_upnp_dump_topology();
}

bool sonos_ctl_poll_dump_topology(char *out, size_t cap, size_t *len, bool *ok) {
    return s_demo ? sonos_demo_poll_dump_topology(out, cap, len, ok)
                  : sonos_upnp_poll_dump_topology(out, cap, len, ok);
}

void sonos_ctl_browse(sonos_list_t kind, const char *uuid) {
    if (s_demo) { sonos_demo_browse(kind, uuid); return; }
    sonos_upnp_browse(kind, uuid);
}

bool sonos_ctl_poll_list(sonos_item_t *items, size_t cap, size_t *count, sonos_list_t *kind) {
    return s_demo ? sonos_demo_poll_list(items, cap, count, kind)
                  : sonos_upnp_poll_list(items, cap, count, kind);
}

void sonos_ctl_browse_window(sonos_list_t kind, const char *uuid, uint32_t start_index) {
    if (s_demo) { sonos_demo_browse_window(kind, uuid, start_index); return; }
    sonos_upnp_browse_window(kind, uuid, start_index);
}

bool sonos_ctl_poll_list_window(sonos_item_t *items, size_t cap, size_t *count,
                                 sonos_list_t *kind, uint32_t *start_index,
                                 uint32_t *total_matches, uint32_t *update_id) {
    return s_demo ? sonos_demo_poll_list_window(items, cap, count, kind, start_index,
                                                 total_matches, update_id)
                  : sonos_upnp_poll_list_window(items, cap, count, kind, start_index,
                                                 total_matches, update_id);
}

void sonos_ctl_set_volume(const char *uuid, uint8_t volume) {
    if (s_demo) { sonos_demo_set_volume(uuid, volume); return; }
    sonos_upnp_set_volume(uuid, volume);
}

void sonos_ctl_play_item(const char *uuid, const sonos_item_t *item) {
    if (s_demo) { sonos_demo_play_item(uuid, item); return; }
    sonos_upnp_play_item(uuid, item);
}

void sonos_ctl_add_to_queue(const char *uuid, const sonos_item_t *item) {
    if (s_demo) { sonos_demo_add_to_queue(uuid, item); return; }
    sonos_upnp_add_to_queue(uuid, item);
}

void sonos_ctl_play_queue_item(const char *uuid, uint32_t track_nr) {
    if (s_demo) { sonos_demo_play_queue_item(uuid, track_nr); return; }
    sonos_upnp_play_queue_item(uuid, track_nr);
}

void sonos_ctl_reorder_queue_item(const char *uuid, uint32_t starting_index,
                                   uint32_t insert_before, uint32_t update_id) {
    if (s_demo) { sonos_demo_reorder_queue_item(uuid, starting_index, insert_before, update_id); return; }
    sonos_upnp_reorder_queue_item(uuid, starting_index, insert_before, update_id);
}

void sonos_ctl_pause(const char *uuid) {
    if (s_demo) { sonos_demo_pause(uuid); return; }
    sonos_upnp_pause(uuid);
}

void sonos_ctl_resume(const char *uuid) {
    if (s_demo) { sonos_demo_resume(uuid); return; }
    sonos_upnp_resume(uuid);
}

void sonos_ctl_next(const char *uuid) {
    if (s_demo) { sonos_demo_next(uuid); return; }
    sonos_upnp_next(uuid);
}

void sonos_ctl_prev(const char *uuid) {
    if (s_demo) { sonos_demo_prev(uuid); return; }
    sonos_upnp_prev(uuid);
}

void sonos_ctl_join(const char *uuid, const char *coordinator_uuid) {
    if (s_demo) { sonos_demo_join(uuid, coordinator_uuid); return; }
    sonos_upnp_join(uuid, coordinator_uuid);
}

void sonos_ctl_leave(const char *uuid) {
    if (s_demo) { sonos_demo_leave(uuid); return; }
    sonos_upnp_leave(uuid);
}
