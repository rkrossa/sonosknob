// Host unit tests for sonos_art_url (components/sonos/sonos_art.c).
#include <string.h>
#include "unity.h"
#include "sonos_art.h"

void setUp(void) {}
void tearDown(void) {}

// The real shape: a host-relative path off TrackMetaData/DIDL, resolved against the owning
// player's own ip on port 1400 — same port every other control-point request already uses.
void test_art_url_resolves_relative_path_against_player_ip(void) {
    char out[SONOS_ART_URL_LEN];
    TEST_ASSERT_TRUE(sonos_art_url("/getaa?u=x-file-cifs%3a%2f%2fa&v=1199", "10.0.0.12", out, sizeof(out)));
    TEST_ASSERT_EQUAL_STRING("http://10.0.0.12:1400/getaa?u=x-file-cifs%3a%2f%2fa&v=1199", out);
}

// No art for this entry/track at all — nothing to resolve.
void test_art_url_fails_on_empty_uri(void) {
    char out[SONOS_ART_URL_LEN];
    TEST_ASSERT_FALSE(sonos_art_url("", "10.0.0.12", out, sizeof(out)));
}

// No known ip for the player (not yet discovered) — nothing to resolve against.
void test_art_url_fails_on_empty_ip(void) {
    char out[SONOS_ART_URL_LEN];
    TEST_ASSERT_FALSE(sonos_art_url("/getaa?u=x", "", out, sizeof(out)));
}

// Synthetic: no captured fixture carries an absolute albumArtURI, but nothing rules a service
// out, so an already-absolute uri is passed through rather than double-prefixed into
// "http://ip:1400http://...".
void test_art_url_passes_through_already_absolute_http(void) {
    char out[SONOS_ART_URL_LEN];
    TEST_ASSERT_TRUE(sonos_art_url("http://example.com/cover.jpg", "10.0.0.12", out, sizeof(out)));
    TEST_ASSERT_EQUAL_STRING("http://example.com/cover.jpg", out);
}

void test_art_url_passes_through_already_absolute_https(void) {
    char out[SONOS_ART_URL_LEN];
    TEST_ASSERT_TRUE(sonos_art_url("https://example.com/cover.jpg", "10.0.0.12", out, sizeof(out)));
    TEST_ASSERT_EQUAL_STRING("https://example.com/cover.jpg", out);
}

// A resolved url that does not fit cap is dropped cleanly — never a truncated url, which would
// fetch whatever happens to sit at the cut-off path.
void test_art_url_fails_cleanly_when_resolved_url_does_not_fit(void) {
    char art[SONOS_ART_URI_LEN - 1];
    memset(art, 'a', sizeof(art) - 1);
    art[0] = '/';
    art[sizeof(art) - 1] = '\0';

    char out[16];  // far too small for "http://10.0.0.12:1400" + art
    TEST_ASSERT_FALSE(sonos_art_url(art, "10.0.0.12", out, sizeof(out)));
}

// Real-shaped, max-length fixture (components/sonos/sonos_didl.c's extraction of this exact
// string, test_sonos_didl.c's test_didl_parse_real_saved_queue_container) must still resolve
// within SONOS_ART_URL_LEN — the bound this header defines specifically so it does.
void test_art_url_resolves_real_captured_fixture(void) {
    const char *art_uri =
        "/getaa?u=x-file-cifs%3a%2f%2fArchiveNasX7Pro%2fPublic%2fShared%2520Music%2fMusic%2fMusic"
        "%2fOliver%2520Harper%2fNeon%2520Drive%2520-%2520Past%2520Evening%2520Noon%2520Daylight"
        "%2520-%2520Single%2f02%2520Neon%2520Drive%2520(Club%2520Mix).m4a&v=1199";
    char out[SONOS_ART_URL_LEN];
    TEST_ASSERT_TRUE(sonos_art_url(art_uri, "203.0.113.50", out, sizeof(out)));
    TEST_ASSERT_EQUAL_STRING(
        "http://203.0.113.50:1400/getaa?u=x-file-cifs%3a%2f%2fArchiveNasX7Pro%2fPublic%2fShared"
        "%2520Music%2fMusic%2fMusic%2fOliver%2520Harper%2fNeon%2520Drive%2520-%2520Past%2520Evening"
        "%2520Noon%2520Daylight%2520-%2520Single%2f02%2520Neon%2520Drive%2520(Club%2520Mix).m4a"
        "&v=1199",
        out);
}

int main(void) {
    UNITY_BEGIN();
    RUN_TEST(test_art_url_resolves_relative_path_against_player_ip);
    RUN_TEST(test_art_url_fails_on_empty_uri);
    RUN_TEST(test_art_url_fails_on_empty_ip);
    RUN_TEST(test_art_url_passes_through_already_absolute_http);
    RUN_TEST(test_art_url_passes_through_already_absolute_https);
    RUN_TEST(test_art_url_fails_cleanly_when_resolved_url_does_not_fit);
    RUN_TEST(test_art_url_resolves_real_captured_fixture);
    return UNITY_END();
}
