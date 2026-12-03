// Host unit tests for the pure navigation layer (components/app/app_nav.c): HOME is the floor,
// MUSIK/GROUP/QUEUE/VOLUME are its own doors (CONTROL/GRUPPE, the old tap-a-room-first spine,
// are deleted — unreachable dead ends, same as the ring screen before them).
// Pure C, no ESP-IDF, no LVGL.
#include <string.h>
#include "unity.h"
#include "app_nav.h"

void setUp(void) {}
void tearDown(void) {}

static sonos_player_t make_player(const char *uuid, const char *name, uint8_t volume, bool playing) {
    sonos_player_t p;
    memset(&p, 0, sizeof(p));
    strncpy(p.uuid, uuid, SONOS_UUID_LEN - 1);
    strncpy(p.name, name, SONOS_NAME_LEN - 1);
    strncpy(p.coordinator, uuid, SONOS_UUID_LEN - 1);
    p.volume = volume;
    p.volume_known = true;
    p.playing = playing;
    p.transport_known = true;
    p.muted_known = true;
    p.track_known = true;
    return p;
}

static void refresh_three(app_nav_state_t *s) {
    sonos_player_t ps[3] = {
        make_player("RINCON_A", "Kitchen", 20, true),
        make_player("RINCON_B", "Bedroom", 30, false),
        make_player("RINCON_C", "Living", 40, false),
    };
    sonos_model_refresh(&s->model, ps, 3);
}

static void load_two_items(app_nav_state_t *s, sonos_list_t kind) {
    sonos_item_t items[2];
    memset(items, 0, sizeof(items));
    strncpy(items[0].title, "Jazz", SONOS_TITLE_LEN - 1);
    strncpy(items[1].title, "Rock", SONOS_TITLE_LEN - 1);
    sonos_model_set_list(&s->model, kind, items, 2);
}

// Item 0 ("DR P3") carries real metadata; item 1 ("Oversized") has an empty meta, as a browse
// leaves an entry whose r:resMD overflowed SONOS_META_LEN (sonos_ctl_browse.c's warning). Both
// carry a uri — a parsed <item> always has a <res>, favorite or not (sonos_didl.c drops any
// entry without one) — so "Oversized" is the case a favorite's bare uri is not enough on its
// own: only its (here missing) resMD can make it playable.
static void load_two_items_one_without_meta(app_nav_state_t *s, sonos_list_t kind) {
    sonos_item_t items[2];
    memset(items, 0, sizeof(items));
    strncpy(items[0].title, "DR P3", SONOS_TITLE_LEN - 1);
    strncpy(items[0].uri, "x-sonosapi-stream:s1", SONOS_URI_LEN - 1);
    strncpy(items[0].meta, "<DIDL-Lite/>", SONOS_META_LEN - 1);
    strncpy(items[1].title, "Oversized", SONOS_TITLE_LEN - 1);
    strncpy(items[1].uri, "x-sonosapi-stream:s2", SONOS_URI_LEN - 1);
    sonos_model_set_list(&s->model, kind, items, 2);
}

// Playlist rows (SQ: saved queues) carry what ctl_action_play_item actually sends on the
// wire — SetAVTransportURI(uri, meta) — in their own uri, already keyed by the container's id
// (sonos_didl.c); item 0 has both uri and meta, item 1 has uri but empty meta, exactly as a
// browse leaves an entry whose r:resMD (or, lacking one, its own raw fragment) overflowed
// SONOS_META_LEN.
static void load_two_playlists_one_without_meta(app_nav_state_t *s) {
    sonos_item_t items[2];
    memset(items, 0, sizeof(items));
    strncpy(items[0].title, "Dinner", SONOS_TITLE_LEN - 1);
    strncpy(items[0].uri, "file:///jffs/settings/savedqueues.rsq#1", SONOS_URI_LEN - 1);
    strncpy(items[0].meta, "<DIDL-Lite/>", SONOS_META_LEN - 1);
    strncpy(items[1].title, "Party", SONOS_TITLE_LEN - 1);
    strncpy(items[1].uri, "file:///jffs/settings/savedqueues.rsq#2", SONOS_URI_LEN - 1);
    sonos_model_set_list(&s->model, SONOS_LIST_PLAYLISTS, items, 2);
}

// ── init / HOME ────────────────────────────────────────────────────────────
void test_init_starts_on_the_ring(void) {
    app_nav_state_t s;
    app_nav_init(&s);
    TEST_ASSERT_EQUAL(APP_SURFACE_HOME, s.surface);
    TEST_ASSERT_EQUAL_UINT(0, s.model.player_count);
}

void test_knob_on_home_adjusts_volume(void) {
    app_nav_state_t s;
    app_nav_init(&s);
    refresh_three(&s);  // selected defaults to 0, Bedroom (sorted), volume 30
    sonos_intent_batch_t b = app_nav_knob(&s, +5);
    TEST_ASSERT_EQUAL_UINT(1, b.count);
    TEST_ASSERT_EQUAL(SONOS_INTENT_SET_VOLUME, b.intents[0].kind);
    TEST_ASSERT_EQUAL_UINT8(35, b.intents[0].volume);
}

void test_tap_on_home_is_always_a_noop(void) {
    app_nav_state_t s;
    app_nav_init(&s);
    refresh_three(&s);
    sonos_intent_batch_t b = app_nav_tap(&s);
    TEST_ASSERT_EQUAL_UINT(0, b.count);
    TEST_ASSERT_EQUAL(APP_SURFACE_HOME, s.surface);
}

void test_play_pause_on_home_toggles_the_selected_player(void) {
    app_nav_state_t s;
    app_nav_init(&s);
    refresh_three(&s);
    for (size_t i = 0; i < s.model.player_count; i++)
        if (0 == strcmp(s.model.players[i].uuid, "RINCON_A")) s.model.selected = i;
    sonos_intent_batch_t b = app_nav_play_pause(&s);
    TEST_ASSERT_EQUAL_UINT(1, b.count);
    TEST_ASSERT_EQUAL(SONOS_INTENT_PAUSE, b.intents[0].kind);  // RINCON_A is playing
    TEST_ASSERT_EQUAL_STRING("RINCON_A", b.intents[0].uuid);
    TEST_ASSERT_EQUAL(APP_SURFACE_HOME, s.surface);  // toggles, never navigates
}

void test_track_next_and_prev_on_home(void) {
    app_nav_state_t s;
    app_nav_init(&s);
    refresh_three(&s);
    sonos_intent_batch_t next = app_nav_track(&s, +1);
    TEST_ASSERT_EQUAL_UINT(1, next.count);
    TEST_ASSERT_EQUAL(SONOS_INTENT_NEXT, next.intents[0].kind);

    sonos_intent_batch_t prev = app_nav_track(&s, -1);
    TEST_ASSERT_EQUAL_UINT(1, prev.count);
    TEST_ASSERT_EQUAL(SONOS_INTENT_PREV, prev.intents[0].kind);
}

void test_track_next_with_no_speakers_is_empty(void) {
    app_nav_state_t s;
    app_nav_init(&s);
    sonos_intent_batch_t b = app_nav_track(&s, +1);
    TEST_ASSERT_EQUAL_UINT(0, b.count);
}

// The room selector / Music / Volumes screens don't exist yet: the chevron and doors on Now
// Playing are wired to this and must do nothing but reset the idle clock.
void test_stub_resets_idle_but_changes_nothing(void) {
    app_nav_state_t s;
    app_nav_init(&s);
    refresh_three(&s);
    app_nav_door_musik(&s);
    app_nav_tick(&s, 1000);
    app_nav_stub(&s);
    TEST_ASSERT_EQUAL_UINT32(0, s.idle_ms);
    TEST_ASSERT_EQUAL(APP_SURFACE_MUSIK, s.surface);
}

// ── MUSIK's door and back arrow ──────────────────────────────────────────────
void test_door_musik_opens_musik_from_home(void) {
    app_nav_state_t s;
    app_nav_init(&s);
    refresh_three(&s);
    app_nav_door_musik(&s);
    TEST_ASSERT_EQUAL(APP_SURFACE_MUSIK, s.surface);
}

void test_door_musik_is_a_noop_off_home(void) {
    app_nav_state_t s;
    app_nav_init(&s);
    refresh_three(&s);
    s.surface = APP_SURFACE_VOLUME;
    app_nav_door_musik(&s);
    TEST_ASSERT_EQUAL(APP_SURFACE_VOLUME, s.surface);
}

// MUSIK is only ever reached from HOME, so its back arrow returns there directly.
void test_back_from_musik_goes_home(void) {
    app_nav_state_t s;
    app_nav_init(&s);
    refresh_three(&s);
    app_nav_door_musik(&s);
    app_nav_back(&s);
    TEST_ASSERT_EQUAL(APP_SURFACE_HOME, s.surface);
}

void test_back_on_home_is_a_noop(void) {
    app_nav_state_t s;
    app_nav_init(&s);
    app_nav_back(&s);
    TEST_ASSERT_EQUAL(APP_SURFACE_HOME, s.surface);
}

// ── MUSIK: knob moves a list cursor (hard stop, not a ring); tap does nothing this round ──
void test_knob_on_musik_moves_cursor(void) {
    app_nav_state_t s;
    app_nav_init(&s);
    refresh_three(&s);
    load_two_items(&s, SONOS_LIST_FAVORITES);
    app_nav_door_musik(&s);
    s.model.cursor = 0;
    app_nav_knob(&s, +1);
    TEST_ASSERT_EQUAL_UINT(1, s.model.cursor);
}

// A list is not a ring (app_list_scroll.h): the cursor hard-stops at both ends instead of
// wrapping, unlike sonos_knob_list()'s own wrap (still used by whatever reaches it directly).
void test_knob_on_musik_hard_stops_at_both_ends(void) {
    app_nav_state_t s;
    app_nav_init(&s);
    refresh_three(&s);
    load_two_items(&s, SONOS_LIST_FAVORITES);
    app_nav_door_musik(&s);

    s.model.cursor = 0;
    app_nav_knob(&s, -1);
    TEST_ASSERT_EQUAL_UINT(0, s.model.cursor);  // stays, does not wrap to the last item

    s.model.cursor = 1;
    app_nav_knob(&s, +1);
    TEST_ASSERT_EQUAL_UINT(1, s.model.cursor);  // stays, does not wrap to the first item
}

// Favorites and playlists share one combined list (app_nav.h): turning past the last
// favorite continues into the first playlist instead of stopping there, and turning back
// returns to the last favorite — the household's real per-item kind (sonos_model_list_kind_at)
// is the one thing that says which is on screen.
void test_knob_crosses_from_last_favorite_into_first_playlist(void) {
    app_nav_state_t s;
    app_nav_init(&s);
    refresh_three(&s);
    load_two_items(&s, SONOS_LIST_FAVORITES);   // combined indices 0,1
    load_two_items(&s, SONOS_LIST_PLAYLISTS);   // combined indices 2,3
    app_nav_door_musik(&s);

    s.model.cursor = 1;  // the last favorite
    app_nav_knob(&s, +1);
    TEST_ASSERT_EQUAL_UINT(2, s.model.cursor);  // continues into the first playlist
    TEST_ASSERT_EQUAL(SONOS_LIST_PLAYLISTS, sonos_model_list_kind_at(&s.model, s.model.cursor));

    app_nav_knob(&s, -1);
    TEST_ASSERT_EQUAL_UINT(1, s.model.cursor);  // turning back returns to the last favorite
    TEST_ASSERT_EQUAL(SONOS_LIST_FAVORITES, sonos_model_list_kind_at(&s.model, s.model.cursor));
}

// A tap on a playable row no longer plays at once: it opens the play-now/add-to-queue choice
// sheet, cursor defaulting to PLAY_NOW, and stays on MUSIK. See app_nav.h / app_nav_tap.
void test_tap_on_musik_opens_the_choice_sheet_instead_of_playing(void) {
    app_nav_state_t s;
    app_nav_init(&s);
    refresh_three(&s);
    load_two_items_one_without_meta(&s, SONOS_LIST_FAVORITES);
    app_nav_door_musik(&s);
    s.model.cursor = 0;  // "DR P3", has real metadata
    sonos_intent_batch_t b = app_nav_tap(&s);
    TEST_ASSERT_EQUAL_UINT(0, b.count);
    TEST_ASSERT_EQUAL(APP_SURFACE_MUSIK, s.surface);
    TEST_ASSERT_TRUE(s.musik_choice_open);
    TEST_ASSERT_EQUAL(APP_MUSIK_CHOICE_PLAY_NOW, s.musik_choice_cursor);
}

// A second tap, with the sheet's cursor still on PLAY_NOW, plays that favorite (sonos_tap_commit:
// the cursor's item, on the selected room), closes the sheet and lands on Now Playing.
void test_tap_on_musik_choice_play_now_plays_the_cursor_item_and_goes_home(void) {
    app_nav_state_t s;
    app_nav_init(&s);
    refresh_three(&s);
    for (size_t i = 0; i < s.model.player_count; i++)
        if (0 == strcmp(s.model.players[i].uuid, "RINCON_B")) s.model.selected = i;
    load_two_items_one_without_meta(&s, SONOS_LIST_FAVORITES);
    app_nav_door_musik(&s);
    s.model.cursor = 0;  // "DR P3", has real metadata
    app_nav_tap(&s);  // opens the sheet
    sonos_intent_batch_t b = app_nav_tap(&s);  // commits PLAY_NOW
    TEST_ASSERT_EQUAL_UINT(1, b.count);
    TEST_ASSERT_EQUAL(SONOS_INTENT_PLAY_ITEM, b.intents[0].kind);
    TEST_ASSERT_EQUAL_UINT(0, b.intents[0].item_index);
    TEST_ASSERT_EQUAL_STRING("RINCON_B", b.intents[0].uuid);  // the selected room, not the cursor
    TEST_ASSERT_EQUAL(APP_SURFACE_HOME, s.surface);
    TEST_ASSERT_FALSE(s.musik_choice_open);
}

// A playlist is queueable (not a stream): turning the dial once from the sheet's default PLAY_NOW
// reaches ADD_TO_QUEUE, and committing there enqueues it (sonos_add_to_queue_commit) instead of
// playing it, stays on MUSIK — queueing a row is not "go look at Now Playing".
void test_tap_on_musik_choice_add_to_queue_enqueues_and_stays_on_musik(void) {
    app_nav_state_t s;
    app_nav_init(&s);
    refresh_three(&s);
    load_two_playlists_one_without_meta(&s);
    app_nav_door_musik(&s);
    s.model.cursor = 0;  // "Dinner", a playlist — queueable
    app_nav_tap(&s);     // opens the sheet
    app_nav_knob(&s, +1);
    TEST_ASSERT_EQUAL(APP_MUSIK_CHOICE_ADD_TO_QUEUE, s.musik_choice_cursor);
    sonos_intent_batch_t b = app_nav_tap(&s);  // commits ADD_TO_QUEUE
    TEST_ASSERT_EQUAL_UINT(1, b.count);
    TEST_ASSERT_EQUAL(SONOS_INTENT_ADD_TO_QUEUE, b.intents[0].kind);
    TEST_ASSERT_EQUAL_UINT(0, b.intents[0].item_index);
    TEST_ASSERT_EQUAL(APP_SURFACE_MUSIK, s.surface);  // never jumps to Now Playing
    TEST_ASSERT_FALSE(s.musik_choice_open);
}

// A radio favorite (uri "x-sonosapi-stream:...") has no track list: the sheet's dial must not
// reach ADD_TO_QUEUE for it at all, regardless of how far it is turned.
void test_musik_choice_knob_hard_stops_at_play_now_for_a_stream(void) {
    app_nav_state_t s;
    app_nav_init(&s);
    refresh_three(&s);
    load_two_items_one_without_meta(&s, SONOS_LIST_FAVORITES);
    app_nav_door_musik(&s);
    s.model.cursor = 0;  // "DR P3": uri is x-sonosapi-stream:s1, a stream
    app_nav_tap(&s);     // opens the sheet
    app_nav_knob(&s, +1);
    TEST_ASSERT_EQUAL(APP_MUSIK_CHOICE_PLAY_NOW, s.musik_choice_cursor);  // never moved
}

// The dial itself never reaches ADD_TO_QUEUE for a stream (above), but the commit path re-checks
// queueability on its own rather than trusting a stale cursor: forcing it anyway still falls
// back to PLAY_NOW's own commit, never a silent no-op pretending to have queued something.
void test_musik_choice_commit_falls_back_to_play_for_a_forced_queue_choice_on_a_stream(void) {
    app_nav_state_t s;
    app_nav_init(&s);
    refresh_three(&s);
    load_two_items_one_without_meta(&s, SONOS_LIST_FAVORITES);
    app_nav_door_musik(&s);
    s.model.cursor = 0;  // "DR P3", a stream
    app_nav_tap(&s);     // opens the sheet
    s.musik_choice_cursor = APP_MUSIK_CHOICE_ADD_TO_QUEUE;  // forced past the hard stop
    sonos_intent_batch_t b = app_nav_tap(&s);
    TEST_ASSERT_EQUAL_UINT(1, b.count);
    TEST_ASSERT_EQUAL(SONOS_INTENT_PLAY_ITEM, b.intents[0].kind);  // not ADD_TO_QUEUE
    TEST_ASSERT_EQUAL(APP_SURFACE_HOME, s.surface);
}

// The back affordance leaves the sheet without playing or queueing either, and without leaving
// MUSIK itself — it only closes the modal in front of it.
void test_back_closes_the_musik_choice_sheet_without_committing(void) {
    app_nav_state_t s;
    app_nav_init(&s);
    refresh_three(&s);
    load_two_items_one_without_meta(&s, SONOS_LIST_FAVORITES);
    app_nav_door_musik(&s);
    s.model.cursor = 0;
    app_nav_tap(&s);  // opens the sheet
    app_nav_back(&s);
    TEST_ASSERT_FALSE(s.musik_choice_open);
    TEST_ASSERT_EQUAL(APP_SURFACE_MUSIK, s.surface);
}

// An item whose metadata could not be carried (empty meta; sonos_ctl_browse.c's warning) must
// never go out as an empty CurrentURIMetaData pretending to have worked: the tap is a no-op,
// visibly so (app_nav_item_playable, surfaced by app_screen_musik.c as a dimmed row), not just
// logged.
void test_tap_on_musik_with_empty_meta_is_a_noop(void) {
    app_nav_state_t s;
    app_nav_init(&s);
    refresh_three(&s);
    load_two_items_one_without_meta(&s, SONOS_LIST_FAVORITES);
    app_nav_door_musik(&s);
    s.model.cursor = 1;  // "Oversized", meta empty
    sonos_intent_batch_t b = app_nav_tap(&s);
    TEST_ASSERT_EQUAL_UINT(0, b.count);
    TEST_ASSERT_EQUAL(APP_SURFACE_MUSIK, s.surface);
    TEST_ASSERT_FALSE(s.musik_choice_open);  // never offers a choice for a row it can't play at all
}

void test_item_playable_reflects_whether_meta_survived(void) {
    app_nav_state_t s;
    app_nav_init(&s);
    load_two_items_one_without_meta(&s, SONOS_LIST_FAVORITES);
    TEST_ASSERT_TRUE(app_nav_item_playable(&s, 0));
    TEST_ASSERT_FALSE(app_nav_item_playable(&s, 1));
    TEST_ASSERT_FALSE(app_nav_item_playable(&s, 99));  // out of range
}

// A playlist (SQ: container) is played by its own uri, not by metadata it has no reason to
// carry (ctl_action_play_item sends uri+meta regardless of kind; a container's meta is only
// ever supplementary) — so a blank meta must not refuse a row that can still be played.
void test_item_playable_container_with_blank_meta_is_still_playable(void) {
    app_nav_state_t s;
    app_nav_init(&s);
    load_two_playlists_one_without_meta(&s);
    TEST_ASSERT_TRUE(app_nav_item_playable(&s, 1));  // "Party": uri present, meta blank
}

// A playlist is queueable: playable, and its uri is a saved-queue file path, never a stream.
void test_item_queueable_true_for_a_playable_playlist(void) {
    app_nav_state_t s;
    app_nav_init(&s);
    load_two_playlists_one_without_meta(&s);
    TEST_ASSERT_TRUE(app_nav_item_queueable(&s, 0));  // "Dinner": uri+meta both present
}

// A radio favorite is a stream (uri x-sonosapi-stream:): playable (it has real metadata), but
// not queueable — no track list for AddURIToQueue to enqueue.
void test_item_queueable_false_for_a_playable_stream(void) {
    app_nav_state_t s;
    app_nav_init(&s);
    load_two_items_one_without_meta(&s, SONOS_LIST_FAVORITES);
    TEST_ASSERT_TRUE(app_nav_item_playable(&s, 0));    // "DR P3" plays fine
    TEST_ASSERT_FALSE(app_nav_item_queueable(&s, 0));  // but is a stream
}

// Not playable at all (blank meta) is not queueable either — queueable implies playable.
void test_item_queueable_false_when_not_playable(void) {
    app_nav_state_t s;
    app_nav_init(&s);
    load_two_items_one_without_meta(&s, SONOS_LIST_FAVORITES);
    TEST_ASSERT_FALSE(app_nav_item_queueable(&s, 1));   // "Oversized": meta empty
    TEST_ASSERT_FALSE(app_nav_item_queueable(&s, 99));  // out of range
}

// A favorite IS its resource: the <item>'s own uri never carries the service descriptor a
// streaming/radio favorite needs, so only its resMD (meta) can make it playable — a blank
// meta here is a real refusal, unlike a container's.
void test_item_playable_favorite_with_blank_meta_is_not_playable(void) {
    app_nav_state_t s;
    app_nav_init(&s);
    load_two_items_one_without_meta(&s, SONOS_LIST_FAVORITES);
    TEST_ASSERT_FALSE(app_nav_item_playable(&s, 1));  // "Oversized": meta blank
}

// A row that carries its own metadata is playable regardless of kind.
void test_item_playable_with_meta_is_playable_for_either_kind(void) {
    app_nav_state_t s;
    app_nav_init(&s);
    load_two_items_one_without_meta(&s, SONOS_LIST_FAVORITES);
    TEST_ASSERT_TRUE(app_nav_item_playable(&s, 0));  // "DR P3": favorite, has meta

    app_nav_state_t c;
    app_nav_init(&c);
    load_two_playlists_one_without_meta(&c);
    TEST_ASSERT_TRUE(app_nav_item_playable(&c, 0));  // "Dinner": playlist, has meta too
}

// ── idle timeout ─────────────────────────────────────────────────────────
void test_idle_resets_on_every_input(void) {
    app_nav_state_t s;
    app_nav_init(&s);
    refresh_three(&s);
    app_nav_door_musik(&s);
    app_nav_tick(&s, APP_NAV_IDLE_MS - 1);
    app_nav_knob(&s, +1);
    TEST_ASSERT_EQUAL_UINT32(0, s.idle_ms);

    app_nav_tick(&s, APP_NAV_IDLE_MS - 1);
    app_nav_tap(&s);
    TEST_ASSERT_EQUAL_UINT32(0, s.idle_ms);
}

void test_idle_tick_off_home_returns_to_home_after_threshold(void) {
    app_nav_state_t s;
    app_nav_init(&s);
    refresh_three(&s);
    app_nav_door_musik(&s);
    app_nav_tick(&s, APP_NAV_IDLE_MS - 1);
    TEST_ASSERT_EQUAL(APP_SURFACE_MUSIK, s.surface);
    app_nav_tick(&s, 1);
    TEST_ASSERT_EQUAL(APP_SURFACE_HOME, s.surface);
}

// An idle timeout must not leave the choice sheet's modal flag set behind a HOME that no longer
// shows it — the caller's next render would have no idea to hide it.
void test_idle_tick_closes_an_open_musik_choice_sheet_too(void) {
    app_nav_state_t s;
    app_nav_init(&s);
    refresh_three(&s);
    load_two_items_one_without_meta(&s, SONOS_LIST_FAVORITES);
    app_nav_door_musik(&s);
    s.model.cursor = 0;
    app_nav_tap(&s);  // opens the sheet
    app_nav_tick(&s, APP_NAV_IDLE_MS);
    TEST_ASSERT_EQUAL(APP_SURFACE_HOME, s.surface);
    TEST_ASSERT_FALSE(s.musik_choice_open);
}

void test_idle_tick_on_home_never_moves(void) {
    app_nav_state_t s;
    app_nav_init(&s);
    app_nav_tick(&s, APP_NAV_IDLE_MS * 2);
    TEST_ASSERT_EQUAL(APP_SURFACE_HOME, s.surface);
}

// ── provisioning screen (README item 4 loop 2): a surface like any other, driven by whether the
// AP + setup server are up, not drawn over the top of whatever else is on glass ──────────────

void test_provision_sync_active_switches_to_provision_from_home(void) {
    app_nav_state_t s;
    app_nav_init(&s);
    app_nav_provision_sync(&s, true);
    TEST_ASSERT_EQUAL(APP_SURFACE_PROVISION, s.surface);
}

void test_provision_sync_inactive_returns_to_home(void) {
    app_nav_state_t s;
    app_nav_init(&s);
    app_nav_provision_sync(&s, true);
    app_nav_provision_sync(&s, false);
    TEST_ASSERT_EQUAL(APP_SURFACE_HOME, s.surface);
}

void test_provision_sync_inactive_off_provision_is_a_noop(void) {
    app_nav_state_t s;
    app_nav_init(&s);
    refresh_three(&s);
    app_nav_door_musik(&s);
    app_nav_provision_sync(&s, false);
    TEST_ASSERT_EQUAL(APP_SURFACE_MUSIK, s.surface);
}

void test_provision_sync_active_overrides_whatever_surface_was_current(void) {
    app_nav_state_t s;
    app_nav_init(&s);
    refresh_three(&s);
    app_nav_door_musik(&s);
    app_nav_provision_sync(&s, true);
    TEST_ASSERT_EQUAL(APP_SURFACE_PROVISION, s.surface);
}

void test_provision_sync_active_twice_stays_on_provision(void) {
    app_nav_state_t s;
    app_nav_init(&s);
    app_nav_provision_sync(&s, true);
    app_nav_provision_sync(&s, true);
    TEST_ASSERT_EQUAL(APP_SURFACE_PROVISION, s.surface);
}

// The idle timeout must never pull the owner off the provisioning screen on its own — nobody is
// expected to be touching the knob while a phone finishes the join.
void test_idle_tick_never_moves_off_provision(void) {
    app_nav_state_t s;
    app_nav_init(&s);
    app_nav_provision_sync(&s, true);
    app_nav_tick(&s, APP_NAV_IDLE_MS * 2);
    TEST_ASSERT_EQUAL(APP_SURFACE_PROVISION, s.surface);
}

// The security invariant itself: the AP must be up exactly when, and only when, the surface is
// current — a station being associated never buys an exception, since that is precisely the
// case (a phone mid-form) the requirement exists to cover.
void test_provision_ap_should_be_up_when_surface_is_provision(void) {
    TEST_ASSERT_TRUE(app_nav_provision_ap_should_be_up(true, false));
}

void test_provision_ap_should_be_up_when_surface_is_provision_and_station_associated(void) {
    TEST_ASSERT_TRUE(app_nav_provision_ap_should_be_up(true, true));
}

void test_provision_ap_should_not_be_up_off_provision(void) {
    TEST_ASSERT_FALSE(app_nav_provision_ap_should_be_up(false, false));
}

void test_provision_ap_should_not_be_up_off_provision_even_with_station_associated(void) {
    TEST_ASSERT_FALSE(app_nav_provision_ap_should_be_up(false, true));
}

// ── HOME's own "Set up" door offer: joined to a network, nothing on it ─────────────────────
// No gate any more (APP_HOME_QR_GATE_MS is gone): an empty ANSWER offers the button the same
// tick it lands, never a list still in flight.

void test_home_qr_offer_true_once_list_is_empty(void) {
    TEST_ASSERT_TRUE(app_nav_home_qr_offer(APP_LIST_EMPTY, false));
}

// A cold boot's first sweep (LOADING, !waking) is "looking for speakers", not "no speakers" —
// but someone who already knows the knob is on the wrong network shouldn't have to wait out a
// discovery that is going to fail before they can do anything about it, so the button offers
// itself here too.
void test_home_qr_offer_true_while_looking_on_cold_boot(void) {
    TEST_ASSERT_TRUE(app_nav_home_qr_offer(APP_LIST_LOADING, false));
}

// A post-wake refresh still outstanding ("Waking up…", app_now_playing_empty_title()'s own
// split) is not the same offer — the model is already known, nothing to set up.
void test_home_qr_offer_false_while_waking(void) {
    TEST_ASSERT_FALSE(app_nav_home_qr_offer(APP_LIST_LOADING, true));
}

void test_home_qr_offer_false_once_populated(void) {
    TEST_ASSERT_FALSE(app_nav_home_qr_offer(APP_LIST_POPULATED, false));
}

// ── HOME's "Set up" door: a plain door like musik/queue/volume/group, not a splash ─────────

void test_door_provision_opens_provision_from_home(void) {
    app_nav_state_t s;
    app_nav_init(&s);
    app_nav_door_provision(&s);
    TEST_ASSERT_EQUAL(APP_SURFACE_PROVISION, s.surface);
}

void test_door_provision_is_a_noop_off_home(void) {
    app_nav_state_t s;
    app_nav_init(&s);
    refresh_three(&s);
    app_nav_door_musik(&s);
    app_nav_door_provision(&s);
    TEST_ASSERT_EQUAL(APP_SURFACE_MUSIK, s.surface);
}

// ── room overlay: Now Playing's room name/chevron, modal over HOME ─────────

void test_room_toggle_opens_from_home_only_and_starts_on_the_selection(void) {
    app_nav_state_t s;
    app_nav_init(&s);
    refresh_three(&s);  // selected defaults to 0, Bedroom (sorted)
    app_nav_door_musik(&s);
    app_nav_room_toggle(&s);
    TEST_ASSERT_FALSE(s.room_open);  // no-op off HOME

    s.surface = APP_SURFACE_HOME;
    s.model.selected = 2;
    app_nav_room_toggle(&s);
    TEST_ASSERT_TRUE(s.room_open);
    TEST_ASSERT_EQUAL(APP_SURFACE_HOME, s.surface);  // still HOME: a modal, not a new surface
    TEST_ASSERT_EQUAL_UINT(2, s.room_cursor);
}

void test_room_toggle_again_closes_without_changing_selection(void) {
    app_nav_state_t s;
    app_nav_init(&s);
    refresh_three(&s);
    app_nav_room_toggle(&s);
    s.room_cursor = 1;  // moved the cursor, never tapped

    app_nav_room_toggle(&s);
    TEST_ASSERT_FALSE(s.room_open);
    TEST_ASSERT_EQUAL_UINT(0, s.model.selected);
}

void test_knob_routes_to_room_cursor_while_open_and_hard_stops(void) {
    app_nav_state_t s;
    app_nav_init(&s);
    refresh_three(&s);
    app_nav_room_toggle(&s);  // room_cursor = 0 (model.selected)

    app_nav_knob(&s, -1);
    TEST_ASSERT_EQUAL_UINT(0, s.room_cursor);  // top: no wrap

    app_nav_knob(&s, +1);
    app_nav_knob(&s, +1);
    TEST_ASSERT_EQUAL_UINT(2, s.room_cursor);
    app_nav_knob(&s, +1);
    TEST_ASSERT_EQUAL_UINT(2, s.room_cursor);  // bottom: no wrap

    TEST_ASSERT_EQUAL_UINT8(30, s.model.players[0].volume);  // HOME's volume untouched
}

void test_room_select_commits_and_closes(void) {
    app_nav_state_t s;
    app_nav_init(&s);
    refresh_three(&s);
    app_nav_room_toggle(&s);
    s.room_cursor = 2;

    sonos_intent_batch_t b = app_nav_room_select(&s, s.room_cursor);
    TEST_ASSERT_EQUAL_UINT(0, b.count);  // selecting a room is local state, not a command
    TEST_ASSERT_EQUAL_UINT(2, s.model.selected);
    TEST_ASSERT_FALSE(s.room_open);
}

void test_room_select_a_different_row_than_the_cursor(void) {
    // Direct touch on a row: commits that row, independent of where the knob cursor was.
    app_nav_state_t s;
    app_nav_init(&s);
    refresh_three(&s);
    app_nav_room_toggle(&s);
    s.room_cursor = 0;

    app_nav_room_select(&s, 1);
    TEST_ASSERT_EQUAL_UINT(1, s.model.selected);
    TEST_ASSERT_FALSE(s.room_open);
}

void test_room_select_out_of_range_stays_open_and_commits_nothing(void) {
    app_nav_state_t s;
    app_nav_init(&s);
    refresh_three(&s);
    app_nav_room_toggle(&s);

    sonos_intent_batch_t b = app_nav_room_select(&s, 99);
    TEST_ASSERT_EQUAL_UINT(0, b.count);
    TEST_ASSERT_EQUAL_UINT(0, s.model.selected);
    TEST_ASSERT_TRUE(s.room_open);
}

void test_room_dismiss_closes_without_changing_selection(void) {
    app_nav_state_t s;
    app_nav_init(&s);
    refresh_three(&s);
    app_nav_room_toggle(&s);
    s.room_cursor = 2;

    app_nav_room_dismiss(&s);
    TEST_ASSERT_FALSE(s.room_open);
    TEST_ASSERT_EQUAL_UINT(0, s.model.selected);  // untouched: dismiss never commits
}

void test_room_dismisses_after_10s_untouched(void) {
    app_nav_state_t s;
    app_nav_init(&s);
    refresh_three(&s);
    app_nav_room_toggle(&s);

    app_nav_tick(&s, APP_NAV_ROOM_DISMISS_MS - 1);
    TEST_ASSERT_TRUE(s.room_open);
    app_nav_tick(&s, 1);
    TEST_ASSERT_FALSE(s.room_open);
    TEST_ASSERT_EQUAL_UINT(0, s.model.selected);  // untouched dial dismisses, never commits
}

void test_room_commits_2s_after_the_only_detent(void) {
    app_nav_state_t s;
    app_nav_init(&s);
    refresh_three(&s);
    app_nav_room_toggle(&s);
    app_nav_knob(&s, +1);  // room_cursor 1

    app_nav_tick(&s, APP_NAV_ROOM_COMMIT_MS - 1);
    TEST_ASSERT_TRUE(s.room_open);
    app_nav_tick(&s, 1);
    TEST_ASSERT_FALSE(s.room_open);
    TEST_ASSERT_EQUAL_UINT(1, s.model.selected);  // committed the highlighted room
}

void test_room_every_detent_restarts_the_commit_countdown(void) {
    app_nav_state_t s;
    app_nav_init(&s);
    refresh_three(&s);
    app_nav_room_toggle(&s);
    app_nav_knob(&s, +1);

    app_nav_tick(&s, APP_NAV_ROOM_COMMIT_MS - 1);
    app_nav_knob(&s, +1);  // room_cursor 2, countdown restarts
    app_nav_tick(&s, APP_NAV_ROOM_COMMIT_MS - 1);
    TEST_ASSERT_TRUE(s.room_open);  // would have committed by now without the restart
    app_nav_tick(&s, 1);
    TEST_ASSERT_FALSE(s.room_open);
    TEST_ASSERT_EQUAL_UINT(2, s.model.selected);
}

void test_room_detent_late_in_the_dismiss_window_still_commits_not_dismisses(void) {
    // A detent at 9.5 s (inside the 10 s no-touch dismiss window) must switch the overlay to
    // the 2 s commit path, not let the dismiss fire 0.5 s later.
    app_nav_state_t s;
    app_nav_init(&s);
    refresh_three(&s);
    app_nav_room_toggle(&s);

    app_nav_tick(&s, APP_NAV_ROOM_DISMISS_MS - 500);
    TEST_ASSERT_TRUE(s.room_open);
    app_nav_knob(&s, +1);  // detent at 9.5s: resets the clock, switches to the commit path

    app_nav_tick(&s, 500);  // 10s mark: dismiss would have fired here, but must not
    TEST_ASSERT_TRUE(s.room_open);
    app_nav_tick(&s, APP_NAV_ROOM_COMMIT_MS - 500 - 1);
    TEST_ASSERT_TRUE(s.room_open);
    app_nav_tick(&s, 1);
    TEST_ASSERT_FALSE(s.room_open);
    TEST_ASSERT_EQUAL_UINT(1, s.model.selected);  // a commit, not a dismiss
}

// ── Group rooms (app_screen_group_rooms.h): swipe right off HOME ───────────

void test_door_group_rooms_opens_from_home_only(void) {
    app_nav_state_t s;
    app_nav_init(&s);
    refresh_three(&s);
    app_nav_door_musik(&s);
    app_nav_door_group_rooms(&s);
    TEST_ASSERT_EQUAL(APP_SURFACE_MUSIK, s.surface);  // no-op off HOME
}

void test_door_group_rooms_seeds_ticks_from_membership(void) {
    app_nav_state_t s;
    app_nav_init(&s);
    refresh_three(&s);  // Bedroom(0) Kitchen(1) Living(2), all standalone
    app_nav_door_group_rooms(&s);
    TEST_ASSERT_EQUAL(APP_SURFACE_GROUP, s.surface);
    TEST_ASSERT_EQUAL_UINT(0, s.rooms_anchor);  // selected defaults to 0
    TEST_ASSERT_TRUE(s.rooms_ticked[0]);         // the anchor: always in
    TEST_ASSERT_FALSE(s.rooms_ticked[1]);        // Kitchen stands alone: not joined
    TEST_ASSERT_FALSE(s.rooms_ticked[2]);
    TEST_ASSERT_EQUAL_UINT(1, app_nav_group_rooms_count(&s));
}

void test_group_rooms_toggle_row_joins_and_leaves(void) {
    app_nav_state_t s;
    app_nav_init(&s);
    refresh_three(&s);
    app_nav_door_group_rooms(&s);
    app_nav_group_rooms_toggle_row(&s, 1);  // Kitchen in
    TEST_ASSERT_TRUE(s.rooms_ticked[1]);
    TEST_ASSERT_EQUAL_UINT(1, s.rooms_cursor);
    TEST_ASSERT_EQUAL_UINT(2, app_nav_group_rooms_count(&s));
    app_nav_group_rooms_toggle_row(&s, 1);  // Kitchen out again
    TEST_ASSERT_FALSE(s.rooms_ticked[1]);
    TEST_ASSERT_EQUAL_UINT(1, app_nav_group_rooms_count(&s));
}

void test_group_rooms_anchor_row_is_locked(void) {
    app_nav_state_t s;
    app_nav_init(&s);
    refresh_three(&s);
    app_nav_door_group_rooms(&s);
    app_nav_group_rooms_toggle_row(&s, 0);  // the anchor's own row
    TEST_ASSERT_TRUE(s.rooms_ticked[0]);    // unchanged: still in
}

void test_group_rooms_toggle_cursor_follows_the_knob(void) {
    app_nav_state_t s;
    app_nav_init(&s);
    refresh_three(&s);
    app_nav_door_group_rooms(&s);
    app_nav_knob(&s, +1);  // cursor 0 -> 1 (Kitchen)
    app_nav_group_rooms_toggle_cursor(&s);
    TEST_ASSERT_TRUE(s.rooms_ticked[1]);
}

void test_group_rooms_apply_joins_a_newly_ticked_room(void) {
    app_nav_state_t s;
    app_nav_init(&s);
    refresh_three(&s);
    app_nav_door_group_rooms(&s);
    app_nav_group_rooms_toggle_row(&s, 1);  // Kitchen in
    app_group_apply_batch_t b = app_nav_group_rooms_apply(&s);
    TEST_ASSERT_EQUAL_UINT(1, b.count);
    TEST_ASSERT_EQUAL(SONOS_INTENT_JOIN, b.intents[0].kind);
    TEST_ASSERT_EQUAL(APP_SURFACE_HOME, s.surface);  // always returns to Now Playing
}

void test_group_rooms_apply_with_no_changes_is_empty_but_still_goes_home(void) {
    app_nav_state_t s;
    app_nav_init(&s);
    refresh_three(&s);
    app_nav_door_group_rooms(&s);
    app_group_apply_batch_t b = app_nav_group_rooms_apply(&s);
    TEST_ASSERT_EQUAL_UINT(0, b.count);
    TEST_ASSERT_EQUAL(APP_SURFACE_HOME, s.surface);
}

void test_group_rooms_apply_leaves_a_room_already_joined_elsewhere(void) {
    app_nav_state_t s;
    app_nav_init(&s);
    refresh_three(&s);
    app_nav_door_group_rooms(&s);          // anchor = Bedroom(0)
    app_nav_group_rooms_toggle_row(&s, 2); // Living in
    app_nav_group_rooms_apply(&s);         // Living now follows Bedroom
    app_nav_door_group_rooms(&s);          // re-open: anchor still Bedroom
    TEST_ASSERT_TRUE(s.rooms_ticked[2]);   // Living's membership carried over
    app_nav_group_rooms_toggle_row(&s, 2); // tick it off
    app_group_apply_batch_t b = app_nav_group_rooms_apply(&s);
    TEST_ASSERT_EQUAL_UINT(1, b.count);
    TEST_ASSERT_EQUAL(SONOS_INTENT_LEAVE, b.intents[0].kind);
}

// A household bug report: Bathroom follows Kitchen (GetZoneGroupState puts
// both in one ZoneGroup whose Coordinator is Kitchen). Sorted by name, that is
// Bathroom(0) Kitchen(1) Living(2).
static void refresh_bathroom_follows_kitchen(app_nav_state_t *s) {
    sonos_player_t ps[3] = {
        make_player("RINCON_BATH", "Bathroom", 0, false),
        make_player("RINCON_KITCHEN", "Kitchen", 0, false),
        make_player("RINCON_LIVING", "Living", 0, false),
    };
    strncpy(ps[0].coordinator, "RINCON_KITCHEN", SONOS_UUID_LEN - 1);  // follows Kitchen
    sonos_model_refresh(&s->model, ps, 3);
}

// Membership is "we are in the same group", not "you follow me": opened from the follower, the
// room it follows must be ticked, or the group is invisible from one of the two rooms that are
// in it.
void test_group_rooms_from_a_follower_ticks_its_coordinator(void) {
    app_nav_state_t s;
    app_nav_init(&s);
    refresh_bathroom_follows_kitchen(&s);
    s.model.selected = 0;  // Bathroom, the follower
    app_nav_door_group_rooms(&s);
    TEST_ASSERT_TRUE(s.rooms_ticked[0]);   // itself: the anchor
    TEST_ASSERT_TRUE(s.rooms_ticked[1]);   // Kitchen: the group it already plays with
    TEST_ASSERT_FALSE(s.rooms_ticked[2]);  // Living: a group of its own
    TEST_ASSERT_EQUAL_UINT(2, app_nav_group_rooms_count(&s));
}

// The owner-visible consequence of the tick above: with the group seen, unticking the room it
// follows breaks the group from the follower, instead of needing the coordinator's room first.
void test_group_rooms_apply_from_a_follower_breaks_the_group(void) {
    app_nav_state_t s;
    app_nav_init(&s);
    refresh_bathroom_follows_kitchen(&s);
    s.model.selected = 0;
    app_nav_door_group_rooms(&s);
    app_nav_group_rooms_toggle_row(&s, 1);  // untick Kitchen
    app_group_apply_batch_t b = app_nav_group_rooms_apply(&s);
    TEST_ASSERT_EQUAL_UINT(1, b.count);
    TEST_ASSERT_EQUAL(SONOS_INTENT_LEAVE, b.intents[0].kind);
    TEST_ASSERT_EQUAL_STRING("RINCON_BATH", b.intents[0].uuid);
}

void test_knob_on_group_rooms_moves_cursor_with_hard_stop(void) {
    app_nav_state_t s;
    app_nav_init(&s);
    refresh_three(&s);
    app_nav_door_group_rooms(&s);
    app_nav_knob(&s, -5);
    TEST_ASSERT_EQUAL_UINT(0, s.rooms_cursor);  // clamps, no wrap
    app_nav_knob(&s, +5);
    TEST_ASSERT_EQUAL_UINT(2, s.rooms_cursor);
}

void test_back_from_group_rooms_goes_straight_home(void) {
    app_nav_state_t s;
    app_nav_init(&s);
    refresh_three(&s);
    app_nav_door_group_rooms(&s);
    app_nav_back(&s);
    TEST_ASSERT_EQUAL(APP_SURFACE_HOME, s.surface);
}

// ── app_nav_gesture_action: the swipe handler's pure (surface, dir) -> action dispatch ──

void test_gesture_home_right_opens_group_rooms(void) {
    TEST_ASSERT_EQUAL(APP_NAV_GESTURE_DOOR_GROUP_ROOMS,
                       app_nav_gesture_action(APP_SURFACE_HOME, APP_NAV_SWIPE_RIGHT));
}

void test_gesture_home_left_opens_queue(void) {
    TEST_ASSERT_EQUAL(APP_NAV_GESTURE_DOOR_QUEUE,
                       app_nav_gesture_action(APP_SURFACE_HOME, APP_NAV_SWIPE_LEFT));
}

void test_gesture_group_left_goes_back(void) {
    TEST_ASSERT_EQUAL(APP_NAV_GESTURE_BACK,
                       app_nav_gesture_action(APP_SURFACE_GROUP, APP_NAV_SWIPE_LEFT));
}

void test_gesture_queue_right_goes_back(void) {
    TEST_ASSERT_EQUAL(APP_NAV_GESTURE_BACK,
                       app_nav_gesture_action(APP_SURFACE_QUEUE, APP_NAV_SWIPE_RIGHT));
}

// Every other surface/direction pairing is a no-op — spot-check the ones a mis-mirrored table
// would most plausibly get wrong (the entry directions reversed, or QUEUE/GROUP swapped).
void test_gesture_everything_else_is_none(void) {
    TEST_ASSERT_EQUAL(APP_NAV_GESTURE_NONE,
                       app_nav_gesture_action(APP_SURFACE_GROUP, APP_NAV_SWIPE_RIGHT));
    TEST_ASSERT_EQUAL(APP_NAV_GESTURE_NONE,
                       app_nav_gesture_action(APP_SURFACE_QUEUE, APP_NAV_SWIPE_LEFT));
    TEST_ASSERT_EQUAL(APP_NAV_GESTURE_NONE,
                       app_nav_gesture_action(APP_SURFACE_MUSIK, APP_NAV_SWIPE_LEFT));
    TEST_ASSERT_EQUAL(APP_NAV_GESTURE_NONE,
                       app_nav_gesture_action(APP_SURFACE_MUSIK, APP_NAV_SWIPE_RIGHT));
    TEST_ASSERT_EQUAL(APP_NAV_GESTURE_NONE,
                       app_nav_gesture_action(APP_SURFACE_VOLUME, APP_NAV_SWIPE_LEFT));
    TEST_ASSERT_EQUAL(APP_NAV_GESTURE_NONE,
                       app_nav_gesture_action(APP_SURFACE_VOLUME, APP_NAV_SWIPE_RIGHT));
}

// ── the queue surface: door, knob (hard stop, own count), tap (no-op), back ──────────────

void test_door_queue_opens_from_home_only(void) {
    app_nav_state_t s;
    app_nav_init(&s);
    refresh_three(&s);
    app_nav_door_queue(&s);
    TEST_ASSERT_EQUAL(APP_SURFACE_QUEUE, s.surface);
}

void test_door_queue_is_a_noop_off_home(void) {
    app_nav_state_t s;
    app_nav_init(&s);
    refresh_three(&s);
    s.surface = APP_SURFACE_MUSIK;
    app_nav_door_queue(&s);
    TEST_ASSERT_EQUAL(APP_SURFACE_MUSIK, s.surface);
}

static void load_queue(app_nav_state_t *s, size_t count) {
    sonos_item_t q[3];
    memset(q, 0, sizeof(q));
    for (size_t i = 0; i < count; i++) { strncpy(q[i].title, "Track", SONOS_TITLE_LEN - 1); }
    sonos_model_set_queue(&s->model, q, count, 0, count);
}

// A later window: `count` items starting at `start_index` into a real queue of `total` —
// exercises the same loaded-window shape a 72-track household queue would hand back past its
// first page (sonos_ctl_browse.c), unlike load_queue's single always-at-the-top window above.
static void load_queue_window(app_nav_state_t *s, size_t count, uint32_t start_index,
                               uint32_t total) {
    sonos_item_t q[3];
    memset(q, 0, sizeof(q));
    for (size_t i = 0; i < count; i++) { strncpy(q[i].title, "Track", SONOS_TITLE_LEN - 1); }
    sonos_model_set_queue(&s->model, q, count, start_index, total);
}

void test_knob_on_queue_moves_cursor_with_hard_stop(void) {
    app_nav_state_t s;
    app_nav_init(&s);
    refresh_three(&s);
    load_queue(&s, 3);
    app_nav_door_queue(&s);

    app_nav_knob(&s, +1);
    TEST_ASSERT_EQUAL_UINT(1, s.model.queue_cursor);
    app_nav_knob(&s, +5);
    TEST_ASSERT_EQUAL_UINT(2, s.model.queue_cursor);  // clamps at the last row, no wrap
    app_nav_knob(&s, -5);
    TEST_ASSERT_EQUAL_UINT(0, s.model.queue_cursor);  // clamps at the first row
}

// A playable favorite sits at the (unrelated) favorites cursor, so a tap wrongly wired to
// tap_musik's commit path instead of the queue's own would be caught here: it would play
// "Jazz" (favorites/playlists item_index 0), not seek the queue to TRACK_NR 1.
void test_tap_on_queue_plays_first_row(void) {
    app_nav_state_t s;
    app_nav_init(&s);
    refresh_three(&s);  // sorted: 0 Bedroom(RINCON_B), 1 Kitchen(RINCON_A), 2 Living(RINCON_C)
    sonos_item_t fav[1];
    memset(fav, 0, sizeof(fav));
    strncpy(fav[0].title, "Jazz", SONOS_TITLE_LEN - 1);
    strncpy(fav[0].meta, "<DIDL-Lite/>", SONOS_META_LEN - 1);  // non-empty: playable
    sonos_model_set_list(&s.model, SONOS_LIST_FAVORITES, fav, 1);
    load_queue(&s, 2);  // window starts at 0
    app_nav_door_queue(&s);

    sonos_intent_batch_t b = app_nav_tap(&s);
    TEST_ASSERT_EQUAL_UINT(1, b.count);
    TEST_ASSERT_EQUAL(SONOS_INTENT_PLAY_QUEUE_ITEM, b.intents[0].kind);
    TEST_ASSERT_EQUAL_STRING("RINCON_B", b.intents[0].uuid);  // the selected (index 0) player
    TEST_ASSERT_EQUAL_UINT(1, b.intents[0].item_index);  // TRACK_NR 1: start_index 0 + cursor 0 + 1
    TEST_ASSERT_EQUAL(APP_SURFACE_HOME, s.surface);  // same as tap_musik: commit, then home
}

// A window that does not start at the top of the real queue — the arithmetic
// (queue_start_index + the tapped row's offset) is the one place this feature can quietly get
// the wrong track, and it would only show up past the first loaded page.
void test_tap_on_queue_plays_row_in_later_window(void) {
    app_nav_state_t s;
    app_nav_init(&s);
    refresh_three(&s);
    load_queue_window(&s, 3, 20, 72);  // window [20, 23) of a 72-track queue
    app_nav_door_queue(&s);
    s.model.queue_cursor = 1;  // the window's second row: real queue position 21 (0-based)

    sonos_intent_batch_t b = app_nav_tap(&s);
    TEST_ASSERT_EQUAL_UINT(1, b.count);
    TEST_ASSERT_EQUAL(SONOS_INTENT_PLAY_QUEUE_ITEM, b.intents[0].kind);
    TEST_ASSERT_EQUAL_UINT(22, b.intents[0].item_index);  // TRACK_NR 22: 20 + 1 + 1
    TEST_ASSERT_EQUAL(APP_SURFACE_HOME, s.surface);
}

// The room's transport may be pointed at anything when the tap lands (here: a radio stream
// mid-playback, not the queue) — the decided rule is that the nav layer never special-cases
// this, so the same intent comes out either way; ctl_action_play_queue_item (not host-tested,
// ESP-IDF-dependent) is the one place that unconditionally re-points the transport at the
// room's own queue before seeking, regardless of what it finds there.
void test_tap_on_queue_ignores_what_the_player_was_playing(void) {
    app_nav_state_t s;
    app_nav_init(&s);
    refresh_three(&s);
    strncpy(s.model.players[s.model.selected].track_title, "DR P3", SONOS_TRACK_TITLE_LEN - 1);
    s.model.players[s.model.selected].playing = true;
    load_queue(&s, 2);
    app_nav_door_queue(&s);

    sonos_intent_batch_t b = app_nav_tap(&s);
    TEST_ASSERT_EQUAL_UINT(1, b.count);
    TEST_ASSERT_EQUAL(SONOS_INTENT_PLAY_QUEUE_ITEM, b.intents[0].kind);
    TEST_ASSERT_EQUAL_UINT(1, b.intents[0].item_index);
    TEST_ASSERT_EQUAL(APP_SURFACE_HOME, s.surface);
}

void test_tap_on_queue_with_no_rows_is_a_noop(void) {
    app_nav_state_t s;
    app_nav_init(&s);
    refresh_three(&s);
    load_queue(&s, 0);
    app_nav_door_queue(&s);

    sonos_intent_batch_t b = app_nav_tap(&s);
    TEST_ASSERT_EQUAL_UINT(0, b.count);
    TEST_ASSERT_EQUAL(APP_SURFACE_QUEUE, s.surface);
}

void test_back_from_queue_goes_home(void) {
    app_nav_state_t s;
    app_nav_init(&s);
    refresh_three(&s);
    app_nav_door_queue(&s);
    app_nav_back(&s);
    TEST_ASSERT_EQUAL(APP_SURFACE_HOME, s.surface);
}

// ── hold-to-reorder: grab, drag with the dial, drop, cancel ─────────────────────────────

void test_hold_on_queue_grabs_the_cursor_row(void) {
    app_nav_state_t s;
    app_nav_init(&s);
    refresh_three(&s);
    load_queue(&s, 3);
    app_nav_door_queue(&s);
    s.model.queue_cursor = 1;

    app_nav_queue_hold(&s);

    TEST_ASSERT_TRUE(s.queue_held);
    TEST_ASSERT_EQUAL_UINT(1, s.queue_hold_origin);
}

void test_hold_off_queue_is_a_noop(void) {
    app_nav_state_t s;
    app_nav_init(&s);
    refresh_three(&s);
    app_nav_queue_hold(&s);
    TEST_ASSERT_FALSE(s.queue_held);
}

void test_hold_on_empty_queue_is_a_noop(void) {
    app_nav_state_t s;
    app_nav_init(&s);
    refresh_three(&s);
    load_queue(&s, 0);
    app_nav_door_queue(&s);
    app_nav_queue_hold(&s);
    TEST_ASSERT_FALSE(s.queue_held);
}

// While held, the knob moves the grabbed row instead of the cursor's hard stop.
void test_knob_while_held_moves_the_row_not_just_the_cursor(void) {
    app_nav_state_t s;
    app_nav_init(&s);
    refresh_three(&s);
    load_queue(&s, 3);
    app_nav_door_queue(&s);
    s.model.queue_cursor = 0;
    strncpy(s.model.queue[0].title, "Grabbed", SONOS_TITLE_LEN - 1);
    app_nav_queue_hold(&s);

    app_nav_knob(&s, +1);

    TEST_ASSERT_EQUAL_UINT(1, s.model.queue_cursor);
    TEST_ASSERT_EQUAL_STRING("Grabbed", s.model.queue[1].title);  // the row travelled with it
}

// A second hold cancels: the row walks back to where the grab started and the grab releases,
// without committing anything.
void test_second_hold_cancels_and_restores_original_position(void) {
    app_nav_state_t s;
    app_nav_init(&s);
    refresh_three(&s);
    load_queue(&s, 3);
    app_nav_door_queue(&s);
    s.model.queue_cursor = 0;
    strncpy(s.model.queue[0].title, "Grabbed", SONOS_TITLE_LEN - 1);
    app_nav_queue_hold(&s);
    app_nav_knob(&s, +1);
    app_nav_knob(&s, +1);  // dragged to window index 2

    app_nav_queue_hold(&s);  // second hold: cancel

    TEST_ASSERT_FALSE(s.queue_held);
    TEST_ASSERT_EQUAL_UINT(0, s.model.queue_cursor);
    TEST_ASSERT_EQUAL_STRING("Grabbed", s.model.queue[0].title);
}

// A tap while held drops the row and commits a reorder, staying on QUEUE (not HOME, unlike a
// play-commit tap) — the row already moved by two knob steps lands at real position 3.
void test_tap_while_held_drops_and_commits_reorder_and_stays_on_queue(void) {
    app_nav_state_t s;
    app_nav_init(&s);
    refresh_three(&s);
    load_queue(&s, 3);
    app_nav_door_queue(&s);
    s.model.queue_cursor = 0;
    app_nav_queue_hold(&s);
    app_nav_knob(&s, +1);
    app_nav_knob(&s, +1);

    sonos_intent_batch_t b = app_nav_tap(&s);

    TEST_ASSERT_FALSE(s.queue_held);
    TEST_ASSERT_EQUAL(APP_SURFACE_QUEUE, s.surface);
    TEST_ASSERT_EQUAL_UINT(1, b.count);
    TEST_ASSERT_EQUAL(SONOS_INTENT_REORDER_QUEUE_ITEM, b.intents[0].kind);
    TEST_ASSERT_EQUAL_UINT(1, b.intents[0].item_index);       // original real position
    TEST_ASSERT_EQUAL_UINT32(4, b.intents[0].insert_before);  // 3 + 1: moved down
}

// Dropped back at the origin: releases the grab but sends nothing.
void test_tap_while_held_at_origin_releases_with_no_intent(void) {
    app_nav_state_t s;
    app_nav_init(&s);
    refresh_three(&s);
    load_queue(&s, 3);
    app_nav_door_queue(&s);
    s.model.queue_cursor = 1;
    app_nav_queue_hold(&s);

    sonos_intent_batch_t b = app_nav_tap(&s);

    TEST_ASSERT_FALSE(s.queue_held);
    TEST_ASSERT_EQUAL_UINT(0, b.count);
    TEST_ASSERT_EQUAL(APP_SURFACE_QUEUE, s.surface);
}

// Leaving mid-drag (the back arrow) cancels in place rather than stranding the grab off-screen.
void test_back_while_held_cancels_instead_of_leaving(void) {
    app_nav_state_t s;
    app_nav_init(&s);
    refresh_three(&s);
    load_queue(&s, 3);
    app_nav_door_queue(&s);
    s.model.queue_cursor = 0;
    app_nav_queue_hold(&s);
    app_nav_knob(&s, +1);

    app_nav_back(&s);

    TEST_ASSERT_FALSE(s.queue_held);
    TEST_ASSERT_EQUAL(APP_SURFACE_QUEUE, s.surface);  // not HOME: the drag was cancelled, not left
    TEST_ASSERT_EQUAL_UINT(0, s.model.queue_cursor);
}

// ── Volume (app_screen_volume.h), Now Playing's Volumes door ────────────────────────────────

// Bedroom(0) standalone, Kitchen(1) follows Living(2) — a bonded-pair-style group, same shape
// as the design (docs/design/figma/04-room-pair-volume.png).
static void refresh_grouped(app_nav_state_t *s) {
    sonos_player_t ps[3] = {
        make_player("RINCON_A", "Bedroom", 55, false),
        make_player("RINCON_B", "Kitchen", 24, false),
        make_player("RINCON_C", "Living", 32, true),
    };
    strncpy(ps[1].coordinator, "RINCON_C", SONOS_UUID_LEN - 1);
    sonos_model_refresh(&s->model, ps, 3);
}

void test_door_volume_opens_from_home(void) {
    app_nav_state_t s;
    app_nav_init(&s);
    refresh_grouped(&s);
    app_nav_door_volume(&s);
    TEST_ASSERT_EQUAL(APP_SURFACE_VOLUME, s.surface);
}

void test_door_volume_lists_the_selected_rooms_own_group(void) {
    app_nav_state_t s;
    app_nav_init(&s);
    refresh_grouped(&s);
    for (size_t i = 0; i < s.model.player_count; i++) {
        if (0 == strcmp(s.model.players[i].uuid, "RINCON_B")) s.model.selected = i;
    }
    app_nav_door_volume(&s);
    TEST_ASSERT_EQUAL(APP_SURFACE_VOLUME, s.surface);
    TEST_ASSERT_EQUAL_UINT(2, s.vol_room_count);  // Kitchen + Living, not Bedroom
    TEST_ASSERT_FALSE(s.vol_is_group);
    // The dial keeps adjusting the room it was already on (Kitchen) until a tap retargets it.
    TEST_ASSERT_EQUAL_STRING("RINCON_B", s.model.players[s.vol_rooms[s.vol_target]].uuid);
}

void test_door_volume_is_a_noop_off_home(void) {
    app_nav_state_t s;
    app_nav_init(&s);
    refresh_grouped(&s);
    s.surface = APP_SURFACE_MUSIK;
    app_nav_door_volume(&s);
    TEST_ASSERT_EQUAL(APP_SURFACE_MUSIK, s.surface);
}

void test_volume_tap_row_retargets_the_dial(void) {
    app_nav_state_t s;
    app_nav_init(&s);
    refresh_grouped(&s);
    app_nav_door_volume(&s);  // selected = Bedroom(0): vol_rooms = [Bedroom] only
    // Reopen on Kitchen's group so there is more than one row to retarget onto.
    for (size_t i = 0; i < s.model.player_count; i++) {
        if (0 == strcmp(s.model.players[i].uuid, "RINCON_B")) s.model.selected = i;
    }
    s.surface = APP_SURFACE_HOME;
    app_nav_door_volume(&s);

    app_nav_volume_tap_row(&s, true, 0);
    TEST_ASSERT_TRUE(s.vol_is_group);

    app_nav_volume_tap_row(&s, false, 0);
    TEST_ASSERT_FALSE(s.vol_is_group);
    TEST_ASSERT_EQUAL_UINT(0, s.vol_target);
}

void test_volume_tap_row_out_of_range_is_a_noop(void) {
    app_nav_state_t s;
    app_nav_init(&s);
    refresh_grouped(&s);
    app_nav_door_volume(&s);
    app_nav_volume_tap_row(&s, false, 99);
    TEST_ASSERT_FALSE(s.vol_is_group);
    TEST_ASSERT_EQUAL_UINT(0, s.vol_target);
}

void test_volume_knob_off_screen_is_a_noop(void) {
    app_nav_state_t s;
    app_nav_init(&s);
    refresh_grouped(&s);
    app_volume_turn_batch_t b = app_nav_volume_knob(&s, +1);
    TEST_ASSERT_EQUAL_UINT(0, b.count);
}

void test_volume_knob_on_single_room_sends_one_intent(void) {
    app_nav_state_t s;
    app_nav_init(&s);
    refresh_grouped(&s);
    for (size_t i = 0; i < s.model.player_count; i++) {
        if (0 == strcmp(s.model.players[i].uuid, "RINCON_B")) s.model.selected = i;
    }
    app_nav_door_volume(&s);  // targets Kitchen by default
    app_volume_turn_batch_t b = app_nav_volume_knob(&s, +5);
    TEST_ASSERT_EQUAL_UINT(1, b.count);
    TEST_ASSERT_EQUAL(SONOS_INTENT_SET_VOLUME, b.intents[0].kind);
    TEST_ASSERT_EQUAL_STRING("RINCON_B", b.intents[0].uuid);
    TEST_ASSERT_EQUAL_UINT8(29, b.intents[0].volume);
    // Written back into the model so the next step continues from it.
    size_t kitchen = 0;
    for (size_t i = 0; i < s.model.player_count; i++) {
        if (0 == strcmp(s.model.players[i].uuid, "RINCON_B")) kitchen = i;
    }
    TEST_ASSERT_EQUAL_UINT8(29, s.model.players[kitchen].volume);
}

// The group row's own promise, end to end through app_nav: both rooms move, in one batch —
// proof this needed a bigger batch than the shared 2-slot sonos_intent_batch_t.
void test_volume_knob_on_group_row_sends_an_intent_per_room(void) {
    app_nav_state_t s;
    app_nav_init(&s);
    refresh_grouped(&s);
    for (size_t i = 0; i < s.model.player_count; i++) {
        if (0 == strcmp(s.model.players[i].uuid, "RINCON_B")) s.model.selected = i;
    }
    app_nav_door_volume(&s);
    app_nav_volume_tap_row(&s, true, 0);
    app_volume_turn_batch_t b = app_nav_volume_knob(&s, +5);
    TEST_ASSERT_EQUAL_UINT(2, b.count);  // Kitchen (24->29) and Living (32->37)
}

void test_back_from_volume_goes_home(void) {
    app_nav_state_t s;
    app_nav_init(&s);
    refresh_grouped(&s);
    app_nav_door_volume(&s);
    app_nav_back(&s);
    TEST_ASSERT_EQUAL(APP_SURFACE_HOME, s.surface);
}

int main(void) {
    UNITY_BEGIN();
    RUN_TEST(test_init_starts_on_the_ring);
    RUN_TEST(test_knob_on_home_adjusts_volume);
    RUN_TEST(test_tap_on_home_is_always_a_noop);
    RUN_TEST(test_play_pause_on_home_toggles_the_selected_player);
    RUN_TEST(test_track_next_and_prev_on_home);
    RUN_TEST(test_track_next_with_no_speakers_is_empty);
    RUN_TEST(test_stub_resets_idle_but_changes_nothing);
    RUN_TEST(test_door_musik_opens_musik_from_home);
    RUN_TEST(test_door_musik_is_a_noop_off_home);
    RUN_TEST(test_back_from_musik_goes_home);
    RUN_TEST(test_back_on_home_is_a_noop);
    RUN_TEST(test_knob_on_musik_moves_cursor);
    RUN_TEST(test_knob_on_musik_hard_stops_at_both_ends);
    RUN_TEST(test_knob_crosses_from_last_favorite_into_first_playlist);
    RUN_TEST(test_tap_on_musik_opens_the_choice_sheet_instead_of_playing);
    RUN_TEST(test_tap_on_musik_choice_play_now_plays_the_cursor_item_and_goes_home);
    RUN_TEST(test_tap_on_musik_choice_add_to_queue_enqueues_and_stays_on_musik);
    RUN_TEST(test_musik_choice_knob_hard_stops_at_play_now_for_a_stream);
    RUN_TEST(test_musik_choice_commit_falls_back_to_play_for_a_forced_queue_choice_on_a_stream);
    RUN_TEST(test_back_closes_the_musik_choice_sheet_without_committing);
    RUN_TEST(test_tap_on_musik_with_empty_meta_is_a_noop);
    RUN_TEST(test_item_playable_reflects_whether_meta_survived);
    RUN_TEST(test_item_playable_container_with_blank_meta_is_still_playable);
    RUN_TEST(test_item_playable_favorite_with_blank_meta_is_not_playable);
    RUN_TEST(test_item_playable_with_meta_is_playable_for_either_kind);
    RUN_TEST(test_item_queueable_true_for_a_playable_playlist);
    RUN_TEST(test_item_queueable_false_for_a_playable_stream);
    RUN_TEST(test_item_queueable_false_when_not_playable);
    RUN_TEST(test_idle_resets_on_every_input);
    RUN_TEST(test_idle_tick_off_home_returns_to_home_after_threshold);
    RUN_TEST(test_idle_tick_closes_an_open_musik_choice_sheet_too);
    RUN_TEST(test_idle_tick_on_home_never_moves);
    RUN_TEST(test_provision_sync_active_switches_to_provision_from_home);
    RUN_TEST(test_provision_sync_inactive_returns_to_home);
    RUN_TEST(test_provision_sync_inactive_off_provision_is_a_noop);
    RUN_TEST(test_provision_sync_active_overrides_whatever_surface_was_current);
    RUN_TEST(test_provision_sync_active_twice_stays_on_provision);
    RUN_TEST(test_idle_tick_never_moves_off_provision);
    RUN_TEST(test_provision_ap_should_be_up_when_surface_is_provision);
    RUN_TEST(test_provision_ap_should_be_up_when_surface_is_provision_and_station_associated);
    RUN_TEST(test_provision_ap_should_not_be_up_off_provision);
    RUN_TEST(test_provision_ap_should_not_be_up_off_provision_even_with_station_associated);

    RUN_TEST(test_home_qr_offer_true_once_list_is_empty);
    RUN_TEST(test_home_qr_offer_true_while_looking_on_cold_boot);
    RUN_TEST(test_home_qr_offer_false_while_waking);
    RUN_TEST(test_home_qr_offer_false_once_populated);

    RUN_TEST(test_door_provision_opens_provision_from_home);
    RUN_TEST(test_door_provision_is_a_noop_off_home);
    RUN_TEST(test_room_toggle_opens_from_home_only_and_starts_on_the_selection);
    RUN_TEST(test_room_toggle_again_closes_without_changing_selection);
    RUN_TEST(test_knob_routes_to_room_cursor_while_open_and_hard_stops);
    RUN_TEST(test_room_select_commits_and_closes);
    RUN_TEST(test_room_select_a_different_row_than_the_cursor);
    RUN_TEST(test_room_select_out_of_range_stays_open_and_commits_nothing);
    RUN_TEST(test_room_dismiss_closes_without_changing_selection);
    RUN_TEST(test_room_dismisses_after_10s_untouched);
    RUN_TEST(test_room_commits_2s_after_the_only_detent);
    RUN_TEST(test_room_every_detent_restarts_the_commit_countdown);
    RUN_TEST(test_room_detent_late_in_the_dismiss_window_still_commits_not_dismisses);
    RUN_TEST(test_door_group_rooms_opens_from_home_only);
    RUN_TEST(test_door_group_rooms_seeds_ticks_from_membership);
    RUN_TEST(test_group_rooms_toggle_row_joins_and_leaves);
    RUN_TEST(test_group_rooms_anchor_row_is_locked);
    RUN_TEST(test_group_rooms_toggle_cursor_follows_the_knob);
    RUN_TEST(test_group_rooms_apply_joins_a_newly_ticked_room);
    RUN_TEST(test_group_rooms_apply_with_no_changes_is_empty_but_still_goes_home);
    RUN_TEST(test_group_rooms_apply_leaves_a_room_already_joined_elsewhere);
    RUN_TEST(test_group_rooms_from_a_follower_ticks_its_coordinator);
    RUN_TEST(test_group_rooms_apply_from_a_follower_breaks_the_group);
    RUN_TEST(test_knob_on_group_rooms_moves_cursor_with_hard_stop);
    RUN_TEST(test_back_from_group_rooms_goes_straight_home);
    RUN_TEST(test_gesture_home_right_opens_group_rooms);
    RUN_TEST(test_gesture_home_left_opens_queue);
    RUN_TEST(test_gesture_group_left_goes_back);
    RUN_TEST(test_gesture_queue_right_goes_back);
    RUN_TEST(test_gesture_everything_else_is_none);
    RUN_TEST(test_door_queue_opens_from_home_only);
    RUN_TEST(test_door_queue_is_a_noop_off_home);
    RUN_TEST(test_knob_on_queue_moves_cursor_with_hard_stop);
    RUN_TEST(test_tap_on_queue_plays_first_row);
    RUN_TEST(test_tap_on_queue_plays_row_in_later_window);
    RUN_TEST(test_tap_on_queue_ignores_what_the_player_was_playing);
    RUN_TEST(test_tap_on_queue_with_no_rows_is_a_noop);
    RUN_TEST(test_back_from_queue_goes_home);
    RUN_TEST(test_hold_on_queue_grabs_the_cursor_row);
    RUN_TEST(test_hold_off_queue_is_a_noop);
    RUN_TEST(test_hold_on_empty_queue_is_a_noop);
    RUN_TEST(test_knob_while_held_moves_the_row_not_just_the_cursor);
    RUN_TEST(test_second_hold_cancels_and_restores_original_position);
    RUN_TEST(test_tap_while_held_drops_and_commits_reorder_and_stays_on_queue);
    RUN_TEST(test_tap_while_held_at_origin_releases_with_no_intent);
    RUN_TEST(test_back_while_held_cancels_instead_of_leaving);
    RUN_TEST(test_door_volume_opens_from_home);
    RUN_TEST(test_door_volume_lists_the_selected_rooms_own_group);
    RUN_TEST(test_door_volume_is_a_noop_off_home);
    RUN_TEST(test_volume_tap_row_retargets_the_dial);
    RUN_TEST(test_volume_tap_row_out_of_range_is_a_noop);
    RUN_TEST(test_volume_knob_off_screen_is_a_noop);
    RUN_TEST(test_volume_knob_on_single_room_sends_one_intent);
    RUN_TEST(test_volume_knob_on_group_row_sends_an_intent_per_room);
    RUN_TEST(test_back_from_volume_goes_home);
    return UNITY_END();
}
