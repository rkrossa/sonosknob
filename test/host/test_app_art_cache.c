// Host unit tests for app_art_cache (components/app/app_art_cache.c): lookup, insertion and
// bounded LRU eviction, with no LVGL/ESP-IDF — "bitmap" is just an opaque pointer here.
#include <stdio.h>
#include <string.h>
#include "unity.h"
#include "app_art_cache.h"

static int fake_bitmap[32];  // distinct addresses stand in for distinct decoded thumbnails

void setUp(void) {}
void tearDown(void) {}

void test_miss_on_empty_cache(void) {
    app_art_cache_t c;
    app_art_cache_init(&c);
    TEST_ASSERT_NULL(app_art_cache_get(&c, "/getaa?u=a"));
    TEST_ASSERT_FALSE(app_art_cache_has(&c, "/getaa?u=a"));
}

void test_put_then_get_hits(void) {
    app_art_cache_t c;
    app_art_cache_init(&c);
    app_art_cache_put(&c, "/getaa?u=a", &fake_bitmap[0]);
    TEST_ASSERT_TRUE(app_art_cache_has(&c, "/getaa?u=a"));
    TEST_ASSERT_EQUAL_PTR(&fake_bitmap[0], app_art_cache_get(&c, "/getaa?u=a"));
}

void test_put_same_uri_again_overwrites_and_returns_old_bitmap(void) {
    app_art_cache_t c;
    app_art_cache_init(&c);
    app_art_cache_put(&c, "/getaa?u=a", &fake_bitmap[0]);
    void *old = app_art_cache_put(&c, "/getaa?u=a", &fake_bitmap[1]);
    TEST_ASSERT_EQUAL_PTR(&fake_bitmap[0], old);
    TEST_ASSERT_EQUAL_PTR(&fake_bitmap[1], app_art_cache_get(&c, "/getaa?u=a"));
}

// Fills every slot, then one more insert must evict the least-recently-used one (slot 3 —
// deliberately not slot 0, so a "the LRU slot is always slot 0" bug cannot pass this by
// accident) and hand its bitmap back so the caller can free it.
#define STALE_SLOT 3

void test_eviction_picks_least_recently_used(void) {
    app_art_cache_t c;
    app_art_cache_init(&c);
    char uri[16];
    for (int i = 0; i < APP_ART_CACHE_CAP; i++) {
        snprintf(uri, sizeof(uri), "/u%d", i);
        app_art_cache_put(&c, uri, &fake_bitmap[i]);
    }
    // Touch every slot except STALE_SLOT so it becomes the LRU one.
    for (int i = 0; i < APP_ART_CACHE_CAP; i++) {
        if (i == STALE_SLOT) { continue; }
        snprintf(uri, sizeof(uri), "/u%d", i);
        app_art_cache_get(&c, uri);
    }

    void *evicted = app_art_cache_put(&c, "/new", &fake_bitmap[APP_ART_CACHE_CAP]);
    TEST_ASSERT_EQUAL_PTR(&fake_bitmap[STALE_SLOT], evicted);
    snprintf(uri, sizeof(uri), "/u%d", STALE_SLOT);
    TEST_ASSERT_FALSE(app_art_cache_has(&c, uri));
    TEST_ASSERT_TRUE(app_art_cache_has(&c, "/new"));
    // Every other slot survived the eviction.
    for (int i = 0; i < APP_ART_CACHE_CAP; i++) {
        if (i == STALE_SLOT) { continue; }
        snprintf(uri, sizeof(uri), "/u%d", i);
        TEST_ASSERT_TRUE(app_art_cache_has(&c, uri));
    }
}

// Inserting into a cache that still has a free slot must not evict anything, even if every
// existing slot is "older" than nothing — a correctness check distinct from the full-cache case.
void test_no_eviction_while_a_slot_is_still_free(void) {
    app_art_cache_t c;
    app_art_cache_init(&c);
    app_art_cache_put(&c, "/u0", &fake_bitmap[0]);
    void *evicted = app_art_cache_put(&c, "/u1", &fake_bitmap[1]);
    TEST_ASSERT_NULL(evicted);
    TEST_ASSERT_TRUE(app_art_cache_has(&c, "/u0"));
    TEST_ASSERT_TRUE(app_art_cache_has(&c, "/u1"));
}

// A full scroll through the combined Musik list (favorites + playlists, up to
// 2 * SONOS_MAX_ITEMS rows) must never evict anything: the cache is sized to the list, not to a
// guess of how many rows are visible at once. Then scrolling back to the first two rows — the
// ones the owner actually waited on — must still be a hit, not a re-fetch.
void test_cache_sized_to_full_musik_list_survives_scroll_out_and_back(void) {
    app_art_cache_t c;
    app_art_cache_init(&c);
    char uri[16];
    const int ROWS = 2 * SONOS_MAX_ITEMS;  // the combined favorites+playlists list, full size
    for (int i = 0; i < ROWS; i++) {
        snprintf(uri, sizeof(uri), "/u%d", i);
        void *evicted = app_art_cache_put(&c, uri, &fake_bitmap[i % 32]);
        TEST_ASSERT_NULL(evicted);
    }
    TEST_ASSERT_TRUE(app_art_cache_has(&c, "/u0"));
    TEST_ASSERT_TRUE(app_art_cache_has(&c, "/u1"));
}

// A failed fetch (worker_task in app_musik_art.c passes a NULL dsc through to
// app_art_cache_put when net_http_get_bin/decode_thumbnail failed) must leave no slot behind —
// otherwise app_art_cache_has() answers yes for that uri and app_art_decide_next_fetch() skips
// it forever, blanking that row until a reboot.
void test_failed_fetch_leaves_no_slot_behind(void) {
    app_art_cache_t c;
    app_art_cache_init(&c);
    void *evicted = app_art_cache_put(&c, "/u-failed", NULL);
    TEST_ASSERT_NULL(evicted);
    TEST_ASSERT_FALSE(app_art_cache_has(&c, "/u-failed"));
}

// A failed fetch for a uri that is already cached (a later re-fetch of a row that succeeded
// before) must not wipe the existing bitmap out from under the row that is still showing it.
void test_failed_refetch_does_not_wipe_existing_bitmap(void) {
    app_art_cache_t c;
    app_art_cache_init(&c);
    app_art_cache_put(&c, "/u-ok", &fake_bitmap[0]);
    void *evicted = app_art_cache_put(&c, "/u-ok", NULL);
    TEST_ASSERT_NULL(evicted);
    TEST_ASSERT_EQUAL_PTR(&fake_bitmap[0], app_art_cache_get(&c, "/u-ok"));
}

int main(void) {
    UNITY_BEGIN();
    RUN_TEST(test_miss_on_empty_cache);
    RUN_TEST(test_put_then_get_hits);
    RUN_TEST(test_put_same_uri_again_overwrites_and_returns_old_bitmap);
    RUN_TEST(test_eviction_picks_least_recently_used);
    RUN_TEST(test_no_eviction_while_a_slot_is_still_free);
    RUN_TEST(test_cache_sized_to_full_musik_list_survives_scroll_out_and_back);
    RUN_TEST(test_failed_fetch_leaves_no_slot_behind);
    RUN_TEST(test_failed_refetch_does_not_wipe_existing_bitmap);
    return UNITY_END();
}
