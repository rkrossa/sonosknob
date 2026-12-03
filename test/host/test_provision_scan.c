// Host unit tests for provision_scan_pure.c — ordering, de-duplication, dropping empties, lock
// state. Pure C, no ESP-IDF.
#include "unity.h"
#include "provision_scan_pure.h"
#include <string.h>

void setUp(void) {}
void tearDown(void) {}

static provision_net_t net_at(const char *ssid, int8_t rssi, bool secure) {
    provision_net_t n = {0};
    snprintf(n.ssid, sizeof(n.ssid), "%s", ssid);
    n.rssi = rssi;
    n.secure = secure;
    n.band = PROVISION_BAND_2_4GHZ;
    return n;
}

static provision_net_t net_at_band(const char *ssid, int8_t rssi, bool secure, provision_band_t band) {
    provision_net_t n = net_at(ssid, rssi, secure);
    n.band = band;
    return n;
}

void test_sorts_strongest_first(void) {
    provision_net_t raw[] = {
        net_at("Weak", -80, true),
        net_at("Strong", -40, true),
        net_at("Mid", -60, true),
    };
    provision_net_t out[PROVISION_SCAN_MAX];
    size_t n = provision_scan_reduce(raw, 3, out, PROVISION_SCAN_MAX);
    TEST_ASSERT_EQUAL(3, n);
    TEST_ASSERT_EQUAL_STRING("Strong", out[0].ssid);
    TEST_ASSERT_EQUAL_STRING("Mid",    out[1].ssid);
    TEST_ASSERT_EQUAL_STRING("Weak",   out[2].ssid);
}

void test_dedups_by_ssid_keeping_strongest(void) {
    // Same household SSID on two bands/APs; the weaker one must not appear as a second row.
    provision_net_t raw[] = {
        net_at("Home", -75, true),
        net_at("Home", -45, true),
        net_at("Home", -60, true),
    };
    provision_net_t out[PROVISION_SCAN_MAX];
    size_t n = provision_scan_reduce(raw, 3, out, PROVISION_SCAN_MAX);
    TEST_ASSERT_EQUAL(1, n);
    TEST_ASSERT_EQUAL_STRING("Home", out[0].ssid);
    TEST_ASSERT_EQUAL(-45, out[0].rssi);
}

void test_drops_empty_ssid(void) {
    provision_net_t raw[] = {
        net_at("", -40, true),      // hidden network's empty broadcast
        net_at("Visible", -50, true),
    };
    provision_net_t out[PROVISION_SCAN_MAX];
    size_t n = provision_scan_reduce(raw, 2, out, PROVISION_SCAN_MAX);
    TEST_ASSERT_EQUAL(1, n);
    TEST_ASSERT_EQUAL_STRING("Visible", out[0].ssid);
}

void test_lock_state_carried_through(void) {
    provision_net_t raw[] = {
        net_at("Open", -50, false),
        net_at("Locked", -50, true),
    };
    provision_net_t out[PROVISION_SCAN_MAX];
    size_t n = provision_scan_reduce(raw, 2, out, PROVISION_SCAN_MAX);
    TEST_ASSERT_EQUAL(2, n);
    for (size_t i = 0; i < n; i++) {
        if (strcmp(out[i].ssid, "Open") == 0)   TEST_ASSERT_FALSE(out[i].secure);
        if (strcmp(out[i].ssid, "Locked") == 0) TEST_ASSERT_TRUE(out[i].secure);
    }
}

void test_output_capped(void) {
    provision_net_t raw[PROVISION_SCAN_MAX + 5];
    char name[8];
    for (size_t i = 0; i < PROVISION_SCAN_MAX + 5; i++) {
        snprintf(name, sizeof(name), "N%02u", (unsigned)i);
        raw[i] = net_at(name, (int8_t)(-30 - (int)i), true);   // strictly descending signal
    }
    provision_net_t out[PROVISION_SCAN_MAX];
    size_t n = provision_scan_reduce(raw, PROVISION_SCAN_MAX + 5, out, PROVISION_SCAN_MAX);
    TEST_ASSERT_EQUAL(PROVISION_SCAN_MAX, n);
    TEST_ASSERT_EQUAL_STRING("N00", out[0].ssid);   // the strongest ones survive the cap
}

void test_empty_input(void) {
    provision_net_t out[PROVISION_SCAN_MAX];
    size_t n = provision_scan_reduce(NULL, 0, out, PROVISION_SCAN_MAX);
    TEST_ASSERT_EQUAL(0, n);
}

void test_weak_unique_sorts_below_duplicates_of_a_strong_one(void) {
    // The cap must count distinct (SSID, band) pairs, never raw scan hits: two sightings of the
    // same network collapse to its strongest reading, one row, not two slots spent.
    provision_net_t raw[] = {
        net_at("Strong", -40, true),
        net_at("Strong", -45, true),   // weaker duplicate of the same network
        net_at("WeakUnique", -80, true),
    };
    provision_net_t out[PROVISION_SCAN_MAX];
    size_t n = provision_scan_reduce(raw, 3, out, PROVISION_SCAN_MAX);
    TEST_ASSERT_EQUAL(2, n);
    TEST_ASSERT_EQUAL_STRING("Strong", out[0].ssid);
    TEST_ASSERT_EQUAL(-40, out[0].rssi);
    TEST_ASSERT_EQUAL_STRING("WeakUnique", out[1].ssid);
}

void test_band_from_channel(void) {
    TEST_ASSERT_EQUAL(PROVISION_BAND_2_4GHZ, provision_band_from_channel(1));
    TEST_ASSERT_EQUAL(PROVISION_BAND_2_4GHZ, provision_band_from_channel(14));
    TEST_ASSERT_EQUAL(PROVISION_BAND_5GHZ,   provision_band_from_channel(36));
    TEST_ASSERT_EQUAL(PROVISION_BAND_5GHZ,   provision_band_from_channel(165));
    TEST_ASSERT_EQUAL(PROVISION_BAND_UNKNOWN, provision_band_from_channel(0));
    TEST_ASSERT_EQUAL(PROVISION_BAND_UNKNOWN, provision_band_from_channel(200));
}

void test_same_ssid_two_bands_is_two_rows(void) {
    // A household's router routinely gives its 2.4 and 5 GHz radios the same name; the knob can
    // only join one, so folding them into one row would hide which one a tap actually picks.
    provision_net_t raw[] = {
        net_at_band("Home", -50, true, PROVISION_BAND_2_4GHZ),
        net_at_band("Home", -45, true, PROVISION_BAND_5GHZ),
    };
    provision_net_t out[PROVISION_SCAN_MAX];
    size_t n = provision_scan_reduce(raw, 2, out, PROVISION_SCAN_MAX);
    TEST_ASSERT_EQUAL(2, n);
    TEST_ASSERT_EQUAL_STRING("Home", out[0].ssid);
    TEST_ASSERT_EQUAL(PROVISION_BAND_5GHZ, out[0].band);     // stronger sighting, listed first
    TEST_ASSERT_EQUAL_STRING("Home", out[1].ssid);
    TEST_ASSERT_EQUAL(PROVISION_BAND_2_4GHZ, out[1].band);
}

void test_same_band_duplicate_still_collapses(void) {
    provision_net_t raw[] = {
        net_at_band("Home", -70, true, PROVISION_BAND_2_4GHZ),
        net_at_band("Home", -50, true, PROVISION_BAND_2_4GHZ),   // same SSID, same band: one row
    };
    provision_net_t out[PROVISION_SCAN_MAX];
    size_t n = provision_scan_reduce(raw, 2, out, PROVISION_SCAN_MAX);
    TEST_ASSERT_EQUAL(1, n);
    TEST_ASSERT_EQUAL(-50, out[0].rssi);
}

void test_scan_should_run_skips_while_sta_associated(void) {
    // A scan takes the one radio off-channel; running it while a phone is already associated
    // to the AP is what drops it mid-provisioning.
    TEST_ASSERT_TRUE(provision_scan_should_run(false));
    TEST_ASSERT_FALSE(provision_scan_should_run(true));
}

int main(void) {
    UNITY_BEGIN();
    RUN_TEST(test_sorts_strongest_first);
    RUN_TEST(test_dedups_by_ssid_keeping_strongest);
    RUN_TEST(test_drops_empty_ssid);
    RUN_TEST(test_lock_state_carried_through);
    RUN_TEST(test_output_capped);
    RUN_TEST(test_empty_input);
    RUN_TEST(test_weak_unique_sorts_below_duplicates_of_a_strong_one);
    RUN_TEST(test_band_from_channel);
    RUN_TEST(test_same_ssid_two_bands_is_two_rows);
    RUN_TEST(test_same_band_duplicate_still_collapses);
    RUN_TEST(test_scan_should_run_skips_while_sta_associated);
    return UNITY_END();
}
