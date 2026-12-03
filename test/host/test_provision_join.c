// Host test for provision_join_pure.c — the provisioning screen's join-progress state machine:
// transitions, the wifi_err_reason_t -> plain-words mapping, and which headline each state/
// reason shows. Pure C.
#include "unity.h"
#include "provision_join_pure.h"
#include <string.h>

void setUp(void) {}
void tearDown(void) {}

void test_waiting_is_the_starting_state(void) {
    provision_join_status_t st = provision_join_waiting();
    TEST_ASSERT_EQUAL(PROVISION_JOIN_WAITING, st.state);
    TEST_ASSERT_EQUAL_STRING("", st.ssid);
    TEST_ASSERT_FALSE(provision_join_showing(&st));
    TEST_ASSERT_EQUAL_STRING("", provision_join_headline(&st));
}

void test_start_sets_joining_and_the_ssid(void) {
    provision_join_status_t st = provision_join_start("Kitchen");
    TEST_ASSERT_EQUAL(PROVISION_JOIN_JOINING, st.state);
    TEST_ASSERT_EQUAL_STRING("Kitchen", st.ssid);
    TEST_ASSERT_TRUE(provision_join_showing(&st));
    TEST_ASSERT_EQUAL_STRING(PROVISION_JOIN_TEXT_JOINING, provision_join_headline(&st));
}

void test_succeed_sets_joined_and_keeps_the_ssid(void) {
    provision_join_status_t st = provision_join_succeed("Kitchen");
    TEST_ASSERT_EQUAL(PROVISION_JOIN_JOINED, st.state);
    TEST_ASSERT_EQUAL_STRING("Kitchen", st.ssid);
    TEST_ASSERT_TRUE(provision_join_showing(&st));
    TEST_ASSERT_EQUAL_STRING(PROVISION_JOIN_TEXT_JOINED, provision_join_headline(&st));
}

void test_fail_wrong_password_reads_as_wrong_password_not_a_code(void) {
    provision_join_status_t st = provision_join_fail("Kitchen", PROVISION_FAIL_WRONG_PASSWORD);
    TEST_ASSERT_EQUAL(PROVISION_JOIN_FAILED, st.state);
    TEST_ASSERT_EQUAL_STRING("Kitchen", st.ssid);
    TEST_ASSERT_TRUE(provision_join_showing(&st));
    TEST_ASSERT_EQUAL_STRING(PROVISION_JOIN_TEXT_WRONG_PASSWORD, provision_join_headline(&st));
    // Never a crash-sounding string, never a bare number.
    TEST_ASSERT_NULL(strstr(provision_join_headline(&st), "15"));
    TEST_ASSERT_NULL(strstr(provision_join_headline(&st), "error"));
}

void test_fail_not_found_reads_as_not_found(void) {
    provision_join_status_t st = provision_join_fail("Kitchen", PROVISION_FAIL_NOT_FOUND);
    TEST_ASSERT_EQUAL_STRING(PROVISION_JOIN_TEXT_NOT_FOUND, provision_join_headline(&st));
}

void test_fail_unknown_still_plain_words(void) {
    provision_join_status_t st = provision_join_fail("Kitchen", PROVISION_FAIL_UNKNOWN);
    TEST_ASSERT_EQUAL_STRING(PROVISION_JOIN_TEXT_UNKNOWN, provision_join_headline(&st));
}

void test_ssid_longer_than_cap_is_truncated_not_overflowed(void) {
    char long_ssid[PROVISION_SSID_CAP + 20];
    memset(long_ssid, 'x', sizeof(long_ssid) - 1);
    long_ssid[sizeof(long_ssid) - 1] = '\0';
    provision_join_status_t st = provision_join_start(long_ssid);
    TEST_ASSERT_EQUAL(PROVISION_SSID_CAP - 1, strlen(st.ssid));
}

// ── provision_join_reason_from_wifi: wifi_err_reason_t -> plain-words category ──────────────

void test_reason_15_four_way_handshake_timeout_is_wrong_password(void) {
    TEST_ASSERT_EQUAL(PROVISION_FAIL_WRONG_PASSWORD, provision_join_reason_from_wifi(15));
}

void test_reason_202_auth_fail_is_wrong_password(void) {
    TEST_ASSERT_EQUAL(PROVISION_FAIL_WRONG_PASSWORD, provision_join_reason_from_wifi(202));
}

void test_reason_201_no_ap_found_is_not_found(void) {
    TEST_ASSERT_EQUAL(PROVISION_FAIL_NOT_FOUND, provision_join_reason_from_wifi(201));
}

void test_reason_200_beacon_timeout_is_not_found(void) {
    TEST_ASSERT_EQUAL(PROVISION_FAIL_NOT_FOUND, provision_join_reason_from_wifi(200));
}

void test_reason_210_212_no_ap_found_variants_are_not_found(void) {
    TEST_ASSERT_EQUAL(PROVISION_FAIL_NOT_FOUND, provision_join_reason_from_wifi(210));
    TEST_ASSERT_EQUAL(PROVISION_FAIL_NOT_FOUND, provision_join_reason_from_wifi(211));
    TEST_ASSERT_EQUAL(PROVISION_FAIL_NOT_FOUND, provision_join_reason_from_wifi(212));
}

void test_reason_zero_no_disconnect_event_is_unknown(void) {
    TEST_ASSERT_EQUAL(PROVISION_FAIL_UNKNOWN, provision_join_reason_from_wifi(0));
}

void test_reason_unrecognized_is_unknown_not_a_guess(void) {
    TEST_ASSERT_EQUAL(PROVISION_FAIL_UNKNOWN, provision_join_reason_from_wifi(3));
}

int main(void) {
    UNITY_BEGIN();
    RUN_TEST(test_waiting_is_the_starting_state);
    RUN_TEST(test_start_sets_joining_and_the_ssid);
    RUN_TEST(test_succeed_sets_joined_and_keeps_the_ssid);
    RUN_TEST(test_fail_wrong_password_reads_as_wrong_password_not_a_code);
    RUN_TEST(test_fail_not_found_reads_as_not_found);
    RUN_TEST(test_fail_unknown_still_plain_words);
    RUN_TEST(test_ssid_longer_than_cap_is_truncated_not_overflowed);
    RUN_TEST(test_reason_15_four_way_handshake_timeout_is_wrong_password);
    RUN_TEST(test_reason_202_auth_fail_is_wrong_password);
    RUN_TEST(test_reason_201_no_ap_found_is_not_found);
    RUN_TEST(test_reason_200_beacon_timeout_is_not_found);
    RUN_TEST(test_reason_210_212_no_ap_found_variants_are_not_found);
    RUN_TEST(test_reason_zero_no_disconnect_event_is_unknown);
    RUN_TEST(test_reason_unrecognized_is_unknown_not_a_guess);
    return UNITY_END();
}
