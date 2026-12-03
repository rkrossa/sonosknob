// Host unit tests for the Sonos decision layer (components/sonos/sonos_model.c).
// Pure C, no ESP-IDF, no LVGL.
#define _POSIX_C_SOURCE 200809L  // strnlen
#include <stdio.h>
#include <string.h>
#include "unity.h"
#include "sonos_model.h"
#include "sonos_ctl_pure.h"  // sonos_ctl_has_more: the windowed-queue "more to come" guard below

void setUp(void) {}
void tearDown(void) {}

// A fully-read player: every field counts as known this cycle, matching the common case
// (every SOAP call succeeded). test_refresh_merge_* below builds its own not-fully-read
// players directly, to exercise sonos_model_refresh()'s per-field merge.
static sonos_player_t make_player(const char *uuid, const char *name,
                                   uint8_t volume, const char *coordinator) {
    sonos_player_t p;
    memset(&p, 0, sizeof(p));
    strncpy(p.uuid, uuid, SONOS_UUID_LEN - 1);
    strncpy(p.name, name, SONOS_NAME_LEN - 1);
    strncpy(p.ip, "10.0.0.1", SONOS_IP_LEN - 1);
    strncpy(p.coordinator, coordinator ? coordinator : uuid, SONOS_UUID_LEN - 1);
    p.volume = volume;
    p.volume_known = true;
    p.muted_known = true;
    p.transport_known = true;
    p.track_known = true;
    return p;
}

static void refresh_three(sonos_model_t *m) {
    sonos_player_t ps[3] = {
        make_player("RINCON_A", "Kitchen", 20, NULL),
        make_player("RINCON_B", "Bedroom", 30, NULL),
        make_player("RINCON_C", "Living", 40, NULL),
    };
    sonos_model_refresh(m, ps, 3);
}

// ── volume: clamp both ends, never wraps ─────────────────────────────────
void test_volume_clamps_at_100(void) {
    sonos_model_t m;
    sonos_model_init(&m);
    refresh_three(&m);
    m.players[m.selected].volume = 95;
    sonos_intent_t in = sonos_knob_volume(&m, 10);
    TEST_ASSERT_EQUAL(SONOS_INTENT_SET_VOLUME, in.kind);
    TEST_ASSERT_EQUAL_UINT8(100, in.volume);
    TEST_ASSERT_EQUAL_UINT8(100, m.players[m.selected].volume);
}

void test_volume_clamps_at_0(void) {
    sonos_model_t m;
    sonos_model_init(&m);
    refresh_three(&m);
    m.players[m.selected].volume = 5;
    sonos_intent_t in = sonos_knob_volume(&m, -10);
    TEST_ASSERT_EQUAL(SONOS_INTENT_SET_VOLUME, in.kind);
    TEST_ASSERT_EQUAL_UINT8(0, in.volume);
    TEST_ASSERT_EQUAL_UINT8(0, m.players[m.selected].volume);
}

void test_volume_step_does_not_wrap_past_zero(void) {
    sonos_model_t m;
    sonos_model_init(&m);
    refresh_three(&m);
    m.players[m.selected].volume = 2;
    sonos_knob_volume(&m, -5);
    TEST_ASSERT_EQUAL_UINT8(0, m.players[m.selected].volume);
}

// ── player selection: wraps both directions ──────────────────────────────
void test_player_selection_wraps_forward(void) {
    sonos_model_t m;
    sonos_model_init(&m);
    refresh_three(&m);
    m.selected = 2;
    sonos_knob_player(&m, 1);
    TEST_ASSERT_EQUAL_UINT(0, m.selected);
}

void test_player_selection_wraps_backward(void) {
    sonos_model_t m;
    sonos_model_init(&m);
    refresh_three(&m);
    m.selected = 0;
    sonos_knob_player(&m, -1);
    TEST_ASSERT_EQUAL_UINT(2, m.selected);
}

// ── list cursor: wraps both directions ────────────────────────────────────
static void load_two_items(sonos_model_t *m) {
    sonos_item_t items[2];
    memset(items, 0, sizeof(items));
    strncpy(items[0].title, "Jazz", SONOS_TITLE_LEN - 1);
    strncpy(items[1].title, "Rock", SONOS_TITLE_LEN - 1);
    sonos_model_set_list(m, SONOS_LIST_FAVORITES, items, 2);
}

void test_list_cursor_wraps_forward(void) {
    sonos_model_t m;
    sonos_model_init(&m);
    load_two_items(&m);
    m.cursor = 1;
    sonos_knob_list(&m, 1);
    TEST_ASSERT_EQUAL_UINT(0, m.cursor);
}

void test_list_cursor_wraps_backward(void) {
    sonos_model_t m;
    sonos_model_init(&m);
    load_two_items(&m);
    m.cursor = 0;
    sonos_knob_list(&m, -1);
    TEST_ASSERT_EQUAL_UINT(1, m.cursor);
}

// ── tap commit ─────────────────────────────────────────────────────────────
void test_tap_commit_plays_item_on_selected_player(void) {
    sonos_model_t m;
    sonos_model_init(&m);
    refresh_three(&m);
    load_two_items(&m);
    m.cursor = 1;
    m.selected = 1;  // sorted: 0 Bedroom, 1 Kitchen, 2 Living
    sonos_intent_t in = sonos_tap_commit(&m);
    TEST_ASSERT_EQUAL(SONOS_INTENT_PLAY_ITEM, in.kind);
    TEST_ASSERT_EQUAL_UINT(1, in.item_index);
    TEST_ASSERT_EQUAL_STRING("RINCON_A", in.uuid);
}

void test_tap_commit_none_when_list_empty(void) {
    sonos_model_t m;
    sonos_model_init(&m);
    refresh_three(&m);
    sonos_intent_t in = sonos_tap_commit(&m);
    TEST_ASSERT_EQUAL(SONOS_INTENT_NONE, in.kind);
}

// ── sonos_item_is_stream: read from the uri scheme, not the title ─────────
void test_item_is_stream_true_for_sonosapi_stream_uri(void) {
    sonos_item_t it;
    memset(&it, 0, sizeof(it));
    strncpy(it.title, "DR P3", SONOS_TITLE_LEN - 1);
    strncpy(it.uri, "x-sonosapi-stream:s12345?sid=254", SONOS_URI_LEN - 1);
    TEST_ASSERT_TRUE(sonos_item_is_stream(&it));
}

void test_item_is_stream_true_for_rincon_mp3radio_uri(void) {
    sonos_item_t it;
    memset(&it, 0, sizeof(it));
    strncpy(it.uri, "x-rincon-mp3radio://https://live-icy.dr.dk/A/A05H.mp3", SONOS_URI_LEN - 1);
    TEST_ASSERT_TRUE(sonos_item_is_stream(&it));
}

void test_item_is_stream_false_for_a_library_track_uri(void) {
    sonos_item_t it;
    memset(&it, 0, sizeof(it));
    strncpy(it.title, "x-sonosapi-stream radio hits", SONOS_TITLE_LEN - 1);  // title is not uri
    strncpy(it.uri, "x-file-cifs://ArchiveNasX7Pro/music/01 Skyline.m4a", SONOS_URI_LEN - 1);
    TEST_ASSERT_FALSE(sonos_item_is_stream(&it));
}

void test_item_is_stream_false_for_a_saved_playlist_uri(void) {
    sonos_item_t it;
    memset(&it, 0, sizeof(it));
    strncpy(it.uri, "file:///jffs/settings/savedqueues.rsq#1", SONOS_URI_LEN - 1);
    it.is_container = true;
    TEST_ASSERT_FALSE(sonos_item_is_stream(&it));
}

// ── sonos_item_is_playable: the shared rule app_nav and the browse path must agree on ──────
void test_item_is_playable_favorite_with_meta(void) {
    sonos_item_t it;
    memset(&it, 0, sizeof(it));
    strncpy(it.uri, "x-sonosapi-stream:s1", SONOS_URI_LEN - 1);
    strncpy(it.meta, "<DIDL-Lite/>", SONOS_META_LEN - 1);
    TEST_ASSERT_TRUE(sonos_item_is_playable(&it));
}

// The "Skyline" favorite: its DIDL entry overflowed the meta buffer, so meta is empty even
// though uri is not — a favorite is its own resource and has nothing else to send.
void test_item_is_playable_favorite_without_meta_is_false(void) {
    sonos_item_t it;
    memset(&it, 0, sizeof(it));
    strncpy(it.uri, "x-sonosapi-stream:s1", SONOS_URI_LEN - 1);
    TEST_ASSERT_FALSE(sonos_item_is_playable(&it));
}

void test_item_is_playable_playlist_with_uri_ignores_meta(void) {
    sonos_item_t it;
    memset(&it, 0, sizeof(it));
    it.is_container = true;
    strncpy(it.uri, "file:///jffs/settings/savedqueues.rsq#1", SONOS_URI_LEN - 1);
    TEST_ASSERT_TRUE(sonos_item_is_playable(&it));
}

void test_item_is_playable_playlist_without_uri_is_false(void) {
    sonos_item_t it;
    memset(&it, 0, sizeof(it));
    it.is_container = true;
    TEST_ASSERT_FALSE(sonos_item_is_playable(&it));
}

// ── add-to-queue commit ─────────────────────────────────────────────────────
static void load_one_playlist(sonos_model_t *m) {
    sonos_item_t items[1];
    memset(items, 0, sizeof(items));
    strncpy(items[0].title, "Dinner", SONOS_TITLE_LEN - 1);
    strncpy(items[0].uri, "file:///jffs/settings/savedqueues.rsq#1", SONOS_URI_LEN - 1);
    strncpy(items[0].meta, "<DIDL-Lite/>", SONOS_META_LEN - 1);
    sonos_model_set_list(m, SONOS_LIST_PLAYLISTS, items, 1);
}

void test_add_to_queue_commit_enqueues_item_on_selected_player(void) {
    sonos_model_t m;
    sonos_model_init(&m);
    refresh_three(&m);
    load_one_playlist(&m);
    m.cursor = 0;
    m.selected = 1;  // sorted: 0 Bedroom, 1 Kitchen, 2 Living
    sonos_intent_t in = sonos_add_to_queue_commit(&m);
    TEST_ASSERT_EQUAL(SONOS_INTENT_ADD_TO_QUEUE, in.kind);
    TEST_ASSERT_EQUAL_UINT(0, in.item_index);
    TEST_ASSERT_EQUAL_STRING("RINCON_A", in.uuid);
}

void test_add_to_queue_commit_none_when_list_empty(void) {
    sonos_model_t m;
    sonos_model_init(&m);
    refresh_three(&m);
    sonos_intent_t in = sonos_add_to_queue_commit(&m);
    TEST_ASSERT_EQUAL(SONOS_INTENT_NONE, in.kind);
}

// A stream has no track list: refused even though it is otherwise a perfectly playable favorite
// with real metadata — the same refusal the UI gate (app_nav_item_queueable) applies first.
void test_add_to_queue_commit_refuses_a_stream(void) {
    sonos_model_t m;
    sonos_model_init(&m);
    refresh_three(&m);
    sonos_item_t items[1];
    memset(items, 0, sizeof(items));
    strncpy(items[0].title, "DR P3", SONOS_TITLE_LEN - 1);
    strncpy(items[0].uri, "x-sonosapi-stream:s1", SONOS_URI_LEN - 1);
    strncpy(items[0].meta, "<DIDL-Lite/>", SONOS_META_LEN - 1);
    sonos_model_set_list(&m, SONOS_LIST_FAVORITES, items, 1);
    m.cursor = 0;
    sonos_intent_t in = sonos_add_to_queue_commit(&m);
    TEST_ASSERT_EQUAL(SONOS_INTENT_NONE, in.kind);
}

// ── refresh: selection survives / is lost ─────────────────────────────────
void test_refresh_preserves_selection_by_uuid(void) {
    sonos_model_t m;
    sonos_model_init(&m);
    refresh_three(&m);
    // Select "Living" (RINCON_C) by scanning for it.
    for (size_t i = 0; i < m.player_count; i++) {
        if (0 == strcmp(m.players[i].uuid, "RINCON_C")) { m.selected = i; }
    }
    char selected_uuid[SONOS_UUID_LEN];
    strcpy(selected_uuid, m.players[m.selected].uuid);

    // Refresh with the same players in a different order.
    sonos_player_t ps[3] = {
        make_player("RINCON_C", "Living", 40, NULL),
        make_player("RINCON_A", "Kitchen", 20, NULL),
        make_player("RINCON_B", "Bedroom", 30, NULL),
    };
    sonos_model_refresh(&m, ps, 3);

    TEST_ASSERT_EQUAL_STRING(selected_uuid, m.players[m.selected].uuid);
}

// Same shared rule the browse list's cursor uses (sonos_selection_track, sonos_selection.h):
// a selection whose identity is gone lands on a sane neighbour, clamped into the new list,
// rather than always snapping back to the top.
void test_refresh_lands_on_a_neighbour_when_selected_player_gone(void) {
    sonos_model_t m;
    sonos_model_init(&m);
    refresh_three(&m);
    for (size_t i = 0; i < m.player_count; i++) {
        if (0 == strcmp(m.players[i].uuid, "RINCON_C")) { m.selected = i; }
    }
    size_t old_selected = m.selected;  // last of 3 (sorted: Bedroom, Kitchen, Living)

    sonos_player_t ps[2] = {
        make_player("RINCON_A", "Kitchen", 20, NULL),
        make_player("RINCON_B", "Bedroom", 30, NULL),
    };
    sonos_model_refresh(&m, ps, 2);

    TEST_ASSERT_EQUAL_UINT(old_selected, 2);
    TEST_ASSERT_EQUAL_UINT(1, m.selected);  // clamped to the new last row, not reset to 0
}

void test_refresh_sorts_players_by_name(void) {
    sonos_model_t m;
    sonos_model_init(&m);
    sonos_player_t ps[3] = {
        make_player("RINCON_C", "Zebra", 1, NULL),
        make_player("RINCON_A", "Alpha", 1, NULL),
        make_player("RINCON_B", "Mango", 1, NULL),
    };
    sonos_model_refresh(&m, ps, 3);
    TEST_ASSERT_EQUAL_STRING("Alpha", m.players[0].name);
    TEST_ASSERT_EQUAL_STRING("Mango", m.players[1].name);
    TEST_ASSERT_EQUAL_STRING("Zebra", m.players[2].name);
}

// ── grouping: join, join-while-already-following, leave ──────────────────
void test_join_simple(void) {
    sonos_model_t m;
    sonos_model_init(&m);
    refresh_three(&m);
    m.selected = 0;  // Kitchen is coordinator
    size_t other = 1;
    sonos_intent_batch_t b = sonos_join(&m, other);
    TEST_ASSERT_EQUAL_UINT(1, b.count);
    TEST_ASSERT_EQUAL(SONOS_INTENT_JOIN, b.intents[0].kind);
    TEST_ASSERT_EQUAL_STRING(m.players[other].uuid, b.intents[0].uuid);
    TEST_ASSERT_EQUAL_STRING(m.players[0].uuid, b.intents[0].coordinator);
    TEST_ASSERT_EQUAL_STRING(m.players[0].uuid, m.players[other].coordinator);
}

void test_join_player_already_following_another_coordinator(void) {
    sonos_model_t m;
    sonos_model_init(&m);
    refresh_three(&m);
    // Player 2 (Living) already follows player 1 (Bedroom).
    strcpy(m.players[2].coordinator, m.players[1].uuid);
    m.selected = 0;  // Kitchen

    sonos_intent_batch_t b = sonos_join(&m, 2);

    TEST_ASSERT_EQUAL_UINT(2, b.count);
    TEST_ASSERT_EQUAL(SONOS_INTENT_LEAVE, b.intents[0].kind);
    TEST_ASSERT_EQUAL_STRING(m.players[2].uuid, b.intents[0].uuid);
    TEST_ASSERT_EQUAL(SONOS_INTENT_JOIN, b.intents[1].kind);
    TEST_ASSERT_EQUAL_STRING(m.players[2].uuid, b.intents[1].uuid);
    TEST_ASSERT_EQUAL_STRING(m.players[0].uuid, b.intents[1].coordinator);
    TEST_ASSERT_EQUAL_STRING(m.players[0].uuid, m.players[2].coordinator);
}

void test_join_self_is_noop(void) {
    sonos_model_t m;
    sonos_model_init(&m);
    refresh_three(&m);
    m.selected = 0;
    sonos_intent_batch_t b = sonos_join(&m, 0);
    TEST_ASSERT_EQUAL_UINT(0, b.count);
}

void test_leave_restores_standing_alone(void) {
    sonos_model_t m;
    sonos_model_init(&m);
    refresh_three(&m);
    m.selected = 0;
    sonos_join(&m, 1);
    TEST_ASSERT_EQUAL_STRING(m.players[0].uuid, m.players[1].coordinator);

    sonos_intent_t in = sonos_leave(&m, 1);
    TEST_ASSERT_EQUAL(SONOS_INTENT_LEAVE, in.kind);
    TEST_ASSERT_EQUAL_STRING(m.players[1].uuid, in.uuid);
    TEST_ASSERT_EQUAL_STRING(m.players[1].uuid, m.players[1].coordinator);
}

void test_leave_already_alone_is_none(void) {
    sonos_model_t m;
    sonos_model_init(&m);
    refresh_three(&m);
    sonos_intent_t in = sonos_leave(&m, 1);
    TEST_ASSERT_EQUAL(SONOS_INTENT_NONE, in.kind);
}

// ── empty system: handled without crashing ────────────────────────────────
void test_empty_system_knob_and_tap_are_safe(void) {
    sonos_model_t m;
    sonos_model_init(&m);

    sonos_knob_player(&m, 1);
    sonos_knob_list(&m, -1);
    sonos_intent_t vol = sonos_knob_volume(&m, 5);
    sonos_intent_t tap = sonos_tap_commit(&m);
    sonos_intent_t lv = sonos_leave(&m, 0);
    sonos_intent_batch_t jn = sonos_join(&m, 0);

    TEST_ASSERT_EQUAL(SONOS_INTENT_NONE, vol.kind);
    TEST_ASSERT_EQUAL(SONOS_INTENT_NONE, tap.kind);
    TEST_ASSERT_EQUAL(SONOS_INTENT_NONE, lv.kind);
    TEST_ASSERT_EQUAL_UINT(0, jn.count);
    TEST_ASSERT_NULL(sonos_model_selected_player(&m));
    TEST_ASSERT_EQUAL_UINT(0, m.selected);
    TEST_ASSERT_EQUAL_UINT(0, m.cursor);
}

// ── grouping against real Sonos semantics ────────────────────────────────
void test_join_targets_the_groups_coordinator_not_a_follower(void) {
    sonos_model_t m;
    sonos_model_init(&m);
    refresh_three(&m);
    // Kitchen already follows Bedroom; Kitchen is the selected player.
    strcpy(m.players[1].coordinator, m.players[0].uuid);
    m.selected = 1;

    sonos_intent_batch_t b = sonos_join(&m, 2);  // Living

    TEST_ASSERT_EQUAL_UINT(1, b.count);
    TEST_ASSERT_EQUAL(SONOS_INTENT_JOIN, b.intents[0].kind);
    TEST_ASSERT_EQUAL_STRING("RINCON_B", b.intents[0].coordinator);
    TEST_ASSERT_EQUAL_STRING("RINCON_B", m.players[2].coordinator);
}

void test_join_player_already_in_the_target_group_is_noop(void) {
    sonos_model_t m;
    sonos_model_init(&m);
    refresh_three(&m);
    strcpy(m.players[2].coordinator, m.players[0].uuid);  // Living follows Bedroom
    m.selected = 0;

    sonos_intent_batch_t b = sonos_join(&m, 2);

    TEST_ASSERT_EQUAL_UINT(0, b.count);
    TEST_ASSERT_EQUAL_STRING("RINCON_B", m.players[2].coordinator);
}

void test_join_coordinator_takes_its_followers_along(void) {
    sonos_model_t m;
    sonos_model_init(&m);
    refresh_three(&m);
    strcpy(m.players[2].coordinator, m.players[1].uuid);  // Living follows Kitchen
    m.selected = 0;                                       // Bedroom

    sonos_intent_batch_t b = sonos_join(&m, 1);  // Kitchen, a coordinator

    TEST_ASSERT_EQUAL_UINT(1, b.count);
    TEST_ASSERT_EQUAL(SONOS_INTENT_JOIN, b.intents[0].kind);
    TEST_ASSERT_EQUAL_STRING("RINCON_A", b.intents[0].uuid);
    TEST_ASSERT_EQUAL_STRING("RINCON_B", m.players[1].coordinator);
    // No coordinator chain may survive: Living must not follow a follower.
    TEST_ASSERT_EQUAL_STRING("RINCON_B", m.players[2].coordinator);
}

void test_changing_selection_leaves_group_membership_alone(void) {
    sonos_model_t m;
    sonos_model_init(&m);
    refresh_three(&m);
    m.selected = 0;
    sonos_join(&m, 1);

    sonos_knob_player(&m, 2);

    TEST_ASSERT_EQUAL_UINT(2, m.selected);
    TEST_ASSERT_EQUAL_STRING("RINCON_B", m.players[1].coordinator);
    TEST_ASSERT_EQUAL_STRING("RINCON_B", m.players[0].coordinator);
    TEST_ASSERT_EQUAL_STRING("RINCON_C", m.players[2].coordinator);
}

// ── grouping: a player discovered before its coordinator is known ─────────
void test_leave_on_player_with_empty_coordinator_is_none(void) {
    sonos_model_t m;
    sonos_model_init(&m);
    refresh_three(&m);
    strcpy(m.players[1].coordinator, "");  // group state not read yet

    sonos_intent_t in = sonos_leave(&m, 1);

    TEST_ASSERT_EQUAL(SONOS_INTENT_NONE, in.kind);
    TEST_ASSERT_EQUAL_STRING("", m.players[1].coordinator);
}

void test_join_player_with_empty_coordinator_emits_single_join(void) {
    sonos_model_t m;
    sonos_model_init(&m);
    refresh_three(&m);
    strcpy(m.players[1].coordinator, "");  // group state not read yet
    m.selected = 0;                        // Kitchen is coordinator

    sonos_intent_batch_t b = sonos_join(&m, 1);

    TEST_ASSERT_EQUAL_UINT(1, b.count);
    TEST_ASSERT_EQUAL(SONOS_INTENT_JOIN, b.intents[0].kind);
    TEST_ASSERT_EQUAL_STRING(m.players[1].uuid, b.intents[0].uuid);
    TEST_ASSERT_EQUAL_STRING(m.players[0].uuid, b.intents[0].coordinator);
}

// ── boundaries: ingest termination and capacity ───────────────────────────
void test_refresh_terminates_unterminated_fields(void) {
    sonos_player_t p;
    memset(&p, 0, sizeof(p));
    memset(p.uuid, 'A', SONOS_UUID_LEN);  // fills the array, no terminator
    memset(p.name, 'B', SONOS_NAME_LEN);
    strncpy(p.ip, "10.0.0.1", SONOS_IP_LEN - 1);

    sonos_model_t m;
    sonos_model_init(&m);
    sonos_model_refresh(&m, &p, 1);

    TEST_ASSERT_EQUAL_UINT(SONOS_UUID_LEN - 1, strlen(m.players[0].uuid));
    TEST_ASSERT_EQUAL_UINT(SONOS_NAME_LEN - 1, strlen(m.players[0].name));
}

// Generic over SONOS_PLAYER_STR_FIELDS (sonos_types.h) rather than naming fields here by
// hand: every byte of the ingested player starts non-NUL, so a field terminate_player()
// (sonos_model.c) forgets reads as "no NUL within its own capacity" instead of silently
// passing because this test happened not to check it.
void test_refresh_terminates_every_char_field_generically(void) {
    sonos_player_t p;
    memset(&p, 0xFF, sizeof(p));

    sonos_model_t m;
    sonos_model_init(&m);
    sonos_model_refresh(&m, &p, 1);

#define ASSERT_FIELD_TERMINATED(field, len) \
    TEST_ASSERT_EQUAL_UINT((size_t)(len) - 1, strnlen(m.players[0].field, (size_t)(len)));
    SONOS_PLAYER_STR_FIELDS(ASSERT_FIELD_TERMINATED)
#undef ASSERT_FIELD_TERMINATED
}

void test_refresh_caps_at_max_players(void) {
    sonos_player_t ps[SONOS_MAX_PLAYERS + 1];
    for (size_t i = 0; i < SONOS_MAX_PLAYERS + 1; i++) {
        char uuid[SONOS_UUID_LEN];
        char name[SONOS_NAME_LEN];
        snprintf(uuid, sizeof(uuid), "RINCON_%02u", (unsigned)i);
        snprintf(name, sizeof(name), "Room%02u", (unsigned)i);
        ps[i] = make_player(uuid, name, 10, NULL);
    }
    sonos_model_t m;
    sonos_model_init(&m);
    sonos_model_refresh(&m, ps, SONOS_MAX_PLAYERS + 1);
    TEST_ASSERT_EQUAL_UINT(SONOS_MAX_PLAYERS, m.player_count);
    TEST_ASSERT_EQUAL_STRING("Room00", m.players[0].name);
}

// Favorites and playlists are loaded independently and coexist as one combined list,
// favorites first then playlists (see sonos_model.h).
void test_favorites_and_playlists_coexist_as_one_combined_list(void) {
    sonos_item_t favs[2], lists[1];
    memset(favs, 0, sizeof(favs));
    memset(lists, 0, sizeof(lists));
    snprintf(favs[0].title, SONOS_TITLE_LEN, "Jazz");
    snprintf(favs[1].title, SONOS_TITLE_LEN, "Rock");
    snprintf(lists[0].title, SONOS_TITLE_LEN, "Roadtrip");

    sonos_model_t m;
    sonos_model_init(&m);
    sonos_model_set_list(&m, SONOS_LIST_FAVORITES, favs, 2);
    sonos_model_set_list(&m, SONOS_LIST_PLAYLISTS, lists, 1);

    TEST_ASSERT_EQUAL_UINT(3, sonos_model_item_count(&m));
    TEST_ASSERT_EQUAL(SONOS_LIST_FAVORITES, sonos_model_list_kind_at(&m, 0));
    TEST_ASSERT_EQUAL(SONOS_LIST_FAVORITES, sonos_model_list_kind_at(&m, 1));
    TEST_ASSERT_EQUAL(SONOS_LIST_PLAYLISTS, sonos_model_list_kind_at(&m, 2));
    TEST_ASSERT_EQUAL_STRING("Roadtrip", sonos_model_item_at(&m, 2)->title);
    TEST_ASSERT_NULL(sonos_model_item_at(&m, 3));
}

// sonos_model_set_list is the one place that stamps is_container — app_nav's playable gate and
// ctl_action_play_item's wire decision (sonos_ctl_action.c) both read it instead of each
// recomputing "which list did this come from" on their own.
void test_set_list_stamps_is_container_by_kind(void) {
    sonos_item_t favs[1], lists[1];
    memset(favs, 0, sizeof(favs));
    memset(lists, 0, sizeof(lists));
    lists[0].is_container = false;  // even a mis-flagged input item is overwritten by kind

    sonos_model_t m;
    sonos_model_init(&m);
    sonos_model_set_list(&m, SONOS_LIST_FAVORITES, favs, 1);
    sonos_model_set_list(&m, SONOS_LIST_PLAYLISTS, lists, 1);

    TEST_ASSERT_FALSE(sonos_model_item_at(&m, 0)->is_container);
    TEST_ASSERT_TRUE(sonos_model_item_at(&m, 1)->is_container);
}

void test_set_list_caps_at_max_items(void) {
    sonos_item_t items[SONOS_MAX_ITEMS + 1];
    memset(items, 0, sizeof(items));
    for (size_t i = 0; i < SONOS_MAX_ITEMS + 1; i++) {
        snprintf(items[i].title, SONOS_TITLE_LEN, "Item%02u", (unsigned)i);
    }
    sonos_model_t m;
    sonos_model_init(&m);
    m.cursor = 5;
    sonos_model_set_list(&m, SONOS_LIST_PLAYLISTS, items, SONOS_MAX_ITEMS + 1);
    TEST_ASSERT_EQUAL_UINT(SONOS_MAX_ITEMS, sonos_model_item_count(&m));
    TEST_ASSERT_EQUAL_UINT(0, m.cursor);
    TEST_ASSERT_EQUAL_STRING("Item23",
        sonos_model_item_at(&m, SONOS_MAX_ITEMS - 1)->title);
}

// ── browse landing: a reload must not move the cursor off the row the owner is on ─────────
// Same shared rule the player ring uses (sonos_selection_track, sonos_selection.h), keyed on
// sonos_item_t.id instead of a player's uuid. One bug behind these: the periodic refresh in
// app_screen.c re-browses Musik every few seconds, and opening the door lands two browses
// (favorites then playlists) back to back.

void test_set_list_keeps_cursor_when_relist_comes_back_identical(void) {
    sonos_item_t favs[2];
    memset(favs, 0, sizeof(favs));
    snprintf(favs[0].id, SONOS_ID_LEN, "FV:1");
    snprintf(favs[1].id, SONOS_ID_LEN, "FV:2");

    sonos_model_t m;
    sonos_model_init(&m);
    sonos_model_set_list(&m, SONOS_LIST_FAVORITES, favs, 2);
    m.cursor = 1;  // the owner turned onto the second row

    sonos_model_set_list(&m, SONOS_LIST_FAVORITES, favs, 2);  // periodic refresh, unchanged

    TEST_ASSERT_EQUAL_UINT(1, m.cursor);
}

void test_set_list_keeps_cursor_when_playlists_arrive_after_favorites(void) {
    sonos_item_t favs[2];
    memset(favs, 0, sizeof(favs));
    snprintf(favs[0].id, SONOS_ID_LEN, "FV:1");
    snprintf(favs[1].id, SONOS_ID_LEN, "FV:2");
    sonos_item_t lists[1];
    memset(lists, 0, sizeof(lists));
    snprintf(lists[0].id, SONOS_ID_LEN, "SQ:1");

    sonos_model_t m;
    sonos_model_init(&m);
    sonos_model_set_list(&m, SONOS_LIST_FAVORITES, favs, 2);
    m.cursor = 1;  // the owner turned onto the second favorite, FV:2

    sonos_model_set_list(&m, SONOS_LIST_PLAYLISTS, lists, 1);  // the door's second browse lands

    TEST_ASSERT_EQUAL_UINT(1, m.cursor);  // still FV:2, not reset by the playlists landing
}

void test_set_list_lands_on_neighbour_when_list_shrinks_past_cursor(void) {
    sonos_item_t favs3[3];
    memset(favs3, 0, sizeof(favs3));
    snprintf(favs3[0].id, SONOS_ID_LEN, "FV:1");
    snprintf(favs3[1].id, SONOS_ID_LEN, "FV:2");
    snprintf(favs3[2].id, SONOS_ID_LEN, "FV:3");

    sonos_model_t m;
    sonos_model_init(&m);
    sonos_model_set_list(&m, SONOS_LIST_FAVORITES, favs3, 3);
    m.cursor = 2;  // on FV:3, the last row

    sonos_item_t favs2[2];
    memset(favs2, 0, sizeof(favs2));
    snprintf(favs2[0].id, SONOS_ID_LEN, "FV:1");
    snprintf(favs2[1].id, SONOS_ID_LEN, "FV:2");
    sonos_model_set_list(&m, SONOS_LIST_FAVORITES, favs2, 2);  // FV:3 removed

    TEST_ASSERT_EQUAL_UINT(1, m.cursor);  // the new last row, not out of bounds, not the top
}

void test_set_list_starts_at_top_for_a_genuinely_fresh_list(void) {
    sonos_item_t lists[2];
    memset(lists, 0, sizeof(lists));
    snprintf(lists[0].id, SONOS_ID_LEN, "SQ:1");
    snprintf(lists[1].id, SONOS_ID_LEN, "SQ:2");

    sonos_model_t m;
    sonos_model_init(&m);  // nothing browsed yet: no selection to anchor on

    sonos_model_set_list(&m, SONOS_LIST_PLAYLISTS, lists, 2);

    TEST_ASSERT_EQUAL_UINT(0, m.cursor);
}

// ── the room's own queue (Q:0): its own window/total/cursor, never spliced into
// favorites/playlists (sonos_model_set_list, untouched by any of this) ──────────────────────

void test_set_queue_keeps_cursor_when_window_reloads_identical(void) {
    sonos_item_t q[2];
    memset(q, 0, sizeof(q));
    snprintf(q[0].id, SONOS_ID_LEN, "Q:0/1");
    snprintf(q[1].id, SONOS_ID_LEN, "Q:0/2");

    sonos_model_t m;
    sonos_model_init(&m);
    sonos_model_set_queue(&m, q, 2, 0, 2);
    m.queue_cursor = 1;  // the owner turned onto the second track

    sonos_model_set_queue(&m, q, 2, 0, 2);  // periodic refresh, unchanged

    TEST_ASSERT_EQUAL_UINT(1, m.queue_cursor);
}

void test_set_queue_lands_on_neighbour_when_window_shrinks_past_cursor(void) {
    sonos_item_t q3[3];
    memset(q3, 0, sizeof(q3));
    snprintf(q3[0].id, SONOS_ID_LEN, "Q:0/1");
    snprintf(q3[1].id, SONOS_ID_LEN, "Q:0/2");
    snprintf(q3[2].id, SONOS_ID_LEN, "Q:0/3");

    sonos_model_t m;
    sonos_model_init(&m);
    sonos_model_set_queue(&m, q3, 3, 0, 3);
    m.queue_cursor = 2;  // on the last row

    sonos_item_t q2[2];
    memset(q2, 0, sizeof(q2));
    snprintf(q2[0].id, SONOS_ID_LEN, "Q:0/1");
    snprintf(q2[1].id, SONOS_ID_LEN, "Q:0/2");
    sonos_model_set_queue(&m, q2, 2, 0, 2);  // Q:0/3 removed

    TEST_ASSERT_EQUAL_UINT(1, m.queue_cursor);  // the new last row, not out of bounds
}

// A room change: a totally different room's queue lands (different ids throughout), favorites
// and playlists must come out exactly as they went in — set_queue touches nothing of theirs.
void test_set_queue_room_change_replaces_queue_but_not_favorites(void) {
    sonos_item_t favs[1];
    memset(favs, 0, sizeof(favs));
    snprintf(favs[0].id, SONOS_ID_LEN, "FV:1");

    sonos_model_t m;
    sonos_model_init(&m);
    sonos_model_set_list(&m, SONOS_LIST_FAVORITES, favs, 1);

    sonos_item_t kitchen_q[2];
    memset(kitchen_q, 0, sizeof(kitchen_q));
    snprintf(kitchen_q[0].id, SONOS_ID_LEN, "Q:0/1");
    snprintf(kitchen_q[1].id, SONOS_ID_LEN, "Q:0/2");
    sonos_model_set_queue(&m, kitchen_q, 2, 0, 2);
    m.queue_cursor = 1;

    sonos_item_t bedroom_q[1];
    memset(bedroom_q, 0, sizeof(bedroom_q));
    snprintf(bedroom_q[0].id, SONOS_ID_LEN, "Q:0/99");  // a different room's queue entirely
    sonos_model_set_queue(&m, bedroom_q, 1, 0, 1);

    TEST_ASSERT_EQUAL_UINT(1, m.queue_count);
    TEST_ASSERT_EQUAL_STRING("Q:0/99", m.queue[0].id);
    TEST_ASSERT_EQUAL_UINT(0, m.queue_cursor);  // old id is gone: falls back to the top
    TEST_ASSERT_EQUAL_UINT(1, m.favorite_count);  // untouched by either set_queue call
    TEST_ASSERT_EQUAL_STRING("FV:1", m.favorites[0].id);
}

// An empty queue (a genuinely empty room, not a failed browse) is a normal state: zero items,
// cursor at 0, nothing to crash on, favorites/playlists untouched.
void test_set_queue_empty_is_a_normal_state(void) {
    sonos_item_t favs[1];
    memset(favs, 0, sizeof(favs));
    snprintf(favs[0].id, SONOS_ID_LEN, "FV:1");

    sonos_model_t m;
    sonos_model_init(&m);
    sonos_model_set_list(&m, SONOS_LIST_FAVORITES, favs, 1);

    sonos_model_set_queue(&m, NULL, 0, 0, 0);  // total=0: the backend confirms it is empty

    TEST_ASSERT_EQUAL_UINT(0, m.queue_count);
    TEST_ASSERT_EQUAL_UINT(0, m.queue_cursor);
    TEST_ASSERT_EQUAL_UINT(0, m.queue_total);
    TEST_ASSERT_EQUAL_UINT(1, m.favorite_count);
}

// A 24-item window of a 72-track queue: sonos_ctl_has_more (the same pure helper the real
// backend's paging uses) must see more to come; a window that reaches queue_total must not.
void test_set_queue_windowed_reports_more_to_come(void) {
    sonos_item_t window[SONOS_MAX_ITEMS];
    memset(window, 0, sizeof(window));
    for (size_t i = 0; i < SONOS_MAX_ITEMS; i++) {
        snprintf(window[i].id, SONOS_ID_LEN, "Q:0/%u", (unsigned)i);
    }

    sonos_model_t m;
    sonos_model_init(&m);
    sonos_model_set_queue(&m, window, SONOS_MAX_ITEMS, 0, 72);

    TEST_ASSERT_EQUAL_UINT(SONOS_MAX_ITEMS, m.queue_count);
    TEST_ASSERT_TRUE(sonos_ctl_has_more(m.queue_start_index, m.queue_count, m.queue_total));

    sonos_model_set_queue(&m, window, 24, 48, 72);  // the third and final window: [48, 72)
    TEST_ASSERT_FALSE(sonos_ctl_has_more(m.queue_start_index, m.queue_count, m.queue_total));
}

void test_set_queue_unknown_total_never_reports_more(void) {
    sonos_item_t q[1];
    memset(q, 0, sizeof(q));
    snprintf(q[0].id, SONOS_ID_LEN, "Q:0/1");

    sonos_model_t m;
    sonos_model_init(&m);
    sonos_model_set_queue(&m, q, 1, 0, SONOS_QUEUE_TOTAL_UNKNOWN);

    TEST_ASSERT_FALSE(sonos_ctl_has_more(m.queue_start_index, m.queue_count, m.queue_total));
}

// ── queue tap commit: seeks the real queue position, not the window offset ─────────────────
static void load_queue_window(sonos_model_t *m, size_t count, uint32_t start_index,
                               uint32_t total) {
    sonos_item_t q[3];
    memset(q, 0, sizeof(q));
    for (size_t i = 0; i < count; i++) { strncpy(q[i].title, "Track", SONOS_TITLE_LEN - 1); }
    sonos_model_set_queue(m, q, count, start_index, total);
}

void test_queue_tap_commit_plays_first_row_of_the_real_queue(void) {
    sonos_model_t m;
    sonos_model_init(&m);
    refresh_three(&m);
    m.selected = 1;  // sorted: 0 Bedroom, 1 Kitchen, 2 Living
    load_queue_window(&m, 2, 0, 2);

    sonos_intent_t in = sonos_queue_tap_commit(&m);
    TEST_ASSERT_EQUAL(SONOS_INTENT_PLAY_QUEUE_ITEM, in.kind);
    TEST_ASSERT_EQUAL_STRING("RINCON_A", in.uuid);
    TEST_ASSERT_EQUAL_UINT(1, in.item_index);  // TRACK_NR 1: start_index 0 + cursor 0 + 1
}

// A window that does not start at the top — the arithmetic this feature depends on
// (queue_start_index + the cursor's offset in the loaded window) only shows up here.
void test_queue_tap_commit_plays_row_in_a_later_window(void) {
    sonos_model_t m;
    sonos_model_init(&m);
    refresh_three(&m);
    load_queue_window(&m, 3, 20, 72);  // window [20, 23) of a 72-track queue
    m.queue_cursor = 2;  // the window's third row: real queue position 22 (0-based)

    sonos_intent_t in = sonos_queue_tap_commit(&m);
    TEST_ASSERT_EQUAL(SONOS_INTENT_PLAY_QUEUE_ITEM, in.kind);
    TEST_ASSERT_EQUAL_UINT(23, in.item_index);  // TRACK_NR 23: 20 + 2 + 1
}

void test_queue_tap_commit_none_when_queue_empty(void) {
    sonos_model_t m;
    sonos_model_init(&m);
    refresh_three(&m);
    sonos_intent_t in = sonos_queue_tap_commit(&m);
    TEST_ASSERT_EQUAL(SONOS_INTENT_NONE, in.kind);
}

void test_queue_tap_commit_refuses_when_uuid_not_terminated(void) {
    sonos_model_t m;
    sonos_model_init(&m);
    refresh_three(&m);
    load_queue_window(&m, 2, 0, 2);
    memset(m.players[m.selected].uuid, 'A', SONOS_UUID_LEN);
    sonos_intent_t in = sonos_queue_tap_commit(&m);
    TEST_ASSERT_EQUAL(SONOS_INTENT_NONE, in.kind);
}

// ── hold-to-reorder: grab (app_nav_queue_hold), move within the window (sonos_queue_move_row),
// drop (sonos_queue_hold_commit) and the ReorderTracksInQueue InsertBefore translation ─────────

// A real-looking five-track window (distinct titles/ids, not an empty fixture) so a swap can
// be verified by what actually moved, not just by index.
static void load_queue_titled(sonos_model_t *m, uint32_t start_index, uint32_t total) {
    sonos_item_t q[5];
    memset(q, 0, sizeof(q));
    static const char *titles[5] =
        {"Space Oddity", "Life on Mars?", "Heroes", "Let's Dance", "Ashes to Ashes"};
    for (size_t i = 0; i < 5; i++) {
        strncpy(q[i].title, titles[i], SONOS_TITLE_LEN - 1);
        strncpy(q[i].artist, "David Bowie", SONOS_ARTIST_LEN - 1);
        snprintf(q[i].id, SONOS_ID_LEN, "Q:0/%u", (unsigned)(start_index + i + 1));
    }
    sonos_model_set_queue(m, q, 5, start_index, total);
}

void test_queue_move_row_swaps_adjacent_and_follows_cursor(void) {
    sonos_model_t m;
    sonos_model_init(&m);
    load_queue_titled(&m, 0, 5);
    m.queue_cursor = 1;  // "Life on Mars?"

    TEST_ASSERT_TRUE(sonos_queue_move_row(&m, +1));

    TEST_ASSERT_EQUAL_UINT(2, m.queue_cursor);  // the grab followed the row down
    TEST_ASSERT_EQUAL_STRING("Life on Mars?", m.queue[2].title);  // the grabbed row landed here
    TEST_ASSERT_EQUAL_STRING("Heroes", m.queue[1].title);         // displaced the other row up
}

void test_queue_move_row_clamps_at_window_top_edge(void) {
    sonos_model_t m;
    sonos_model_init(&m);
    load_queue_titled(&m, 0, 5);
    m.queue_cursor = 0;  // "Space Oddity", already first

    TEST_ASSERT_FALSE(sonos_queue_move_row(&m, -1));

    TEST_ASSERT_EQUAL_UINT(0, m.queue_cursor);
    TEST_ASSERT_EQUAL_STRING("Space Oddity", m.queue[0].title);  // untouched
}

void test_queue_move_row_clamps_at_window_bottom_edge(void) {
    sonos_model_t m;
    sonos_model_init(&m);
    load_queue_titled(&m, 0, 5);
    m.queue_cursor = 4;  // "Ashes to Ashes", already last loaded row

    TEST_ASSERT_FALSE(sonos_queue_move_row(&m, +1));

    TEST_ASSERT_EQUAL_UINT(4, m.queue_cursor);
    TEST_ASSERT_EQUAL_STRING("Ashes to Ashes", m.queue[4].title);
}

void test_queue_move_row_on_empty_queue_is_false(void) {
    sonos_model_t m;
    sonos_model_init(&m);
    TEST_ASSERT_FALSE(sonos_queue_move_row(&m, +1));
}

// Moving a row LATER shifts everything between its old and new spot one position earlier once
// it is removed, so InsertBefore must name the row one past the target in the original
// numbering — the classic off-by-one this API is known for.
void test_queue_insert_before_moving_down_adds_one(void) {
    TEST_ASSERT_EQUAL_UINT32(5, sonos_queue_reorder_insert_before(2, 4));
}

// Moving a row EARLIER needs no such adjustment: nothing before the target has shifted.
void test_queue_insert_before_moving_up_is_unchanged(void) {
    TEST_ASSERT_EQUAL_UINT32(2, sonos_queue_reorder_insert_before(4, 2));
}

void test_queue_hold_commit_builds_reorder_intent_moving_down(void) {
    sonos_model_t m;
    sonos_model_init(&m);
    refresh_three(&m);
    m.selected = 1;  // sorted: 0 Bedroom, 1 Kitchen, 2 Living
    load_queue_titled(&m, 0, 5);
    m.queue_update_id = 42;  // as if Browse's own UpdateID had just landed
    size_t origin = 1;       // grabbed "Life on Mars?", real position 2
    m.queue_cursor = origin;
    sonos_queue_move_row(&m, +1);
    sonos_queue_move_row(&m, +1);  // dragged down to real position 4

    sonos_intent_t in = sonos_queue_hold_commit(&m, origin);

    TEST_ASSERT_EQUAL(SONOS_INTENT_REORDER_QUEUE_ITEM, in.kind);
    TEST_ASSERT_EQUAL_STRING("RINCON_A", in.uuid);
    TEST_ASSERT_EQUAL_UINT(2, in.item_index);       // StartingIndex: original real position
    TEST_ASSERT_EQUAL_UINT32(5, in.insert_before);  // 4 + 1: moving down
    TEST_ASSERT_EQUAL_UINT32(42, in.update_id);
}

void test_queue_hold_commit_builds_reorder_intent_moving_up(void) {
    sonos_model_t m;
    sonos_model_init(&m);
    refresh_three(&m);
    load_queue_titled(&m, 0, 5);
    size_t origin = 3;  // grabbed "Let's Dance", real position 4
    m.queue_cursor = origin;
    sonos_queue_move_row(&m, -1);
    sonos_queue_move_row(&m, -1);  // dragged up to real position 2

    sonos_intent_t in = sonos_queue_hold_commit(&m, origin);

    TEST_ASSERT_EQUAL(SONOS_INTENT_REORDER_QUEUE_ITEM, in.kind);
    TEST_ASSERT_EQUAL_UINT(4, in.item_index);       // StartingIndex: original real position
    TEST_ASSERT_EQUAL_UINT32(2, in.insert_before);  // moving up: no +1
}

void test_queue_hold_commit_none_when_dropped_at_origin(void) {
    sonos_model_t m;
    sonos_model_init(&m);
    refresh_three(&m);
    load_queue_titled(&m, 0, 5);
    size_t origin = 2;
    m.queue_cursor = origin;
    sonos_queue_move_row(&m, +1);
    sonos_queue_move_row(&m, -1);  // back where it started

    sonos_intent_t in = sonos_queue_hold_commit(&m, origin);
    TEST_ASSERT_EQUAL(SONOS_INTENT_NONE, in.kind);
}

void test_queue_hold_commit_none_when_queue_empty(void) {
    sonos_model_t m;
    sonos_model_init(&m);
    refresh_three(&m);
    sonos_intent_t in = sonos_queue_hold_commit(&m, 0);
    TEST_ASSERT_EQUAL(SONOS_INTENT_NONE, in.kind);
}

// A window that does not start at the top of the real queue — the same arithmetic gap
// test_queue_tap_commit_plays_row_in_a_later_window guards for the play path.
void test_queue_hold_commit_uses_real_position_in_a_later_window(void) {
    sonos_model_t m;
    sonos_model_init(&m);
    refresh_three(&m);
    load_queue_titled(&m, 20, 72);  // window [20, 25) of a 72-track queue
    size_t origin = 0;              // real position 21
    m.queue_cursor = origin;
    sonos_queue_move_row(&m, +1);  // dragged to real position 22

    sonos_intent_t in = sonos_queue_hold_commit(&m, origin);
    TEST_ASSERT_EQUAL(SONOS_INTENT_REORDER_QUEUE_ITEM, in.kind);
    TEST_ASSERT_EQUAL_UINT(21, in.item_index);
    TEST_ASSERT_EQUAL_UINT32(23, in.insert_before);  // 22 + 1: moving down
}

// ── uuid invariant: a corrupt (unterminated) uuid is refused, never
// silently truncated ────────────────────────────────────────────────────
void test_knob_volume_refuses_when_uuid_not_terminated(void) {
    sonos_model_t m;
    sonos_model_init(&m);
    refresh_three(&m);
    memset(m.players[m.selected].uuid, 'A', SONOS_UUID_LEN);  // no NUL anywhere
    uint8_t before = m.players[m.selected].volume;
    sonos_intent_t in = sonos_knob_volume(&m, 5);
    TEST_ASSERT_EQUAL(SONOS_INTENT_NONE, in.kind);
    TEST_ASSERT_EQUAL_UINT8(before, m.players[m.selected].volume);
}

void test_tap_commit_refuses_when_uuid_not_terminated(void) {
    sonos_model_t m;
    sonos_model_init(&m);
    refresh_three(&m);
    load_two_items(&m);
    memset(m.players[m.selected].uuid, 'A', SONOS_UUID_LEN);
    sonos_intent_t in = sonos_tap_commit(&m);
    TEST_ASSERT_EQUAL(SONOS_INTENT_NONE, in.kind);
}

void test_join_refuses_when_joining_players_uuid_not_terminated(void) {
    sonos_model_t m;
    sonos_model_init(&m);
    refresh_three(&m);
    m.selected = 0;
    memset(m.players[1].uuid, 'A', SONOS_UUID_LEN);  // the player being joined
    sonos_intent_batch_t b = sonos_join(&m, 1);
    TEST_ASSERT_EQUAL_UINT(0, b.count);
}

void test_leave_refuses_when_uuid_not_terminated(void) {
    sonos_model_t m;
    sonos_model_init(&m);
    refresh_three(&m);
    m.selected = 0;
    sonos_join(&m, 1);
    memset(m.players[1].uuid, 'A', SONOS_UUID_LEN);
    sonos_intent_t in = sonos_leave(&m, 1);
    TEST_ASSERT_EQUAL(SONOS_INTENT_NONE, in.kind);
}

void test_refresh_falls_back_to_index_0_when_selected_uuid_not_terminated(void) {
    sonos_model_t m;
    sonos_model_init(&m);
    refresh_three(&m);
    m.selected = 1;
    memset(m.players[1].uuid, 'A', SONOS_UUID_LEN);

    sonos_player_t ps[3] = {
        make_player("RINCON_A", "Kitchen", 20, NULL),
        make_player("RINCON_B", "Bedroom", 30, NULL),
        make_player("RINCON_C", "Living", 40, NULL),
    };
    sonos_model_refresh(&m, ps, 3);

    TEST_ASSERT_EQUAL_UINT(0, m.selected);
}

// ── refresh merge: a field not known this cycle keeps its previous value ────────────────

// A sweep's early publish (names/ips from topology, before the per-player SOAP reads land):
// every live field unknown.
static sonos_player_t make_unknown(const char *uuid, const char *name) {
    sonos_player_t p;
    memset(&p, 0, sizeof(p));
    strncpy(p.uuid, uuid, SONOS_UUID_LEN - 1);
    strncpy(p.name, name, SONOS_NAME_LEN - 1);
    strncpy(p.ip, "10.0.0.1", SONOS_IP_LEN - 1);
    strncpy(p.coordinator, uuid, SONOS_UUID_LEN - 1);
    return p;
}

void test_refresh_keeps_previous_volume_when_not_known_this_cycle(void) {
    sonos_model_t m;
    sonos_model_init(&m);
    refresh_three(&m);  // RINCON_A volume 20, fully known

    sonos_player_t unknown[3] = {
        make_unknown("RINCON_A", "Kitchen"),
        make_unknown("RINCON_B", "Bedroom"),
        make_unknown("RINCON_C", "Living"),
    };
    sonos_model_refresh(&m, unknown, 3);

    for (size_t i = 0; i < m.player_count; i++) {
        if (0 == strcmp(m.players[i].uuid, "RINCON_A")) {
            TEST_ASSERT_EQUAL_UINT8(20, m.players[i].volume);  // not zeroed, not blanked
            TEST_ASSERT_TRUE(m.players[i].volume_known);  // inherited knowledge, not just value
        }
    }
}

void test_refresh_replaces_volume_when_known_this_cycle(void) {
    sonos_model_t m;
    sonos_model_init(&m);
    refresh_three(&m);  // RINCON_A volume 20

    sonos_player_t ps[1] = { make_player("RINCON_A", "Kitchen", 55, NULL) };
    sonos_model_refresh(&m, ps, 1);

    TEST_ASSERT_EQUAL_UINT8(55, m.players[0].volume);
}

void test_refresh_keeps_previous_track_when_not_known_this_cycle(void) {
    sonos_model_t m;
    sonos_model_init(&m);
    sonos_player_t playing = make_player("RINCON_A", "Kitchen", 20, NULL);
    strncpy(playing.track_title, "A Walk", SONOS_TRACK_TITLE_LEN - 1);
    playing.playing = true;
    sonos_model_refresh(&m, &playing, 1);

    sonos_player_t unknown[1] = { make_unknown("RINCON_A", "Kitchen") };
    sonos_model_refresh(&m, unknown, 1);

    TEST_ASSERT_EQUAL_STRING("A Walk", m.players[0].track_title);  // not blanked to ""
    TEST_ASSERT_TRUE(m.players[0].playing);  // not reverted to stopped
}

// The legitimate case the merge must not mask: a room that genuinely stops playing, read
// successfully as stopped, must show stopped — "known" data always wins over the old value.
void test_refresh_shows_genuinely_stopped_room_when_known_this_cycle(void) {
    sonos_model_t m;
    sonos_model_init(&m);
    sonos_player_t playing = make_player("RINCON_A", "Kitchen", 20, NULL);
    playing.playing = true;
    sonos_model_refresh(&m, &playing, 1);

    sonos_player_t stopped = make_player("RINCON_A", "Kitchen", 20, NULL);
    stopped.playing = false;  // track_known/transport_known still true: this IS a real read
    sonos_model_refresh(&m, &stopped, 1);

    TEST_ASSERT_FALSE(m.players[0].playing);
}

void test_refresh_drops_a_player_that_disappears_entirely(void) {
    sonos_model_t m;
    sonos_model_init(&m);
    refresh_three(&m);

    sonos_player_t ps[2] = {
        make_player("RINCON_A", "Kitchen", 20, NULL),
        make_player("RINCON_B", "Bedroom", 30, NULL),
    };
    sonos_model_refresh(&m, ps, 2);

    for (size_t i = 0; i < m.player_count; i++) {
        TEST_ASSERT_NOT_EQUAL(0, strcmp(m.players[i].uuid, "RINCON_C"));
    }
    TEST_ASSERT_EQUAL_UINT(2, m.player_count);
}

int main(void) {
    UNITY_BEGIN();
    RUN_TEST(test_volume_clamps_at_100);
    RUN_TEST(test_volume_clamps_at_0);
    RUN_TEST(test_volume_step_does_not_wrap_past_zero);
    RUN_TEST(test_player_selection_wraps_forward);
    RUN_TEST(test_player_selection_wraps_backward);
    RUN_TEST(test_list_cursor_wraps_forward);
    RUN_TEST(test_list_cursor_wraps_backward);
    RUN_TEST(test_tap_commit_plays_item_on_selected_player);
    RUN_TEST(test_tap_commit_none_when_list_empty);
    RUN_TEST(test_item_is_stream_true_for_sonosapi_stream_uri);
    RUN_TEST(test_item_is_stream_true_for_rincon_mp3radio_uri);
    RUN_TEST(test_item_is_stream_false_for_a_library_track_uri);
    RUN_TEST(test_item_is_stream_false_for_a_saved_playlist_uri);
    RUN_TEST(test_item_is_playable_favorite_with_meta);
    RUN_TEST(test_item_is_playable_favorite_without_meta_is_false);
    RUN_TEST(test_item_is_playable_playlist_with_uri_ignores_meta);
    RUN_TEST(test_item_is_playable_playlist_without_uri_is_false);
    RUN_TEST(test_add_to_queue_commit_enqueues_item_on_selected_player);
    RUN_TEST(test_add_to_queue_commit_none_when_list_empty);
    RUN_TEST(test_add_to_queue_commit_refuses_a_stream);
    RUN_TEST(test_refresh_preserves_selection_by_uuid);
    RUN_TEST(test_refresh_lands_on_a_neighbour_when_selected_player_gone);
    RUN_TEST(test_refresh_sorts_players_by_name);
    RUN_TEST(test_join_simple);
    RUN_TEST(test_join_player_already_following_another_coordinator);
    RUN_TEST(test_join_self_is_noop);
    RUN_TEST(test_leave_restores_standing_alone);
    RUN_TEST(test_leave_already_alone_is_none);
    RUN_TEST(test_empty_system_knob_and_tap_are_safe);
    RUN_TEST(test_join_targets_the_groups_coordinator_not_a_follower);
    RUN_TEST(test_join_player_already_in_the_target_group_is_noop);
    RUN_TEST(test_join_coordinator_takes_its_followers_along);
    RUN_TEST(test_changing_selection_leaves_group_membership_alone);
    RUN_TEST(test_leave_on_player_with_empty_coordinator_is_none);
    RUN_TEST(test_join_player_with_empty_coordinator_emits_single_join);
    RUN_TEST(test_refresh_terminates_unterminated_fields);
    RUN_TEST(test_refresh_terminates_every_char_field_generically);
    RUN_TEST(test_refresh_caps_at_max_players);
    RUN_TEST(test_favorites_and_playlists_coexist_as_one_combined_list);
    RUN_TEST(test_set_list_stamps_is_container_by_kind);
    RUN_TEST(test_set_list_caps_at_max_items);
    RUN_TEST(test_set_list_keeps_cursor_when_relist_comes_back_identical);
    RUN_TEST(test_set_list_keeps_cursor_when_playlists_arrive_after_favorites);
    RUN_TEST(test_set_list_lands_on_neighbour_when_list_shrinks_past_cursor);
    RUN_TEST(test_set_list_starts_at_top_for_a_genuinely_fresh_list);
    RUN_TEST(test_set_queue_keeps_cursor_when_window_reloads_identical);
    RUN_TEST(test_set_queue_lands_on_neighbour_when_window_shrinks_past_cursor);
    RUN_TEST(test_set_queue_room_change_replaces_queue_but_not_favorites);
    RUN_TEST(test_set_queue_empty_is_a_normal_state);
    RUN_TEST(test_set_queue_windowed_reports_more_to_come);
    RUN_TEST(test_set_queue_unknown_total_never_reports_more);
    RUN_TEST(test_queue_tap_commit_plays_first_row_of_the_real_queue);
    RUN_TEST(test_queue_tap_commit_plays_row_in_a_later_window);
    RUN_TEST(test_queue_tap_commit_none_when_queue_empty);
    RUN_TEST(test_queue_tap_commit_refuses_when_uuid_not_terminated);
    RUN_TEST(test_queue_move_row_swaps_adjacent_and_follows_cursor);
    RUN_TEST(test_queue_move_row_clamps_at_window_top_edge);
    RUN_TEST(test_queue_move_row_clamps_at_window_bottom_edge);
    RUN_TEST(test_queue_move_row_on_empty_queue_is_false);
    RUN_TEST(test_queue_insert_before_moving_down_adds_one);
    RUN_TEST(test_queue_insert_before_moving_up_is_unchanged);
    RUN_TEST(test_queue_hold_commit_builds_reorder_intent_moving_down);
    RUN_TEST(test_queue_hold_commit_builds_reorder_intent_moving_up);
    RUN_TEST(test_queue_hold_commit_none_when_dropped_at_origin);
    RUN_TEST(test_queue_hold_commit_none_when_queue_empty);
    RUN_TEST(test_queue_hold_commit_uses_real_position_in_a_later_window);
    RUN_TEST(test_knob_volume_refuses_when_uuid_not_terminated);
    RUN_TEST(test_tap_commit_refuses_when_uuid_not_terminated);
    RUN_TEST(test_join_refuses_when_joining_players_uuid_not_terminated);
    RUN_TEST(test_leave_refuses_when_uuid_not_terminated);
    RUN_TEST(test_refresh_falls_back_to_index_0_when_selected_uuid_not_terminated);
    RUN_TEST(test_refresh_keeps_previous_volume_when_not_known_this_cycle);
    RUN_TEST(test_refresh_replaces_volume_when_known_this_cycle);
    RUN_TEST(test_refresh_keeps_previous_track_when_not_known_this_cycle);
    RUN_TEST(test_refresh_shows_genuinely_stopped_room_when_known_this_cycle);
    RUN_TEST(test_refresh_drops_a_player_that_disappears_entirely);
    return UNITY_END();
}
