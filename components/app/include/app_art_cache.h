#pragma once
// app_art_cache — bounded uri -> decoded-thumbnail-handle cache, shared by every Musik row so
// the same album art fetched for one row is reused by any other row (or a later redraw of the
// same row) that names the same art uri. Pure: no ESP-IDF, no LVGL, no malloc of its own — the
// "bitmap" a slot holds is an opaque pointer the caller allocated and must free itself (on
// eviction, app_art_cache_put hands the evicted one back instead of silently dropping it).
//
// APP_ART_CACHE_CAP (48) slots, least-recently-used eviction: 2 * SONOS_MAX_ITEMS, the combined
// Musik list's own worst case (favorites + playlists, sonos_model.h), so a scroll all the way
// out and back is always a cache lookup and never a re-fetch — LRU eviction only ever trims rows
// that were never on screen this household, not the ones a scroll back returns to. Cost: 48 *
// (SONOS_ART_URI_LEN (320 B) key + a ~2.3 KB 34x34 RGB565 thumbnail) = 126,336 B (~123 KiB) of
// PSRAM, cheap next to sonos_model_t's own 26 KB.
#include <stdbool.h>
#include <stddef.h>
#include "sonos_types.h"

#define APP_ART_CACHE_CAP 48

typedef struct {
    char uri[SONOS_ART_URI_LEN];
    bool valid;
    uint32_t last_used;
    void *bitmap;
} app_art_cache_slot_t;

typedef struct {
    app_art_cache_slot_t slots[APP_ART_CACHE_CAP];
    uint32_t clock;  // bumped on every touch; the slot with the smallest last_used is the LRU
} app_art_cache_t;

void app_art_cache_init(app_art_cache_t *c);

// The cached bitmap for `uri`, or NULL on a miss. A hit counts as a use for LRU purposes.
void *app_art_cache_get(app_art_cache_t *c, const char *uri);

// True when some slot already holds `uri` (regardless of whether app_art_cache_get was ever
// called on it) — app_art_decide.h's "already cached, nothing to fetch" check, without the
// side effect of counting as a use.
bool app_art_cache_has(const app_art_cache_t *c, const char *uri);

// Inserts `bitmap` under `uri`, overwriting an existing slot for the same uri in place (no
// eviction, same bitmap ownership rule — the caller frees the OLD bitmap, found via the return
// value, if any). When `uri` is new and every slot is full, evicts the least-recently-used slot
// and returns its bitmap so the caller can free it; returns NULL when nothing was evicted
// (an empty slot was free, or this uri already had one).
//
// A NULL `bitmap` (a failed fetch) is a no-op: nothing is inserted and any existing slot for
// `uri` is left untouched, always returning NULL. Otherwise a failed fetch would leave a slot
// "valid" with nothing to show, making app_art_cache_has() answer yes and
// app_art_decide_next_fetch() skip that row's uri forever.
void *app_art_cache_put(app_art_cache_t *c, const char *uri, void *bitmap);
