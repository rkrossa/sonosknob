#pragma once
// app_screen_musik — Browse music (docs/design/figma/03-browse-music.png, spec.md's "Browse
// music" table): a vertically scrolled list of the household's real favorites/playlists, a
// knob cursor (app_nav.h moves it with a hard stop, not a wrap — app_list_scroll.h windows
// the rows exactly like app_screen_group_rooms.c), and a back arrow to Now Playing.
//
// A tap plays the cursor's row (app_nav_tap -> sonos_tap_commit) and returns to Now Playing.
// A favorite whose metadata could not be carried never reaches this screen at all —
// sonos_didl_drop_unplayable (sonos_didl.c) drops it in the browse path itself, on the owner's
// own rule that a favorite the knob cannot reach should not be shown rather than shown refusing.
// What app_nav_item_playable (see app_nav.h) still catches here is a playlist with no uri of its
// own: rendered dimmed, with its second line saying so, since a tap there is refused silently by
// app_nav and that refusal must still be visible. The design's
// "Spotify" heading and its per-row track counts are fiction a local browse cannot know; this
// screen's heading is the list's real kind (favorites/playlists) and the second line names only
// that same kind, which is the one thing the model actually holds per item.
//
// Album art (README item 9, app_musik_art.h): `art[i]` is whatever app_screen.c's render_musik()
// already resolved for row i via app_musik_art_lookup — this file only ever draws it or not; it
// never fetches, decides or caches anything itself, keeping it free of ESP-IDF/net includes.
// NULL (no uri, not fetched yet, or the fetch/decode failed) keeps the music-note glyph.
//
// Private to components/app. Every function assumes the LVGL lock is held.
#include <stddef.h>
#include <stdbool.h>
#include "lvgl.h"
#include "app_list_load_state.h"

#define APP_SCREEN_MUSIK_VISIBLE 2  // rows visible at once; see app_screen.c's render

// Build title/subtitle/rows/back arrow once on `parent` (a fresh lv_screen). `on_back` fires
// on the back arrow.
void app_screen_musik_build(lv_obj_t *parent, void (*on_back)(void));

// Redraw for `titles[0..count)`, the knob `cursor`, and the room this would play on.
// Favorites and playlists are one combined list the knob walks with a single boundary
// (app_nav.h): `is_favorite[i]` names each row's own kind (favorites first, then playlists),
// and the heading reads is_favorite[cursor] rather than deciding the kind separately — one
// definition of which kind is on screen. `playable[i]` is app_nav_item_playable(i): false
// dims that row and marks it unplayable instead of naming its kind, since a tap there is a
// no-op the person pressing it must be able to see, not just something logged. `state`
// (app_list_load_state.h): LOADING/EMPTY (`count` == 0 either way) hide every row and show one
// message naming which — a browse still in flight (LOADING) must never look the same as a
// household with no favorites or playlists (EMPTY).
void app_screen_musik_set(app_list_load_state_t state, const char *const *titles,
                           const bool *playable, const bool *is_favorite,
                           const lv_image_dsc_t *const *art, size_t count,
                           size_t cursor, const char *room_name);

// Pause/resume the row-title marquees (app_marquee_label.h) — active only while this surface
// is actually on glass, same rule as Now Playing's own title/artist marquee.
void app_screen_musik_set_marquee_active(bool active);

// A tap anywhere on this screen commits the cursor's own row (see the header above), so the
// 09-touch-feedback.png "Play music row" RING belongs to whichever row the cursor is on, not
// whatever the finger happens to be over. app_screen.c calls this on the screen-wide
// LV_EVENT_PRESSED/RELEASED/PRESS_LOST, mirroring app_room_overlay.c's own card, which is
// clickable itself and needs no such relay.
void app_screen_musik_set_pressed(bool pressed);
