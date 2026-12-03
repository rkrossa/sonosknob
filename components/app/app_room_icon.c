// app_room_icon.c — see components/app/include/app_room_icon.h. Pure: no ESP-IDF, no LVGL.
#include "app_room_icon.h"

bool app_room_icon_is_pair(const sonos_player_t *p) {
    return p->is_pair;
}

app_room_icon_t app_room_icon_for(const sonos_player_t *p) {
    return app_room_icon_is_pair(p) ? APP_ROOM_ICON_PAIR : APP_ROOM_ICON_SPEAKER;
}
