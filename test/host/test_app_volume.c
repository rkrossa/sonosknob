// Host unit tests for Now Playing's local volume arithmetic (components/app/app_volume.c):
// local input owns the display during/just after a turn, an echo is dropped, a genuine phone
// change is adopted immediately.
#include "unity.h"
#include "app_volume.h"

void setUp(void) {}
void tearDown(void) {}

void test_reset_adopts_outright(void) {
    app_volume_t v;
    app_volume_reset(&v, 40);
    TEST_ASSERT_EQUAL_UINT8(40, app_volume_display(&v));
}

void test_knob_updates_the_display(void) {
    app_volume_t v;
    app_volume_reset(&v, 40);
    app_volume_knob(&v, 45);
    TEST_ASSERT_EQUAL_UINT8(45, app_volume_display(&v));
}

void test_poll_in_flight_when_the_turn_began_is_discarded_not_eased_toward(void) {
    app_volume_t v;
    app_volume_reset(&v, 40);
    app_volume_knob(&v, 45);            // the turn
    app_volume_tick(&v, APP_VOLUME_GRACE_MS - 1);
    app_volume_poll(&v, 40);            // the pre-turn value, still in flight
    TEST_ASSERT_EQUAL_UINT8(45, app_volume_display(&v));  // not overwritten, not eased
}

void test_poll_matching_last_sent_after_grace_is_dropped_as_echo(void) {
    app_volume_t v;
    app_volume_reset(&v, 40);
    app_volume_knob(&v, 45);
    app_volume_tick(&v, APP_VOLUME_GRACE_MS);
    app_volume_poll(&v, 45);            // the knob's own command, echoed back
    TEST_ASSERT_EQUAL_UINT8(45, app_volume_display(&v));
}

void test_poll_differing_after_grace_is_the_phone_and_is_adopted(void) {
    app_volume_t v;
    app_volume_reset(&v, 40);
    app_volume_knob(&v, 45);
    app_volume_tick(&v, APP_VOLUME_GRACE_MS);
    app_volume_poll(&v, 60);            // the owner changed it on the phone
    TEST_ASSERT_EQUAL_UINT8(60, app_volume_display(&v));
}

void test_dial_continues_from_the_adopted_value(void) {
    app_volume_t v;
    app_volume_reset(&v, 40);
    app_volume_knob(&v, 45);
    app_volume_tick(&v, APP_VOLUME_GRACE_MS);
    app_volume_poll(&v, 60);            // adopted
    app_volume_knob(&v, 65);            // the owner keeps turning from the adopted value
    TEST_ASSERT_EQUAL_UINT8(65, app_volume_display(&v));
}

void test_every_detent_restarts_the_grace_clock(void) {
    app_volume_t v;
    app_volume_reset(&v, 40);
    app_volume_knob(&v, 45);
    app_volume_tick(&v, APP_VOLUME_GRACE_MS - 1);
    app_volume_knob(&v, 46);            // another detent: restarts the clock
    app_volume_tick(&v, APP_VOLUME_GRACE_MS - 1);
    app_volume_poll(&v, 40);            // still within the restarted grace window
    TEST_ASSERT_EQUAL_UINT8(46, app_volume_display(&v));
}

int main(void) {
    UNITY_BEGIN();
    RUN_TEST(test_reset_adopts_outright);
    RUN_TEST(test_knob_updates_the_display);
    RUN_TEST(test_poll_in_flight_when_the_turn_began_is_discarded_not_eased_toward);
    RUN_TEST(test_poll_matching_last_sent_after_grace_is_dropped_as_echo);
    RUN_TEST(test_poll_differing_after_grace_is_the_phone_and_is_adopted);
    RUN_TEST(test_dial_continues_from_the_adopted_value);
    RUN_TEST(test_every_detent_restarts_the_grace_clock);
    return UNITY_END();
}
