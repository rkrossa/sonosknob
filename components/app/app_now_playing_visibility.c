// app_now_playing_visibility.c — see app_now_playing_visibility.h. Pure: no ESP-IDF, no LVGL.
#include "app_now_playing_visibility.h"

bool app_now_playing_controls_visible(size_t player_count) {
    return player_count > 0;
}

const char *app_now_playing_empty_title(app_list_load_state_t state, bool waking) {
    if (state != APP_LIST_LOADING) { return "No speakers"; }
    return waking ? "Waking up…" : "Looking for speakers";
}
