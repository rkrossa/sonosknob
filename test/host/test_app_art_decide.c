// Host unit tests for app_art_decide (components/app/app_art_decide.c): which art uri (if any)
// the Musik rows should fetch next, and — the one that produces a wrong cover on a real screen —
// that a row scrolled away before its fetch landed never gets the art meant for whatever used
// to be in that slot. No LVGL/ESP-IDF.
#include <stdio.h>
#include <string.h>
#include "unity.h"
#include "app_art_decide.h"

static int fake_bitmap;

void setUp(void) {}
void tearDown(void) {}

void test_picks_first_uncached_non_empty_uri(void) {
    app_art_cache_t c;
    app_art_cache_init(&c);
    const char *uris[] = {"", "/u1", "/u2"};
    char out[32];
    TEST_ASSERT_TRUE(app_art_decide_next_fetch(uris, 3, &c, "", NULL, 0, out, sizeof(out)));
    TEST_ASSERT_EQUAL_STRING("/u1", out);
}

void test_skips_already_cached_rows(void) {
    app_art_cache_t c;
    app_art_cache_init(&c);
    app_art_cache_put(&c, "/u1", &fake_bitmap);
    const char *uris[] = {"/u1", "/u2"};
    char out[32];
    TEST_ASSERT_TRUE(app_art_decide_next_fetch(uris, 2, &c, "", NULL, 0, out, sizeof(out)));
    TEST_ASSERT_EQUAL_STRING("/u2", out);
}

// The same album on two rows must fetch once: the second row's uri is already the one in
// flight, so it is not handed out again while the first fetch is still outstanding.
void test_dedupes_against_the_uri_already_in_flight(void) {
    app_art_cache_t c;
    app_art_cache_init(&c);
    const char *uris[] = {"/u1", "/u1"};
    char out[32];
    TEST_ASSERT_FALSE(app_art_decide_next_fetch(uris, 2, &c, "/u1", NULL, 0, out, sizeof(out)));
}

void test_nothing_to_fetch_when_every_row_is_cached_or_empty(void) {
    app_art_cache_t c;
    app_art_cache_init(&c);
    app_art_cache_put(&c, "/u1", &fake_bitmap);
    const char *uris[] = {"/u1", ""};
    char out[32];
    TEST_ASSERT_FALSE(app_art_decide_next_fetch(uris, 2, &c, "", NULL, 0, out, sizeof(out)));
}

// The stale-row case: slot 0 asked for "/A" (not yet cached, now in flight). Before "/A" lands,
// the visible window scrolls so slot 0's row is now "/C" (a different item — "/A" is no longer
// shown anywhere). "/A" then lands and is inserted into the cache under its own key. What slot 0
// must draw is decided by looking up ITS OWN current uri ("/C") in the cache, never by the fact
// that a fetch just completed — so it must still be a miss, not "/A"'s bitmap.
void test_stale_row_lookup_never_returns_the_art_of_a_uri_the_row_no_longer_shows(void) {
    app_art_cache_t c;
    app_art_cache_init(&c);
    const char *before[] = {"/A", "/B"};
    char out[32];
    TEST_ASSERT_TRUE(app_art_decide_next_fetch(before, 2, &c, "", NULL, 0, out, sizeof(out)));
    TEST_ASSERT_EQUAL_STRING("/A", out);  // "/A" is now the in-flight uri

    // Scrolled: slot 0 now shows "/C", a row that never asked for "/A".
    const char *after_scroll[] = {"/C", "/B"};

    // "/A"'s fetch lands and is cached under its own key, same as any other completion.
    app_art_cache_put(&c, "/A", &fake_bitmap);

    // What slot 0 draws is a lookup of its OWN current uri, not the uri that just finished.
    TEST_ASSERT_NULL(app_art_cache_get(&c, after_scroll[0]));
    TEST_ASSERT_FALSE(app_art_cache_has(&c, "/C"));
    // "/A" is still in the cache — a later row naming it again would hit — just not slot 0 now.
    TEST_ASSERT_TRUE(app_art_cache_has(&c, "/A"));
}

// The regression this fixes (345c240): a failed fetch leaves no cache slot (correctly — a sticky
// NULL slot blanked the row until reboot), but with no memory of the failure at all the very next
// sweep picks the same dead uri again — the fetch-404-every-few-seconds loop seen on the board.
// A uri marked failed "now" must not be handed out again a moment later.
void test_recently_failed_uri_is_not_retried_immediately(void) {
    app_art_cache_t c;
    app_art_cache_init(&c);
    app_art_retry_t r;
    app_art_retry_init(&r);
    app_art_retry_mark_failed(&r, "/u1", 1000);
    const char *uris[] = {"/u1"};
    char out[32];
    TEST_ASSERT_FALSE(app_art_decide_next_fetch(uris, 1, &c, "", &r, 1001, out, sizeof(out)));
}

// A uri with a recent failure must not block the rest of the list: a later, healthy uri is
// still offered this sweep.
void test_recently_failed_uri_does_not_block_a_later_healthy_uri(void) {
    app_art_cache_t c;
    app_art_cache_init(&c);
    app_art_retry_t r;
    app_art_retry_init(&r);
    app_art_retry_mark_failed(&r, "/u1", 1000);
    const char *uris[] = {"/u1", "/u2"};
    char out[32];
    TEST_ASSERT_TRUE(app_art_decide_next_fetch(uris, 2, &c, "", &r, 1001, out, sizeof(out)));
    TEST_ASSERT_EQUAL_STRING("/u2", out);
}

// Once APP_ART_RETRY_DELAY_MS has passed, the failed uri is fair game again.
void test_failed_uri_is_retried_once_the_delay_has_elapsed(void) {
    app_art_cache_t c;
    app_art_cache_init(&c);
    app_art_retry_t r;
    app_art_retry_init(&r);
    app_art_retry_mark_failed(&r, "/u1", 1000);
    const char *uris[] = {"/u1"};
    char out[32];
    TEST_ASSERT_TRUE(app_art_decide_next_fetch(uris, 1, &c, "", &r, 1000 + APP_ART_RETRY_DELAY_MS,
                                                out, sizeof(out)));
    TEST_ASSERT_EQUAL_STRING("/u1", out);
}

// A uri that succeeds afterwards must have its failure memory cleared, so an later unrelated
// failure of some OTHER uri cannot be confused with this one's old record, and this uri is not
// made to wait out a delay it no longer owes.
void test_clearing_failure_memory_makes_the_uri_immediately_fetchable_again(void) {
    app_art_cache_t c;
    app_art_cache_init(&c);
    app_art_retry_t r;
    app_art_retry_init(&r);
    app_art_retry_mark_failed(&r, "/u1", 1000);
    app_art_retry_clear(&r, "/u1");
    const char *uris[] = {"/u1"};
    char out[32];
    TEST_ASSERT_TRUE(app_art_decide_next_fetch(uris, 1, &c, "", &r, 1001, out, sizeof(out)));
    TEST_ASSERT_EQUAL_STRING("/u1", out);
}

// The retry table is bounded the same way the cache is: once APP_ART_RETRY_CAP distinct uris
// have failed, one more failure must evict the oldest record rather than growing without limit.
void test_retry_table_bounded_oldest_record_evicted_when_full(void) {
    app_art_retry_t r;
    app_art_retry_init(&r);
    char uri[16];
    for (int i = 0; i < APP_ART_RETRY_CAP; i++) {
        snprintf(uri, sizeof(uri), "/u%d", i);
        app_art_retry_mark_failed(&r, uri, (uint32_t)(1000 + i));
    }
    // One more failure, for a brand new uri: the oldest record ("/u0", failed_at=1000) must be
    // the one evicted, not some arbitrary slot.
    app_art_retry_mark_failed(&r, "/new", 1000 + APP_ART_RETRY_CAP);

    app_art_cache_t c;
    app_art_cache_init(&c);
    const char *uris[] = {"/u0"};
    char out[32];
    // "/u0"'s record is gone, so it is fetchable immediately again, well before its own delay.
    TEST_ASSERT_TRUE(app_art_decide_next_fetch(uris, 1, &c, "", &r, 1001, out, sizeof(out)));
    TEST_ASSERT_EQUAL_STRING("/u0", out);
}

int main(void) {
    UNITY_BEGIN();
    RUN_TEST(test_picks_first_uncached_non_empty_uri);
    RUN_TEST(test_skips_already_cached_rows);
    RUN_TEST(test_dedupes_against_the_uri_already_in_flight);
    RUN_TEST(test_nothing_to_fetch_when_every_row_is_cached_or_empty);
    RUN_TEST(test_stale_row_lookup_never_returns_the_art_of_a_uri_the_row_no_longer_shows);
    RUN_TEST(test_recently_failed_uri_is_not_retried_immediately);
    RUN_TEST(test_recently_failed_uri_does_not_block_a_later_healthy_uri);
    RUN_TEST(test_failed_uri_is_retried_once_the_delay_has_elapsed);
    RUN_TEST(test_clearing_failure_memory_makes_the_uri_immediately_fetchable_again);
    RUN_TEST(test_retry_table_bounded_oldest_record_evicted_when_full);
    return UNITY_END();
}
