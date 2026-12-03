// Host unit tests for the pure helpers behind the real sonos_ctl backend
// (components/sonos/sonos_ctl_pure.c): the x-rincon group URI, the coordinator-ip
// resolution, and the bounded-retry delay table.
#include <stdio.h>
#include <string.h>
#include "unity.h"
#include "sonos_ctl_pure.h"

void setUp(void) {}
void tearDown(void) {}

void test_rincon_uri_builds_prefixed_uuid(void) {
    char out[64];
    TEST_ASSERT_TRUE(sonos_rincon_uri("RINCON_ABC123", out, sizeof(out)));
    TEST_ASSERT_EQUAL_STRING("x-rincon:RINCON_ABC123", out);
}

void test_rincon_uri_overflow_fails(void) {
    char out[10];
    TEST_ASSERT_FALSE(sonos_rincon_uri("RINCON_ABC123", out, sizeof(out)));
}

// A cap far from the boundary passes a bound that forgot the NUL, so test the
// boundary itself: exactly enough works, one byte less fails.
void test_rincon_uri_exact_capacity_boundary(void) {
    const char *uuid = "RINCON_ABC123";
    size_t need = strlen("x-rincon:") + strlen(uuid) + 1;
    char out[64];

    TEST_ASSERT_TRUE(sonos_rincon_uri(uuid, out, need));
    TEST_ASSERT_EQUAL_STRING("x-rincon:RINCON_ABC123", out);
    TEST_ASSERT_FALSE(sonos_rincon_uri(uuid, out, need - 1));
}

// ── sonos_rincon_queue_uri ────────────────────────────────────────────────
// The transport uri a saved-queue play points at once AddURIToQueue has loaded the room's own
// queue (sonos_ctl_action.c).
void test_rincon_queue_uri_builds_prefixed_uuid(void) {
    char out[64];
    TEST_ASSERT_TRUE(sonos_rincon_queue_uri("RINCON_ABC123", out, sizeof(out)));
    TEST_ASSERT_EQUAL_STRING("x-rincon-queue:RINCON_ABC123#0", out);
}

void test_rincon_queue_uri_overflow_fails(void) {
    char out[10];
    TEST_ASSERT_FALSE(sonos_rincon_queue_uri("RINCON_ABC123", out, sizeof(out)));
}

void test_rincon_queue_uri_exact_capacity_boundary(void) {
    const char *uuid = "RINCON_ABC123";
    size_t need = strlen("x-rincon-queue:") + strlen(uuid) + strlen("#0") + 1;
    char out[64];

    TEST_ASSERT_TRUE(sonos_rincon_queue_uri(uuid, out, need));
    TEST_ASSERT_EQUAL_STRING("x-rincon-queue:RINCON_ABC123#0", out);
    TEST_ASSERT_FALSE(sonos_rincon_queue_uri(uuid, out, need - 1));
}

// ── sonos_ctl_resolve_coordinator_ip ─────────────────────────────────────
// Play/Pause/SetAVTransportURI must reach the coordinator, never a follower (confirmed on real
// hardware: a follower refuses or ignores a transport command). Volume/mute stay per-player —
// see sonos_ctl_action.c.
static sonos_player_t make_player(const char *uuid, const char *ip, const char *coordinator) {
    sonos_player_t p;
    memset(&p, 0, sizeof(p));
    snprintf(p.uuid, sizeof(p.uuid), "%s", uuid);
    snprintf(p.ip, sizeof(p.ip), "%s", ip);
    snprintf(p.coordinator, sizeof(p.coordinator), "%s", coordinator);
    return p;
}

void test_resolve_coordinator_ip_for_a_follower_is_the_coordinators_ip(void) {
    sonos_player_t players[] = {
        make_player("RINCON_LEADER", "10.0.0.1", "RINCON_LEADER"),
        make_player("RINCON_FOLLOWER", "10.0.0.2", "RINCON_LEADER"),
    };
    TEST_ASSERT_EQUAL_STRING(
        "10.0.0.1", sonos_ctl_resolve_coordinator_ip(players, 2, "RINCON_FOLLOWER"));
}

void test_resolve_coordinator_ip_for_a_standalone_player_is_its_own_ip(void) {
    sonos_player_t players[] = {make_player("RINCON_SOLO", "10.0.0.5", "RINCON_SOLO")};
    TEST_ASSERT_EQUAL_STRING("10.0.0.5", sonos_ctl_resolve_coordinator_ip(players, 1, "RINCON_SOLO"));
}

void test_resolve_coordinator_ip_unknown_uuid_is_null(void) {
    sonos_player_t players[] = {make_player("RINCON_SOLO", "10.0.0.5", "RINCON_SOLO")};
    TEST_ASSERT_NULL(sonos_ctl_resolve_coordinator_ip(players, 1, "RINCON_GONE"));
}

// A snapshot mid-rescan can list a follower whose coordinator already dropped out.
void test_resolve_coordinator_ip_unknown_coordinator_is_null(void) {
    sonos_player_t players[] = {make_player("RINCON_FOLLOWER", "10.0.0.2", "RINCON_GONE")};
    TEST_ASSERT_NULL(sonos_ctl_resolve_coordinator_ip(players, 1, "RINCON_FOLLOWER"));
}

// ── sonos_ctl_resolve_coordinator_uuid ───────────────────────────────────
// Same lookup as sonos_ctl_resolve_coordinator_ip, but the uuid a saved-queue play's
// x-rincon-queue transport uri needs — the queue belongs to the coordinator, not the follower.
void test_resolve_coordinator_uuid_for_a_follower_is_the_coordinators_uuid(void) {
    sonos_player_t players[] = {
        make_player("RINCON_LEADER", "10.0.0.1", "RINCON_LEADER"),
        make_player("RINCON_FOLLOWER", "10.0.0.2", "RINCON_LEADER"),
    };
    TEST_ASSERT_EQUAL_STRING(
        "RINCON_LEADER", sonos_ctl_resolve_coordinator_uuid(players, 2, "RINCON_FOLLOWER"));
}

void test_resolve_coordinator_uuid_for_a_standalone_player_is_its_own_uuid(void) {
    sonos_player_t players[] = {make_player("RINCON_SOLO", "10.0.0.5", "RINCON_SOLO")};
    TEST_ASSERT_EQUAL_STRING(
        "RINCON_SOLO", sonos_ctl_resolve_coordinator_uuid(players, 1, "RINCON_SOLO"));
}

void test_resolve_coordinator_uuid_unknown_uuid_is_null(void) {
    sonos_player_t players[] = {make_player("RINCON_SOLO", "10.0.0.5", "RINCON_SOLO")};
    TEST_ASSERT_NULL(sonos_ctl_resolve_coordinator_uuid(players, 1, "RINCON_GONE"));
}

// ">=" passed a table that never grows at all, so it guarded nothing: a flat
// {150,150,150} hammers a dead speaker three times in under half a second.
void test_retry_delay_grows_then_holds(void) {
    uint32_t d1 = sonos_ctl_retry_delay_ms(1);
    uint32_t d2 = sonos_ctl_retry_delay_ms(2);
    uint32_t d3 = sonos_ctl_retry_delay_ms(3);
    TEST_ASSERT_TRUE(d1 > 0);
    TEST_ASSERT_TRUE(d2 > d1);
    TEST_ASSERT_TRUE(d3 > d2);
    TEST_ASSERT_TRUE(d3 < 5000);  // bounded: never a near-infinite backoff
    // Past the table it holds, and holds at the last value rather than resetting.
    TEST_ASSERT_EQUAL_UINT32(d3, sonos_ctl_retry_delay_ms(4));
    TEST_ASSERT_EQUAL_UINT32(d3, sonos_ctl_retry_delay_ms(99));
}

void test_retry_delay_clamps_a_nonsense_attempt(void) {
    TEST_ASSERT_EQUAL_UINT32(sonos_ctl_retry_delay_ms(1), sonos_ctl_retry_delay_ms(0));
    TEST_ASSERT_EQUAL_UINT32(sonos_ctl_retry_delay_ms(1), sonos_ctl_retry_delay_ms(-7));
}

// ── sonos_ctl_transport_ip ───────────────────────────────────────────────
// Transport and position reads must land on the coordinator, same rule as the commands in
// sonos_ctl_action.c, so a follower's Now Playing screen shows the group's actual state.
void test_transport_ip_for_a_follower_is_the_coordinators_ip(void) {
    sonos_player_t players[] = {
        make_player("RINCON_LEADER", "10.0.0.1", "RINCON_LEADER"),
        make_player("RINCON_FOLLOWER", "10.0.0.2", "RINCON_LEADER"),
    };
    TEST_ASSERT_EQUAL_STRING("10.0.0.1", sonos_ctl_transport_ip(players, 2, "RINCON_FOLLOWER"));
}

void test_transport_ip_for_a_standalone_player_is_its_own_ip(void) {
    sonos_player_t players[] = {make_player("RINCON_SOLO", "10.0.0.5", "RINCON_SOLO")};
    TEST_ASSERT_EQUAL_STRING("10.0.0.5", sonos_ctl_transport_ip(players, 1, "RINCON_SOLO"));
}

// A snapshot mid-rescan can list a follower whose coordinator already dropped out: reading the
// follower's own state is better than reading nothing.
void test_transport_ip_unknown_coordinator_falls_back_to_own_ip(void) {
    sonos_player_t players[] = {make_player("RINCON_FOLLOWER", "10.0.0.2", "RINCON_GONE")};
    TEST_ASSERT_EQUAL_STRING("10.0.0.2", sonos_ctl_transport_ip(players, 1, "RINCON_FOLLOWER"));
}

void test_transport_ip_unknown_uuid_is_null(void) {
    sonos_player_t players[] = {make_player("RINCON_SOLO", "10.0.0.5", "RINCON_SOLO")};
    TEST_ASSERT_NULL(sonos_ctl_transport_ip(players, 1, "RINCON_GONE"));
}

// ── sonos_ctl_has_more ───────────────────────────────────────────────────
// A service's playlist can run to hundreds of entries against SONOS_MAX_ITEMS of 24; this is
// the UI's cue to ask for the next window rather than assume the list ended at 24.
void test_has_more_true_when_window_does_not_reach_the_end(void) {
    TEST_ASSERT_TRUE(sonos_ctl_has_more(0, 24, 100));
}

void test_has_more_false_when_window_reaches_the_end_exactly(void) {
    TEST_ASSERT_FALSE(sonos_ctl_has_more(76, 24, 100));
}

void test_has_more_false_when_the_whole_list_fit_in_one_window(void) {
    TEST_ASSERT_FALSE(sonos_ctl_has_more(0, 5, 5));
}

// A failed browse or a stub backend reports total_matches as SONOS_CTL_TOTAL_UNKNOWN; offering
// "more" on an unknown total would let the UI page forever past a list that never grows.
void test_has_more_false_when_total_is_unknown(void) {
    TEST_ASSERT_FALSE(sonos_ctl_has_more(0, 24, SONOS_CTL_TOTAL_UNKNOWN));
}

void test_has_more_false_on_an_empty_window(void) {
    TEST_ASSERT_FALSE(sonos_ctl_has_more(0, 0, 0));
}

int main(void) {
    UNITY_BEGIN();
    RUN_TEST(test_rincon_uri_builds_prefixed_uuid);
    RUN_TEST(test_rincon_uri_overflow_fails);
    RUN_TEST(test_rincon_uri_exact_capacity_boundary);
    RUN_TEST(test_rincon_queue_uri_builds_prefixed_uuid);
    RUN_TEST(test_rincon_queue_uri_overflow_fails);
    RUN_TEST(test_rincon_queue_uri_exact_capacity_boundary);
    RUN_TEST(test_resolve_coordinator_ip_for_a_follower_is_the_coordinators_ip);
    RUN_TEST(test_resolve_coordinator_ip_for_a_standalone_player_is_its_own_ip);
    RUN_TEST(test_resolve_coordinator_ip_unknown_uuid_is_null);
    RUN_TEST(test_resolve_coordinator_ip_unknown_coordinator_is_null);
    RUN_TEST(test_resolve_coordinator_uuid_for_a_follower_is_the_coordinators_uuid);
    RUN_TEST(test_resolve_coordinator_uuid_for_a_standalone_player_is_its_own_uuid);
    RUN_TEST(test_resolve_coordinator_uuid_unknown_uuid_is_null);
    RUN_TEST(test_transport_ip_for_a_follower_is_the_coordinators_ip);
    RUN_TEST(test_transport_ip_for_a_standalone_player_is_its_own_ip);
    RUN_TEST(test_transport_ip_unknown_coordinator_falls_back_to_own_ip);
    RUN_TEST(test_transport_ip_unknown_uuid_is_null);
    RUN_TEST(test_retry_delay_grows_then_holds);
    RUN_TEST(test_retry_delay_clamps_a_nonsense_attempt);
    RUN_TEST(test_has_more_true_when_window_does_not_reach_the_end);
    RUN_TEST(test_has_more_false_when_window_reaches_the_end_exactly);
    RUN_TEST(test_has_more_false_when_the_whole_list_fit_in_one_window);
    RUN_TEST(test_has_more_false_when_total_is_unknown);
    RUN_TEST(test_has_more_false_on_an_empty_window);
    return UNITY_END();
}
