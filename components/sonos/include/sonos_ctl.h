#pragma once
// sonos_ctl — the seam between the pure decision layer (sonos_model.h / app_nav.h) and whatever
// actually talks to Sonos players. The UI/app layer (components/app) calls the functions below
// and reads results back through the poll functions; nothing here is allowed to touch LVGL or
// block the caller. A different backend — the real SSDP/UPnP implementation, a cloud bridge, a
// mock for host tests — can implement this header unchanged, which is the point: if Sonos's own
// protocol changes, only the backend behind this header changes, not app or ui.
//
// Depends on: sonos_types.h only. Must never include ESP-IDF or LVGL headers, so a test backend
// can link under plain gcc.
//
// Threading: every sonos_ctl_* call is safe from any task and MUST return immediately — queue
// the work internally (on a task of the backend's choosing) and let the caller observe the
// result later through a poll_* call. The LVGL task is expected to poll once per UI tick
// (components/app's 200 ms timer); poll_* functions must themselves never block or do I/O.
// discover/browse/set_volume/play_item/pause/resume/join/leave are fire-and-forget: the caller
// does not wait for them, and must not call them from inside an LVGL callback's render path
// without going through app_nav first (app_nav decides WHAT to call; app.c calls it from a
// plain function, still on the LVGL task, so the call itself must be non-blocking here).
//
// Lifetime: arrays passed to poll_* are filled in place up to `cap`; the backend never keeps a
// pointer into caller-owned memory past the call.

#include <stdbool.h>
#include <stdint.h>
#include "sonos_types.h"

// Bring up whatever the backend needs (sockets, a task, timers). Call once at boot, before any
// other sonos_ctl_* call. Idempotent.
void sonos_ctl_init(void);

// ---- discovery --------------------------------------------------------------------------
// Kick off an SSDP discovery sweep (and, for already-known players, a state refresh: volume,
// mute, playing, group membership). Returns immediately. Safe to call again to re-scan; a sweep
// already running is restarted or ignored, backend's choice, but it must not pile up tasks.
void sonos_ctl_discover(void);

// Refresh `uuid`'s own volume/mute/transport/position directly against its known ip — no SSDP,
// no ZoneGroupTopology re-read. For a frequent "is Now Playing still accurate" tick, where a
// full sonos_ctl_discover() sweep's SSDP window would be too slow and too often. A uuid not
// already known from a previous discover() is silently ignored. Returns immediately; the
// result lands in the next sonos_ctl_poll_players(), same as a full sweep.
void sonos_ctl_refresh_player(const char *uuid);

// Edge-triggered: returns true exactly once per completed discovery/refresh sweep, with
// `players`/`*count` filled (`*count` capped at `cap`, may be 0 — nothing found is a valid
// result, not an error). Returns false when no new sweep has completed since the last call.
// Call every UI tick; never blocks.
bool sonos_ctl_poll_players(sonos_player_t *players, size_t cap, size_t *count);

// Non-consuming peek at whichever player sonos_ctl_refresh_player() was most recently asked to
// refresh — the room the UI's own light-refresh tick (app_screen.c, APP_SURFACE_HOME) is
// currently tracking as Now Playing's selection. Unlike poll_players() above, this never
// drains the edge trigger the UI's own tick depends on, so a diagnostic caller (components/
// testctl) can read it at any time without ever causing app_screen.c to miss a refresh.
// Returns false (out untouched) before the first sonos_ctl_refresh_player() call, or once that
// uuid is no longer in the last known player set.
bool sonos_ctl_peek_selected(sonos_player_t *out);

// ---- diagnostics ---------------------------------------------------------------------------
// Read-only: GetPositionInfo against uuid's transport, published verbatim for inspection
// (components/testctl's "rawpos" verb) instead of parsed into a sonos_player_t. Never changes
// playback, volume or any published player state. Fire-and-forget like the calls above.
void sonos_ctl_dump_position(const char *uuid);
// Edge-triggered like sonos_ctl_poll_players: true exactly once per completed
// sonos_ctl_dump_position(), with `out[0..*len)` the raw response (NUL-terminated, truncated at
// cap-1) and `*ok` false when the request itself failed (nothing to show, not an empty body).
bool sonos_ctl_poll_dump_position(char *out, size_t cap, size_t *len, bool *ok);

// Read-only: ZoneGroupTopology#GetZoneGroupState's raw SOAP response, published verbatim for
// inspection (components/testctl's "rawtopo" verb) — the same household-wide request
// sonos_ctl_discover() sends, no uuid. Fire-and-forget like sonos_ctl_dump_position.
void sonos_ctl_dump_topology(void);
// Edge-triggered like sonos_ctl_poll_dump_position; same truncation/ok contract.
bool sonos_ctl_poll_dump_topology(char *out, size_t cap, size_t *len, bool *ok);

// ---- browsing ----------------------------------------------------------------------------
// Kick off a browse of `kind` on the currently selected player. `uuid` is the target room and
// matters only for SONOS_LIST_QUEUE (that room's own Q:0); favorites/playlists are
// household-wide, so pass NULL/ignored for those — any discovered player answers. Returns
// immediately. Equivalent to sonos_ctl_browse_window(kind, uuid, 0) — the first page.
void sonos_ctl_browse(sonos_list_t kind, const char *uuid);

// Edge-triggered, mirrors sonos_ctl_poll_players: true exactly once per completed browse, with
// `items`/`*count`/`*kind` filled. False when nothing new. Always the first page — see
// sonos_ctl_poll_list_window() for a window's position and whether more follows.
bool sonos_ctl_poll_list(sonos_item_t *items, size_t cap, size_t *count, sonos_list_t *kind);

// Windowed browse: `kind`'s entries starting at `start_index`, for a list that can run to
// hundreds of entries against SONOS_MAX_ITEMS of 24 (a service's playlist, a long saved queue —
// this household's queue is 72 tracks). One request, one window — the backend fetches at most
// SONOS_MAX_ITEMS entries starting there; call again with the next start_index (see
// sonos_ctl_has_more(), sonos_ctl_pure.h) to page further. `uuid`: see sonos_ctl_browse() above.
// Returns immediately.
void sonos_ctl_browse_window(sonos_list_t kind, const char *uuid, uint32_t start_index);

// Edge-triggered like sonos_ctl_poll_list, plus the window's position: *start_index echoes
// back what the triggering sonos_ctl_browse_window() call asked for, and *total_matches is the
// backend's reported size of `kind`'s whole list — SONOS_CTL_TOTAL_UNKNOWN (sonos_ctl_pure.h)
// when the backend never learned it (a failed browse, or the stub backend's fixed fake list).
// Feed start_index/count/total_matches to sonos_ctl_has_more() to decide whether to page on.
// *update_id is the backend's reported Browse UpdateID for this window (0 when the browse
// failed before reading one) — SONOS_LIST_QUEUE callers store it on sonos_model_t.
// queue_update_id; sonos_ctl_reorder_queue_item below needs it unchanged.
bool sonos_ctl_poll_list_window(sonos_item_t *items, size_t cap, size_t *count,
                                 sonos_list_t *kind, uint32_t *start_index,
                                 uint32_t *total_matches, uint32_t *update_id);

// ---- control -------------------------------------------------------------------------------
// Fire-and-forget: each call starts an action on the backend's own task and returns
// immediately. The outcome (new volume, new transport state, new group membership) is observed
// indirectly through the next sonos_ctl_poll_players() refresh, not through a return value —
// there is deliberately no per-call success/failure here, so the UI never blocks on the network.
void sonos_ctl_set_volume(const char *uuid, uint8_t volume);
void sonos_ctl_play_item(const char *uuid, const sonos_item_t *item);
// Enqueue `item` onto `uuid`'s own queue (AddURIToQueue) without touching the transport — the
// owner's "add to queue" choice (app_nav.h's musik choice sheet). Never sent for a stream
// (sonos_item_is_stream): the caller (sonos_add_to_queue_commit) already refuses those, and
// ctl_action_add_to_queue (sonos_ctl_action.c) refuses again rather than trust that alone.
void sonos_ctl_add_to_queue(const char *uuid, const sonos_item_t *item);
// Seek `uuid`'s own queue to `track_nr` (1-based, per sonos_queue_tap_commit) and play it —
// re-points the transport at the room's own queue first, every time, regardless of what it was
// last pointed at. Never AddURIToQueue, never SetAVTransportURI to the track's own uri: see
// sonos_ctl_action.c's ctl_action_play_queue_item.
void sonos_ctl_play_queue_item(const char *uuid, uint32_t track_nr);
// ReorderTracksInQueue for one row of `uuid`'s own queue: moves the row at `starting_index`
// (1-based real position) to just before `insert_before` (sonos_queue_reorder_insert_before's
// own numbering), tagged with the queue's `update_id` so a stale one refuses rather than
// silently reordering the wrong snapshot. See app_nav.h's queue-hold gesture for where these
// three numbers come from.
void sonos_ctl_reorder_queue_item(const char *uuid, uint32_t starting_index,
                                   uint32_t insert_before, uint32_t update_id);
void sonos_ctl_pause(const char *uuid);
void sonos_ctl_resume(const char *uuid);
// Transport actions, routed to the group coordinator exactly like pause/resume — see
// sonos_ctl_action.c for why (only the coordinator accepts them).
void sonos_ctl_next(const char *uuid);
void sonos_ctl_prev(const char *uuid);
void sonos_ctl_join(const char *uuid, const char *coordinator_uuid);
void sonos_ctl_leave(const char *uuid);

// ---- backend selection ----------------------------------------------------------------------
// Switches every sonos_ctl_* call above to the fake demo backend and initializes it. One-way
// for the session: there is no sonos_ctl_upnp_enable() back — getting the real backend back
// needs a reboot. Must be called from the LVGL task, like every other sonos_ctl_* call.
void sonos_ctl_demo_enable(void);

// True once sonos_ctl_demo_enable() has switched the mux to the fake backend, false until
// then. Lets a watcher (components/app's Now Playing surface) show a quiet "Demo" marker
// without mirroring sonos_ctl_demo_enable()'s own one-way switch in a second flag.
bool sonos_ctl_demo_active(void);

// Advances the demo household's clock (progress bars, queue rollover) by elapsed_ms. Call every
// UI tick, same as app_position_tick/app_volume_tick; a no-op against the real upnp backend.
void sonos_ctl_demo_tick(uint32_t elapsed_ms);
