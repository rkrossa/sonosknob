#pragma once
// app_art_decide — which art uri (if any) the Musik rows should fetch next. Pure: no ESP-IDF,
// no LVGL. One fetch in flight at a time (components/app/app_musik_art.c's worker task mirrors
// sonos_ctl_task.c's single-worker pattern), so this never needs to name more than one uri.
//
// The stale-row guard (README item 9 piece 4) is NOT here: it falls out of how the caller uses
// app_art_cache.h instead. A fetch that lands always inserts into the cache keyed by uri, never
// attached to a row/slot index; each redraw looks up the cache by that row's OWN current uri.
// A row scrolled away before its fetch landed has simply stopped asking for that uri — there is
// no slot-keyed state to go stale. See test/host/test_app_art_decide.c's stale-row case.
#include <stdbool.h>
#include <stddef.h>
#include "app_art_cache.h"

// A uri whose fetch failed is remembered here, separately from app_art_cache.h: a failure is not
// a result, so it is never worth a cache slot (that would make app_art_cache_has() answer yes and
// blank the row forever — the exact defect this replaces). This is the other half of "may I fetch
// this uri now", alongside the cache; app_art_decide_next_fetch() is still the one place that
// combines both into an answer.
//
// How long a uri that just failed is left alone before being offered again. net_http_get() can
// block up to 8 s and there is exactly one fetch worker (app_musik_art.c: one fetch in flight,
// ever), so retrying a dead uri on every sweep — called on every redraw, several times a second
// while idle on Musik — reruns that same 8 s wait before anything else in the combined list (up
// to 2 * SONOS_MAX_ITEMS = 48 rows) gets a turn, which is the regression this fixes: a dead uri
// hammered forever instead of leaving room for the rest of the list. A minute-scale delay instead
// lets a sweep clear the backlog of every OTHER row between retries of the same dead one, while a
// uri that was only briefly unreachable (a player mid-reboot, a Wi-Fi hiccup) still recovers
// within the session rather than needing a power cycle.
#define APP_ART_RETRY_DELAY_MS (60u * 1000u)

// Bounded the same way as the cache (app_art_cache.h): a household's own worst case can never
// produce more distinct failing uris than rows in the combined list, so this is sized the same.
#define APP_ART_RETRY_CAP APP_ART_CACHE_CAP

typedef struct {
    char uri[SONOS_ART_URI_LEN];
    bool used;
    uint32_t failed_at;
} app_art_retry_slot_t;

typedef struct {
    app_art_retry_slot_t slots[APP_ART_RETRY_CAP];
} app_art_retry_t;

void app_art_retry_init(app_art_retry_t *r);

// Records that `uri`'s fetch failed at `now` (a caller-supplied clock, milliseconds, any epoch —
// app_musik_art.c passes esp_timer_get_time()/1000). Overwrites `uri`'s own existing record if
// there is one, otherwise the oldest record once the table is full: losing the oldest memory and
// retrying it a little early is the harmless failure mode, not losing the memory that the uri
// just handed to it is dead.
void app_art_retry_mark_failed(app_art_retry_t *r, const char *uri, uint32_t now);

// Clears the memory of `uri`'s failure — call when a fetch of it succeeds, so a uri that recovers
// does not have to wait out APP_ART_RETRY_DELAY_MS it no longer needs.
void app_art_retry_clear(app_art_retry_t *r, const char *uri);

// Scans `uris[0..count)` in order and returns (via `out_uri`, copied, cap-bounded) the first one
// that: is non-empty, is not already in `cache`, does not already equal `in_flight_uri` (empty
// in_flight_uri means nothing is currently being fetched), and either has no recent failure in
// `retry` or has outlived APP_ART_RETRY_DELAY_MS as measured against `now` (both evaluated at
// `now`; `retry` may be NULL, meaning no uri has ever failed). Returns false when every row is
// either empty, cached already, the one already in flight, or still waiting out a recent failure
// — nothing new to do yet.
bool app_art_decide_next_fetch(const char *const *uris, size_t count, const app_art_cache_t *cache,
                                const char *in_flight_uri, const app_art_retry_t *retry, uint32_t now,
                                char *out_uri, size_t cap);
