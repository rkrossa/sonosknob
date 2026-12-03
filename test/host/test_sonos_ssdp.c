// Host unit tests for Sonos SSDP discovery (components/sonos/sonos_ssdp.c). Pure C, no ESP-IDF.
#include <stdio.h>
#include <string.h>
#include "unity.h"
#include "sonos_ssdp.h"

void setUp(void) {}
void tearDown(void) {}

// ── build_msearch ─────────────────────────────────────────────────────────
void test_build_msearch_contains_st_and_method(void) {
    char buf[256];
    int n = sonos_ssdp_build_msearch(buf, sizeof(buf));
    TEST_ASSERT_TRUE(n > 0);
    TEST_ASSERT_EQUAL_INT((int)strlen(buf), n);
    TEST_ASSERT_NOT_NULL(strstr(buf, "M-SEARCH * HTTP/1.1"));
    TEST_ASSERT_NOT_NULL(strstr(buf, "239.255.255.250:1900"));
    TEST_ASSERT_NOT_NULL(strstr(buf, SONOS_SSDP_ST));
}

void test_build_msearch_too_small_buffer(void) {
    char buf[8];
    int n = sonos_ssdp_build_msearch(buf, sizeof(buf));
    TEST_ASSERT_EQUAL_INT(-1, n);
}

// A buffer of exactly the request length plus its NUL must succeed.
void test_build_msearch_exact_capacity(void) {
    char buf[256];
    int n = sonos_ssdp_build_msearch(buf, sizeof(buf));
    TEST_ASSERT_TRUE(n > 0);

    char exact[256];
    TEST_ASSERT_EQUAL_INT(n, sonos_ssdp_build_msearch(exact, (size_t)n + 1));
    TEST_ASSERT_EQUAL_STRING(buf, exact);
    TEST_ASSERT_EQUAL_INT(-1, sonos_ssdp_build_msearch(exact, (size_t)n));
}

// ── parse_response: happy path ───────────────────────────────────────────
static const char *k_good_response =
    "HTTP/1.1 200 OK\r\n"
    "CACHE-CONTROL: max-age=1800\r\n"
    "ST: urn:schemas-upnp-org:device:ZonePlayer:1\r\n"
    "USN: uuid:RINCON_0123456789AB:01400::urn:schemas-upnp-org:device:ZonePlayer:1\r\n"
    "LOCATION: http://203.0.113.50:1400/xml/device_description.xml\r\n"
    "SERVER: Linux UPnP/1.0 Sonos/79.2 (ZPS21)\r\n"
    "\r\n";

void test_parse_response_happy_path(void) {
    sonos_ssdp_response_t out;
    bool ok = sonos_ssdp_parse_response(k_good_response, "203.0.113.50", &out);
    TEST_ASSERT_TRUE(ok);
    TEST_ASSERT_EQUAL_STRING("http://203.0.113.50:1400/xml/device_description.xml", out.location);
    TEST_ASSERT_EQUAL_STRING("RINCON_0123456789AB", out.uuid);
    TEST_ASSERT_EQUAL_STRING("203.0.113.50", out.ip);
}

// An ssdp:alive NOTIFY names the device type in NT, not ST.
void test_parse_notify_alive_uses_nt_header(void) {
    const char *resp =
        "NOTIFY * HTTP/1.1\r\n"
        "HOST: 239.255.255.250:1900\r\n"
        "NTS: ssdp:alive\r\n"
        "NT: urn:schemas-upnp-org:device:ZonePlayer:1\r\n"
        "USN: uuid:RINCON_0123456789AB:01400::urn:schemas-upnp-org:device:ZonePlayer:1\r\n"
        "LOCATION: http://203.0.113.50:1400/xml/device_description.xml\r\n"
        "\r\n";
    sonos_ssdp_response_t out;
    TEST_ASSERT_TRUE(sonos_ssdp_parse_response(resp, "203.0.113.50", &out));
    TEST_ASSERT_EQUAL_STRING("RINCON_0123456789AB", out.uuid);
}

// ── parse_response: rejection paths ──────────────────────────────────────
void test_parse_response_not_zoneplayer(void) {
    const char *resp =
        "HTTP/1.1 200 OK\r\n"
        "ST: urn:schemas-upnp-org:device:MediaServer:1\r\n"
        "USN: uuid:RINCON_0123456789AB::urn:schemas-upnp-org:device:MediaServer:1\r\n"
        "LOCATION: http://203.0.113.50:1400/xml/device_description.xml\r\n"
        "\r\n";
    sonos_ssdp_response_t out;
    TEST_ASSERT_FALSE(sonos_ssdp_parse_response(resp, "203.0.113.50", &out));
}

void test_parse_response_missing_location(void) {
    const char *resp =
        "HTTP/1.1 200 OK\r\n"
        "ST: urn:schemas-upnp-org:device:ZonePlayer:1\r\n"
        "USN: uuid:RINCON_0123456789AB::urn:schemas-upnp-org:device:ZonePlayer:1\r\n"
        "\r\n";
    sonos_ssdp_response_t out;
    TEST_ASSERT_FALSE(sonos_ssdp_parse_response(resp, "203.0.113.50", &out));
}

void test_parse_response_missing_usn(void) {
    const char *resp =
        "HTTP/1.1 200 OK\r\n"
        "ST: urn:schemas-upnp-org:device:ZonePlayer:1\r\n"
        "LOCATION: http://203.0.113.50:1400/xml/device_description.xml\r\n"
        "\r\n";
    sonos_ssdp_response_t out;
    TEST_ASSERT_FALSE(sonos_ssdp_parse_response(resp, "203.0.113.50", &out));
}

void test_parse_response_usn_missing_rincon(void) {
    const char *resp =
        "HTTP/1.1 200 OK\r\n"
        "ST: urn:schemas-upnp-org:device:ZonePlayer:1\r\n"
        "USN: uuid:not-a-sonos-id::urn:schemas-upnp-org:device:ZonePlayer:1\r\n"
        "LOCATION: http://203.0.113.50:1400/xml/device_description.xml\r\n"
        "\r\n";
    sonos_ssdp_response_t out;
    TEST_ASSERT_FALSE(sonos_ssdp_parse_response(resp, "203.0.113.50", &out));
}

// Builds a response whose LOCATION value is exactly loc_len characters long.
static void make_response(char *resp, size_t resp_cap, size_t loc_len) {
    const char *prefix = "http://203.0.113.50:1400/";
    char loc[SONOS_URI_LEN * 2];
    size_t plen = strlen(prefix);
    memcpy(loc, prefix, plen);
    memset(loc + plen, 'a', loc_len - plen);
    loc[loc_len] = '\0';
    snprintf(resp, resp_cap,
             "HTTP/1.1 200 OK\r\n"
             "ST: urn:schemas-upnp-org:device:ZonePlayer:1\r\n"
             "USN: uuid:RINCON_0123456789AB::urn:schemas-upnp-org:device:ZonePlayer:1\r\n"
             "LOCATION: %s\r\n"
             "\r\n",
             loc);
}

// A LOCATION filling out->location exactly (SONOS_URI_LEN - 1 plus the NUL)
// must be kept; one byte more must be rejected, not truncated.
void test_parse_response_location_exact_capacity(void) {
    char resp[1024];
    sonos_ssdp_response_t out;

    make_response(resp, sizeof(resp), SONOS_URI_LEN - 1);
    TEST_ASSERT_TRUE(sonos_ssdp_parse_response(resp, "203.0.113.50", &out));
    TEST_ASSERT_EQUAL_UINT(SONOS_URI_LEN - 1, strlen(out.location));

    make_response(resp, sizeof(resp), SONOS_URI_LEN);
    TEST_ASSERT_FALSE(sonos_ssdp_parse_response(resp, "203.0.113.50", &out));
}

void test_parse_response_location_too_long(void) {
    char padding[256];
    memset(padding, 'a', sizeof(padding) - 1);
    padding[sizeof(padding) - 1] = '\0';

    char resp[1024];
    // SONOS_URI_LEN (192) is well under the padded path length here.
    snprintf(resp, sizeof(resp),
             "HTTP/1.1 200 OK\r\n"
             "ST: urn:schemas-upnp-org:device:ZonePlayer:1\r\n"
             "USN: uuid:RINCON_0123456789AB::urn:schemas-upnp-org:device:ZonePlayer:1\r\n"
             "LOCATION: http://203.0.113.50:1400/xml/%s_device_description.xml\r\n"
             "\r\n",
             padding);
    sonos_ssdp_response_t out;
    TEST_ASSERT_FALSE(sonos_ssdp_parse_response(resp, "203.0.113.50", &out));
}

int main(void) {
    UNITY_BEGIN();
    RUN_TEST(test_build_msearch_contains_st_and_method);
    RUN_TEST(test_build_msearch_too_small_buffer);
    RUN_TEST(test_build_msearch_exact_capacity);
    RUN_TEST(test_parse_response_happy_path);
    RUN_TEST(test_parse_notify_alive_uses_nt_header);
    RUN_TEST(test_parse_response_not_zoneplayer);
    RUN_TEST(test_parse_response_missing_location);
    RUN_TEST(test_parse_response_missing_usn);
    RUN_TEST(test_parse_response_usn_missing_rincon);
    RUN_TEST(test_parse_response_location_exact_capacity);
    RUN_TEST(test_parse_response_location_too_long);
    return UNITY_END();
}
