// Host unit tests for components/app/app_list_load_state.c.
#include "unity.h"
#include "app_list_load_state.h"

void setUp(void) {}
void tearDown(void) {}

void test_loading_while_no_answer_has_landed(void) {
    TEST_ASSERT_EQUAL(APP_LIST_LOADING, app_list_load_state(false, 0));
}

// !loaded ignores count: a stale count left over from before the current request must not
// masquerade as a real answer.
void test_loading_ignores_a_stale_count(void) {
    TEST_ASSERT_EQUAL(APP_LIST_LOADING, app_list_load_state(false, 7));
}

void test_empty_once_the_answer_lands_with_nothing(void) {
    TEST_ASSERT_EQUAL(APP_LIST_EMPTY, app_list_load_state(true, 0));
}

void test_populated_once_the_answer_lands_with_rows(void) {
    TEST_ASSERT_EQUAL(APP_LIST_POPULATED, app_list_load_state(true, 1));
}

int main(void) {
    UNITY_BEGIN();
    RUN_TEST(test_loading_while_no_answer_has_landed);
    RUN_TEST(test_loading_ignores_a_stale_count);
    RUN_TEST(test_empty_once_the_answer_lands_with_nothing);
    RUN_TEST(test_populated_once_the_answer_lands_with_rows);
    return UNITY_END();
}
