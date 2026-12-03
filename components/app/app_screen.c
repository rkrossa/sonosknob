// app_screen.c — see app_screen.h. Four lv_screen objects, swapped with no slide (a tap always
// goes one level deeper or the back arrow/idle takes it back, never sideways): app_nav decides,
// this file only renders + collects knob/tap/door/back and fires the resulting intents at
// sonos_ctl — a non-blocking, fire-and-forget call per sonos_ctl.h, so making it from here (the
// LVGL task) is safe.
#include "app_screen.h"
#include "app_position.h"
#include "app_volume.h"
#include "app_screen_now_playing.h"
#include "app_screen_musik.h"
#include "app_screen_group_rooms.h"
#include "app_screen_queue.h"
#include "app_queue_text.h"
#include "app_screen_volume.h"
#include "app_volume_rooms.h"
#include "app_room_overlay.h"
#include "app_room_overlay_text.h"
#include "app_musik_choice_overlay.h"
#include "app_screen_provision.h"
#include "app_demo_gate.h"
#include "app_list_load_state.h"
#include "power_idle_sleep.h"
#include "ui.h"
#include "provision.h"
#include "app_musik_art.h"
#include "app_list_scroll.h"
#include "app_musik_browse_gate.h"
#include "sonos_ctl.h"
#include "sonos_room_persist.h"
#include "haptic.h"
#include "tokens.h"
#include "esp_attr.h"
#include "esp_timer.h"
#include "nvs.h"
#include <stdio.h>
#include <string.h>

static app_nav_state_t *s_nav;
static lv_obj_t *s_screen[APP_SURFACE_COUNT];

// Set by request_fresh_data(MUSIK), cleared once the favorites browse it queued has landed and
// the playlists browse has been queued behind it — see request_fresh_data's own comment.
static bool s_musik_want_playlists;

// Whether an answer has ever landed for each list surface (app_list_load_state.h's `loaded`):
// set the moment its response lands in app_screen_on_tick, even an empty one — the model's own
// item/queue counts cannot tell LOADING from EMPTY apart on their own, since both read zero.
// MUSIK needs both halves of its combined list landed (favorites then playlists, queued behind
// each other — see request_fresh_data), or a household with only playlists would flash "No
// favorites" the instant the (empty) favorites browse lands and before playlists is even asked.
//
// Musik's own pair is never reset back to false once set: start_musik_browse() runs again every
// time Musik becomes current (and on the periodic full refresh while it is current), and a
// re-browse must refresh the list in place, not say LOADING over rows already held from a
// previous answer (genuinely never-loaded still reads LOADING, from these two starting false).
// The queue is reset on every fresh browse instead (request_fresh_data's QUEUE case) — a room
// switch's queue has nothing in common with the previous room's, so there is no "in place" to
// hold onto the way Musik's own list (the same household, re-browsed) has.
static bool s_musik_favorites_loaded, s_musik_playlists_loaded;
static bool s_queue_loaded;

// README item 9's cold-boot gap: whether the household-landed path (app_screen_on_tick's
// poll_players branch) has already started the favorites/playlists chain once, so a later
// landing (every discovery/refresh) never re-browses on top of Musik's own per-entry fetch —
// see app_musik_browse_gate.h.
static bool s_musik_browse_started;

static const char *const SURFACE_NAME[APP_SURFACE_COUNT] = {
    "home", "musik", "group", "queue", "volume", "provision",
};

// sonos_ctl fills these on every tick. 25 KB of sonos_item_t cannot live on the LVGL task's
// 7 KB stack, and they are cold between ticks, so they are static and in PSRAM.
EXT_RAM_BSS_ATTR static sonos_player_t s_poll_players[SONOS_MAX_PLAYERS];
EXT_RAM_BSS_ATTR static sonos_item_t   s_poll_items[SONOS_MAX_ITEMS];

// Now Playing's progress bar, run locally between refreshes (app_position.h). Keyed off
// track identity, not room — a room switch is handled explicitly in sync_position() below.
static app_position_t s_position;
static char s_position_uuid[SONOS_UUID_LEN];

// Now Playing's volume number/ring, run locally so a poll in flight when a turn began can
// never overwrite it (app_volume.h). Keyed off the room the same way s_position is.
static app_volume_t s_volume;
static char s_volume_uuid[SONOS_UUID_LEN];

// The Volume screen's own rooms (app_screen_volume.h), one app_volume_t per listed room — the
// same turn/echo rule as s_volume above, run once per room instead of growing a second copy of
// it. Keyed by uuid the same way, one slot per app_nav_state_t.vol_rooms entry.
static app_volume_t s_vol_rooms[SONOS_MAX_PLAYERS];
static char s_vol_rooms_uuid[SONOS_MAX_PLAYERS][SONOS_UUID_LEN];

// HOME's empty-state Demo button gate (app_demo_gate.h): whether "No speakers" has held long
// enough to offer it, re-evaluated once per tick against the model's own player count.
static app_demo_gate_t s_demo_gate;
static bool s_demo_offer;

// HOME's own "Set up" button offer (app_nav_home_qr_offer): true from the cold boot's first
// sweep (no need to wait out a discovery that's going to fail on the wrong network) through an
// answer that comes back empty, false only while waking from sleep (the model is already known).
// No gate of its own — see app_nav.h. Does nothing to the AP by itself; only the button's own
// press (app_screen_on_setup_door) does that.
static bool s_setup_offer;

// Whether a discover answer has landed at least once since boot — app_list_load_state.h's
// `loaded` for the household itself. `!s_waking` alone (README item 5's post-wake proxy) reads
// true from the moment this file starts, before the very first sweep has had a chance to
// answer, which would call an empty household before it is actually known to be one; this is
// what keeps that window LOADING instead.
static bool s_household_loaded;

// Provisioning's own Demo offer: the same app_demo_gate.h rule, reused rather than a second
// timer, ticked against how long APP_SURFACE_PROVISION has been current instead of how long the
// household has read empty — covers both ways a knob ends up showing the QR (no credentials
// ever stored, and stored credentials whose network keeps failing to join; provision_init()
// reaches APP_SURFACE_PROVISION the same way either time, so one gate on that surface covers
// both without telling them apart).
static app_demo_gate_t s_provision_demo_gate;

// README item 8: remember the selected room across a repower. "room" NVS namespace, "uuid" key
// — sonos_room_persist.h decides *when* a write is due, this file only does the NVS read/write
// and the post-discovery re-select, once, the first time discovery returns any player at all.
#define ROOM_PERSIST_NVS_NAMESPACE "room"
#define ROOM_PERSIST_NVS_KEY "uuid"
static sonos_room_persist_t s_room_persist;
static bool s_room_reselect_pending = true;

// README item 5: true from the moment a dark-level wake needs a fresh poll until the next
// sonos_ctl_poll_players() lands (app_screen_on_tick, below) — feeds app_list_load_state()'s
// `loaded` as its negation, so Now Playing's empty state reads LOADING ("Waking up…") instead
// of EMPTY ("No speakers") for that one window (app_now_playing_visibility.h).
static bool s_waking;

static bool room_persist_load(char *out, size_t cap) {
    nvs_handle_t h;
    if (nvs_open(ROOM_PERSIST_NVS_NAMESPACE, NVS_READONLY, &h) != ESP_OK) { return false; }
    esp_err_t err = nvs_get_str(h, ROOM_PERSIST_NVS_KEY, out, &cap);
    nvs_close(h);
    return err == ESP_OK && out[0] != '\0';
}

static void room_persist_save(const char *uuid) {
    nvs_handle_t h;
    if (nvs_open(ROOM_PERSIST_NVS_NAMESPACE, NVS_READWRITE, &h) != ESP_OK) { return; }
    nvs_set_str(h, ROOM_PERSIST_NVS_KEY, uuid);
    nvs_commit(h);
    nvs_close(h);
}

// Runs once, the first time discovery returns at least one player: if the stored uuid is among
// them, that is the selection (overriding sonos_model_refresh's own default of index 0 for a
// fresh model) and sonos_room_persist_confirm() marks it a real choice, so room_persist_tick may
// write it back out again once something actually changes. Gone from the household so far —
// maybe it is truly gone, maybe discovery is just slow and it hasn't answered SSDP yet — index 0
// stands as the on-screen selection exactly as it already did before this landed, but stays
// unconfirmed: sonos_room_persist_tick() refuses to write it over the stored uuid, since this is
// the firmware's own guess, not a choice (README item 8's regression: an incomplete first sweep
// must never overwrite the owner's real pick).
static void room_persist_reselect(void) {
    s_room_reselect_pending = false;
    if (!s_room_persist.has_stored) { return; }
    for (size_t i = 0; i < s_nav->model.player_count; i++) {
        if (0 == strcmp(s_nav->model.players[i].uuid, s_room_persist.stored_uuid)) {
            s_nav->model.selected = i;
            sonos_room_persist_confirm(&s_room_persist);
            return;
        }
    }
}

// Every tick, after the model's selection for this tick is settled: debounce the write per
// sonos_room_persist.h, independent of whether this tick's poll actually refreshed anything.
static void room_persist_tick(void) {
    const sonos_player_t *p = sonos_model_selected_player(&s_nav->model);
    char out[SONOS_UUID_LEN];
    if (sonos_room_persist_tick(&s_room_persist, p ? p->uuid : NULL,
                                 (uint32_t)(esp_timer_get_time() / 1000), out, sizeof(out))) {
        room_persist_save(out);
    }
}

// Every real input (knob, tap, door, …) calls this first — the one choke point hardware input
// and testctl injection both already share. Resets the idle clock and decides whether the
// caller must only have woken/lit the display, never also act (idle-dim-sleep spec, "Dim
// changes the brightness and nothing else... Swallowing an input is only correct once the
// display is fully dark"). Two sources of swallow: power_idle_sleep_consume_wake_swallow()'s
// one-shot battery-wake latch (by the time this call lands the level has already snapped back
// to LIT, so power_idle_swallows_input() alone can't see it), and power_idle_swallows_input()
// itself for the cable-dark case, where the level is still DARK and the two kinds part company.
// `kind` is which gesture this call-site is — the caller knows, this function must not guess.
static bool gate_input(power_idle_input_kind_t kind) {
    bool wake_swallow = power_idle_sleep_consume_wake_swallow();
    bool level_swallow = power_idle_swallows_input(power_idle_sleep_level(),
                                                    power_idle_sleep_on_cable(), kind);
    power_idle_sleep_notify_input();
    return wake_swallow || level_swallow;
}

// ---- execute intents decided by app_nav (fire-and-forget: see sonos_ctl.h) ----

static void execute(const sonos_intent_t *in) {
    switch (in->kind) {
    case SONOS_INTENT_SET_VOLUME: sonos_ctl_set_volume(in->uuid, in->volume); break;
    case SONOS_INTENT_PLAY_ITEM: {
        const sonos_item_t *it = sonos_model_item_at(&s_nav->model, in->item_index);
        if (it) sonos_ctl_play_item(in->uuid, it);
        break;
    }
    case SONOS_INTENT_ADD_TO_QUEUE: {
        const sonos_item_t *it = sonos_model_item_at(&s_nav->model, in->item_index);
        if (it) sonos_ctl_add_to_queue(in->uuid, it);
        break;
    }
    case SONOS_INTENT_PLAY_QUEUE_ITEM:
        sonos_ctl_play_queue_item(in->uuid, (uint32_t)in->item_index);
        break;
    case SONOS_INTENT_REORDER_QUEUE_ITEM:
        sonos_ctl_reorder_queue_item(in->uuid, (uint32_t)in->item_index, in->insert_before,
                                      in->update_id);
        break;
    case SONOS_INTENT_JOIN:  sonos_ctl_join(in->uuid, in->coordinator); break;
    case SONOS_INTENT_LEAVE: sonos_ctl_leave(in->uuid); break;
    case SONOS_INTENT_PAUSE:  sonos_ctl_pause(in->uuid); break;
    case SONOS_INTENT_RESUME: sonos_ctl_resume(in->uuid); break;
    case SONOS_INTENT_NEXT:   sonos_ctl_next(in->uuid); break;
    case SONOS_INTENT_PREV:   sonos_ctl_prev(in->uuid); break;
    default: break;
    }
}

static void execute_batch(const sonos_intent_batch_t *b) {
    for (size_t i = 0; i < b->count; i++) execute(&b->intents[i]);
}

// Starts the favorites-then-playlists browse chain (README item 9). Playlists are requested
// once the favorites browse lands (app_screen_on_tick), not here: the backend has one in-flight
// browse slot (sonos_ctl_poll_list), so queueing both at once would let the second overwrite the
// first before it is ever polled. Two callers, not two rules: request_fresh_data() below (Musik
// becoming current) and app_screen_on_tick's household-landed branch (so the list is already
// warm the first time Musik is ever opened, and app_musik_art_sweep() has something to work on
// before that — see sweep_musik_art's own doc).
// Does NOT clear s_musik_favorites_loaded/s_musik_playlists_loaded: a re-browse (Musik reopened,
// or its own periodic full refresh) must refresh the list in place, still showing whatever rows
// are already held until the fresh answer actually lands and overwrites the model — see the
// flags' own comment above.
static void start_musik_browse(void) {
    s_musik_want_playlists = true;
    sonos_ctl_browse(SONOS_LIST_FAVORITES, NULL);
}

// A surface asks sonos_ctl for fresh remote data the moment it becomes current.
static void request_fresh_data(app_surface_t surface) {
    switch (surface) {
    case APP_SURFACE_HOME:
    case APP_SURFACE_GROUP:
    case APP_SURFACE_VOLUME: sonos_ctl_discover(); break;
    case APP_SURFACE_MUSIK: start_musik_browse(); break;
    case APP_SURFACE_QUEUE: {
        const sonos_player_t *p = sonos_model_selected_player(&s_nav->model);
        if (p) {
            s_queue_loaded = false;
            sonos_ctl_browse_window(SONOS_LIST_QUEUE, p->uuid, 0);
        }
        break;
    }
    default: break;
    }
}

// ---- rendering ----

// HOME is the Now Playing floor (Figma screen 1): model.selected's transport + volume. The
// room-picking ring that used to live here, app_screen_home.c, is deleted; app_room_icon.c
// lives on, shared with the room overlay. CONTROL/GRUPPE (the tap-a-room-then-pick-a-door
// spine, and app_ring.c with them) went the same way, in git history.
// A fresh refresh landed (sonos_ctl_poll_players fired): re-sync the local position clock. A
// room switch (not just a track change within the same room) also resets it outright — easing
// from one room's elapsed time into another's would be nonsense.
static void sync_position(void) {
    const sonos_player_t *p = sonos_model_selected_player(&s_nav->model);
    if (!p) { return; }
    if (0 != strcmp(p->uuid, s_position_uuid)) {
        app_position_init(&s_position);
        snprintf(s_position_uuid, sizeof(s_position_uuid), "%s", p->uuid);
    }
    app_position_sync(&s_position, p->track_title, p->elapsed_sec, p->duration_sec, p->playing);
}

// Reconciles app_volume's local state against the model's own idea of the selected player's
// volume (app_volume.h): a room switch adopts it outright; otherwise it is a poll reading,
// filtered through the turn/echo rules. Written back into the model so the next knob detent
// (sonos_knob_volume, components/sonos, not editable from here) steps from the value this
// decided to trust rather than a stale one a filtered-out poll would otherwise have left
// behind. Run every tick (not just when a fresh poll lands) so a room switch is picked up
// immediately, before the new room's first poll.
static void sync_volume(void) {
    size_t idx = s_nav->model.selected;
    if (idx >= s_nav->model.player_count) { return; }
    sonos_player_t *p = &s_nav->model.players[idx];
    if (0 != strcmp(p->uuid, s_volume_uuid)) {
        app_volume_reset(&s_volume, p->volume);
        snprintf(s_volume_uuid, sizeof(s_volume_uuid), "%s", p->uuid);
    } else {
        app_volume_poll(&s_volume, p->volume);
    }
    p->volume = app_volume_display(&s_volume);
}

// Same reconciliation as sync_volume() above, run once per room the Volume screen currently
// lists (s_nav->vol_rooms) instead of once for model.selected alone. A no-op when the screen
// has never been opened (vol_room_count == 0).
static void sync_volume_rooms(void) {
    for (size_t i = 0; i < s_nav->vol_room_count; i++) {
        size_t idx = s_nav->vol_rooms[i];
        if (idx >= s_nav->model.player_count) { continue; }
        sonos_player_t *p = &s_nav->model.players[idx];
        if (0 != strcmp(p->uuid, s_vol_rooms_uuid[i])) {
            app_volume_reset(&s_vol_rooms[i], p->volume);
            snprintf(s_vol_rooms_uuid[i], SONOS_UUID_LEN, "%s", p->uuid);
        } else {
            app_volume_poll(&s_vol_rooms[i], p->volume);
        }
        p->volume = app_volume_display(&s_vol_rooms[i]);
    }
}

static void render_home(void) {
    const sonos_player_t *p = sonos_model_selected_player(&s_nav->model);
    app_now_playing_t np = {
        .player_count = s_nav->model.player_count,
        .room = p ? p->name : NULL,
        .playing = p && p->playing,
        .track_title = p ? p->track_title : "",
        .track_artist = p ? p->track_artist : "",
        .elapsed_sec = p ? app_position_display_sec(&s_position) : 0,
        .duration_sec = p ? p->duration_sec : 0,
        .volume = p ? app_volume_display(&s_volume) : 0,
        .demo_offer = s_demo_offer,
        .setup_offer = s_setup_offer,
        .empty_state = app_list_load_state(s_household_loaded && !s_waking,
                                            s_nav->model.player_count),
        .waking = s_waking,
        .demo_active = sonos_ctl_demo_active(),
    };
    app_screen_now_playing_set(&np);
}

// Cap: favorites and playlists are now one combined list (sonos_model_item_count), up to
// two SONOS_MAX_ITEMS-sized arrays' worth.
#define MUSIK_COMBINED_CAP (2 * SONOS_MAX_ITEMS)

// README item 9: one rule — feed app_musik_art_sweep() the WHOLE list in fetch-priority order
// (app_list_scroll_fetch_order: the window app_list_scroll.h is currently showing first, then
// everything else as backlog) so a sweep of the list can never starve the rows actually on
// screen. Called from render_musik() below (covers entering Musik and every redraw while it
// stays current) and again from app_screen_on_tick's poll-players landing (covers discovery/
// wake completing the household even while a different screen is current) — see
// app_musik_art.h's own doc for why one function from two call sites is enough.
// Shared by every windowed list's art sweep (README item 9, this task's queue-art addition):
// builds the fetch-priority order over `uris[0..n)` — the `visible`-row window at the cursor
// first when `window_active` (this screen is the one currently on glass, so it has a real
// window to protect), otherwise plain list order — and hands it to app_musik_art_sweep. One
// rule, one cache, one fetch worker for every list screen; `order`/`ordered` are the caller's
// own scratch arrays, sized for its own list's cap.
static void sweep_list_art(const char *const *uris, size_t n, size_t cursor, size_t visible,
                            bool window_active, const char *player_ip,
                            size_t *order, size_t cap, const char **ordered) {
    size_t offset = window_active ? app_list_scroll_offset(cursor, n, visible) : 0;
    size_t win = window_active ? visible : 0;
    size_t ordered_n = app_list_scroll_fetch_order(n, offset, win, order, cap);
    for (size_t i = 0; i < ordered_n; i++) { ordered[i] = uris[order[i]]; }
    app_musik_art_sweep(ordered, ordered_n, player_ip);
}

static void sweep_musik_art(void) {
    static size_t order[MUSIK_COMBINED_CAP];
    static const char *uris[MUSIK_COMBINED_CAP];
    static const char *ordered_uris[MUSIK_COMBINED_CAP];
    size_t n = sonos_model_item_count(&s_nav->model);
    if (n > MUSIK_COMBINED_CAP) { n = MUSIK_COMBINED_CAP; }
    const sonos_player_t *p = sonos_model_selected_player(&s_nav->model);
    if (n == 0 || !p) { return; }  // list not loaded yet, or no player: nothing to fetch for

    for (size_t i = 0; i < n; i++) { uris[i] = sonos_model_item_at(&s_nav->model, i)->art_uri; }
    sweep_list_art(uris, n, s_nav->model.cursor, APP_SCREEN_MUSIK_VISIBLE,
                   s_nav->surface == APP_SURFACE_MUSIK, p->ip, order, MUSIK_COMBINED_CAP,
                   ordered_uris);
}

static void render_musik(void) {
    static const char *titles[MUSIK_COMBINED_CAP];
    static bool playable[MUSIK_COMBINED_CAP];
    static bool is_favorite[MUSIK_COMBINED_CAP];
    static const lv_image_dsc_t *art[MUSIK_COMBINED_CAP];
    size_t n = sonos_model_item_count(&s_nav->model);
    if (n > MUSIK_COMBINED_CAP) { n = MUSIK_COMBINED_CAP; }
    const sonos_player_t *p = sonos_model_selected_player(&s_nav->model);
    size_t offset = app_list_scroll_offset(s_nav->model.cursor, n, APP_SCREEN_MUSIK_VISIBLE);
    for (size_t i = 0; i < n; i++) {
        titles[i] = sonos_model_item_at(&s_nav->model, i)->title;
        playable[i] = app_nav_item_playable(s_nav, i);
        is_favorite[i] = sonos_model_list_kind_at(&s_nav->model, i) == SONOS_LIST_FAVORITES;
        bool visible = p && app_list_scroll_row_visible(i, offset, APP_SCREEN_MUSIK_VISIBLE);
        art[i] = visible
                     ? app_musik_art_lookup(sonos_model_item_at(&s_nav->model, i)->art_uri)
                     : NULL;
    }
    sweep_musik_art();
    bool loaded = s_musik_favorites_loaded && s_musik_playlists_loaded;
    app_screen_musik_set(app_list_load_state(loaded, n), titles, playable, is_favorite, art, n,
                          s_nav->model.cursor, p ? p->name : NULL);
}

// The room overlay: separate from render_current() below — it sits on lv_layer_top() over
// whatever surface is current (always HOME in practice; app_nav_room_toggle only opens it
// there), so it is redrawn on its own whenever the cursor or model changes.
static void render_room_overlay(void) {
    static const sonos_player_t *players[SONOS_MAX_PLAYERS];
    size_t n = s_nav->model.player_count;
    for (size_t i = 0; i < n; i++) players[i] = &s_nav->model.players[i];
    // Before the first detent, room_ms counts toward APP_NAV_ROOM_DISMISS_MS and the quiet
    // line/bar show that countdown; once room_turned, room_ms is the dwell-commit clock
    // instead (APP_NAV_ROOM_COMMIT_MS) and the same line/bar switch to naming and timing that
    // commit — app_room_overlay_set() reads room_ms either way, never a second copy of it.
    bool show_dismiss = !s_nav->room_turned;
    uint32_t seconds_left =
        app_room_overlay_seconds_left(s_nav->room_ms, APP_NAV_ROOM_DISMISS_MS);
    app_room_overlay_set(players, n, s_nav->room_cursor, s_nav->model.selected, show_dismiss,
                          seconds_left, s_nav->room_ms);
}

// The MUSIK choice sheet: same lv_layer_top() pattern as render_room_overlay above, redrawn
// whenever it is open. The row it is about is model.cursor, frozen while the sheet is open
// (app_nav_knob routes the dial to musik_choice_cursor instead, see app_nav.h).
static void render_musik_choice_overlay(void) {
    const sonos_item_t *it = sonos_model_item_at(&s_nav->model, s_nav->model.cursor);
    app_musik_choice_overlay_set(it ? it->title : "", app_nav_item_queueable(s_nav, s_nav->model.cursor),
                                  s_nav->musik_choice_cursor);
}

// Group rooms: one row per room (including the anchor itself, always ticked and locked — see
// app_nav_group_rooms_toggle_row). Nothing is skipped: "one row per room" per
// app_screen_group_rooms.h.
static void render_group_rooms(void) {
    static const char *names[SONOS_MAX_PLAYERS];
    size_t n = s_nav->model.player_count;
    for (size_t i = 0; i < n; i++) names[i] = s_nav->model.players[i].name;
    app_screen_group_rooms_set(names, s_nav->rooms_ticked, n, s_nav->rooms_cursor,
                                app_nav_group_rooms_count(s_nav));
}

// The queue's own art sweep: same app_musik_art_lookup()/app_musik_art_sweep() pair as Musik,
// one cache and one fetch worker for both screens (this task) — windowed by the queue's own
// cursor/visible count (APP_SCREEN_QUEUE_VISIBLE), never Musik's.
static void sweep_queue_art(void) {
    static size_t order[SONOS_MAX_ITEMS];
    static const char *uris[SONOS_MAX_ITEMS];
    static const char *ordered_uris[SONOS_MAX_ITEMS];
    size_t n = s_nav->model.queue_count;
    const sonos_player_t *p = sonos_model_selected_player(&s_nav->model);
    if (n == 0 || !p) { return; }

    for (size_t i = 0; i < n; i++) { uris[i] = s_nav->model.queue[i].art_uri; }
    sweep_list_art(uris, n, s_nav->model.queue_cursor, APP_SCREEN_QUEUE_VISIBLE,
                   s_nav->surface == APP_SURFACE_QUEUE, p->ip, order, SONOS_MAX_ITEMS,
                   ordered_uris);
}

// The queue's own screen (app_screen_queue.h) — never spliced into render_musik's favorites/
// playlists list (the owner: "the music has its own icon - please don't mix it").
static void render_queue(void) {
    static const char *titles[SONOS_MAX_ITEMS];
    static const char *second_lines[SONOS_MAX_ITEMS];
    static const lv_image_dsc_t *art[SONOS_MAX_ITEMS];
    size_t n = s_nav->model.queue_count;
    const sonos_player_t *p = sonos_model_selected_player(&s_nav->model);
    size_t offset = app_list_scroll_offset(s_nav->model.queue_cursor, n, APP_SCREEN_QUEUE_VISIBLE);
    for (size_t i = 0; i < n; i++) {
        const sonos_item_t *it = &s_nav->model.queue[i];
        titles[i] = it->title;
        second_lines[i] = app_queue_row_subtitle(it->artist);
        bool visible = p && app_list_scroll_row_visible(i, offset, APP_SCREEN_QUEUE_VISIBLE);
        art[i] = visible ? app_musik_art_lookup(it->art_uri) : NULL;
    }
    sweep_queue_art();
    app_screen_queue_set(app_list_load_state(s_queue_loaded, n), titles, second_lines, art, n,
                          s_nav->model.queue_cursor, p ? p->name : NULL, p && p->playing,
                          s_nav->queue_held);
}

// Volume: the whole-group row plus one row per room in the selected room's own group
// (s_nav->vol_rooms, built by app_nav_door_volume). Each room's volume goes through its own
// echo-armed app_volume_t (sync_volume_rooms above) the same way HOME's does, before it is
// shown or used for the whole-group row's own number.
static void render_volume(void) {
    static const char *names[SONOS_MAX_PLAYERS];
    static char descriptors_buf[SONOS_MAX_PLAYERS][40];
    static const char *descriptors[SONOS_MAX_PLAYERS];
    static uint8_t volumes[SONOS_MAX_PLAYERS];

    size_t n = s_nav->vol_room_count;
    for (size_t i = 0; i < n; i++) {
        const sonos_player_t *p = &s_nav->model.players[s_nav->vol_rooms[i]];
        names[i] = p->name;
        app_room_overlay_line2(p, descriptors_buf[i], sizeof(descriptors_buf[i]));
        descriptors[i] = descriptors_buf[i];
        volumes[i] = p->volume;
    }

    size_t coord_slot = app_volume_rooms_coordinator_slot(s_nav->model.players, s_nav->vol_rooms, n);
    uint8_t group_volume = coord_slot < n ? volumes[coord_slot] : 0;
    const char *target_name = (!s_nav->vol_is_group && s_nav->vol_target < n)
        ? names[s_nav->vol_target] : NULL;

    app_screen_volume_set(names, descriptors, volumes, n, group_volume, s_nav->vol_is_group,
                          s_nav->vol_target, target_name);
}

static void render_current(void) {
    switch (s_nav->surface) {
    case APP_SURFACE_HOME:    render_home(); break;
    case APP_SURFACE_MUSIK:   render_musik(); break;
    case APP_SURFACE_GROUP:   render_group_rooms(); break;
    case APP_SURFACE_QUEUE:   render_queue(); break;
    case APP_SURFACE_VOLUME:  render_volume(); break;
    default: break;
    }
}

static void show_surface(void) {
    lv_screen_load(s_screen[s_nav->surface]);
    render_current();
}

// ---- inputs ----

void app_screen_on_knob(int dir) {
    if (gate_input(POWER_IDLE_INPUT_DETENT)) return;
    // PROVISION has nothing for the dial to do (the QR survives a turn; app_nav_knob's own
    // default case and render_current()'s own default case are both already no-ops for it).
    if (s_nav->surface == APP_SURFACE_VOLUME) {
        app_volume_turn_batch_t b = app_nav_volume_knob(s_nav, dir);
        for (size_t i = 0; i < b.count; i++) execute(&b.intents[i]);
        // Arm the local echo state for every room this turn actually touched — the same rule
        // app_volume_knob() already is, run once per room instead of a second copy of it.
        for (size_t i = 0; i < s_nav->vol_room_count; i++) {
            if (!s_nav->vol_is_group && i != s_nav->vol_target) { continue; }
            size_t idx = s_nav->vol_rooms[i];
            app_volume_knob(&s_vol_rooms[i], s_nav->model.players[idx].volume);
        }
        render_current();
        return;
    }
    sonos_intent_batch_t b = app_nav_knob(s_nav, dir);
    execute_batch(&b);
    for (size_t i = 0; i < b.count; i++) {
        if (b.intents[i].kind == SONOS_INTENT_SET_VOLUME) {
            app_volume_knob(&s_volume, b.intents[i].volume);
        }
    }
    // The detent already gives its own mechanical feel; a buzz on top of every one is noise,
    // not feedback. Rotation stays silent.
    if (s_nav->room_open) render_room_overlay();
    else if (s_nav->musik_choice_open) render_musik_choice_overlay();
    else render_current();
}

void app_screen_on_tap(void) {
    if (gate_input(POWER_IDLE_INPUT_TAP)) return;
    // PROVISION's only touch target, the Demo offer, is its own clickable widget (on_provision_
    // demo below) — nothing for this generic screen-wide tap to do there.
    // The overlay is modal (lv_layer_top() intercepts every real touch while it is up); this
    // generic screen-wide tap only still fires for testctl's "tap", which has no coordinate of
    // its own — map it to the same thing a physical tap inside the sheet does.
    if (s_nav->room_open) { app_screen_on_room_commit_cursor(); return; }

    app_surface_t before = s_nav->surface;
    bool choice_was_open = s_nav->musik_choice_open;
    sonos_intent_batch_t b = app_nav_tap(s_nav);
    execute_batch(&b);
    bool choice_changed = s_nav->musik_choice_open != choice_was_open;
    // A tap that decided nothing (no speakers, no other player to group) is not a commit and
    // must stay silent, or the click stops meaning "that worked" — opening/closing the choice
    // sheet is a real change too, even though it sends no intent of its own.
    if (b.count > 0 || s_nav->surface != before || choice_changed) haptic_click();
    if (s_nav->surface != before) { request_fresh_data(s_nav->surface); show_surface(); }
    else render_current();
    if (choice_changed) {
        if (s_nav->musik_choice_open) render_musik_choice_overlay();
        app_musik_choice_overlay_show(s_nav->musik_choice_open);
    }
}

// ---- Now Playing's own touch targets (HOME's generic tap is a no-op; see app_nav.h) ----

void app_screen_on_play_pause(void) {
    if (gate_input(POWER_IDLE_INPUT_TAP)) return;
    sonos_intent_batch_t b = app_nav_play_pause(s_nav);
    execute_batch(&b);
    if (b.count > 0) haptic_click();
    render_current();
}

static void on_track(int dir) {
    if (gate_input(POWER_IDLE_INPUT_TAP)) return;
    sonos_intent_batch_t b = app_nav_track(s_nav, dir);
    execute_batch(&b);
    if (b.count > 0) haptic_click();
}

void app_screen_on_track_prev(void) { on_track(-1); }
void app_screen_on_track_next(void) { on_track(+1); }

// Music door: the target screen doesn't exist yet. app_nav_stub only resets the idle clock —
// no haptic, nothing changed to confirm. (Volumes door now has a real handler, below.)
void app_screen_on_stub(void) { if (gate_input(POWER_IDLE_INPUT_TAP)) return; app_nav_stub(s_nav); }

// The one entry point every Demo offer calls: switch the backend to its fake household, then
// kick a discover so those rooms land on the next poll. sonos_ctl_demo_enable() is one-way (no
// un-demo this side of a reboot) — a real network or a real player turning up later never
// un-does it, same as the household staying silent never did.
static void enter_demo(void) {
    sonos_ctl_demo_enable();
    sonos_ctl_discover();
    haptic_click();
}

// Empty state's Demo button (app_demo_gate.h).
void app_screen_on_demo(void) {
    if (gate_input(POWER_IDLE_INPUT_TAP)) return;
    enter_demo();
}

// PROVISION's own Demo offer (app_screen_provision.h, s_provision_demo_gate above). Unlike
// HOME's button, the AP is still up here and app_nav_provision_sync() reasserts
// APP_SURFACE_PROVISION every tick for as long as provision_is_active() says so — so entering
// demo must also tear the AP down (provision_stop(), the same call a phone's successful POST
// /join already makes — one function, two trigger points) before the next tick's sync, or the
// fake household would never reach the glass. The tick's own should-be-up backstop (above) would
// eventually catch a forgotten call here too, but only up to a tick late — not soon enough to
// beat this same tick's sync back onto PROVISION, so this call stays.

void app_screen_on_provision_demo(void) {
    if (gate_input(POWER_IDLE_INPUT_TAP)) return;
    provision_stop();
    enter_demo();
}

static void enter(app_surface_t surface) {
    request_fresh_data(surface);
    show_surface();
}

// HOME's own "Set up" door (app_nav_door_provision): pressing it is what brings the AP up, not
// the button's mere appearance (provision_start() is idempotent — a no-op if already starting or
// active, provision.h) — the screen itself does not draw a scannable QR until provision_is_
// active() confirms it, see app_screen_provision_tick()'s `starting`.
void app_screen_on_setup_door(void) {
    if (gate_input(POWER_IDLE_INPUT_TAP)) return;
    app_surface_t before = s_nav->surface;
    app_nav_door_provision(s_nav);
    if (s_nav->surface == before) return;
    haptic_click();
    provision_start();
    app_screen_provision_reset();
    enter(s_nav->surface);
}

// The provisioning screen's own back chevron: always tears the AP down and leaves, whichever of
// the three reasons (no credentials, a join that keeps failing, or this voluntary door) brought
// it up — "the person leaves that screen (back out, or into demo)" is commissioning's other end,
// same as a successful join. provision_stop() here, not app_nav_back, so the surface actually
// moves: app_nav_provision_sync's own true-branch would otherwise reassert PROVISION on the very
// next tick for as long as provision_is_active() still read true (same ordering app_screen_on_
// provision_demo already relies on, above).
void app_screen_on_provision_back(void) {
    if (gate_input(POWER_IDLE_INPUT_TAP)) return;
    if (s_nav->surface != APP_SURFACE_PROVISION) return;
    provision_stop();
    haptic_click();
}

void app_screen_on_door_musik(void) {
    if (gate_input(POWER_IDLE_INPUT_TAP)) return;
    app_surface_t before = s_nav->surface;
    app_nav_door_musik(s_nav);
    if (s_nav->surface != before) { haptic_click(); enter(s_nav->surface); }
}


// ---- room overlay: Now Playing's room name/chevron, modal over HOME (app_room_overlay.h) ----

void app_screen_on_room_toggle(void) {
    if (gate_input(POWER_IDLE_INPUT_TAP)) return;
    bool was_open = s_nav->room_open;
    app_nav_room_toggle(s_nav);
    if (!was_open && !s_nav->room_open) return;  // off HOME: no-op, nothing to show or hide
    haptic_click();
    if (s_nav->room_open) {
        sonos_ctl_discover();
        render_room_overlay();
    }
    app_room_overlay_show(s_nav->room_open);
}

void app_screen_on_room_dismiss(void) {
    if (gate_input(POWER_IDLE_INPUT_TAP)) return;
    if (!s_nav->room_open) return;
    app_nav_room_dismiss(s_nav);
    haptic_click();
    app_room_overlay_show(false);
}

void app_screen_on_room_commit_cursor(void) {
    if (gate_input(POWER_IDLE_INPUT_TAP)) return;
    if (!s_nav->room_open) return;
    app_nav_room_select(s_nav, s_nav->room_cursor);  // local state only; no intent to execute
    sonos_room_persist_confirm(&s_room_persist);  // the owner's own pick: a real choice
    haptic_click();
    app_room_overlay_show(false);
}

void app_screen_on_room_tap_row(size_t player_index) {
    if (gate_input(POWER_IDLE_INPUT_TAP)) return;
    if (!s_nav->room_open) return;
    app_nav_room_select(s_nav, player_index);
    sonos_room_persist_confirm(&s_room_persist);  // the owner's own pick: a real choice
    haptic_click();
    app_room_overlay_show(false);
}

void app_screen_on_back(void) {
    if (gate_input(POWER_IDLE_INPUT_TAP)) return;
    app_surface_t before = s_nav->surface;
    bool choice_was_open = s_nav->musik_choice_open;
    app_nav_back(s_nav);
    if (s_nav->surface != before) { haptic_click(); enter(s_nav->surface); }
    else if (choice_was_open && !s_nav->musik_choice_open) {
        // Closed the choice sheet without leaving MUSIK — app_nav_back's own modal guard.
        haptic_click();
        app_musik_choice_overlay_show(false);
    }
}

// ---- MUSIK choice sheet: play-now/add-to-queue, modal over MUSIK (app_musik_choice_overlay.h) --

// A tap directly on a sheet row (not the cursor's current one): force the cursor there first,
// same as app_screen_on_room_tap_row's direct-row-tap, then commit through the one path
// (app_screen_on_tap) that already does the bookkeeping render/haptic/hide.
void app_screen_on_musik_choice_tap_row(app_musik_choice_t choice) {
    if (gate_input(POWER_IDLE_INPUT_TAP)) return;
    if (!s_nav->musik_choice_open) return;
    s_nav->musik_choice_cursor = choice;
    app_screen_on_tap();
}

// A tap on the dim backdrop outside the sheet: leaves without playing or queueing either, same
// as the back affordance (app_nav_back's own modal guard above).
void app_screen_on_musik_choice_dismiss(void) {
    if (gate_input(POWER_IDLE_INPUT_TAP)) return;
    if (!s_nav->musik_choice_open) return;
    app_nav_back(s_nav);
    haptic_click();
    app_musik_choice_overlay_show(false);
}

// ---- Group rooms (app_screen_group_rooms.h): swipe right off Now Playing ----

void app_screen_on_door_group_rooms(void) {
    if (gate_input(POWER_IDLE_INPUT_TAP)) return;
    app_surface_t before = s_nav->surface;
    app_nav_door_group_rooms(s_nav);
    if (s_nav->surface != before) { haptic_click(); enter(s_nav->surface); }
}

void app_screen_on_door_queue(void) {
    if (gate_input(POWER_IDLE_INPUT_TAP)) return;
    app_surface_t before = s_nav->surface;
    app_nav_door_queue(s_nav);
    if (s_nav->surface != before) { haptic_click(); enter(s_nav->surface); }
}

// Hold-to-reorder (app_nav_queue_hold): grabs the cursor row, or — a second hold — cancels an
// in-progress drag. Clicks only when something actually changed (off QUEUE, or an empty queue,
// app_nav_queue_hold is a silent no-op), the same "no click on a no-op" rule every other touch
// target here follows.
void app_screen_on_queue_hold(void) {
    if (gate_input(POWER_IDLE_INPUT_TAP)) return;
    bool was_held = s_nav->queue_held;
    app_nav_queue_hold(s_nav);
    if (s_nav->queue_held != was_held) haptic_click();
    render_current();
}

void app_screen_on_group_tap_row(size_t player_index) {
    if (gate_input(POWER_IDLE_INPUT_TAP)) return;
    app_nav_group_rooms_toggle_row(s_nav, player_index);
    haptic_click();
    render_current();
}

// ---- Volume (app_screen_volume.h): Now Playing's Volumes door ----

void app_screen_on_door_volume(void) {
    if (gate_input(POWER_IDLE_INPUT_TAP)) return;
    app_surface_t before = s_nav->surface;
    app_nav_door_volume(s_nav);
    if (s_nav->surface != before) { haptic_click(); enter(s_nav->surface); }
}

void app_screen_on_volume_tap_group(void) {
    if (gate_input(POWER_IDLE_INPUT_TAP)) return;
    bool was_group = s_nav->vol_is_group;
    app_nav_volume_tap_row(s_nav, true, 0);
    if (!was_group) haptic_click();  // already the target: not a change, stay silent
    render_current();
}

void app_screen_on_volume_tap_room(size_t slot) {
    if (gate_input(POWER_IDLE_INPUT_TAP)) return;
    bool was_group = s_nav->vol_is_group;
    size_t was_target = s_nav->vol_target;
    app_nav_volume_tap_row(s_nav, false, slot);
    if (was_group || was_target != s_nav->vol_target) haptic_click();
    render_current();
}

void app_screen_on_group_apply(void) {
    if (gate_input(POWER_IDLE_INPUT_TAP)) return;
    app_group_apply_batch_t b = app_nav_group_rooms_apply(s_nav);
    for (size_t i = 0; i < b.count; i++) execute(&b.intents[i]);
    haptic_click();
    show_surface();  // app_nav_group_rooms_apply already switched s_nav->surface to HOME
}

void app_screen_on_tick(uint32_t elapsed_ms) {
    sonos_ctl_demo_tick(elapsed_ms);  // no-op against the real backend

    // A fetch landing is the one event that changes what Musik should draw without anything
    // else (model, cursor) having changed this tick — app_musik_art.c's worker has no other way
    // to ask for a redraw.
    if (app_musik_art_take_dirty() && s_nav->surface == APP_SURFACE_MUSIK) { render_current(); }

    // README item 5: may block for the whole DARK excursion (power_idle_sleep.c releases/
    // reacquires the LVGL lock around it, never holding it while asleep). On wake, force both
    // refreshes now rather than waiting on app_nav's own clocks — the household the screen last
    // knew about may be stale, and if it slept long enough a plain light refresh of the
    // previously-selected room is not enough to notice a room appearing, disappearing or
    // regrouping.
    power_idle_sleep_result_t sleep_result = power_idle_sleep_tick(elapsed_ms);
    if (sleep_result.just_woke) {
        s_waking = true;
        const sonos_player_t *p = sonos_model_selected_player(&s_nav->model);
        if (p) { sonos_ctl_refresh_player(p->uuid); }
        if (sleep_result.slept_ms >= APP_NAV_FULL_REFRESH_MS) { sonos_ctl_discover(); }
    }

    app_surface_t before = s_nav->surface;
    bool room_was_open = s_nav->room_open;
    bool choice_was_open = s_nav->musik_choice_open;

    s_demo_offer = app_demo_gate_tick(&s_demo_gate, s_nav->model.player_count == 0, elapsed_ms);
    app_list_load_state_t home_empty_state =
        app_list_load_state(s_household_loaded && !s_waking, s_nav->model.player_count);
    s_setup_offer =
        s_nav->surface == APP_SURFACE_HOME && app_nav_home_qr_offer(home_empty_state, s_waking);

    // README item 4 loop 2: provisioning is a surface like any other, never a door/back/swipe —
    // provision_is_active() only ever starts it (net_has_credentials() being false, a join that
    // keeps failing, or now HOME's own "Set up" door, app_nav_door_provision) or confirms a
    // teardown already in flight; it is never itself the reason the surface leaves PROVISION
    // once something else has decided to. ORed with provision_join_showing(): a join attempt
    // tears the AP down BEFORE it even starts (one radio, freed to follow the target network's
    // own channel — see provision.c's join_attempt_task), so provision_is_active() alone would
    // otherwise drop the surface the instant a POST /join lands, losing the one place the result
    // can still appear.
    provision_join_status_t join_status = provision_get_join_status();
    bool provision_showing = provision_is_active() || provision_join_showing(&join_status);
    app_nav_provision_sync(s_nav, provision_showing);
    if (s_nav->surface == APP_SURFACE_PROVISION && before != APP_SURFACE_PROVISION) {
        // Just became current: start back at the QR code (README item 4 loop 3's own doc),
        // never wherever the list cursor was left by a join that then failed and reopened it.
        app_screen_provision_reset();
    }
    // The security requirement as a standing check, not a trust that every path off PROVISION
    // remembers to call provision_stop() itself: the AP must never outlive the surface that is
    // supposed to be the only reason it exists — one decision, keyed only on APP_SURFACE_
    // PROVISION being current, whichever door got it there (app_nav_provision_ap_should_be_up,
    // test/host/test_app_nav.c); a station being associated buys it no exception. The join
    // attempt's own teardown (provision.c's join_attempt_task, commit 8a23b3b) is inside this
    // same window, not the end of it — provision_is_active() only goes false for good once the
    // join actually succeeds, so this check never fights that path mid-attempt.
    if (!app_nav_provision_ap_should_be_up(s_nav->surface == APP_SURFACE_PROVISION,
                                            provision_station_associated())
        && provision_is_active()) {
        provision_stop();
    }
    app_nav_refresh_t refresh = app_nav_tick(s_nav, elapsed_ms);
    bool provision_demo_offer = app_demo_gate_tick(&s_provision_demo_gate,
                                                    s_nav->surface == APP_SURFACE_PROVISION,
                                                    elapsed_ms);
    if (s_nav->surface != before) show_surface();
    if (s_nav->surface == APP_SURFACE_PROVISION) {
        app_screen_provision_set_demo_offer(provision_demo_offer);
        app_screen_provision_tick(&join_status, provision_is_starting());
    }
    if (room_was_open && !s_nav->room_open) app_room_overlay_show(false);  // idle dismissed it
    if (choice_was_open && !s_nav->musik_choice_open) app_musik_choice_overlay_show(false);
    // Still open: redraw every tick so the quiet line's countdown ticks on app_nav's own clock
    // instead of freezing at whatever it read on the last knob/tap event.
    if (s_nav->room_open) render_room_overlay();

    // Light: the selected room's own transport/volume/position, no SSDP — cheap enough to run
    // every second so the glyph (and the command a tap sends) never lags far behind reality.
    if (refresh.light && s_nav->surface == APP_SURFACE_HOME) {
        const sonos_player_t *p = sonos_model_selected_player(&s_nav->model);
        if (p) sonos_ctl_refresh_player(p->uuid);
    }
    // Full: the whole household, so a room appearing/disappearing/regrouping is still noticed.
    // Much rarer — its SSDP window is seconds, not something to pay every tick. Skipped while a
    // queue row is held: a fresh browse landing mid-drag would overwrite the window the hold is
    // actively rearranging out from under it.
    bool queue_dragging = s_nav->surface == APP_SURFACE_QUEUE && s_nav->queue_held;
    if (refresh.full && !queue_dragging) request_fresh_data(s_nav->surface);

    size_t count;
    if (sonos_ctl_poll_players(s_poll_players, SONOS_MAX_PLAYERS, &count)) {
        sonos_model_refresh(&s_nav->model, s_poll_players, count);
        if (s_room_reselect_pending && count > 0) room_persist_reselect();
        sync_position();
        s_waking = false;        // the post-wake refresh landed: "Waking up…"'s window is over
        s_household_loaded = true;  // the first-ever sweep has now answered at least once
        // README item 9's cold-boot gap: a player is now known, so the favorites/playlists chain
        // can start without waiting for Musik to be opened — app_musik_browse_gate.h decides
        // once, never twice.
        if (app_musik_browse_should_start(s_musik_browse_started, s_nav->model.player_count)) {
            s_musik_browse_started = true;
            start_musik_browse();
        }
        sweep_musik_art();  // discovery/wake completing is the sweep's other trigger (README 9)
        render_current();
    }
    room_persist_tick();
    sonos_list_t kind;
    uint32_t start_index, total_matches, update_id;
    if (sonos_ctl_poll_list_window(s_poll_items, SONOS_MAX_ITEMS, &count, &kind, &start_index,
                                    &total_matches, &update_id)) {
        if (kind == SONOS_LIST_QUEUE) {
            // Same guard as above: a queue window in flight before the hold started must not
            // land on top of the row the owner is actively dragging.
            if (!queue_dragging) {
                sonos_model_set_queue(&s_nav->model, s_poll_items, count, start_index,
                                       total_matches);
                s_nav->model.queue_update_id = update_id;
                s_queue_loaded = true;
            }
        } else {
            sonos_model_set_list(&s_nav->model, kind, s_poll_items, count);
            if (kind == SONOS_LIST_FAVORITES) {
                s_musik_favorites_loaded = true;
                if (s_musik_want_playlists) {
                    s_musik_want_playlists = false;
                    sonos_ctl_browse(SONOS_LIST_PLAYLISTS, NULL);
                }
            } else if (kind == SONOS_LIST_PLAYLISTS) {
                s_musik_playlists_loaded = true;
            }
        }
        render_current();
    }

    // The progress bar's own clock: advances every tick regardless of whether a refresh just
    // landed, so it moves smoothly on the device's own time between the (infrequent) polls.
    app_position_tick(&s_position, elapsed_ms);
    app_volume_tick(&s_volume, elapsed_ms);
    sync_volume();
    for (size_t i = 0; i < s_nav->vol_room_count; i++) {
        app_volume_tick(&s_vol_rooms[i], elapsed_ms);
    }
    sync_volume_rooms();
    if (s_nav->surface == APP_SURFACE_VOLUME) render_volume();

    // Now Playing's title/artist marquee runs on its own LVGL timer (app_marquee_label.h),
    // not this ~200 ms tick — paused/resumed here, the one place that already tracks whether
    // Now Playing is the thing actually on glass (not another surface, not under the room
    // overlay).
    app_screen_now_playing_set_marquee_active(s_nav->surface == APP_SURFACE_HOME &&
                                               !s_nav->room_open);
    app_screen_musik_set_marquee_active(s_nav->surface == APP_SURFACE_MUSIK);
    app_screen_queue_set_marquee_active(s_nav->surface == APP_SURFACE_QUEUE);
    if (s_nav->surface == APP_SURFACE_HOME) render_home();
}

void app_screen_state_line(char *buf, size_t cap) {
    const sonos_player_t *p = sonos_model_selected_player(&s_nav->model);
    // model.selected IS the HOME ring's highlight (sonos_knob_player moves both as one); name
    // the field "highlighted" there so scripts/testctl.py can drive/verify the ring by name.
    const char *field = s_nav->surface == APP_SURFACE_HOME ? "highlighted" : "selected";
    size_t cursor = s_nav->surface == APP_SURFACE_QUEUE ? s_nav->model.queue_cursor
                                                         : s_nav->model.cursor;
    snprintf(buf, cap, "surface=%s %s=%s cursor=%u room_open=%d room_cursor=%u",
              SURFACE_NAME[s_nav->surface], field, p ? p->name : "-",
              (unsigned)cursor, s_nav->room_open ? 1 : 0,
              (unsigned)s_nav->room_cursor);
}

void app_screen_reset(void) {
    app_nav_init(s_nav);
    app_nav_provision_sync(s_nav, provision_is_active());
    show_surface();
}

// ---- build ----

static lv_obj_t *new_screen(void) {
    lv_obj_t *scr = lv_obj_create(NULL);
    lv_obj_set_scrollable(scr, false);
    return scr;
}

static void on_touch(lv_event_t *e) {
    if (lv_event_get_code(e) == LV_EVENT_CLICKED) app_screen_on_tap();
}

// MUSIK's rows aren't clickable themselves (a tap anywhere commits the cursor's row, not
// whichever one the finger landed on — app_screen_musik.c), so its own 09-touch-feedback.png
// RING is relayed from this screen-wide press instead of arriving as a normal LVGL PRESSED on
// the row. Every other RING control in this app is clickable in its own right and needs none
// of this.
static void on_musik_pressed(lv_event_t *e)  { (void)e; app_screen_musik_set_pressed(true); }
static void on_musik_released(lv_event_t *e) { (void)e; app_screen_musik_set_pressed(false); }

// The one screen-wide gesture handler (round-display-ux-navigation's "one central handler,
// depth-aware"): a swipe right on Now Playing opens Group rooms, a swipe left opens Musik (the
// queue door) — mirror-image pairs, each with its own exit swipe in the opposite direction,
// same as app_screen_group_rooms.h's chevron mirrored top-right and app_screen_musik.c's own
// top-left "<". Every other surface/direction is untouched — these are the only doors
// reachable by swipe, not a full spine; which door (if any) is app_nav_gesture_action's own
// pure decision, not repeated here. lv_indev_wait_release() swallows the rest of the touch so a
// swipe that started on a row never also fires that row's own click on release.
static void on_gesture(lv_event_t *e) {
    (void)e;
    if (s_nav->room_open) return;  // the room overlay is modal; swipes do nothing under it
    lv_indev_t *indev = lv_indev_active();
    lv_dir_t lv_dir = lv_indev_get_gesture_dir(indev);
    app_nav_swipe_dir_t dir;
    if (lv_dir == LV_DIR_RIGHT) { dir = APP_NAV_SWIPE_RIGHT; }
    else if (lv_dir == LV_DIR_LEFT) { dir = APP_NAV_SWIPE_LEFT; }
    else { return; }

    switch (app_nav_gesture_action(s_nav->surface, dir)) {
    case APP_NAV_GESTURE_DOOR_GROUP_ROOMS: app_screen_on_door_group_rooms(); break;
    case APP_NAV_GESTURE_DOOR_QUEUE:       app_screen_on_door_queue();       break;
    case APP_NAV_GESTURE_BACK:             app_screen_on_back();             break;
    default: return;
    }
    lv_indev_wait_release(indev);
}

void app_screen_build(app_nav_state_t *nav) {
    s_nav = nav;

    app_demo_gate_init(&s_demo_gate);
    app_demo_gate_init(&s_provision_demo_gate);

    char stored_uuid[SONOS_UUID_LEN];
    bool has_stored = room_persist_load(stored_uuid, sizeof(stored_uuid));
    sonos_room_persist_init(&s_room_persist, has_stored ? stored_uuid : NULL);
    s_room_reselect_pending = true;

    s_screen[APP_SURFACE_HOME] = new_screen();
    app_screen_now_playing_build(s_screen[APP_SURFACE_HOME], app_screen_on_play_pause,
                                  app_screen_on_track_prev, app_screen_on_track_next,
                                  app_screen_on_room_toggle, app_screen_on_door_musik,
                                  app_screen_on_door_volume, app_screen_on_demo,
                                  app_screen_on_setup_door);

    s_screen[APP_SURFACE_MUSIK] = new_screen();
    app_screen_musik_build(s_screen[APP_SURFACE_MUSIK], app_screen_on_back);

    s_screen[APP_SURFACE_GROUP] = new_screen();
    app_screen_group_rooms_build(s_screen[APP_SURFACE_GROUP], app_screen_on_back,
                                  app_screen_on_group_apply, app_screen_on_group_tap_row);

    s_screen[APP_SURFACE_QUEUE] = new_screen();
    app_screen_queue_build(s_screen[APP_SURFACE_QUEUE], app_screen_on_back);

    s_screen[APP_SURFACE_VOLUME] = new_screen();
    app_screen_volume_build(s_screen[APP_SURFACE_VOLUME], app_screen_on_back,
                              app_screen_on_volume_tap_group, app_screen_on_volume_tap_room);

    s_screen[APP_SURFACE_PROVISION] = new_screen();
    app_screen_provision_build(s_screen[APP_SURFACE_PROVISION], app_screen_on_provision_demo,
                                app_screen_on_provision_back);

    // Tap-to-commit and the swipe handler are both single screen-wide gestures on every
    // surface; doors, rows, the Apply pill and back arrows are their own clickable widgets
    // (non-bubbling, so they intercept before either of these fires).
    for (size_t i = 0; i < APP_SURFACE_COUNT; i++) {
        lv_obj_set_clickable(s_screen[i], true);
        lv_obj_add_event_cb(s_screen[i], on_touch, LV_EVENT_CLICKED, NULL);
        lv_obj_add_event_cb(s_screen[i], on_gesture, LV_EVENT_GESTURE, NULL);
    }
    lv_obj_add_event_cb(s_screen[APP_SURFACE_MUSIK], on_musik_pressed, LV_EVENT_PRESSED, NULL);
    lv_obj_add_event_cb(s_screen[APP_SURFACE_MUSIK], on_musik_released, LV_EVENT_RELEASED, NULL);
    lv_obj_add_event_cb(s_screen[APP_SURFACE_MUSIK], on_musik_released, LV_EVENT_PRESS_LOST, NULL);

    // The room overlay lives on lv_layer_top(), above every surface, built once and shown/
    // hidden rather than swapped — it is a modal, not a surface (app_nav.h).
    // A touch drag over the rows is wired straight to app_screen_on_knob() — the dial's own
    // path — so it steps app_nav's cursor/window exactly as a detent would, never a second
    // (LVGL-scroll) notion of the window.
    app_room_overlay_build(app_screen_on_room_dismiss, app_screen_on_room_commit_cursor,
                            app_screen_on_room_tap_row, app_screen_on_knob);

    app_musik_choice_overlay_build(app_screen_on_musik_choice_dismiss, app_screen_on_tap,
                                    app_screen_on_musik_choice_tap_row);

    // README item 8's NVS debounce compare also runs on the way into DARK, through the same
    // room_persist_tick this file's own on_tick already calls — see power_idle_sleep.h.
    power_idle_sleep_init(room_persist_tick);
    // The device-level counterpart to knob_init(on_knob_step) (app.c): a touch anywhere feeds
    // the idle clock even on a screen with no click target under the finger (the provisioning
    // screen's full-size s_qr_group child is clickable but has no handler and doesn't bubble —
    // app_screen_provision.c — so without this a touch there never reaches gate_input()).
    ui_set_touch_activity_cb(power_idle_sleep_notify_touch_press);

    show_surface();
}
