#pragma once
// Private seam between the sonos_ctl_upnp.c files. Not in include/: nothing
// outside this backend may use it. Owns: the command queue item shape, the
// shared PSRAM scratch buffers (one SSDP buffer, one HTTP response buffer —
// reused by every call, never one per request) and the low-level HTTP/SSDP
// I/O the worker task drives. All of it runs on the worker task only.

#include <stdbool.h>
#include <stdint.h>
#include "sonos_types.h"
#include "sonos_ssdp.h"

// Response buffer: a Browse reply is tens of KB; device_description.xml and
// every SOAP response fit comfortably inside the same buffer.
#define CTL_HTTP_BUF_LEN (48 * 1024)
#define CTL_SSDP_BUF_LEN 1536
#define CTL_SOAP_BODY_LEN 2048
#define CTL_SOAP_MAX_ATTEMPTS 3
#define CTL_HTTP_TIMEOUT_MS 4000
#define SONOS_PORT 1400

// Diagnostic cap for CTL_CMD_DUMP_POSITION (components/testctl's "rawpos"): the raw
// GetPositionInfo SOAP response is copied here verbatim, un-parsed, up to this many bytes —
// enough to see the whole envelope including TrackMetaData for the services tried so far,
// bounded well below CTL_HTTP_BUF_LEN so the console's chunked dump stays quick.
#define CTL_DUMP_CAP 8192

// Diagnostic cap for CTL_CMD_DUMP_TOPOLOGY (components/testctl's "rawtopo"): the raw
// GetZoneGroupState SOAP response is copied here verbatim, un-parsed, up to this many bytes.
// Larger than CTL_DUMP_CAP because the envelope grows with every room and bonded-pair
// satellite in the household, not a fixed few fields — still bounded well below
// CTL_HTTP_BUF_LEN so the console's chunked dump stays quick.
#define CTL_DUMP_TOPO_CAP 16384

typedef enum {
    CTL_CMD_DISCOVER = 0,
    CTL_CMD_REFRESH_PLAYER,  // light path: one player, known ip, no SSDP/topology
    CTL_CMD_BROWSE,
    CTL_CMD_SET_VOLUME,
    CTL_CMD_PLAY_ITEM,
    CTL_CMD_ADD_TO_QUEUE,  // enqueue the pending item onto the room's own queue; see
                           // ctl_action_add_to_queue — shares g_ctl_item_buf with PLAY_ITEM
    CTL_CMD_PLAY_QUEUE_ITEM,  // seek the room's own queue to cmd->track_nr and play
    CTL_CMD_REORDER_QUEUE_ITEM,  // move one row of the room's own queue; see ctl_cmd_t fields
    CTL_CMD_PAUSE,
    CTL_CMD_RESUME,
    CTL_CMD_NEXT,
    CTL_CMD_PREV,
    CTL_CMD_JOIN,
    CTL_CMD_LEAVE,
    CTL_CMD_DUMP_POSITION,  // read-only: raw GetPositionInfo body, see ctl_dump_position_run
    CTL_CMD_DUMP_TOPOLOGY,  // read-only: raw GetZoneGroupState body, see ctl_dump_topology_run
} ctl_cmd_kind_t;

// One queue entry. Deliberately small: SET_VOLUME/PAUSE/RESUME/JOIN/LEAVE
// never carry more than two uuids and a byte. PLAY_ITEM is the exception —
// its sonos_item_t (1056 B) travels in the dedicated single-slot buffer
// below, guarded by the same mutex as the poll-side state, because queueing
// one per command would multiply a 1 KB item by the queue depth for a
// command nobody needs to queue twice: the UI only ever acts on one item at
// a time, and a second PLAY_ITEM before the first is drained simply replaces
// it (last write wins, consistent with "fire-and-forget" in sonos_ctl.h).
typedef struct {
    ctl_cmd_kind_t kind;
    char uuid[SONOS_UUID_LEN];
    char coordinator[SONOS_UUID_LEN];
    uint8_t volume;
    sonos_list_t list_kind;
    uint32_t start_index;  // CTL_CMD_BROWSE's window start; see sonos_ctl_browse_window().
    uint32_t track_nr;     // CTL_CMD_PLAY_QUEUE_ITEM's target Seek TRACK_NR (1-based).
    // CTL_CMD_REORDER_QUEUE_ITEM: ReorderTracksInQueue's own arguments (num_tracks is always 1
    // this round — one row at a time, per the hold-to-reorder gesture).
    uint32_t reorder_starting_index;
    uint32_t reorder_insert_before;
    uint32_t reorder_update_id;
} ctl_cmd_t;

// ---- worker task + queue (sonos_ctl_task.c) ----
void ctl_task_start(void);
bool ctl_task_post(const ctl_cmd_t *cmd);  // never blocks; drops on a full queue

// ---- shared worker-task scratch (sonos_ctl_http.c) ----
extern char *g_ctl_http_buf;   // CTL_HTTP_BUF_LEN, PSRAM
extern char *g_ctl_item_buf;   // one pending PLAY_ITEM, PSRAM (sizeof(sonos_item_t))
extern char *g_ctl_item_work;  // the worker's own copy of it, taken under the lock

// The one SOAP request scratch. Every builder writes its three outputs here
// instead of a ~2.2 KB stack triple per call site, so nothing in this backend
// puts a SOAP envelope on the 12 KB worker stack and the ctrl/soapaction/body
// capacities are decided in one place.
extern char g_ctl_ctrl[64];
extern char g_ctl_sa[96];
extern char g_ctl_body[CTL_SOAP_BODY_LEN];
#define CTL_SOAP_OUT \
    g_ctl_ctrl, sizeof(g_ctl_ctrl), g_ctl_sa, sizeof(g_ctl_sa), g_ctl_body, sizeof(g_ctl_body)

bool ctl_scratch_init(void);

// GET url into g_ctl_http_buf (bounded, logs+fails on truncation). True on HTTP 2xx.
bool ctl_http_get(const char *url, size_t *out_len);

// POSTs whatever a builder just wrote into the CTL_SOAP_OUT scratch to
// ip:1400. `built` is that builder's return value, so a request that did not
// fit its buffer is refused here rather than sent half-formed. Retries up to
// `max_attempts` times with a growing delay. Response lands in g_ctl_http_buf.
bool ctl_soap_send(const char *ip, int built, int max_attempts);

// Reads an unsigned counter tag back out of the response ctl_soap_send just left in
// g_ctl_http_buf. -1 when the tag is absent. See sonos_ctl_http.c.
long ctl_soap_response_counter(const char *tag);

// ---- SSDP (sonos_ctl_ssdp_io.c) ----
// Re-sends M-SEARCH across ~window_ms (multicast is lossy on Wi-Fi: one probe
// loses speakers) and collects distinct-uuid replies. Returns the count
// written to out[0..cap).
size_t ctl_ssdp_search(sonos_ssdp_response_t *out, size_t cap, uint32_t window_ms);

// ---- discovery/refresh (sonos_ctl_discover.c, sonos_ctl_refresh.c) ----
void ctl_discover_run(void);
// False as soon as one read fails: a speaker that went off between the SSDP
// reply and this call must cost one timeout, not one per field. Volume/mute go to p->ip;
// transport/position go to transport_ip (falling back to p->ip when NULL) — see
// sonos_ctl_pure.h's sonos_ctl_transport_ip for why the two differ.
bool ctl_refresh_player(sonos_player_t *p, const char *transport_ip);
// CTL_CMD_REFRESH_PLAYER's handler: looks `uuid` up in the published snapshot, refreshes it
// in place via ctl_refresh_player(), and publishes just that one player back — a no-op if
// `uuid` isn't known (e.g. a stale uuid after a rescan dropped it).
void ctl_refresh_run(const char *uuid);
// CTL_CMD_DUMP_POSITION's handler: GetPositionInfo against uuid's transport ip, published
// verbatim (no tag extraction) via ctl_state_publish_dump — never touches sonos_player_t, so
// it cannot feed back into Now Playing. Read-only: no retries beyond REFRESH_ATTEMPTS, same as
// ctl_refresh_player.
void ctl_dump_position_run(const char *uuid);
// CTL_CMD_DUMP_TOPOLOGY's handler: GetZoneGroupState against any known player (household-wide,
// no uuid — the same request ctl_discover_run() sends), published verbatim via
// ctl_state_publish_dump_topology. Read-only, same retry budget as ctl_dump_position_run.
void ctl_dump_topology_run(void);

// ---- per-player actions (sonos_ctl_action.c, sonos_ctl_group.c) ----
void ctl_action_set_volume(const char *uuid, uint8_t volume);
void ctl_action_play_item(const char *uuid, const sonos_item_t *item);
void ctl_action_add_to_queue(const char *uuid, const sonos_item_t *item);
void ctl_action_play_queue_item(const char *uuid, uint32_t track_nr);
void ctl_action_reorder_queue_item(const char *uuid, uint32_t starting_index,
                                    uint32_t insert_before, uint32_t update_id);
void ctl_action_pause(const char *uuid);
void ctl_action_resume(const char *uuid);
void ctl_action_next(const char *uuid);
void ctl_action_prev(const char *uuid);
void ctl_group_join(const char *uuid, const char *coordinator_uuid);
void ctl_group_leave(const char *uuid);

// ---- browse (sonos_ctl_browse.c) ----
// `uuid` is the queue's own room (SONOS_LIST_QUEUE only, a room-specific list, unlike
// favorites/playlists below); empty/ignored for the other two kinds.
void ctl_browse_run(sonos_list_t kind, const char *uuid, uint32_t start_index);

// ---- shared state the worker publishes and poll_* reads (sonos_ctl_upnp.c) ----
// find_player_ip looks the player up in the last-published snapshot; NULL if unknown
// (e.g. a stale uuid from a queued command after a rescan dropped it).
const char *ctl_state_player_ip(const char *uuid);
// uuid's group coordinator's ip — NULL when uuid itself is unknown. Transport actions
// (Play/Pause/SetAVTransportURI) go to this, not ctl_state_player_ip(uuid): see
// sonos_ctl_action.c for why.
const char *ctl_state_coordinator_ip(const char *uuid);
// uuid's group coordinator's own uuid — NULL under the same conditions as
// ctl_state_coordinator_ip. A saved-queue play needs this for its x-rincon-queue transport uri
// (the queue belongs to the coordinator, not to `uuid` when `uuid` is a follower).
const char *ctl_state_coordinator_uuid(const char *uuid);
// The ip ctl_refresh_run's transport/position reads for uuid should go to: delegates to
// sonos_ctl_transport_ip (sonos_ctl_pure.h) against the published snapshot. NULL only when
// uuid itself is unknown.
const char *ctl_state_transport_ip(const char *uuid);
// Any one known player's ip, for Browse: ContentDirectory (favorites/playlists) is
// household-wide in a real Sonos system, so which player answers does not matter.
// NULL when nothing has been discovered yet.
const char *ctl_state_any_player_ip(void);
void ctl_state_publish_players(const sonos_player_t *players, size_t count);
// Worker-task-side only (see sonos_ctl_upnp.c's note on why no lock is needed here):
// ctl_refresh_run's read-modify-write pair for a single player.
bool ctl_state_get_player(const char *uuid, sonos_player_t *out);
void ctl_state_update_player(const sonos_player_t *p);
// Copies the pending PLAY_ITEM into worker-owned storage under the publish
// lock. Without it a second sonos_ctl_play_item() could rewrite the uri/meta
// the worker is in the middle of reading. NULL when the scratch is missing.
const sonos_item_t *ctl_state_take_item(void);
// start_index/total_matches: the window ctl_browse_run() just fetched, and the backend's
// reported size of the whole list — SONOS_CTL_TOTAL_UNKNOWN (sonos_ctl_pure.h) when the browse
// failed before a TotalMatches was read. update_id: Browse's own <UpdateID> (0 when the browse
// failed before one was read, or for kinds where it is never consulted). See
// sonos_ctl_poll_list_window()'s contract.
void ctl_state_publish_list(sonos_list_t kind, const sonos_item_t *items, size_t count,
                             uint32_t start_index, uint32_t total_matches, uint32_t update_id);
// CTL_CMD_SET_VOLUME's hand-off: the latest value sonos_ctl_set_volume() recorded for `uuid`
// (see its coalescing note), with that pending slot cleared so the next detent posts a fresh
// command instead of silently reusing it. 0 if nothing is pending for `uuid`.
uint8_t ctl_state_take_volume(const char *uuid);
// CTL_CMD_REFRESH_PLAYER's equivalent: drops uuid's pending-refresh flag (a refresh carries no
// value, so there is nothing to return) so the next sonos_ctl_refresh_player() posts again.
// Called at dispatch, before the refresh itself runs — see sonos_ctl_upnp.c.
void ctl_state_clear_refresh(const char *uuid);
// CTL_CMD_DUMP_POSITION's hand-off to sonos_ctl_poll_dump_position(): `data[0..len)` is the raw
// SOAP response (or empty if the request itself failed, in which case ok is false — distinct
// from a successful read whose body happens to be empty, which cannot occur for GetPositionInfo).
void ctl_state_publish_dump(const char *data, size_t len, bool ok);
// CTL_CMD_DUMP_TOPOLOGY's hand-off to sonos_ctl_poll_dump_topology(): same contract as
// ctl_state_publish_dump above, independent slot (a rawpos and a rawtopo in flight at once
// must not clobber each other).
void ctl_state_publish_dump_topology(const char *data, size_t len, bool ok);
