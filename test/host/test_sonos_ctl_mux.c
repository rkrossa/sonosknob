// Host unit test for the backend mux (components/sonos/sonos_ctl_mux.c): every sonos_ctl_*
// call forwards to the upnp backend by default, and to the demo backend once
// sonos_ctl_demo_enable() has been called — one-way for the process. Links sonos_ctl_mux.c
// against fake sonos_upnp_*/sonos_demo_* implementations defined below (sonos_ctl_backend.h)
// that just record which backend answered.
#include <string.h>
#include "unity.h"
#include "sonos_ctl.h"
#include "sonos_ctl_backend.h"

typedef enum { BACKEND_NONE, BACKEND_UPNP, BACKEND_DEMO } backend_t;

static backend_t s_last_backend;
static bool      s_demo_init_called;

static void record(backend_t which) { s_last_backend = which; }

void setUp(void) { s_last_backend = BACKEND_NONE; s_demo_init_called = false; }
void tearDown(void) {}

// ---- fake upnp backend ----
void sonos_upnp_init(void) {}
void sonos_upnp_discover(void) { record(BACKEND_UPNP); }
void sonos_upnp_refresh_player(const char *uuid) { (void)uuid; }
bool sonos_upnp_poll_players(sonos_player_t *players, size_t cap, size_t *count) {
    (void)players; (void)cap; (void)count;
    record(BACKEND_UPNP);
    return false;
}
bool sonos_upnp_peek_selected(sonos_player_t *out) { (void)out; return false; }
void sonos_upnp_dump_position(const char *uuid) { (void)uuid; }
bool sonos_upnp_poll_dump_position(char *out, size_t cap, size_t *len, bool *ok) {
    (void)out; (void)cap; (void)len; (void)ok;
    return false;
}
void sonos_upnp_dump_topology(void) {}
bool sonos_upnp_poll_dump_topology(char *out, size_t cap, size_t *len, bool *ok) {
    (void)out; (void)cap; (void)len; (void)ok;
    return false;
}
void sonos_upnp_browse(sonos_list_t kind, const char *uuid) { (void)kind; (void)uuid; }
void sonos_upnp_browse_window(sonos_list_t kind, const char *uuid, uint32_t start_index) {
    (void)kind; (void)uuid; (void)start_index;
    record(BACKEND_UPNP);
}
bool sonos_upnp_poll_list(sonos_item_t *items, size_t cap, size_t *count, sonos_list_t *kind) {
    (void)items; (void)cap; (void)count; (void)kind;
    return false;
}
bool sonos_upnp_poll_list_window(sonos_item_t *items, size_t cap, size_t *count,
                                  sonos_list_t *kind, uint32_t *start_index,
                                  uint32_t *total_matches, uint32_t *update_id) {
    (void)items; (void)cap; (void)count; (void)kind; (void)start_index; (void)total_matches;
    (void)update_id;
    return false;
}
void sonos_upnp_set_volume(const char *uuid, uint8_t volume) {
    (void)uuid; (void)volume;
    record(BACKEND_UPNP);
}
void sonos_upnp_play_item(const char *uuid, const sonos_item_t *item) { (void)uuid; (void)item; }
void sonos_upnp_add_to_queue(const char *uuid, const sonos_item_t *item) { (void)uuid; (void)item; }
void sonos_upnp_play_queue_item(const char *uuid, uint32_t track_nr) {
    (void)uuid; (void)track_nr;
    record(BACKEND_UPNP);
}
void sonos_upnp_reorder_queue_item(const char *uuid, uint32_t starting_index,
                                    uint32_t insert_before, uint32_t update_id) {
    (void)uuid; (void)starting_index; (void)insert_before; (void)update_id;
    record(BACKEND_UPNP);
}
void sonos_upnp_pause(const char *uuid) { (void)uuid; }
void sonos_upnp_resume(const char *uuid) { (void)uuid; }
void sonos_upnp_next(const char *uuid) { (void)uuid; }
void sonos_upnp_prev(const char *uuid) { (void)uuid; }
void sonos_upnp_join(const char *uuid, const char *coordinator_uuid) {
    (void)uuid; (void)coordinator_uuid;
    record(BACKEND_UPNP);
}
void sonos_upnp_leave(const char *uuid) { (void)uuid; }

// ---- fake demo backend ----
void sonos_demo_init(void) { s_demo_init_called = true; }
void sonos_demo_tick(uint32_t elapsed_ms) { (void)elapsed_ms; }
void sonos_demo_discover(void) { record(BACKEND_DEMO); }
void sonos_demo_refresh_player(const char *uuid) { (void)uuid; }
bool sonos_demo_poll_players(sonos_player_t *players, size_t cap, size_t *count) {
    (void)players; (void)cap; (void)count;
    record(BACKEND_DEMO);
    return false;
}
bool sonos_demo_peek_selected(sonos_player_t *out) { (void)out; return false; }
void sonos_demo_dump_position(const char *uuid) { (void)uuid; }
bool sonos_demo_poll_dump_position(char *out, size_t cap, size_t *len, bool *ok) {
    (void)out; (void)cap; (void)len; (void)ok;
    return false;
}
void sonos_demo_dump_topology(void) {}
bool sonos_demo_poll_dump_topology(char *out, size_t cap, size_t *len, bool *ok) {
    (void)out; (void)cap; (void)len; (void)ok;
    return false;
}
void sonos_demo_browse(sonos_list_t kind, const char *uuid) { (void)kind; (void)uuid; }
void sonos_demo_browse_window(sonos_list_t kind, const char *uuid, uint32_t start_index) {
    (void)kind; (void)uuid; (void)start_index;
    record(BACKEND_DEMO);
}
bool sonos_demo_poll_list(sonos_item_t *items, size_t cap, size_t *count, sonos_list_t *kind) {
    (void)items; (void)cap; (void)count; (void)kind;
    return false;
}
bool sonos_demo_poll_list_window(sonos_item_t *items, size_t cap, size_t *count,
                                  sonos_list_t *kind, uint32_t *start_index,
                                  uint32_t *total_matches, uint32_t *update_id) {
    (void)items; (void)cap; (void)count; (void)kind; (void)start_index; (void)total_matches;
    (void)update_id;
    return false;
}
void sonos_demo_set_volume(const char *uuid, uint8_t volume) {
    (void)uuid; (void)volume;
    record(BACKEND_DEMO);
}
void sonos_demo_play_item(const char *uuid, const sonos_item_t *item) { (void)uuid; (void)item; }
void sonos_demo_add_to_queue(const char *uuid, const sonos_item_t *item) { (void)uuid; (void)item; }
void sonos_demo_play_queue_item(const char *uuid, uint32_t track_nr) {
    (void)uuid; (void)track_nr;
    record(BACKEND_DEMO);
}
void sonos_demo_reorder_queue_item(const char *uuid, uint32_t starting_index,
                                    uint32_t insert_before, uint32_t update_id) {
    (void)uuid; (void)starting_index; (void)insert_before; (void)update_id;
    record(BACKEND_DEMO);
}
void sonos_demo_pause(const char *uuid) { (void)uuid; }
void sonos_demo_resume(const char *uuid) { (void)uuid; }
void sonos_demo_next(const char *uuid) { (void)uuid; }
void sonos_demo_prev(const char *uuid) { (void)uuid; }
void sonos_demo_join(const char *uuid, const char *coordinator_uuid) {
    (void)uuid; (void)coordinator_uuid;
    record(BACKEND_DEMO);
}
void sonos_demo_leave(const char *uuid) { (void)uuid; }

// ---- tests ----

void test_discover_lands_on_upnp_before_demo_enable(void) {
    sonos_ctl_discover();
    TEST_ASSERT_EQUAL(BACKEND_UPNP, s_last_backend);
}

void test_poll_players_lands_on_upnp_before_demo_enable(void) {
    sonos_player_t players[4];
    size_t count;
    sonos_ctl_poll_players(players, 4, &count);
    TEST_ASSERT_EQUAL(BACKEND_UPNP, s_last_backend);
}

void test_set_volume_lands_on_upnp_before_demo_enable(void) {
    sonos_ctl_set_volume("RINCON_1", 20);
    TEST_ASSERT_EQUAL(BACKEND_UPNP, s_last_backend);
}

void test_browse_window_lands_on_upnp_before_demo_enable(void) {
    sonos_ctl_browse_window(SONOS_LIST_FAVORITES, NULL, 0);
    TEST_ASSERT_EQUAL(BACKEND_UPNP, s_last_backend);
}

void test_join_lands_on_upnp_before_demo_enable(void) {
    sonos_ctl_join("RINCON_1", "RINCON_2");
    TEST_ASSERT_EQUAL(BACKEND_UPNP, s_last_backend);
}

void test_play_queue_item_lands_on_upnp_before_demo_enable(void) {
    sonos_ctl_play_queue_item("RINCON_1", 3);
    TEST_ASSERT_EQUAL(BACKEND_UPNP, s_last_backend);
}

void test_reorder_queue_item_lands_on_upnp_before_demo_enable(void) {
    sonos_ctl_reorder_queue_item("RINCON_1", 2, 5, 42);
    TEST_ASSERT_EQUAL(BACKEND_UPNP, s_last_backend);
}

void test_demo_active_false_before_enable(void) {
    TEST_ASSERT_FALSE(sonos_ctl_demo_active());
}

void test_demo_enable_inits_demo_backend(void) {
    sonos_ctl_demo_enable();
    TEST_ASSERT_TRUE(s_demo_init_called);
}

void test_demo_active_true_after_enable(void) {
    TEST_ASSERT_TRUE(sonos_ctl_demo_active());
}

void test_discover_lands_on_demo_after_enable(void) {
    sonos_ctl_demo_enable();
    sonos_ctl_discover();
    TEST_ASSERT_EQUAL(BACKEND_DEMO, s_last_backend);
}

void test_poll_players_lands_on_demo_after_enable(void) {
    sonos_ctl_demo_enable();
    sonos_player_t players[4];
    size_t count;
    sonos_ctl_poll_players(players, 4, &count);
    TEST_ASSERT_EQUAL(BACKEND_DEMO, s_last_backend);
}

void test_set_volume_lands_on_demo_after_enable(void) {
    sonos_ctl_demo_enable();
    sonos_ctl_set_volume("RINCON_1", 20);
    TEST_ASSERT_EQUAL(BACKEND_DEMO, s_last_backend);
}

void test_browse_window_lands_on_demo_after_enable(void) {
    sonos_ctl_demo_enable();
    sonos_ctl_browse_window(SONOS_LIST_FAVORITES, NULL, 0);
    TEST_ASSERT_EQUAL(BACKEND_DEMO, s_last_backend);
}

void test_play_queue_item_lands_on_demo_after_enable(void) {
    sonos_ctl_demo_enable();
    sonos_ctl_play_queue_item("RINCON_1", 3);
    TEST_ASSERT_EQUAL(BACKEND_DEMO, s_last_backend);
}

void test_join_lands_on_demo_after_enable(void) {
    sonos_ctl_demo_enable();
    sonos_ctl_join("RINCON_1", "RINCON_2");
    TEST_ASSERT_EQUAL(BACKEND_DEMO, s_last_backend);
}

void test_reorder_queue_item_lands_on_demo_after_enable(void) {
    sonos_ctl_demo_enable();
    sonos_ctl_reorder_queue_item("RINCON_1", 2, 5, 42);
    TEST_ASSERT_EQUAL(BACKEND_DEMO, s_last_backend);
}

int main(void) {
    UNITY_BEGIN();
    // Run the "before enable" group first: sonos_ctl_demo_enable() is one-way for the
    // process, so once any "after enable" test runs, the mux never reports upnp again.
    RUN_TEST(test_discover_lands_on_upnp_before_demo_enable);
    RUN_TEST(test_poll_players_lands_on_upnp_before_demo_enable);
    RUN_TEST(test_set_volume_lands_on_upnp_before_demo_enable);
    RUN_TEST(test_browse_window_lands_on_upnp_before_demo_enable);
    RUN_TEST(test_join_lands_on_upnp_before_demo_enable);
    RUN_TEST(test_play_queue_item_lands_on_upnp_before_demo_enable);
    RUN_TEST(test_reorder_queue_item_lands_on_upnp_before_demo_enable);
    RUN_TEST(test_demo_active_false_before_enable);
    RUN_TEST(test_demo_enable_inits_demo_backend);
    RUN_TEST(test_demo_active_true_after_enable);
    RUN_TEST(test_discover_lands_on_demo_after_enable);
    RUN_TEST(test_poll_players_lands_on_demo_after_enable);
    RUN_TEST(test_set_volume_lands_on_demo_after_enable);
    RUN_TEST(test_browse_window_lands_on_demo_after_enable);
    RUN_TEST(test_play_queue_item_lands_on_demo_after_enable);
    RUN_TEST(test_join_lands_on_demo_after_enable);
    RUN_TEST(test_reorder_queue_item_lands_on_demo_after_enable);
    return UNITY_END();
}
