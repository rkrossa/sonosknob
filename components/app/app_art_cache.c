// app_art_cache.c — see app_art_cache.h. Pure: no ESP-IDF, no LVGL.
#include <string.h>
#include "app_art_cache.h"

void app_art_cache_init(app_art_cache_t *c) {
    memset(c, 0, sizeof(*c));
}

static int find(const app_art_cache_t *c, const char *uri) {
    for (int i = 0; i < APP_ART_CACHE_CAP; i++) {
        if (c->slots[i].valid && strcmp(c->slots[i].uri, uri) == 0) { return i; }
    }
    return -1;
}

void *app_art_cache_get(app_art_cache_t *c, const char *uri) {
    int i = find(c, uri);
    if (i < 0) { return NULL; }
    c->slots[i].last_used = ++c->clock;
    return c->slots[i].bitmap;
}

bool app_art_cache_has(const app_art_cache_t *c, const char *uri) {
    return find(c, uri) >= 0;
}

void *app_art_cache_put(app_art_cache_t *c, const char *uri, void *bitmap) {
    if (!bitmap) { return NULL; }  // a failed fetch leaves no slot behind — see app_art_cache.h

    int i = find(c, uri);
    if (i >= 0) {
        void *old = c->slots[i].bitmap;
        c->slots[i].bitmap = bitmap;
        c->slots[i].last_used = ++c->clock;
        return old;
    }

    for (int j = 0; j < APP_ART_CACHE_CAP; j++) {
        if (!c->slots[j].valid) { i = j; break; }
    }

    void *evicted = NULL;
    if (i < 0) {
        int lru = 0;
        for (int j = 1; j < APP_ART_CACHE_CAP; j++) {
            if (c->slots[j].last_used < c->slots[lru].last_used) { lru = j; }
        }
        i = lru;
        evicted = c->slots[i].bitmap;
    }

    strncpy(c->slots[i].uri, uri, sizeof(c->slots[i].uri) - 1);
    c->slots[i].uri[sizeof(c->slots[i].uri) - 1] = '\0';
    c->slots[i].valid = true;
    c->slots[i].bitmap = bitmap;
    c->slots[i].last_used = ++c->clock;
    return evicted;
}
