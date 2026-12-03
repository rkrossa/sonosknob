// Host unit tests for provision_captive_pure.c — which paths are the knob's own real routes
// (must be served, never redirected) vs. everything else (captive-probe or unknown; redirected
// by provision.c's named probe handlers or its catch-all 404 handler).
#include "unity.h"
#include "provision_captive_pure.h"
#include <string.h>

void setUp(void) {}
void tearDown(void) {}

void test_real_routes_are_real(void) {
    TEST_ASSERT_TRUE(provision_is_real_route("/"));
    TEST_ASSERT_TRUE(provision_is_real_route("/join"));
    TEST_ASSERT_TRUE(provision_is_real_route("/join-hidden"));
    TEST_ASSERT_TRUE(provision_is_real_route("/rescan"));
}

void test_known_probe_paths_are_not_real_routes(void) {
    for (size_t i = 0; i < PROVISION_PROBE_PATHS_COUNT; i++) {
        TEST_ASSERT_FALSE(provision_is_real_route(PROVISION_PROBE_PATHS[i]));
    }
}

void test_unknown_paths_are_not_real_routes(void) {
    TEST_ASSERT_FALSE(provision_is_real_route("/favicon.ico"));
    TEST_ASSERT_FALSE(provision_is_real_route("/robots.txt"));
    TEST_ASSERT_FALSE(provision_is_real_route(""));
    TEST_ASSERT_FALSE(provision_is_real_route("/join/"));   // trailing slash: a different path
    TEST_ASSERT_FALSE(provision_is_real_route("/Join"));    // case differs: a different path
}

void test_null_is_not_a_real_route(void) {
    TEST_ASSERT_FALSE(provision_is_real_route(NULL));
}

void test_probe_list_has_no_duplicates_and_nonempty_entries(void) {
    TEST_ASSERT_TRUE(PROVISION_PROBE_PATHS_COUNT > 0);
    for (size_t i = 0; i < PROVISION_PROBE_PATHS_COUNT; i++) {
        TEST_ASSERT_TRUE(strlen(PROVISION_PROBE_PATHS[i]) > 0);
        for (size_t j = i + 1; j < PROVISION_PROBE_PATHS_COUNT; j++) {
            TEST_ASSERT_NOT_EQUAL(0, strcmp(PROVISION_PROBE_PATHS[i], PROVISION_PROBE_PATHS[j]));
        }
    }
}

int main(void) {
    UNITY_BEGIN();
    RUN_TEST(test_real_routes_are_real);
    RUN_TEST(test_known_probe_paths_are_not_real_routes);
    RUN_TEST(test_unknown_paths_are_not_real_routes);
    RUN_TEST(test_null_is_not_a_real_route);
    RUN_TEST(test_probe_list_has_no_duplicates_and_nonempty_entries);
    return UNITY_END();
}
