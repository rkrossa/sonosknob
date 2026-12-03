// Host unit tests for provision_form_pure.c — urlencoded parse, bounds, decoding. Pure C.
#include "unity.h"
#include "provision_form_pure.h"
#include <string.h>

void setUp(void) {}
void tearDown(void) {}

void test_parses_ssid_and_pass(void) {
    const char *body = "ssid=MyNetwork&pass=hunter2";
    provision_form_t f = provision_form_parse(body, strlen(body));
    TEST_ASSERT_TRUE(f.ok);
    TEST_ASSERT_EQUAL_STRING("MyNetwork", f.ssid);
    TEST_ASSERT_EQUAL_STRING("hunter2", f.pass);
}

void test_order_independent(void) {
    const char *body = "pass=hunter2&ssid=MyNetwork";
    provision_form_t f = provision_form_parse(body, strlen(body));
    TEST_ASSERT_TRUE(f.ok);
    TEST_ASSERT_EQUAL_STRING("MyNetwork", f.ssid);
    TEST_ASSERT_EQUAL_STRING("hunter2", f.pass);
}

void test_decodes_percent_and_plus(void) {
    // "My Caf\xC3\xA9" url-encoded: space as '+', é as %C3%A9.
    const char *body = "ssid=My+Caf%C3%A9&pass=p%40ss";
    provision_form_t f = provision_form_parse(body, strlen(body));
    TEST_ASSERT_TRUE(f.ok);
    TEST_ASSERT_EQUAL_STRING("My Caf\xC3\xA9", f.ssid);
    TEST_ASSERT_EQUAL_STRING("p@ss", f.pass);
}

void test_missing_pass_is_empty_but_ok(void) {
    const char *body = "ssid=OpenNet";
    provision_form_t f = provision_form_parse(body, strlen(body));
    TEST_ASSERT_TRUE(f.ok);
    TEST_ASSERT_EQUAL_STRING("OpenNet", f.ssid);
    TEST_ASSERT_EQUAL_STRING("", f.pass);
}

void test_missing_ssid_is_not_ok(void) {
    const char *body = "pass=hunter2";
    provision_form_t f = provision_form_parse(body, strlen(body));
    TEST_ASSERT_FALSE(f.ok);
}

void test_empty_ssid_value_is_not_ok(void) {
    const char *body = "ssid=&pass=hunter2";
    provision_form_t f = provision_form_parse(body, strlen(body));
    TEST_ASSERT_FALSE(f.ok);
}

void test_ssid_truncated_to_driver_cap(void) {
    char body[8 + PROVISION_SSID_MAX + 10];
    char over[PROVISION_SSID_MAX + 6];
    memset(over, 'a', sizeof(over) - 1);
    over[sizeof(over) - 1] = '\0';
    snprintf(body, sizeof(body), "ssid=%s", over);
    provision_form_t f = provision_form_parse(body, strlen(body));
    TEST_ASSERT_TRUE(f.ok);
    TEST_ASSERT_EQUAL(PROVISION_SSID_MAX, strlen(f.ssid));
}

void test_pass_truncated_to_driver_cap(void) {
    char over[PROVISION_PASS_MAX + 6];
    memset(over, 'b', sizeof(over) - 1);
    over[sizeof(over) - 1] = '\0';
    char body[16 + PROVISION_PASS_MAX + 10];
    snprintf(body, sizeof(body), "ssid=X&pass=%s", over);
    provision_form_t f = provision_form_parse(body, strlen(body));
    TEST_ASSERT_TRUE(f.ok);
    TEST_ASSERT_EQUAL(PROVISION_PASS_MAX, strlen(f.pass));
}

void test_malformed_percent_escape_does_not_overrun(void) {
    // A trailing '%' or a non-hex pair must not read past the buffer or crash; what it decodes
    // to is secondary to surviving it.
    const char *body1 = "ssid=Weird%";
    const char *body2 = "ssid=Weird%G1";
    provision_form_t f1 = provision_form_parse(body1, strlen(body1));
    provision_form_t f2 = provision_form_parse(body2, strlen(body2));
    TEST_ASSERT_TRUE(f1.ok);
    TEST_ASSERT_TRUE(f2.ok);
}

void test_empty_body(void) {
    provision_form_t f = provision_form_parse("", 0);
    TEST_ASSERT_FALSE(f.ok);
}

// ── provision_hidden_form_parse ───────────────────────────────────────────────

void test_hidden_parses_open(void) {
    const char *body = "ssid=Attic&sec=open&pass=";
    provision_hidden_form_t f = provision_hidden_form_parse(body, strlen(body));
    TEST_ASSERT_TRUE(f.ok);
    TEST_ASSERT_EQUAL_STRING("Attic", f.ssid);
    TEST_ASSERT_TRUE(f.open);
}

void test_hidden_parses_secured(void) {
    const char *body = "ssid=Attic&sec=wpa&pass=hunter2";
    provision_hidden_form_t f = provision_hidden_form_parse(body, strlen(body));
    TEST_ASSERT_TRUE(f.ok);
    TEST_ASSERT_FALSE(f.open);
    TEST_ASSERT_EQUAL_STRING("hunter2", f.pass);
}

void test_hidden_missing_sec_defaults_secured(void) {
    // The safer of the two wrong guesses if a client omits or mangles the field.
    const char *body = "ssid=Attic&pass=hunter2";
    provision_hidden_form_t f = provision_hidden_form_parse(body, strlen(body));
    TEST_ASSERT_TRUE(f.ok);
    TEST_ASSERT_FALSE(f.open);
}

void test_hidden_unrecognized_sec_defaults_secured(void) {
    const char *body = "ssid=Attic&sec=<script>&pass=hunter2";
    provision_hidden_form_t f = provision_hidden_form_parse(body, strlen(body));
    TEST_ASSERT_TRUE(f.ok);
    TEST_ASSERT_FALSE(f.open);
}

void test_hidden_missing_ssid_is_not_ok(void) {
    const char *body = "sec=open&pass=";
    provision_hidden_form_t f = provision_hidden_form_parse(body, strlen(body));
    TEST_ASSERT_FALSE(f.ok);
}

void test_hidden_ssid_truncated_to_driver_cap(void) {
    char over[PROVISION_SSID_MAX + 6];
    memset(over, 'a', sizeof(over) - 1);
    over[sizeof(over) - 1] = '\0';
    char body[16 + PROVISION_SSID_MAX + 10];
    snprintf(body, sizeof(body), "ssid=%s&sec=open", over);
    provision_hidden_form_t f = provision_hidden_form_parse(body, strlen(body));
    TEST_ASSERT_TRUE(f.ok);
    TEST_ASSERT_EQUAL(PROVISION_SSID_MAX, strlen(f.ssid));
}

void test_hidden_pass_truncated_to_driver_cap(void) {
    char over[PROVISION_PASS_MAX + 6];
    memset(over, 'b', sizeof(over) - 1);
    over[sizeof(over) - 1] = '\0';
    char body[32 + PROVISION_PASS_MAX + 10];
    snprintf(body, sizeof(body), "ssid=X&sec=wpa&pass=%s", over);
    provision_hidden_form_t f = provision_hidden_form_parse(body, strlen(body));
    TEST_ASSERT_TRUE(f.ok);
    TEST_ASSERT_EQUAL(PROVISION_PASS_MAX, strlen(f.pass));
}

// ── provision_url_escape ──────────────────────────────────────────────────────
// The href/query-string counterpart to urldecode: an SSID travels into a GET link (step one's
// row -> step two) and must survive that trip byte-for-byte, same trust boundary as the HTML
// escaping in provision_page_pure.c.

void test_url_escape_passes_unreserved_chars(void) {
    char out[64];
    provision_url_escape("My-Network_2.4~Home", out, sizeof(out));
    TEST_ASSERT_EQUAL_STRING("My-Network_2.4~Home", out);
}

void test_url_escape_every_reserved_char(void) {
    char out[64];
    // & = " < and space and % — the set the brief calls out by name.
    provision_url_escape("a&b=c\"d<e f%g", out, sizeof(out));
    TEST_ASSERT_EQUAL_STRING("a%26b%3Dc%22d%3Ce%20f%25g", out);
}

void test_url_escape_round_trips_through_query_parse(void) {
    char escaped[128];
    const char *ssid = "Caf\xC3\xA9 & \"Co\"=<x>";
    provision_url_escape(ssid, escaped, sizeof(escaped));
    char query[160];
    snprintf(query, sizeof(query), "ssid=%s", escaped);
    provision_form_t f = provision_form_parse(query, strlen(query));
    TEST_ASSERT_TRUE(f.ok);
    TEST_ASSERT_EQUAL_STRING(ssid, f.ssid);
}

void test_url_escape_truncates_without_overflow(void) {
    char out[4];
    size_t len = provision_url_escape("&&&&&&", out, sizeof(out));   // "%26" x6, far over cap
    TEST_ASSERT_LESS_OR_EQUAL(sizeof(out) - 1, len);
    TEST_ASSERT_EQUAL('\0', out[sizeof(out) - 1]);
}

int main(void) {
    UNITY_BEGIN();
    RUN_TEST(test_parses_ssid_and_pass);
    RUN_TEST(test_order_independent);
    RUN_TEST(test_decodes_percent_and_plus);
    RUN_TEST(test_missing_pass_is_empty_but_ok);
    RUN_TEST(test_missing_ssid_is_not_ok);
    RUN_TEST(test_empty_ssid_value_is_not_ok);
    RUN_TEST(test_ssid_truncated_to_driver_cap);
    RUN_TEST(test_pass_truncated_to_driver_cap);
    RUN_TEST(test_malformed_percent_escape_does_not_overrun);
    RUN_TEST(test_empty_body);
    RUN_TEST(test_hidden_parses_open);
    RUN_TEST(test_hidden_parses_secured);
    RUN_TEST(test_hidden_missing_sec_defaults_secured);
    RUN_TEST(test_hidden_unrecognized_sec_defaults_secured);
    RUN_TEST(test_hidden_missing_ssid_is_not_ok);
    RUN_TEST(test_hidden_ssid_truncated_to_driver_cap);
    RUN_TEST(test_hidden_pass_truncated_to_driver_cap);
    RUN_TEST(test_url_escape_passes_unreserved_chars);
    RUN_TEST(test_url_escape_every_reserved_char);
    RUN_TEST(test_url_escape_round_trips_through_query_parse);
    RUN_TEST(test_url_escape_truncates_without_overflow);
    return UNITY_END();
}
