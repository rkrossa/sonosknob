#pragma once
// Private seam between sonos_ctl_mux.c and its two backends. Not in include/: nothing outside
// components/sonos may call sonos_upnp_*/sonos_demo_* directly — app/ui code calls sonos_ctl_*
// (sonos_ctl.h) and the mux picks which backend answers. One pair of declarations per public
// sonos_ctl_* function in sonos_ctl.h, except sonos_ctl_has_more, which is pure and stays in
// sonos_ctl_pure.c/.h — it needs no backend.

#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>
#include "sonos_types.h"

// ---- real SSDP/UPnP backend (sonos_ctl_upnp.c) ----
void sonos_upnp_init(void);
void sonos_upnp_discover(void);
void sonos_upnp_refresh_player(const char *uuid);
bool sonos_upnp_poll_players(sonos_player_t *players, size_t cap, size_t *count);
bool sonos_upnp_peek_selected(sonos_player_t *out);
void sonos_upnp_dump_position(const char *uuid);
bool sonos_upnp_poll_dump_position(char *out, size_t cap, size_t *len, bool *ok);
void sonos_upnp_dump_topology(void);
bool sonos_upnp_poll_dump_topology(char *out, size_t cap, size_t *len, bool *ok);
void sonos_upnp_browse(sonos_list_t kind, const char *uuid);
void sonos_upnp_browse_window(sonos_list_t kind, const char *uuid, uint32_t start_index);
bool sonos_upnp_poll_list(sonos_item_t *items, size_t cap, size_t *count, sonos_list_t *kind);
bool sonos_upnp_poll_list_window(sonos_item_t *items, size_t cap, size_t *count,
                                  sonos_list_t *kind, uint32_t *start_index,
                                  uint32_t *total_matches, uint32_t *update_id);
void sonos_upnp_set_volume(const char *uuid, uint8_t volume);
void sonos_upnp_play_item(const char *uuid, const sonos_item_t *item);
void sonos_upnp_add_to_queue(const char *uuid, const sonos_item_t *item);
void sonos_upnp_play_queue_item(const char *uuid, uint32_t track_nr);
void sonos_upnp_reorder_queue_item(const char *uuid, uint32_t starting_index,
                                    uint32_t insert_before, uint32_t update_id);
void sonos_upnp_pause(const char *uuid);
void sonos_upnp_resume(const char *uuid);
void sonos_upnp_next(const char *uuid);
void sonos_upnp_prev(const char *uuid);
void sonos_upnp_join(const char *uuid, const char *coordinator_uuid);
void sonos_upnp_leave(const char *uuid);

// ---- fake demo backend (sonos_ctl_demo.c) ----
void sonos_demo_init(void);
// Advances the demo household's own clock (sonos_demo_world.h); see sonos_ctl_demo_tick.
void sonos_demo_tick(uint32_t elapsed_ms);
void sonos_demo_discover(void);
void sonos_demo_refresh_player(const char *uuid);
bool sonos_demo_poll_players(sonos_player_t *players, size_t cap, size_t *count);
bool sonos_demo_peek_selected(sonos_player_t *out);
void sonos_demo_dump_position(const char *uuid);
bool sonos_demo_poll_dump_position(char *out, size_t cap, size_t *len, bool *ok);
void sonos_demo_dump_topology(void);
bool sonos_demo_poll_dump_topology(char *out, size_t cap, size_t *len, bool *ok);
void sonos_demo_browse(sonos_list_t kind, const char *uuid);
void sonos_demo_browse_window(sonos_list_t kind, const char *uuid, uint32_t start_index);
bool sonos_demo_poll_list(sonos_item_t *items, size_t cap, size_t *count, sonos_list_t *kind);
bool sonos_demo_poll_list_window(sonos_item_t *items, size_t cap, size_t *count,
                                  sonos_list_t *kind, uint32_t *start_index,
                                  uint32_t *total_matches, uint32_t *update_id);
void sonos_demo_set_volume(const char *uuid, uint8_t volume);
void sonos_demo_play_item(const char *uuid, const sonos_item_t *item);
void sonos_demo_add_to_queue(const char *uuid, const sonos_item_t *item);
void sonos_demo_play_queue_item(const char *uuid, uint32_t track_nr);
void sonos_demo_reorder_queue_item(const char *uuid, uint32_t starting_index,
                                    uint32_t insert_before, uint32_t update_id);
void sonos_demo_pause(const char *uuid);
void sonos_demo_resume(const char *uuid);
void sonos_demo_next(const char *uuid);
void sonos_demo_prev(const char *uuid);
void sonos_demo_join(const char *uuid, const char *coordinator_uuid);
void sonos_demo_leave(const char *uuid);
