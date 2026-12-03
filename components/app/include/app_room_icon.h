#pragma once
// app_room_icon — the one place that decides which HOME ring icon a room draws, from the
// bonding bit sonos_topology_parse() stamped onto sonos_player_t.is_pair. Nowhere else reads
// that field for this decision.
#include <stdbool.h>
#include "sonos_model.h"

typedef enum {
    APP_ROOM_ICON_SPEAKER,  // U+E32D, one player
    APP_ROOM_ICON_PAIR,     // U+E32E, a bonded stereo pair — one zone, one icon
} app_room_icon_t;

// True if `p` is a bonded stereo pair (sonos_player_t.is_pair).
bool app_room_icon_is_pair(const sonos_player_t *p);

// The icon to draw for `p`'s ring slot.
app_room_icon_t app_room_icon_for(const sonos_player_t *p);
