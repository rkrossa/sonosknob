// Host unit tests for provision_qr_pure.c — the Wi-Fi-join string the QR code encodes. Pure C.
#include "unity.h"
#include "provision_qr_pure.h"
#include <string.h>

void setUp(void) {}
void tearDown(void) {}

void test_plain_ssid_and_password_encode_wpa2(void) {
    char out[PROVISION_QR_CAP];
    size_t n = provision_qr_join_string("Knob-setup", "A2BC3DEFGH", out, sizeof(out));
    TEST_ASSERT_EQUAL_STRING("WIFI:T:WPA;S:Knob-setup;P:A2BC3DEFGH;;", out);
    TEST_ASSERT_EQUAL(strlen(out), n);
}

void test_semicolon_in_ssid_is_escaped(void) {
    char out[PROVISION_QR_CAP];
    provision_qr_join_string("a;b", "pw", out, sizeof(out));
    TEST_ASSERT_EQUAL_STRING("WIFI:T:WPA;S:a\\;b;P:pw;;", out);
}

void test_colon_in_ssid_is_escaped(void) {
    char out[PROVISION_QR_CAP];
    provision_qr_join_string("a:b", "pw", out, sizeof(out));
    TEST_ASSERT_EQUAL_STRING("WIFI:T:WPA;S:a\\:b;P:pw;;", out);
}

void test_comma_in_ssid_is_escaped(void) {
    char out[PROVISION_QR_CAP];
    provision_qr_join_string("a,b", "pw", out, sizeof(out));
    TEST_ASSERT_EQUAL_STRING("WIFI:T:WPA;S:a\\,b;P:pw;;", out);
}

void test_quote_in_ssid_is_escaped(void) {
    char out[PROVISION_QR_CAP];
    provision_qr_join_string("a\"b", "pw", out, sizeof(out));
    TEST_ASSERT_EQUAL_STRING("WIFI:T:WPA;S:a\\\"b;P:pw;;", out);
}

void test_backslash_in_ssid_is_escaped(void) {
    char out[PROVISION_QR_CAP];
    provision_qr_join_string("a\\b", "pw", out, sizeof(out));
    TEST_ASSERT_EQUAL_STRING("WIFI:T:WPA;S:a\\\\b;P:pw;;", out);
}

// The password gets the same escaping as the SSID — defensive, since the knob's own derived
// password never contains these characters, but the function must not assume that of its
// caller.
void test_semicolon_in_password_is_escaped(void) {
    char out[PROVISION_QR_CAP];
    provision_qr_join_string("ssid", "a;b", out, sizeof(out));
    TEST_ASSERT_EQUAL_STRING("WIFI:T:WPA;S:ssid;P:a\\;b;;", out);
}

void test_colon_in_password_is_escaped(void) {
    char out[PROVISION_QR_CAP];
    provision_qr_join_string("ssid", "a:b", out, sizeof(out));
    TEST_ASSERT_EQUAL_STRING("WIFI:T:WPA;S:ssid;P:a\\:b;;", out);
}

void test_backslash_in_password_is_escaped(void) {
    char out[PROVISION_QR_CAP];
    provision_qr_join_string("ssid", "a\\b", out, sizeof(out));
    TEST_ASSERT_EQUAL_STRING("WIFI:T:WPA;S:ssid;P:a\\\\b;;", out);
}

void test_truncates_rather_than_overflows(void) {
    char out[8];
    size_t n = provision_qr_join_string("Knob-setup", "password", out, sizeof(out));
    TEST_ASSERT_EQUAL(sizeof(out) - 1, n);
    TEST_ASSERT_EQUAL('\0', out[sizeof(out) - 1]);
}

int main(void) {
    UNITY_BEGIN();
    RUN_TEST(test_plain_ssid_and_password_encode_wpa2);
    RUN_TEST(test_semicolon_in_ssid_is_escaped);
    RUN_TEST(test_colon_in_ssid_is_escaped);
    RUN_TEST(test_comma_in_ssid_is_escaped);
    RUN_TEST(test_quote_in_ssid_is_escaped);
    RUN_TEST(test_backslash_in_ssid_is_escaped);
    RUN_TEST(test_semicolon_in_password_is_escaped);
    RUN_TEST(test_colon_in_password_is_escaped);
    RUN_TEST(test_backslash_in_password_is_escaped);
    RUN_TEST(test_truncates_rather_than_overflows);
    return UNITY_END();
}
