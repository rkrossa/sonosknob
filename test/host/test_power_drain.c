// Host unit tests for components/power/power_drain.c — the pure half of the unattended
// discharge recorder. The run this guards is one the owner cannot watch: a cable pulled, a
// knob left alone until it dies, and one read-back afterwards. Nothing here may need a human.
#include "unity.h"
#include "power_drain.h"
#include <string.h>

void setUp(void) {}
void tearDown(void) {}

// ── record layout ────────────────────────────────────────────────────────────────────────

void test_encode_writes_eight_little_endian_bytes(void) {
    power_drain_record_t rec = { .uptime_ms = 0x11223344, .mv = 0x0788, .flags = 0x0001 };
    uint8_t buf[POWER_DRAIN_RECORD_BYTES];
    power_drain_encode(&rec, buf);
    const uint8_t want[POWER_DRAIN_RECORD_BYTES] = { 0x44, 0x33, 0x22, 0x11, 0x88, 0x07, 0x01, 0x00 };
    TEST_ASSERT_EQUAL_UINT8_ARRAY(want, buf, POWER_DRAIN_RECORD_BYTES);
}

void test_decode_round_trips_an_encoded_record(void) {
    power_drain_record_t rec = power_drain_make(123456, 1933, false);
    uint8_t buf[POWER_DRAIN_RECORD_BYTES];
    power_drain_encode(&rec, buf);

    power_drain_record_t back;
    TEST_ASSERT_TRUE(power_drain_decode(buf, &back));
    TEST_ASSERT_EQUAL_UINT32(123456, back.uptime_ms);
    TEST_ASSERT_EQUAL_UINT16(1933, back.mv);
    TEST_ASSERT_FALSE(power_drain_on_cable(&back));
}

void test_on_cable_flag_round_trips(void) {
    power_drain_record_t rec = power_drain_make(1000, 2330, true);
    uint8_t buf[POWER_DRAIN_RECORD_BYTES];
    power_drain_encode(&rec, buf);

    power_drain_record_t back;
    TEST_ASSERT_TRUE(power_drain_decode(buf, &back));
    TEST_ASSERT_TRUE(power_drain_on_cable(&back));
    TEST_ASSERT_EQUAL_UINT16(POWER_DRAIN_FLAG_ON_CABLE, back.flags & POWER_DRAIN_FLAG_ON_CABLE);
}

void test_erased_record_decodes_as_end_of_run(void) {
    // Erased flash reads back 0xFF. That pattern is the end of the run, not a 65535 mV sample.
    uint8_t erased[POWER_DRAIN_RECORD_BYTES];
    memset(erased, 0xFF, sizeof(erased));
    TEST_ASSERT_TRUE(power_drain_record_is_erased(erased));

    power_drain_record_t back = { .uptime_ms = 7, .mv = 7, .flags = 7 };
    TEST_ASSERT_FALSE(power_drain_decode(erased, &back));
    TEST_ASSERT_EQUAL_UINT32(7, back.uptime_ms);   // left untouched
}

void test_record_torn_by_the_brownout_decodes_as_end_of_run(void) {
    // The run is meant to end with the knob dying. That can land mid-write: uptime on flash,
    // the rest still erased. Reading it back as a 65535 mV sample would put a fabricated point
    // at the very end of the curve — the one point the owner is reading the run for.
    uint8_t torn[POWER_DRAIN_RECORD_BYTES] = { 0x44, 0x33, 0x22, 0x11, 0xFF, 0xFF, 0xFF, 0xFF };
    TEST_ASSERT_FALSE(power_drain_record_is_erased(torn));   // not the erased pattern

    power_drain_record_t back = { .uptime_ms = 7, .mv = 7, .flags = 7 };
    TEST_ASSERT_FALSE(power_drain_decode(torn, &back));
    TEST_ASSERT_EQUAL_UINT32(7, back.uptime_ms);
}

void test_the_highest_real_sample_still_decodes(void) {
    // The torn-write sentinel must not eat a legitimate extreme. This is what pins the clamp
    // one below 0xFFFF: raise POWER_DRAIN_MV_MAX to 0xFFFF and this record stops decoding.
    power_drain_record_t rec = power_drain_make(0xFFFFFFFFu, 999999, true);
    uint8_t buf[POWER_DRAIN_RECORD_BYTES];
    power_drain_encode(&rec, buf);

    power_drain_record_t back;
    TEST_ASSERT_TRUE(power_drain_decode(buf, &back));
    TEST_ASSERT_EQUAL_UINT16(POWER_DRAIN_MV_MAX, back.mv);
}

void test_make_clamps_an_impossible_high_reading(void) {
    power_drain_record_t rec = power_drain_make(0, 999999, false);
    TEST_ASSERT_EQUAL_UINT16(POWER_DRAIN_MV_MAX, rec.mv);
}

void test_make_clamps_a_negative_reading_to_zero(void) {
    power_drain_record_t rec = power_drain_make(0, -5, false);
    TEST_ASSERT_EQUAL_UINT16(0, rec.mv);
}

// ── cadence, the record gate, the sleep-inhibit rule ─────────────────────────────────────

void test_cadence_samples_once_per_second_at_the_app_tick(void) {
    // The app tick is 200 ms; the sample rate is 1 Hz. Four ticks are silent, the fifth samples.
    power_drain_cadence_t c = {0};
    for (int i = 0; i < 4; i++) {
        TEST_ASSERT_FALSE(power_drain_cadence_tick(&c, 200));
    }
    TEST_ASSERT_TRUE(power_drain_cadence_tick(&c, 200));
}

void test_cadence_resets_after_a_sample(void) {
    power_drain_cadence_t c = {0};
    for (int i = 0; i < 5; i++) { power_drain_cadence_tick(&c, 200); }   // consumes one sample
    for (int i = 0; i < 4; i++) {
        TEST_ASSERT_FALSE(power_drain_cadence_tick(&c, 200));
    }
    TEST_ASSERT_TRUE(power_drain_cadence_tick(&c, 200));
}

void test_one_long_tick_yields_one_sample_not_a_burst(void) {
    // A stalled tick (a sleep excursion, a slow refresh) must not then fire every tick while it
    // pays off a backlog — the curve wants an even trace, and a burst would eat the partition.
    power_drain_cadence_t c = {0};
    TEST_ASSERT_TRUE(power_drain_cadence_tick(&c, 60000));
    TEST_ASSERT_FALSE(power_drain_cadence_tick(&c, 200));
}

void test_disarmed_records_nothing(void) {
    TEST_ASSERT_FALSE(power_drain_should_record(false, 0));
}

void test_armed_with_room_records(void) {
    TEST_ASSERT_TRUE(power_drain_should_record(true, 0));
    TEST_ASSERT_TRUE(power_drain_should_record(true, POWER_DRAIN_CAPACITY - 1));
}

void test_a_full_partition_stops_rather_than_wrapping(void) {
    // Wrapping would overwrite the start of the run — the part that cost a whole discharge.
    TEST_ASSERT_FALSE(power_drain_should_record(true, POWER_DRAIN_CAPACITY));
}

void test_capacity_covers_a_whole_discharge_at_one_hertz(void) {
    // 512 KB / 8 B = 65536 samples = over 18 h. The point of the rewrite was that the old
    // 64-entry cap filled and stopped recording mid-run; too few points is the failure mode.
    TEST_ASSERT_EQUAL_UINT32(65536, POWER_DRAIN_CAPACITY);
    TEST_ASSERT_TRUE(POWER_DRAIN_CAPACITY * POWER_DRAIN_SAMPLE_MS / 1000u / 3600u >= 18u);
}

void test_armed_on_battery_never_sleeps(void) {
    // Nobody is there to touch it. If it dims or sleeps, the run measures the wrong thing.
    TEST_ASSERT_TRUE(power_drain_inhibit_idle(true, false));
}

void test_armed_on_cable_idles_normally(void) {
    TEST_ASSERT_FALSE(power_drain_inhibit_idle(true, true));
}

void test_disarmed_on_battery_idles_normally(void) {
    TEST_ASSERT_FALSE(power_drain_inhibit_idle(false, false));
}

// ── cursor recovery ──────────────────────────────────────────────────────────────────────

// Stands in for the partition: the first `written` records are written, the rest erased.
typedef struct { uint32_t written; uint32_t reads; } fake_region_t;

static bool fake_is_erased(uint32_t index, void *ctx) {
    fake_region_t *r = (fake_region_t *)ctx;
    r->reads++;
    return index >= r->written;
}

void test_cursor_of_a_freshly_erased_partition_is_zero(void) {
    fake_region_t r = { .written = 0, .reads = 0 };
    TEST_ASSERT_EQUAL_UINT32(0, power_drain_find_cursor(POWER_DRAIN_CAPACITY, fake_is_erased, &r));
}

void test_cursor_lands_on_the_first_erased_record(void) {
    fake_region_t r = { .written = 4321, .reads = 0 };
    TEST_ASSERT_EQUAL_UINT32(4321, power_drain_find_cursor(POWER_DRAIN_CAPACITY, fake_is_erased, &r));
}

void test_cursor_of_a_full_partition_is_the_capacity(void) {
    fake_region_t r = { .written = POWER_DRAIN_CAPACITY, .reads = 0 };
    TEST_ASSERT_EQUAL_UINT32(POWER_DRAIN_CAPACITY,
                             power_drain_find_cursor(POWER_DRAIN_CAPACITY, fake_is_erased, &r));
}

void test_cursor_is_found_without_scanning_the_whole_partition(void) {
    // A linear scan is 65536 flash reads on every boot. Binary search is ~17.
    fake_region_t r = { .written = 40000, .reads = 0 };
    power_drain_find_cursor(POWER_DRAIN_CAPACITY, fake_is_erased, &r);
    TEST_ASSERT_LESS_OR_EQUAL_UINT32(20, r.reads);
}

int main(void) {
    UNITY_BEGIN();
    RUN_TEST(test_encode_writes_eight_little_endian_bytes);
    RUN_TEST(test_decode_round_trips_an_encoded_record);
    RUN_TEST(test_on_cable_flag_round_trips);
    RUN_TEST(test_erased_record_decodes_as_end_of_run);
    RUN_TEST(test_record_torn_by_the_brownout_decodes_as_end_of_run);
    RUN_TEST(test_the_highest_real_sample_still_decodes);
    RUN_TEST(test_make_clamps_an_impossible_high_reading);
    RUN_TEST(test_make_clamps_a_negative_reading_to_zero);
    RUN_TEST(test_cadence_samples_once_per_second_at_the_app_tick);
    RUN_TEST(test_cadence_resets_after_a_sample);
    RUN_TEST(test_one_long_tick_yields_one_sample_not_a_burst);
    RUN_TEST(test_disarmed_records_nothing);
    RUN_TEST(test_armed_with_room_records);
    RUN_TEST(test_a_full_partition_stops_rather_than_wrapping);
    RUN_TEST(test_capacity_covers_a_whole_discharge_at_one_hertz);
    RUN_TEST(test_armed_on_battery_never_sleeps);
    RUN_TEST(test_armed_on_cable_idles_normally);
    RUN_TEST(test_disarmed_on_battery_idles_normally);
    RUN_TEST(test_cursor_of_a_freshly_erased_partition_is_zero);
    RUN_TEST(test_cursor_lands_on_the_first_erased_record);
    RUN_TEST(test_cursor_of_a_full_partition_is_the_capacity);
    RUN_TEST(test_cursor_is_found_without_scanning_the_whole_partition);
    return UNITY_END();
}
