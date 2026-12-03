#pragma once
// app_screen_queue — the selected room's own play queue (Q:0), reached by a swipe left on Now
// Playing (app_nav.h's APP_SURFACE_QUEUE), the mirror image of Group rooms' swipe right. Its
// own screen, its own icon: the owner was explicit that this does not share a list with
// favorites/playlists ("the music has its own icon - please don't mix it, it will make the
// list too long"). Row geometry mirrors app_screen_musik.c (same card/art/title layout) but
// without its play glyph or dim/"Can't play" state — a tap here is a deliberate no-op this
// round (app_nav_tap), not a refusal to render differently; tap/hold-to-reorder land in later
// rounds. Second line is each track's own artist (sonos_item_t.artist, sonos_didl.c's
// dc:creator) when the backend sent one, else nothing (app_queue_text.h) — the NAS files this
// screen was built against carry no dc:creator at all, and the owner's call was silence over
// repeating the list's own kind ("Queue") down every row.
// Private to components/app. Every function assumes the LVGL lock is held.
#include <stddef.h>
#include <stdbool.h>
#include "lvgl.h"
#include "app_list_load_state.h"

#define APP_SCREEN_QUEUE_VISIBLE 3  // rows visible at once; see app_screen.c's render

// Build title/subtitle/rows/back chevron once on `parent` (a fresh lv_screen). `on_back` fires
// on the chevron.
void app_screen_queue_build(lv_obj_t *parent, void (*on_back)(void));

// Redraw for `titles[0..count)`/`second_lines[0..count)`, the knob `cursor`, and the room this
// queue belongs to. `state` (app_list_load_state.h) says what the subtitle names: LOADING says
// the queue is on its way (the browse that loads it is still in flight), EMPTY says the room's
// queue is genuinely empty, POPULATED says what is playing — `playing` is that room's own
// transport state, so a paused room says so instead of claiming it is still playing just
// because its queue loaded (app_queue_text.h). `count` == 0 under LOADING or EMPTY is a normal,
// not an error, state: the rows hide either way. `held`: the cursor row is currently grabbed
// (app_nav_queue_hold) and travelling with the dial — rendered with the room overlay's own
// amber-dimmed fill (KNOB_GLOD) instead of the ordinary focus border alone, so a row that is
// about to move never looks identical to one that is not.
// `art[i]` is whatever app_screen.c's render_queue() already resolved for row i via
// app_musik_art_lookup — same cache, same fetch worker as Musik's own rows (app_musik_art.h);
// this file only ever draws it or not. NULL keeps the music-note fallback glyph.
void app_screen_queue_set(app_list_load_state_t state, const char *const *titles,
                           const char *const *second_lines,
                           const lv_image_dsc_t *const *art, size_t count, size_t cursor,
                           const char *room_name, bool playing, bool held);

// Pause/resume the row-title marquees (app_marquee_label.h) — active only while this surface
// is actually on glass, same rule as Now Playing's/Musik's own marquees.
void app_screen_queue_set_marquee_active(bool active);
