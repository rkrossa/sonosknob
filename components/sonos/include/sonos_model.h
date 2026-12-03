#pragma once
// Pure decision layer for the kitchen Sonos remote. Holds what the user has
// selected and turns knob/tap events into intents; it never touches the
// network. No ESP-IDF, no LVGL, no malloc — host-unit-testable in isolation
// (test/host/test_sonos_model.c).

#include "sonos_types.h"

// One intent kind the caller must execute. `uuid` names the player the
// intent acts on for every kind except SONOS_INTENT_NONE.
typedef enum {
    SONOS_INTENT_NONE = 0,    // nothing to do (e.g. a no-op join/leave)
    SONOS_INTENT_SET_VOLUME,  // set volume on `uuid` to `volume`
    SONOS_INTENT_PLAY_ITEM,   // play item `item_index` of the current list on `uuid`
    SONOS_INTENT_ADD_TO_QUEUE,  // enqueue item `item_index` of the current list onto `uuid`'s
                                 // own queue (AddURIToQueue) without touching the transport —
                                 // see sonos_add_to_queue_commit
    SONOS_INTENT_PLAY_QUEUE_ITEM,  // seek `uuid`'s own queue to `item_index` (1-based TRACK_NR)
                                    // and play — see sonos_queue_tap_commit
    SONOS_INTENT_REORDER_QUEUE_ITEM,  // move one row of `uuid`'s own queue: AVTransport
                                       // ReorderTracksInQueue(StartingIndex=item_index,
                                       // NumberOfTracks=1, InsertBefore=insert_before,
                                       // UpdateID=update_id) — see sonos_queue_hold_commit
    SONOS_INTENT_JOIN,        // join `uuid` to the group led by `coordinator`
    SONOS_INTENT_LEAVE,       // remove `uuid` from whatever group it is in
    SONOS_INTENT_PAUSE,       // pause `uuid`
    SONOS_INTENT_RESUME,      // resume `uuid`
    SONOS_INTENT_NEXT,        // skip to the next track on `uuid`'s group
    SONOS_INTENT_PREV,        // skip to the previous track on `uuid`'s group
} sonos_intent_kind_t;

typedef struct {
    sonos_intent_kind_t kind;
    char uuid[SONOS_UUID_LEN];         // target player (unused when kind == NONE)
    char coordinator[SONOS_UUID_LEN];  // JOIN only: uuid of the group's coordinator
    uint8_t volume;                    // SET_VOLUME only: new volume, 0..100
    // PLAY_ITEM/ADD_TO_QUEUE: index into the current (favorites/playlists) item list.
    // PLAY_QUEUE_ITEM: the real queue's 1-based Seek TRACK_NR (queue_start_index + the tapped
    // row's offset in the loaded window, + 1 — UPnP's TRACK_NR counts from 1, Browse's
    // StartingIndex from 0). Computed once, here, so nothing downstream re-derives it from the
    // window offset and queue_start_index a second time.
    // REORDER_QUEUE_ITEM: the same real-position sum, reused as ReorderTracksInQueue's
    // StartingIndex (the row's position before the move).
    size_t item_index;
    // REORDER_QUEUE_ITEM only: ReorderTracksInQueue's InsertBefore (sonos_queue_reorder_insert_
    // before) and UpdateID (the queue's own, read off the Browse that loaded it — see
    // sonos_model_t.queue_update_id).
    uint32_t insert_before;
    uint32_t update_id;
} sonos_intent_t;

// Joining a player that already follows a different coordinator takes two
// steps — leave the old group, then join the new one — and the model must
// say so rather than silently overwriting the old membership. `count` is
// 0, 1 or 2; the caller executes intents[0..count-1] in order.
typedef struct {
    sonos_intent_t intents[2];
    size_t count;
} sonos_intent_batch_t;

// Group membership, one definition. A player's group is named by its coordinator's uuid, and
// by its own uuid when that coordinator is itself or is empty (the group state has not been
// read yet — unknown, never "follows the same nobody"). Every screen that asks "do these two
// play together?" — the Group rooms door's ticks (app_nav.c), the Volume door's room list
// (app_volume_rooms.c) — calls this instead of comparing coordinator fields itself. Comparing
// `players[i].coordinator` with the anchor's *uuid* is the copy that caused the bug this pair
// exists to prevent: it is only ever true for a room that follows the anchor, so a group was
// invisible from any room that was not leading it. scripts/check-group-rule.sh is the guard.
const char *sonos_group_uuid(const sonos_player_t *p);
bool sonos_same_group(const sonos_player_t *a, const sonos_player_t *b);

// uuid invariant: every uuid this model copies (into an intent, into another
// player's coordinator, or preserved across a refresh) must already be
// NUL-terminated within its own SONOS_UUID_LEN capacity — guaranteed by
// terminate_player() after ingest. If that is ever violated, the affected
// operation refuses rather than acting on a silently truncated uuid: the
// selection falls back to index 0, and knob/tap/join/leave return NONE or an
// empty batch, exactly as they do for an out-of-range index.
//
// The full remote-control state: discovered players, the current selection,
// and a cursor into whichever browse list (favorites/playlists) is loaded.
typedef struct {
    sonos_player_t players[SONOS_MAX_PLAYERS];
    size_t player_count;
    size_t selected;  // index into players; meaningless when player_count == 0

    // Browse music (app_nav.h): favorites and playlists are two arrays, but the knob walks
    // them as one combined list, favorites first then playlists — turning past the last
    // favorite continues into the first playlist rather than stopping. `cursor` indexes that
    // combined list; sonos_model_item_count/_item_at/_list_kind_at below are the one place
    // that knows the split, so nothing else (app_nav, the heading, a row's own label) decides
    // it a second time.
    sonos_item_t favorites[SONOS_MAX_ITEMS];
    size_t favorite_count;
    sonos_item_t playlists[SONOS_MAX_ITEMS];
    size_t playlist_count;
    size_t cursor;  // index into the combined list; meaningless when its count == 0

    // The selected room's own queue (Q:0), a separate screen reached by a swipe left on Now
    // Playing — not spliced into the favorites/playlists list above (the owner: "the music has
    // its own icon - please don't mix it"). A real queue can run past SONOS_MAX_ITEMS (this
    // household's is 72 tracks), so `queue` holds one browsed window, not the whole thing:
    // `queue_start_index`/`queue_total` say where that window sits and how big the real queue
    // is (SONOS_QUEUE_TOTAL_UNKNOWN, below, until a browse answers) — "windowed without
    // pretending to hold it all". `queue_cursor` is preserved the same way `cursor` above is
    // (sonos_selection_track, sonos_selection.c), scoped to this array alone.
    sonos_item_t queue[SONOS_MAX_ITEMS];
    size_t queue_count;          // items actually held: the loaded window, <= SONOS_MAX_ITEMS
    uint32_t queue_start_index;  // that window's offset into the real queue
    uint32_t queue_total;        // backend-reported real queue size, or SONOS_QUEUE_TOTAL_UNKNOWN
    size_t queue_cursor;         // index into queue[0..queue_count); meaningless when count == 0
    // The queue's own UpdateID, as Browse reported it alongside the window that landed in
    // `queue` — ReorderTracksInQueue refuses (silently does nothing) against a stale one, so
    // the caller (app_screen.c) writes this directly whenever a fresh queue window lands,
    // the same way it writes queue_cursor directly; sonos_model_set_queue does not touch it,
    // since a window reload and a fresh UpdateID are reported by the same Browse response and
    // the caller already has both in hand there.
    uint32_t queue_update_id;
} sonos_model_t;

// Sentinel for sonos_model_set_queue()'s `total` when the backend never reported one (a failed
// browse). Same numeric value as SONOS_CTL_TOTAL_UNKNOWN (sonos_ctl_pure.h) so a caller can pass
// a real Browse TotalMatches straight through without translating between the two; defined here
// too so this pure module never has to include the ctl layer's header to use it.
#define SONOS_QUEUE_TOTAL_UNKNOWN UINT32_MAX

// Zero out a model: no players, no items, selection and cursor at 0.
void sonos_model_init(sonos_model_t *m);

// Pointer to the selected player, or NULL when there are none.
const sonos_player_t *sonos_model_selected_player(const sonos_model_t *m);

// Replace the player array with `new_players`/`new_count` (capped at
// SONOS_MAX_PLAYERS), sorted by name so list order is stable between boots.
// String fields are force-terminated on ingest.
// The current selection is preserved by uuid (sonos_selection_track, sonos_selection.h): still
// present -> follows it even if sorting moved its index, gone -> a sane neighbour, nothing
// selected before -> index 0.
void sonos_model_refresh(sonos_model_t *m, const sonos_player_t *new_players,
                          size_t new_count);

// Load a browse list (favorites or playlists) into its own array, capped at SONOS_MAX_ITEMS.
// Loading one kind never touches the other kind's array. The cursor is preserved by the
// selected row's sonos_item_t.id (sonos_selection_track, sonos_selection.h) — the same rule
// sonos_model_refresh uses for the player ring: still present -> stays there even if its index
// moved, gone -> a sane neighbour, nothing selected before -> the top.
void sonos_model_set_list(sonos_model_t *m, sonos_list_t kind,
                           const sonos_item_t *items, size_t count);

// Whether `item` is a live stream (a Sonos radio/line-in favorite): no track list, so
// AddURIToQueue on it would enqueue nothing playable. Read from the uri scheme such a favorite
// always carries (x-sonosapi-stream:, x-rincon-mp3radio:) — the one field both
// sonos_add_to_queue_commit below and the real backend's own refusal (ctl_action_add_to_queue,
// sonos_ctl_action.c) read, so the UI's "only play now" and the wire's refusal never disagree.
bool sonos_item_is_stream(const sonos_item_t *item);

// The one rule for whether `item` has anywhere to send a tap to — shared by app_nav's playable
// gate (app_nav.c) and the browse ingestion path (sonos_ctl_browse.c), which must never
// disagree on which rows are playable and which are not. A playlist (container) is played by
// its own uri (AddURIToQueue, then the room's queue); a favorite is played by pointing the
// transport straight at its own uri/meta, so its resMD (meta) is what it actually needs — a
// favorite whose DIDL entry overflowed meta has nothing to send, uri alone included.
bool sonos_item_is_playable(const sonos_item_t *item);

// Items across both lists, favorites then playlists — what the combined cursor above walks.
size_t sonos_model_item_count(const sonos_model_t *m);

// The combined list's item at `index`, or NULL when index >= sonos_model_item_count(m).
const sonos_item_t *sonos_model_item_at(const sonos_model_t *m, size_t index);

// Which kind `index` falls in. Meaningless when index >= sonos_model_item_count(m).
sonos_list_t sonos_model_list_kind_at(const sonos_model_t *m, size_t index);

// Knob step while picking a player: moves `selected` by `step`, wrapping
// around the player list. No-op on an empty system.
void sonos_knob_player(sonos_model_t *m, int step);

// Knob step while adjusting volume: clamps the selected player's volume by
// `step`, 0..100, never wrapping. Returns SONOS_INTENT_SET_VOLUME, or NONE
// on an empty system.
sonos_intent_t sonos_knob_volume(sonos_model_t *m, int step);

// Knob step while browsing the current list: moves `cursor` by `step`,
// wrapping around the list. No-op on an empty list.
void sonos_knob_list(sonos_model_t *m, int step);

// Tap: commit the cursor, i.e. play the item it points at on the selected
// player. Returns SONOS_INTENT_PLAY_ITEM, or NONE when there is no selected
// player or no items.
sonos_intent_t sonos_tap_commit(sonos_model_t *m);

// The cursor's item, added to the selected player's own queue (AddURIToQueue) rather than
// played — the owner's "add to queue" choice (app_nav.h's musik choice sheet). Returns
// SONOS_INTENT_ADD_TO_QUEUE, or NONE when there is no selected player, no items, or the cursor's
// item is a stream (sonos_item_is_stream) — a stream has no track list to enqueue, so this
// refuses rather than send a request that can't work, the same rule sonos_tap_commit's caller
// (app_nav_item_playable) already follows for a favorite with no metadata.
sonos_intent_t sonos_add_to_queue_commit(sonos_model_t *m);

// Tap on the queue screen: commit queue_cursor, i.e. seek the selected player's own queue to
// that row's real position and play it (sonos_ctl_action.c's ctl_action_play_queue_item) —
// never AddURIToQueue/SetAVTransportURI to the track's own uri, since the row is already a
// track inside a queue the room owns. Returns SONOS_INTENT_PLAY_QUEUE_ITEM with item_index set
// to the 1-based Seek TRACK_NR (queue_start_index + queue_cursor + 1), or NONE when there is no
// selected player or the queue window is empty. Deliberately ignores whatever the player's
// transport currently shows (e.g. a Sonos Radio station) — the backend always re-points the
// transport at this room's own queue before seeking, one rule rather than a guess per case.
sonos_intent_t sonos_queue_tap_commit(sonos_model_t *m);

// The real queue position (1-based Seek TRACK_NR / ReorderTracksInQueue StartingIndex) of the
// loaded window's `window_index` — queue_start_index + window_index + 1. The one place this
// sum is made; sonos_queue_tap_commit and sonos_queue_hold_commit both call it rather than
// each re-deriving it from queue_start_index a second time.
size_t sonos_queue_real_position(const sonos_model_t *m, size_t window_index);

// Hold-to-reorder, within the loaded window (app_nav_queue_hold/app_nav_knob): swaps
// queue[queue_cursor] with its neighbour in `dir` and moves queue_cursor onto it, so the
// grabbed row travels with the dial and the list reorders under it on screen. A no-op (false)
// at either edge of the loaded window — dragging past what is actually loaded is refused
// rather than paging mid-hold, which would risk losing the grab. False also on an empty queue.
bool sonos_queue_move_row(sonos_model_t *m, int dir);

// ReorderTracksInQueue's InsertBefore, in the original (pre-removal) 1-based numbering, for
// moving a row from `from_1based` to `to_1based` (both real queue positions, e.g.
// sonos_queue_real_position's own return value). The classic off-by-one in this API: moving a
// row LATER in the queue removes it first, which shifts every row after it (including the one
// it will land next to) one position earlier, so InsertBefore must be `to_1based + 1` to still
// name the right original row; moving a row EARLIER needs no such adjustment; the two
// positions equal means no move at all (the caller refuses before this is reached).
uint32_t sonos_queue_reorder_insert_before(size_t from_1based, size_t to_1based);

// Drop: commit the row dragged from the window index `origin` (where the hold grabbed it) to
// wherever queue_cursor now sits. Returns SONOS_INTENT_REORDER_QUEUE_ITEM with item_index the
// original real position, insert_before per sonos_queue_reorder_insert_before, and update_id
// from queue_update_id — or NONE when there is no selected player, either window index is out
// of range, or the row was dropped back where it started (nothing to send).
sonos_intent_t sonos_queue_hold_commit(sonos_model_t *m, size_t origin);

// Join the player at `player_index` to the selected player's group. When the
// selection itself follows someone, the group's coordinator is the join
// target, not the selection. If the joined player already follows a different
// coordinator it is first removed from that group (batch[0] = LEAVE) before
// joining the new one (batch[1] = JOIN); if it leads a group, its followers
// move with it, as they do on a real system. A player already in the target
// group, or an out-of-range index, yields an empty batch.
sonos_intent_batch_t sonos_join(sonos_model_t *m, size_t player_index);

// Remove the player at `player_index` from its group, restoring it to stand
// alone. Returns SONOS_INTENT_LEAVE, or NONE when it already stands alone
// or the index is out of range.
sonos_intent_t sonos_leave(sonos_model_t *m, size_t player_index);

// Load one browsed window of the selected room's queue: `items`/`count` (capped at
// SONOS_MAX_ITEMS) starting at `start_index`, with `total` the backend's reported real queue
// size (SONOS_QUEUE_TOTAL_UNKNOWN if it never learned one). Replaces the previous window
// outright — this is the one place the queue array/count/window position change, independent
// of favorites/playlists (sonos_model_set_list) and of each other. queue_cursor is preserved by
// the selected row's sonos_item_t.id (sonos_selection_track, sonos_selection.c), scoped to this
// window alone: still present -> stays there, gone -> a sane neighbour, nothing selected before
// -> the top. A room change calls this with the new room's window; the old window's ids are
// gone, so the cursor falls back to 0 exactly like "gone" above — no special case needed.
void sonos_model_set_queue(sonos_model_t *m, const sonos_item_t *items, size_t count,
                            uint32_t start_index, uint32_t total);
