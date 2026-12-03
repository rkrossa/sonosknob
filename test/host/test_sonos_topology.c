// Host unit tests for the ZoneGroupTopology#GetZoneGroupState parser
// (components/sonos/sonos_topology.c): the single source of household truth.
#include <string.h>
#include "unity.h"
#include "sonos_topology.h"

void setUp(void) {}
void tearDown(void) {}

#define SCRATCH_CAP (4 * 1024)

// A realistic household: a standalone player with a Danish name (æ ø å), a group of two
// (coordinator + follower), a bonded stereo pair in the kitchen whose right satellite is a
// sibling ZoneGroupMember marked Invisible="1" and whose visible member carries ChannelMapSet
// (measured on the live household, /tmp/topology.xml), and a Beam+Sub home theatre room whose
// satellite is a NESTED <Satellite> child of the visible member carrying HTSatChanMapSet, not
// a stereo pair. The <ZoneGroupState> text is escaped exactly one level, like DIDL's <r:resMD>
// — this is the same bug class the brief flags as already found once.
static const char *const k_response =
    "<s:Envelope xmlns:s=\"http://schemas.xmlsoap.org/soap/envelope/\"><s:Body><u:GetZoneGroupS"
    "tateResponse xmlns:u=\"urn:schemas-upnp-org:service:ZoneGroupTopology:1\"><ZoneGroupState>"
    "&lt;ZoneGroups&gt;&lt;ZoneGroup Coordinator=&quot;RINCON_OFFICE&quot; ID=&quot;RINCON_OFFI"
    "CE:1&quot;&gt;&lt;ZoneGroupMember UUID=&quot;RINCON_OFFICE&quot; Location=&quot;http://203"
    ".0.113.20:1400/xml/device_description.xml&quot; ZoneName=&quot;Æblehaven ø å&quot; Invisib"
    "le=&quot;0&quot;/&gt;&lt;/ZoneGroup&gt;&lt;ZoneGroup Coordinator=&quot;RINCON_BEDROOM&quot"
    "; ID=&quot;RINCON_BEDROOM:1&quot;&gt;&lt;ZoneGroupMember UUID=&quot;RINCON_BEDROOM&quot; L"
    "ocation=&quot;http://203.0.113.21:1400/xml/device_description.xml&quot; ZoneName=&quot;Bed"
    "room&quot; Invisible=&quot;0&quot;/&gt;&lt;ZoneGroupMember UUID=&quot;RINCON_BATHROOM&quot"
    "; Location=&quot;http://203.0.113.22:1400/xml/device_description.xml&quot; ZoneName=&quot;"
    "Bathroom&quot; Invisible=&quot;0&quot;/&gt;&lt;/ZoneGroup&gt;&lt;ZoneGroup Coordinator=&qu"
    "ot;RINCON_KITCHEN_L&quot; ID=&quot;RINCON_KITCHEN_L:1&quot;&gt;&lt;ZoneGroupMember UUID=&q"
    "uot;RINCON_KITCHEN_L&quot; Location=&quot;http://203.0.113.23:1400/xml/device_description."
    "xml&quot; ZoneName=&quot;Kitchen&quot; ChannelMapSet=&quot;RINCON_KITCHEN_L:LF,LF;RINCON_K"
    "ITCHEN_R:RF,RF&quot; Invisible=&quot;0&quot;/&gt;&lt;ZoneGroupMember UUID=&q"
    "uot;RINCON_KITCHEN_R&quot; Location=&quot;http://203.0.113.24:1400/xml/device_descript"
    "ion.xml&quot; ZoneName=&quot;Kitchen&quot; ChannelMapSet=&quot;RINCON_KITCHEN_L:LF,LF;RINC"
    "ON_KITCHEN_R:RF,RF&quot; Invisible=&quot;1&quot;/&gt;&lt;/ZoneGroup&gt;&lt;ZoneGroup Coord"
    "inator=&quot;RINCON_LIVING&quot; ID=&quot;RINCON_LIVING:1&quot;&gt;&lt;ZoneGroupMember UUI"
    "D=&quot;RINCON_LIVING&quot; Location=&quot;http://203.0.113.25:1400/xml/device_descriptio"
    "n.xml&quot; ZoneName=&quot;Living&quot; HTSatChanMapSet=&quot;RINCON_LIVING:LF,RF;RINCON_"
    "SUB:SW&quot; Invisible=&quot;0&quot;&gt;&lt;Satellite UUID=&quot;RINCON_SUB&quot; Locatio"
    "n=&quot;http://203.0.113.26:1400/xml/device_description.xml&quot; ZoneName=&quot;Living&q"
    "uot; Invisible=&quot;1&quot; HTSatChanMapSet=&quot;RINCON_LIVING:LF,RF;RINCON_SUB:SW&quot"
    ";/&gt;&lt;/ZoneGroupMember&gt;&lt;/ZoneGroup&gt;"
    "&lt;/ZoneGroups&gt;</ZoneGroupState></u:GetZoneGroupStateResponse></s:Body></s:Envelope>";

static sonos_player_t *find(sonos_player_t *out, size_t n, const char *uuid) {
    for (size_t i = 0; i < n; i++) {
        if (strcmp(out[i].uuid, uuid) == 0) { return &out[i]; }
    }
    return NULL;
}

// Office, Bedroom, Bathroom, Kitchen_L (Kitchen_R invisible, skipped), Living (its satellite
// is a nested <Satellite> child, never a sibling ZoneGroupMember, so it never registers either).
void test_household_parses_five_visible_players(void) {
    sonos_player_t out[8];
    char scratch[SCRATCH_CAP];
    size_t n = sonos_topology_parse(k_response, scratch, sizeof(scratch), out, 8);
    TEST_ASSERT_EQUAL_UINT(5, n);
}

void test_standalone_player_with_danish_name(void) {
    sonos_player_t out[8];
    char scratch[SCRATCH_CAP];
    size_t n = sonos_topology_parse(k_response, scratch, sizeof(scratch), out, 8);
    sonos_player_t *p = find(out, n, "RINCON_OFFICE");
    TEST_ASSERT_NOT_NULL(p);
    TEST_ASSERT_EQUAL_STRING("Æblehaven ø å", p->name);
    TEST_ASSERT_EQUAL_STRING("203.0.113.20", p->ip);
    TEST_ASSERT_EQUAL_STRING("RINCON_OFFICE", p->coordinator);  // leads its own (single-member) group
}

void test_coordinator_leads_its_group(void) {
    sonos_player_t out[8];
    char scratch[SCRATCH_CAP];
    size_t n = sonos_topology_parse(k_response, scratch, sizeof(scratch), out, 8);
    sonos_player_t *p = find(out, n, "RINCON_BEDROOM");
    TEST_ASSERT_NOT_NULL(p);
    TEST_ASSERT_EQUAL_STRING("Bedroom", p->name);
    TEST_ASSERT_EQUAL_STRING("RINCON_BEDROOM", p->coordinator);
}

void test_follower_points_at_its_coordinator(void) {
    sonos_player_t out[8];
    char scratch[SCRATCH_CAP];
    size_t n = sonos_topology_parse(k_response, scratch, sizeof(scratch), out, 8);
    sonos_player_t *p = find(out, n, "RINCON_BATHROOM");
    TEST_ASSERT_NOT_NULL(p);
    TEST_ASSERT_EQUAL_STRING("Bathroom", p->name);
    TEST_ASSERT_EQUAL_STRING("203.0.113.22", p->ip);
    TEST_ASSERT_EQUAL_STRING("RINCON_BEDROOM", p->coordinator);
}

// The bonded pair's hidden satellite (Invisible="1") never reaches the player list; the
// visible half of the pair appears exactly once, with is_pair set from its own ChannelMapSet.
void test_bonded_pair_satellite_skipped(void) {
    sonos_player_t out[8];
    char scratch[SCRATCH_CAP];
    size_t n = sonos_topology_parse(k_response, scratch, sizeof(scratch), out, 8);
    TEST_ASSERT_NULL(find(out, n, "RINCON_KITCHEN_R"));
    sonos_player_t *l = find(out, n, "RINCON_KITCHEN_L");
    TEST_ASSERT_NOT_NULL(l);
    TEST_ASSERT_EQUAL_STRING("Kitchen", l->name);
    TEST_ASSERT_EQUAL_STRING("RINCON_KITCHEN_L", l->coordinator);
    TEST_ASSERT_TRUE(l->is_pair);
}

// A plain single (no ChannelMapSet, no HTSatChanMapSet) is never a pair.
void test_plain_single_is_not_a_pair(void) {
    sonos_player_t out[8];
    char scratch[SCRATCH_CAP];
    size_t n = sonos_topology_parse(k_response, scratch, sizeof(scratch), out, 8);
    sonos_player_t *p = find(out, n, "RINCON_OFFICE");
    TEST_ASSERT_NOT_NULL(p);
    TEST_ASSERT_FALSE(p->is_pair);
}

// A Beam+Sub home theatre room: the member carries HTSatChanMapSet (not ChannelMapSet) and its
// satellite is a nested <Satellite> child, not a sibling member — this is NOT a stereo pair.
void test_home_theatre_satellite_is_not_a_pair(void) {
    sonos_player_t out[8];
    char scratch[SCRATCH_CAP];
    size_t n = sonos_topology_parse(k_response, scratch, sizeof(scratch), out, 8);
    TEST_ASSERT_NULL(find(out, n, "RINCON_SUB"));
    sonos_player_t *living = find(out, n, "RINCON_LIVING");
    TEST_ASSERT_NOT_NULL(living);
    TEST_ASSERT_EQUAL_STRING("Living", living->name);
    TEST_ASSERT_FALSE(living->is_pair);
}

// The shape the household was reported broken on, captured with scripts/testctl.py rawtopo and
// reduced to the attributes this parser reads (uuids and ips replaced, same lengths — a Sonos
// uuid carries a MAC). Three things the fixture above does not have, all of them real:
// the content is wrapped in a SECOND, escaped <ZoneGroupState> element inside the outer one; a
// visible member carries no Invisible attribute at all rather than Invisible="0"; and the
// follower is the FIRST member listed, ahead of the coordinator's own bonded pair.
static const char *const k_follower_of_a_pair =
    "<s:Envelope xmlns:s=\"http://schemas.xmlsoap.org/soap/envelope/\"><s:Body><u:GetZoneGroupS"
    "tateResponse xmlns:u=\"urn:schemas-upnp-org:service:ZoneGroupTopology:1\"><ZoneGroupState>"
    "&lt;ZoneGroupState&gt;&lt;ZoneGroups&gt;"
    "&lt;ZoneGroup Coordinator=&quot;RINCON_44DD55EE66FF01400&quot; ID=&quot;RINCON_44DD55EE66F"
    "F01400:2904064600&quot;&gt;"
    "&lt;ZoneGroupMember UUID=&quot;RINCON_11AA22BB33CC01400&quot; Location=&quot;http://198.51"
    ".100.39:1400/xml/device_description.xml&quot; ZoneName=&quot;Bathroom&quot; Icon=&quot"
    ";&quot; Configuration=&quot;1&quot; BootSeq=&quot;74&quot;/&gt;"
    "&lt;ZoneGroupMember UUID=&quot;RINCON_44DD55EE66FF01400&quot; Location=&quot;http://198.51"
    ".100.14:1400/xml/device_description.xml&quot; ZoneName=&quot;Kitchen&quot; ChannelMapSet=&"
    "quot;RINCON_44DD55EE66FF01400:LF,LF;RINCON_77889900AABB01400:RF,RF&quot; BootSeq=&quot;145"
    "&quot;/&gt;"
    "&lt;ZoneGroupMember UUID=&quot;RINCON_77889900AABB01400&quot; Location=&quot;http://198.51"
    ".100.166:1400/xml/device_description.xml&quot; ZoneName=&quot;Kitchen&quot; Invisible=&quo"
    "t;1&quot; ChannelMapSet=&quot;RINCON_44DD55EE66FF01400:LF,LF;RINCON_77889900AABB01400:RF,R"
    "F&quot;/&gt;"
    "&lt;/ZoneGroup&gt;&lt;/ZoneGroups&gt;&lt;VanishedDevices&gt;&lt;/VanishedDevices&gt;"
    "&lt;/ZoneGroupState&gt;</ZoneGroupState></u:GetZoneGroupStateResponse></s:Body></s:Envelope>";

// Two visible rooms out of three members, and the follower carries the GROUP's coordinator —
// the pair's visible half — not its own uuid.
void test_captured_follower_of_a_bonded_pair(void) {
    sonos_player_t out[8];
    char scratch[SCRATCH_CAP];
    size_t n = sonos_topology_parse(k_follower_of_a_pair, scratch, sizeof(scratch), out, 8);
    TEST_ASSERT_EQUAL_UINT(2, n);

    sonos_player_t *bath = find(out, n, "RINCON_11AA22BB33CC01400");
    TEST_ASSERT_NOT_NULL(bath);
    TEST_ASSERT_EQUAL_STRING("Bathroom", bath->name);
    TEST_ASSERT_EQUAL_STRING("198.51.100.39", bath->ip);
    TEST_ASSERT_EQUAL_STRING("RINCON_44DD55EE66FF01400", bath->coordinator);
    TEST_ASSERT_FALSE(bath->is_pair);

    sonos_player_t *kitchen = find(out, n, "RINCON_44DD55EE66FF01400");
    TEST_ASSERT_NOT_NULL(kitchen);
    TEST_ASSERT_EQUAL_STRING("RINCON_44DD55EE66FF01400", kitchen->coordinator);
    TEST_ASSERT_TRUE(kitchen->is_pair);
}

void test_capacity_reached_stops_without_overflow(void) {
    sonos_player_t out[2];
    char scratch[SCRATCH_CAP];
    size_t n = sonos_topology_parse(k_response, scratch, sizeof(scratch), out, 2);
    TEST_ASSERT_EQUAL_UINT(2, n);
}

void test_malformed_payload_missing_zone_group_state_rejected(void) {
    sonos_player_t out[8];
    char scratch[SCRATCH_CAP];
    size_t n = sonos_topology_parse("<s:Envelope><s:Body>not this</s:Body></s:Envelope>",
                                     scratch, sizeof(scratch), out, 8);
    TEST_ASSERT_EQUAL_UINT(0, n);
}

void test_malformed_payload_empty_zone_group_state_rejected(void) {
    sonos_player_t out[8];
    char scratch[SCRATCH_CAP];
    size_t n = sonos_topology_parse(
        "<u:GetZoneGroupStateResponse><ZoneGroupState></ZoneGroupState></u:GetZoneGroupStateResponse>",
        scratch, sizeof(scratch), out, 8);
    TEST_ASSERT_EQUAL_UINT(0, n);
}

int main(void) {
    UNITY_BEGIN();
    RUN_TEST(test_household_parses_five_visible_players);
    RUN_TEST(test_standalone_player_with_danish_name);
    RUN_TEST(test_coordinator_leads_its_group);
    RUN_TEST(test_follower_points_at_its_coordinator);
    RUN_TEST(test_bonded_pair_satellite_skipped);
    RUN_TEST(test_plain_single_is_not_a_pair);
    RUN_TEST(test_home_theatre_satellite_is_not_a_pair);
    RUN_TEST(test_captured_follower_of_a_bonded_pair);
    RUN_TEST(test_capacity_reached_stops_without_overflow);
    RUN_TEST(test_malformed_payload_missing_zone_group_state_rejected);
    RUN_TEST(test_malformed_payload_empty_zone_group_state_rejected);
    return UNITY_END();
}
