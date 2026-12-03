#pragma once
// app_queue_text — the Queue screen's own text decisions (app_screen_queue.h), pulled out so
// they are host-testable: no ESP-IDF, no LVGL, no malloc.
#include <stddef.h>
#include <stdbool.h>
#include "app_list_load_state.h"

// The heading: LOADING/EMPTY name the room the same way app_screen_queue.c always did;
// POPULATED now also says whether the room is actually playing, instead of assuming it always
// is the moment its queue has loaded.
void app_queue_subtitle(app_list_load_state_t state, bool playing, const char *room_name,
                         char *out, size_t cap);

// A row's second line: the track's own artist (sonos_item_t.artist, sonos_didl.c's dc:creator)
// when the backend sent one, else nothing at all — the owner's call, rather than repeating the
// list's own kind ("Queue") down every row that has none.
const char *app_queue_row_subtitle(const char *artist);
