#pragma once
// app_musik_art — Musik rows' album art (README item 9, pieces 2-4): a fetch+decode worker off
// the LVGL thread, a bounded PSRAM cache (app_art_cache.h), and a pull-based lookup that can
// never draw stale art into a row that has scrolled on to something else (app_art_decide.h).
// net_http_get() blocks for up to 8 s and TJpgDec's own decode work has no place inside an LVGL
// callback or under the lock (CLAUDE.md), so both live on their own task; what crosses back to
// the UI is an already-decoded lv_image_dsc_t in PSRAM, never raw JPEG bytes.
#include <stdbool.h>
#include <stddef.h>
#include "lvgl.h"

// Matches app_screen_musik.c's ART_D — one bitmap pixel per screen pixel, no LVGL-side scaling.
#define APP_MUSIK_ART_DIM 34

// Starts the fetch worker task. Call once from app_init(), before any Musik row asks for art.
void app_musik_art_init(void);

// The cached thumbnail for `art_uri`, or NULL when there is nothing to draw yet (empty uri, not
// fetched yet, or the fetch/decode failed) — the caller's row draws its music-note fallback
// glyph in that case. A pure cache read: triggers no fetch itself (see app_musik_art_sweep
// below). Call with the LVGL lock held, same rule as every other app_screen_* entry point.
const lv_image_dsc_t *app_musik_art_lookup(const char *art_uri);

// Decides the next art to fetch from `uris[0..count)`, given in fetch-priority order (visible
// rows first, then backlog — app_list_scroll_fetch_order), and queues it if anything is owed:
// the first uri that is neither cached, already in flight, nor recently failed
// (app_art_decide_next_fetch, app_art_decide.h's retry table). A no-op when nothing is owed, a
// fetch is already outstanding, every owed uri is still waiting out a recent failure, or `count`
// is 0 (the list isn't loaded yet — this never forces that browse early).
//
// One rule, two callers (app_screen.c): Musik's own render, whenever it is the current surface
// (entering it, and every redraw after — a landed fetch sets the dirty flag below, which
// re-renders Musik and so calls this again, walking the list on its own); and every poll-players
// landing, regardless of which surface is current, so a sweep started by discovery completing
// or a wake finding the household again continues even while the owner is looking at another
// screen. Both callers build the SAME ordered list the SAME way (visible-first only when Musik
// is current, otherwise plain order), so whichever trigger fires, a row on screen is always
// fetched before backlog. Call with the LVGL lock held.
void app_musik_art_sweep(const char *const *uris, size_t count, const char *player_ip);

// True once since the last call: a fetch landed (or failed) and the cache changed, so whatever
// is on screen should be redrawn even though nothing else changed this tick. Clears on read.
bool app_musik_art_take_dirty(void);
