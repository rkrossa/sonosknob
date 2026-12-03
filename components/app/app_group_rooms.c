// app_group_rooms.c — see app_group_rooms.h. Pure: no ESP-IDF, no LVGL.
#include "app_group_rooms.h"

app_group_action_t app_group_room_action(bool was_joined, bool ticked) {
    if (was_joined == ticked) return APP_GROUP_ACTION_NONE;
    return ticked ? APP_GROUP_ACTION_JOIN : APP_GROUP_ACTION_LEAVE;
}

size_t app_group_rooms_count(const bool *ticked, size_t count, size_t anchor) {
    size_t n = 1;  // the anchor: always playing, never a bit in `ticked`
    for (size_t i = 0; i < count; i++) {
        if (i != anchor && ticked[i]) n++;
    }
    return n;
}
