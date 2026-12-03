// Host unit tests for components/app/app_musik_browse_gate.c.
#include "unity.h"
#include "app_musik_browse_gate.h"

void setUp(void) {}
void tearDown(void) {}

void test_does_not_start_before_a_player_is_known(void) {
    TEST_ASSERT_FALSE(app_musik_browse_should_start(false, 0));
}

void test_starts_once_a_player_is_known(void) {
    TEST_ASSERT_TRUE(app_musik_browse_should_start(false, 1));
}

void test_does_not_start_twice(void) {
    TEST_ASSERT_FALSE(app_musik_browse_should_start(true, 1));
}

int main(void) {
    UNITY_BEGIN();
    RUN_TEST(test_does_not_start_before_a_player_is_known);
    RUN_TEST(test_starts_once_a_player_is_known);
    RUN_TEST(test_does_not_start_twice);
    return UNITY_END();
}
