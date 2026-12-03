// Host unit tests for the HOME ring's icon choice (components/app/app_room_icon.c).
#include <string.h>
#include "unity.h"
#include "app_room_icon.h"

void setUp(void) {}
void tearDown(void) {}

static sonos_player_t make_player(const char *name) {
    sonos_player_t p;
    memset(&p, 0, sizeof(p));
    strncpy(p.name, name, SONOS_NAME_LEN - 1);
    return p;
}

// A plain single (is_pair false, the memset default) is a speaker — even a room named after
// one that is bonded in real life, so the test cannot pass by accident on the name.
void test_plain_single_is_speaker(void) {
    sonos_player_t living = make_player("Living Room");
    TEST_ASSERT_FALSE(app_room_icon_is_pair(&living));
    TEST_ASSERT_EQUAL(APP_ROOM_ICON_SPEAKER, app_room_icon_for(&living));
}

// is_pair set (sonos_topology_parse's ChannelMapSet signal) draws the pair icon.
void test_bonded_pair_is_pair_icon(void) {
    sonos_player_t p = make_player("Kitchen");
    p.is_pair = true;
    TEST_ASSERT_TRUE(app_room_icon_is_pair(&p));
    TEST_ASSERT_EQUAL(APP_ROOM_ICON_PAIR, app_room_icon_for(&p));
}

// A Beam+Sub home theatre room (HTSatChanMapSet, not ChannelMapSet) never sets is_pair —
// sonos_topology_parse already told the difference; this is still "Speaker".
void test_home_theatre_room_is_speaker_not_pair(void) {
    sonos_player_t p = make_player("Living Room");
    p.is_pair = false;
    TEST_ASSERT_FALSE(app_room_icon_is_pair(&p));
    TEST_ASSERT_EQUAL(APP_ROOM_ICON_SPEAKER, app_room_icon_for(&p));
}

int main(void) {
    UNITY_BEGIN();
    RUN_TEST(test_plain_single_is_speaker);
    RUN_TEST(test_bonded_pair_is_pair_icon);
    RUN_TEST(test_home_theatre_room_is_speaker_not_pair);
    return UNITY_END();
}
