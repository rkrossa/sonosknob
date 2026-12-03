// app_art_decide.c — see app_art_decide.h. Pure: no ESP-IDF, no LVGL.
#include <string.h>
#include "app_art_decide.h"

void app_art_retry_init(app_art_retry_t *r) {
    memset(r, 0, sizeof(*r));
}

static int retry_find(const app_art_retry_t *r, const char *uri) {
    for (int i = 0; i < APP_ART_RETRY_CAP; i++) {
        if (r->slots[i].used && strcmp(r->slots[i].uri, uri) == 0) { return i; }
    }
    return -1;
}

void app_art_retry_mark_failed(app_art_retry_t *r, const char *uri, uint32_t now) {
    int i = retry_find(r, uri);
    if (i < 0) {
        for (int j = 0; j < APP_ART_RETRY_CAP; j++) {
            if (!r->slots[j].used) { i = j; break; }
        }
    }
    if (i < 0) {
        int oldest = 0;
        for (int j = 1; j < APP_ART_RETRY_CAP; j++) {
            if (r->slots[j].failed_at < r->slots[oldest].failed_at) { oldest = j; }
        }
        i = oldest;
    }
    strncpy(r->slots[i].uri, uri, sizeof(r->slots[i].uri) - 1);
    r->slots[i].uri[sizeof(r->slots[i].uri) - 1] = '\0';
    r->slots[i].used = true;
    r->slots[i].failed_at = now;
}

void app_art_retry_clear(app_art_retry_t *r, const char *uri) {
    int i = retry_find(r, uri);
    if (i >= 0) { r->slots[i].used = false; }
}

// True when `retry` holds a still-live failure record for `uri` as of `now` — the uri must wait.
static bool retry_blocks(const app_art_retry_t *retry, const char *uri, uint32_t now) {
    if (!retry) { return false; }
    int i = retry_find(retry, uri);
    if (i < 0) { return false; }
    return now - retry->slots[i].failed_at < APP_ART_RETRY_DELAY_MS;
}

bool app_art_decide_next_fetch(const char *const *uris, size_t count, const app_art_cache_t *cache,
                                const char *in_flight_uri, const app_art_retry_t *retry, uint32_t now,
                                char *out_uri, size_t cap) {
    for (size_t i = 0; i < count; i++) {
        const char *uri = uris[i];
        if (!uri || uri[0] == '\0') { continue; }
        if (app_art_cache_has(cache, uri)) { continue; }
        if (in_flight_uri && in_flight_uri[0] != '\0' && strcmp(uri, in_flight_uri) == 0) { continue; }
        if (retry_blocks(retry, uri, now)) { continue; }
        strncpy(out_uri, uri, cap - 1);
        out_uri[cap - 1] = '\0';
        return true;
    }
    return false;
}
