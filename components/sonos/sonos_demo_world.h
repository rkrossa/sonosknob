#pragma once
// sonos_demo_world — the fake household behind the demo backend (sonos_ctl_demo.c). Pure: no
// ESP-IDF, no malloc, host-tested in test/host/test_sonos_demo_world.c. Five rooms, each with
// its own short queue; sonos_demo_world_tick() is the single clock that advances whichever
// room is playing, rolls a finished track into the next queue entry (wrapping at both ends),
// and otherwise just sits there. Transport commands (pause/resume/play_item/next/prev) act on
// a room's *coordinator* room, exactly like the real backend's ctl_action_* — a joined
// follower has no queue of its own to move.
//
// sonos_demo_world_player() renders one room as a sonos_player_t the same way a real refresh
// would: its own name/ip/volume/coordinator uuid, but track/transport mirrored from whichever
// room is its coordinator (itself, when standalone or leading).

#include "sonos_types.h"

#define SONOS_DEMO_ROOM_COUNT 5
#define SONOS_DEMO_QUEUE_LEN 3

typedef struct {
    char title[SONOS_TRACK_TITLE_LEN];
    char artist[SONOS_TRACK_ARTIST_LEN];
    uint32_t duration_sec;
} sonos_demo_track_t;

typedef struct {
    char uuid[SONOS_UUID_LEN];
    char ip[SONOS_IP_LEN];
    char name[SONOS_NAME_LEN];
    uint8_t volume;
    bool playing;
    size_t coordinator;  // index into sonos_demo_world_t.rooms; == own index when not joined
    sonos_demo_track_t queue[SONOS_DEMO_QUEUE_LEN];
    size_t queue_len;
    size_t track_index;
    uint32_t elapsed_ms;  // meaningful only while coordinator == own index; see _player()
} sonos_demo_room_t;

typedef struct {
    sonos_demo_room_t rooms[SONOS_DEMO_ROOM_COUNT];
} sonos_demo_world_t;

// Five furnished rooms, each playing (or, for variety, paused) partway into its queue.
void sonos_demo_world_init(sonos_demo_world_t *w);

// Advances real time by elapsed_ms: every room that is its own coordinator and playing moves
// its elapsed_ms forward, rolling into the next queue entry (wrapping) each time it crosses
// the current track's duration. A follower room is untouched here — its position is read from
// its coordinator in sonos_demo_world_player(), not ticked twice.
void sonos_demo_world_tick(sonos_demo_world_t *w, uint32_t elapsed_ms);

// Index of the room with this uuid, or -1.
int sonos_demo_world_find(const sonos_demo_world_t *w, const char *uuid);

// Volume and mute are per-room (never routed through a coordinator).
void sonos_demo_world_set_volume(sonos_demo_world_t *w, size_t room, uint8_t volume);

// Transport: each resolves `room`'s coordinator and acts on it.
void sonos_demo_world_pause(sonos_demo_world_t *w, size_t room);
void sonos_demo_world_resume(sonos_demo_world_t *w, size_t room);
void sonos_demo_world_play_item(sonos_demo_world_t *w, size_t room);
void sonos_demo_world_next(sonos_demo_world_t *w, size_t room);
void sonos_demo_world_prev(sonos_demo_world_t *w, size_t room);

// Grouping: `room` follows `coordinator`'s queue/transport from now on, until leave() restores
// it to standing alone (coordinator == room itself again).
void sonos_demo_world_join(sonos_demo_world_t *w, size_t room, size_t coordinator);
void sonos_demo_world_leave(sonos_demo_world_t *w, size_t room);

// Render `room` as a sonos_player_t: its own identity/volume, transport/track mirrored from
// whichever room is its coordinator.
void sonos_demo_world_player(const sonos_demo_world_t *w, size_t room, sonos_player_t *out);
