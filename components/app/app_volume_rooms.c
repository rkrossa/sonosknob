// app_volume_rooms.c — see app_volume_rooms.h. Pure: no ESP-IDF, no LVGL.
#include "app_volume_rooms.h"
#include <string.h>

static uint8_t clamp_volume(int volume) {
    if (volume < 0) { return 0; }
    if (volume > 100) { return 100; }
    return (uint8_t)volume;
}

size_t app_volume_rooms_list(const sonos_player_t *players, size_t player_count, size_t anchor,
                              size_t *out, size_t cap) {
    if (anchor >= player_count) { return 0; }
    size_t n = 0;
    for (size_t i = 0; i < player_count && n < cap; i++) {
        if (sonos_same_group(&players[i], &players[anchor])) { out[n++] = i; }
    }
    return n;
}

size_t app_volume_rooms_coordinator_slot(const sonos_player_t *players, const size_t *indices,
                                           size_t count) {
    for (size_t slot = 0; slot < count; slot++) {
        size_t i = indices[slot];
        if (0 == strcmp(players[i].uuid, sonos_group_uuid(&players[i]))) { return slot; }
    }
    return (size_t)-1;
}

void app_volume_rooms_turn(const uint8_t *current, uint8_t *out, size_t room_count, bool is_group,
                            size_t target, int delta) {
    for (size_t i = 0; i < room_count; i++) {
        bool moves = is_group || i == target;
        out[i] = moves ? clamp_volume((int)current[i] + delta) : current[i];
    }
}

bool app_volume_rooms_group_row_visible(size_t room_count) {
    return room_count > 1;
}
