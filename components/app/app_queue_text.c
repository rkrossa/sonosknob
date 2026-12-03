// app_queue_text.c — see app_queue_text.h.
#include "app_queue_text.h"
#include <stdio.h>

void app_queue_subtitle(app_list_load_state_t state, bool playing, const char *room_name,
                         char *out, size_t cap) {
    const char *name = room_name ? room_name : "this room";
    switch (state) {
    case APP_LIST_LOADING:
        snprintf(out, cap, "Loading %s's queue\xE2\x80\xA6", name);
        return;
    case APP_LIST_EMPTY:
        snprintf(out, cap, "%s's queue is empty",
                 room_name ? room_name : "This room");
        return;
    default:
        snprintf(out, cap, "%s on %s", playing ? "Playing" : "Paused",
                 room_name ? room_name : "-");
        return;
    }
}

const char *app_queue_row_subtitle(const char *artist) {
    return artist && artist[0] ? artist : "";
}
