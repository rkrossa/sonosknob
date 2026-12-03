// app_list_load_state.c — see app_list_load_state.h. Pure: no ESP-IDF, no LVGL.
#include "app_list_load_state.h"

app_list_load_state_t app_list_load_state(bool loaded, size_t count) {
    if (!loaded) { return APP_LIST_LOADING; }
    return count == 0 ? APP_LIST_EMPTY : APP_LIST_POPULATED;
}
