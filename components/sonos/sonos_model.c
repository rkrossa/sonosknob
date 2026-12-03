// Pure decision layer for the kitchen Sonos remote. See sonos_model.h.
#define _POSIX_C_SOURCE 200809L  // strnlen
#include "sonos_model.h"
#include "sonos_scratch.h"
#include "sonos_selection.h"
#include "sonos_str.h"
#include <string.h>

// ── small shared helpers (factor out clamp + wrap, used by several events) ──

// Wrap `current + step` into [0, count). Assumes count > 0.
static size_t wrap_index(size_t current, int step, size_t count) {
    long n = (long)count;
    long next = ((long)current + step) % n;
    if (next < 0) { next += n; }
    return (size_t)next;
}

static uint8_t clamp_volume(int volume) {
    if (volume < 0) { return 0; }
    if (volume > 100) { return 100; }
    return (uint8_t)volume;
}

// Bounded copy between two SONOS_UUID_LEN fields. False when src has no NUL
// within its own capacity — an invariant violation (ingest always
// force-terminates via terminate_player) that must never produce a silently
// truncated uuid. Callers refuse the operation rather than act on `dst`.
static bool copy_uuid(char *dst, const char *src) {
    return sonos_copy_bounded(src, strnlen(src, SONOS_UUID_LEN), dst, SONOS_UUID_LEN);
}

// Same bounded copy, sized for a browse item's id instead of a player's uuid.
static bool copy_id(char *dst, const char *src) {
    return sonos_copy_bounded(src, strnlen(src, SONOS_ID_LEN), dst, SONOS_ID_LEN);
}

// A player stands alone when it is its own coordinator. An empty coordinator
// means the group state has not been read yet; treat that as standing alone.
static bool stands_alone(const sonos_player_t *p) {
    return p->coordinator[0] == '\0' || 0 == strcmp(p->coordinator, p->uuid);
}

// uuid of the group `p` belongs to. See sonos_model.h: the one definition of membership.
const char *sonos_group_uuid(const sonos_player_t *p) {
    return stands_alone(p) ? p->uuid : p->coordinator;
}

bool sonos_same_group(const sonos_player_t *a, const sonos_player_t *b) {
    return 0 == strcmp(sonos_group_uuid(a), sonos_group_uuid(b));
}

static sonos_intent_t none_intent(void) {
    sonos_intent_t in;
    memset(&in, 0, sizeof(in));
    in.kind = SONOS_INTENT_NONE;
    return in;
}

void sonos_model_init(sonos_model_t *m) {
    memset(m, 0, sizeof(*m));
}

const sonos_player_t *sonos_model_selected_player(const sonos_model_t *m) {
    if (m->player_count == 0 || m->selected >= m->player_count) { return NULL; }
    return &m->players[m->selected];
}

// Insertion sort by name: stable, and the array is tiny (<= SONOS_MAX_PLAYERS).
static void sort_players_by_name(sonos_player_t *players, size_t count) {
    for (size_t i = 1; i < count; i++) {
        sonos_player_t key = players[i];
        size_t j = i;
        while (j > 0 && strcmp(players[j - 1].name, key.name) > 0) {
            players[j] = players[j - 1];
            j--;
        }
        players[j] = key;
    }
}

// Force-terminate every string field of an ingested record: everything below (strcmp, the
// sort, the UI, sonos_art_url) assumes C strings. Expands SONOS_PLAYER_STR_FIELDS
// (sonos_types.h) so a field added to that one list is terminated here without this
// function needing a second, separate edit.
static void terminate_player(sonos_player_t *p) {
#define TERMINATE_FIELD(field, len) p->field[(len) - 1] = '\0';
    SONOS_PLAYER_STR_FIELDS(TERMINATE_FIELD)
#undef TERMINATE_FIELD
}

static void terminate_item(sonos_item_t *it) {
    it->id[SONOS_ID_LEN - 1] = '\0';
    it->title[SONOS_TITLE_LEN - 1] = '\0';
    it->uri[SONOS_URI_LEN - 1] = '\0';
    it->meta[SONOS_META_LEN - 1] = '\0';
    it->artist[SONOS_ARTIST_LEN - 1] = '\0';
}

// Find `uuid` in the model's CURRENT (pre-refresh) player array. Used only to carry forward a
// field a new sweep did not (yet) read; never consulted for a field the sweep did read.
static const sonos_player_t *find_current(const sonos_model_t *m, const char *uuid) {
    for (size_t i = 0; i < m->player_count; i++) {
        if (0 == strcmp(m->players[i].uuid, uuid)) { return &m->players[i]; }
    }
    return NULL;
}

// Merge one incoming player onto whatever the model already knew about that uuid: a field
// marked known this cycle replaces the old value outright (including replacing it with a
// legitimately empty/zero reading); a field not known this cycle keeps the model's previous
// value and known-ness untouched. A player with no previous entry (new to the model) keeps
// whatever the incoming data has — there is nothing earlier to fall back to.
static void merge_player(sonos_player_t *dst, const sonos_player_t *old) {
    if (!old) { return; }
    if (!dst->volume_known) { dst->volume = old->volume; dst->volume_known = old->volume_known; }
    if (!dst->muted_known) { dst->muted = old->muted; dst->muted_known = old->muted_known; }
    if (!dst->transport_known) {
        dst->playing = old->playing;
        dst->transport_known = old->transport_known;
    }
    if (!dst->track_known) {
        memcpy(dst->track_title, old->track_title, sizeof(dst->track_title));
        memcpy(dst->track_artist, old->track_artist, sizeof(dst->track_artist));
        dst->elapsed_sec = old->elapsed_sec;
        dst->duration_sec = old->duration_sec;
        dst->track_known = old->track_known;
    }
}

void sonos_model_refresh(sonos_model_t *m, const sonos_player_t *new_players,
                          size_t new_count) {
    char selected_uuid[SONOS_UUID_LEN] = {0};
    size_t selected_index = m->selected;
    bool had_selection = (m->player_count > 0 && m->selected < m->player_count);
    if (had_selection) {
        // A corrupt (unterminated) uuid can't be preserved; fall back to index 0.
        had_selection = copy_uuid(selected_uuid, m->players[m->selected].uuid);
    }

    if (new_count > SONOS_MAX_PLAYERS) { new_count = SONOS_MAX_PLAYERS; }

    // 6.8 KB, so not a local: the only caller is app_screen_on_tick on the esp_lvgl_port
    // task, whose whole stack is 7168 B. One owner, one call site, so one buffer — see
    // sonos_scratch.h and scripts/check-stack-structs.sh.
    static SONOS_SCRATCH_ATTR sonos_player_t s_merged[SONOS_MAX_PLAYERS];
    for (size_t i = 0; i < new_count; i++) {
        s_merged[i] = new_players[i];
        terminate_player(&s_merged[i]);
        merge_player(&s_merged[i], find_current(m, s_merged[i].uuid));
    }
    if (new_count > 0) { memcpy(m->players, s_merged, new_count * sizeof(sonos_player_t)); }
    m->player_count = new_count;
    sort_players_by_name(m->players, m->player_count);

    // sonos_selection_track (sonos_selection.h) is the one place a selection is tracked across
    // a reload, by identity rather than index — the browse list's cursor goes through the same
    // call in sonos_model_set_list below.
    const char *uuids[SONOS_MAX_PLAYERS];
    for (size_t i = 0; i < m->player_count; i++) { uuids[i] = m->players[i].uuid; }
    m->selected = sonos_selection_track(had_selection, selected_uuid, selected_index,
                                         uuids, m->player_count, SONOS_UUID_LEN);
}

void sonos_model_set_list(sonos_model_t *m, sonos_list_t kind,
                           const sonos_item_t *items, size_t count) {
    // Capture the cursor's identity before either array is touched: loading one kind (e.g. a
    // periodic re-browse of favorites, or playlists landing behind them) must not move a
    // selection that sits in the other kind's rows, or in a row of this kind that is still here.
    char old_id[SONOS_ID_LEN] = {0};
    size_t old_cursor = m->cursor;
    bool had_selection = old_cursor < sonos_model_item_count(m);
    if (had_selection) {
        had_selection = copy_id(old_id, sonos_model_item_at(m, old_cursor)->id);
    }

    if (count > SONOS_MAX_ITEMS) { count = SONOS_MAX_ITEMS; }
    bool is_playlists = (kind == SONOS_LIST_PLAYLISTS);
    sonos_item_t *dst = is_playlists ? m->playlists : m->favorites;
    size_t *dst_count = is_playlists ? &m->playlist_count : &m->favorite_count;
    if (count > 0) { memcpy(dst, items, count * sizeof(sonos_item_t)); }
    for (size_t i = 0; i < count; i++) {
        terminate_item(&dst[i]);
        dst[i].is_container = is_playlists;  // the one stamp both the gate and the backend read
    }
    *dst_count = count;

    // Same shared rule the player ring uses (sonos_model_refresh above), keyed on sonos_item_t.id
    // instead of a player's uuid: the combined list (favorites then playlists) is what the
    // cursor walks, so the search spans both arrays regardless of which one this call touched.
    size_t combined = sonos_model_item_count(m);
    const char *ids[SONOS_MAX_ITEMS * 2];
    for (size_t i = 0; i < combined; i++) { ids[i] = sonos_model_item_at(m, i)->id; }
    m->cursor = sonos_selection_track(had_selection, old_id, old_cursor, ids, combined,
                                       SONOS_ID_LEN);
}

size_t sonos_model_item_count(const sonos_model_t *m) {
    return m->favorite_count + m->playlist_count;
}

const sonos_item_t *sonos_model_item_at(const sonos_model_t *m, size_t index) {
    if (index < m->favorite_count) { return &m->favorites[index]; }
    index -= m->favorite_count;
    if (index < m->playlist_count) { return &m->playlists[index]; }
    return NULL;
}

sonos_list_t sonos_model_list_kind_at(const sonos_model_t *m, size_t index) {
    return (index < m->favorite_count) ? SONOS_LIST_FAVORITES : SONOS_LIST_PLAYLISTS;
}

void sonos_knob_player(sonos_model_t *m, int step) {
    if (m->player_count == 0) { return; }
    m->selected = wrap_index(m->selected, step, m->player_count);
}

sonos_intent_t sonos_knob_volume(sonos_model_t *m, int step) {
    const sonos_player_t *p = sonos_model_selected_player(m);
    if (p == NULL) { return none_intent(); }

    sonos_player_t *mp = &m->players[m->selected];
    sonos_intent_t in = none_intent();
    if (!copy_uuid(in.uuid, mp->uuid)) { return none_intent(); }

    mp->volume = clamp_volume((int)mp->volume + step);
    in.kind = SONOS_INTENT_SET_VOLUME;
    in.volume = mp->volume;
    return in;
}

void sonos_knob_list(sonos_model_t *m, int step) {
    size_t count = sonos_model_item_count(m);
    if (count == 0) { return; }
    m->cursor = wrap_index(m->cursor, step, count);
}

sonos_intent_t sonos_tap_commit(sonos_model_t *m) {
    const sonos_player_t *p = sonos_model_selected_player(m);
    if (p == NULL || sonos_model_item_count(m) == 0) { return none_intent(); }

    sonos_intent_t in = none_intent();
    if (!copy_uuid(in.uuid, p->uuid)) { return none_intent(); }
    in.kind = SONOS_INTENT_PLAY_ITEM;
    in.item_index = m->cursor;
    return in;
}

bool sonos_item_is_stream(const sonos_item_t *item) {
    if (!item) { return false; }
    static const char *const k_stream_prefixes[] = {
        "x-sonosapi-stream:", "x-rincon-mp3radio:",
    };
    for (size_t i = 0; i < sizeof(k_stream_prefixes) / sizeof(k_stream_prefixes[0]); i++) {
        size_t len = strlen(k_stream_prefixes[i]);
        if (0 == strncmp(item->uri, k_stream_prefixes[i], len)) { return true; }
    }
    return false;
}

bool sonos_item_is_playable(const sonos_item_t *item) {
    if (!item) { return false; }
    return item->is_container ? item->uri[0] != '\0' : item->meta[0] != '\0';
}

sonos_intent_t sonos_add_to_queue_commit(sonos_model_t *m) {
    const sonos_player_t *p = sonos_model_selected_player(m);
    if (p == NULL || sonos_model_item_count(m) == 0) { return none_intent(); }
    const sonos_item_t *it = sonos_model_item_at(m, m->cursor);
    if (it == NULL || sonos_item_is_stream(it)) { return none_intent(); }

    sonos_intent_t in = none_intent();
    if (!copy_uuid(in.uuid, p->uuid)) { return none_intent(); }
    in.kind = SONOS_INTENT_ADD_TO_QUEUE;
    in.item_index = m->cursor;
    return in;
}

sonos_intent_t sonos_queue_tap_commit(sonos_model_t *m) {
    const sonos_player_t *p = sonos_model_selected_player(m);
    if (p == NULL || m->queue_cursor >= m->queue_count) { return none_intent(); }

    sonos_intent_t in = none_intent();
    if (!copy_uuid(in.uuid, p->uuid)) { return none_intent(); }
    in.kind = SONOS_INTENT_PLAY_QUEUE_ITEM;
    in.item_index = sonos_queue_real_position(m, m->queue_cursor);
    return in;
}

size_t sonos_queue_real_position(const sonos_model_t *m, size_t window_index) {
    return (size_t)m->queue_start_index + window_index + 1;
}

bool sonos_queue_move_row(sonos_model_t *m, int dir) {
    if (m->queue_count == 0) { return false; }
    int step = dir >= 0 ? 1 : -1;
    long next = (long)m->queue_cursor + step;
    if (next < 0 || (size_t)next >= m->queue_count) { return false; }  // loaded window's edge

    // 1489 B: same hazard as sonos_model_refresh's merge buffer (sonos_scratch.h,
    // check-stack-structs.sh) even though this path only runs on a queue drag, not every
    // refresh.
    static SONOS_SCRATCH_ATTR sonos_item_t s_tmp;
    s_tmp = m->queue[m->queue_cursor];
    m->queue[m->queue_cursor] = m->queue[(size_t)next];
    m->queue[(size_t)next] = s_tmp;
    m->queue_cursor = (size_t)next;
    return true;
}

uint32_t sonos_queue_reorder_insert_before(size_t from_1based, size_t to_1based) {
    return (uint32_t)(to_1based > from_1based ? to_1based + 1 : to_1based);
}

sonos_intent_t sonos_queue_hold_commit(sonos_model_t *m, size_t origin) {
    const sonos_player_t *p = sonos_model_selected_player(m);
    if (p == NULL || origin >= m->queue_count || m->queue_cursor >= m->queue_count) {
        return none_intent();
    }
    size_t from = sonos_queue_real_position(m, origin);
    size_t to = sonos_queue_real_position(m, m->queue_cursor);
    if (from == to) { return none_intent(); }  // dropped back where it started

    sonos_intent_t in = none_intent();
    if (!copy_uuid(in.uuid, p->uuid)) { return none_intent(); }
    in.kind = SONOS_INTENT_REORDER_QUEUE_ITEM;
    in.item_index = from;
    in.insert_before = sonos_queue_reorder_insert_before(from, to);
    in.update_id = m->queue_update_id;
    return in;
}

// Re-point every follower of `old_coord` at `new_coord`. `new_coord` must
// already be a validated SONOS_UUID_LEN buffer (the caller's job), so the
// copy into another field of the same capacity cannot fail.
static void move_followers(sonos_model_t *m, const char *old_coord,
                            const char *new_coord) {
    for (size_t i = 0; i < m->player_count; i++) {
        if (0 == strcmp(m->players[i].coordinator, old_coord)) {
            copy_uuid(m->players[i].coordinator, new_coord);
        }
    }
}

sonos_intent_batch_t sonos_join(sonos_model_t *m, size_t player_index) {
    sonos_intent_batch_t batch = {.count = 0};
    const sonos_player_t *sel = sonos_model_selected_player(m);
    if (sel == NULL || player_index >= m->player_count) { return batch; }

    // A player joins a group's coordinator, never one of its followers, so
    // resolve the selection to the group it belongs to.
    char target[SONOS_UUID_LEN];
    if (!copy_uuid(target, sonos_group_uuid(sel))) { return batch; }

    sonos_player_t *p = &m->players[player_index];
    if (0 == strcmp(sonos_group_uuid(p), target)) { return batch; }  // already there

    char joiner[SONOS_UUID_LEN];
    if (!copy_uuid(joiner, p->uuid)) { return batch; }

    if (!stands_alone(p)) {
        batch.intents[batch.count++] = sonos_leave(m, player_index);
    }

    sonos_intent_t join = none_intent();
    join.kind = SONOS_INTENT_JOIN;
    copy_uuid(join.uuid, joiner);         // joiner/target already validated:
    copy_uuid(join.coordinator, target);  // same-capacity copy cannot fail.
    batch.intents[batch.count++] = join;

    // Sonos moves a whole group when its coordinator joins another group.
    // Leaving the followers pointing at `p` would build a coordinator chain,
    // which the real system never reports.
    move_followers(m, joiner, target);
    copy_uuid(p->coordinator, target);
    return batch;
}

sonos_intent_t sonos_leave(sonos_model_t *m, size_t player_index) {
    if (player_index >= m->player_count) { return none_intent(); }

    sonos_player_t *p = &m->players[player_index];
    if (stands_alone(p)) { return none_intent(); }

    char uuid[SONOS_UUID_LEN];
    if (!copy_uuid(uuid, p->uuid)) { return none_intent(); }

    copy_uuid(p->coordinator, uuid);  // same capacity as uuid: cannot fail

    sonos_intent_t in = none_intent();
    in.kind = SONOS_INTENT_LEAVE;
    copy_uuid(in.uuid, uuid);  // same: cannot fail
    return in;
}

void sonos_model_set_queue(sonos_model_t *m, const sonos_item_t *items, size_t count,
                            uint32_t start_index, uint32_t total) {
    // Same shared rule as sonos_model_set_list, scoped to this array alone: capture the
    // cursor's identity before the window is replaced, re-resolve it after.
    char old_id[SONOS_ID_LEN] = {0};
    bool had_selection = m->queue_cursor < m->queue_count;
    if (had_selection) {
        had_selection = copy_id(old_id, m->queue[m->queue_cursor].id);
    }

    if (count > SONOS_MAX_ITEMS) { count = SONOS_MAX_ITEMS; }
    if (count > 0) { memcpy(m->queue, items, count * sizeof(sonos_item_t)); }
    for (size_t i = 0; i < count; i++) {
        terminate_item(&m->queue[i]);
        m->queue[i].is_container = false;  // a queue entry is a track, never a container
    }
    m->queue_count = count;
    m->queue_start_index = start_index;
    m->queue_total = total;

    const char *ids[SONOS_MAX_ITEMS];
    for (size_t i = 0; i < m->queue_count; i++) { ids[i] = m->queue[i].id; }
    m->queue_cursor = sonos_selection_track(had_selection, old_id, m->queue_cursor, ids,
                                             m->queue_count, SONOS_ID_LEN);
}
