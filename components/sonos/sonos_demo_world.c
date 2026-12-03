// sonos_demo_world.c — see sonos_demo_world.h. Pure: no ESP-IDF, no LVGL.
#include "sonos_demo_world.h"
#include <string.h>

static void set_str(char *dst, size_t cap, const char *src) {
    strncpy(dst, src, cap - 1);
    dst[cap - 1] = '\0';
}

static void push_track(sonos_demo_room_t *r, const char *title, const char *artist,
                        uint32_t duration_sec) {
    sonos_demo_track_t *t = &r->queue[r->queue_len++];
    set_str(t->title, SONOS_TRACK_TITLE_LEN, title);
    set_str(t->artist, SONOS_TRACK_ARTIST_LEN, artist);
    t->duration_sec = duration_sec;
}

static void set_room(sonos_demo_world_t *w, size_t i, const char *uuid, const char *ip,
                      const char *name, uint8_t volume, bool playing, uint32_t elapsed_ms) {
    sonos_demo_room_t *r = &w->rooms[i];
    memset(r, 0, sizeof(*r));
    set_str(r->uuid, SONOS_UUID_LEN, uuid);
    set_str(r->ip, SONOS_IP_LEN, ip);
    set_str(r->name, SONOS_NAME_LEN, name);
    r->volume = volume;
    r->playing = playing;
    r->coordinator = i;  // standalone until joined
    r->elapsed_ms = elapsed_ms;
}

void sonos_demo_world_init(sonos_demo_world_t *w) {
    memset(w, 0, sizeof(*w));

    set_room(w, 0, "RINCON_DEMOKITCHEN01", "10.0.0.101", "Kitchen", 35, true, 45000);
    push_track(&w->rooms[0], "Sommerfugl", "TV-2", 210);
    push_track(&w->rooms[0], "\xc3\x98stergade", "Den Gyldne \xc3\x98rn", 245);
    // The one deliberately long, æøå-bearing title: marquee scroll proof, see CLAUDE.md's font
    // range 0x20-0x7E,0x00C0-0x00FF — every character below is inside it.
    push_track(&w->rooms[0],
               "S\xc3\xb8strene sejler mod nord\xc3\xb8st forbi b\xc3\xa6kken til den stille "
               "\xc3\xa5",
               "Den Gyldne \xc3\x98rn", 260);

    set_room(w, 1, "RINCON_DEMOLIVING01", "10.0.0.102", "Living Room", 45, true, 10000);
    push_track(&w->rooms[1], "Vild Dans", "Rasmus Seebach", 190);
    push_track(&w->rooms[1], "Nattevagt", "Tina Dickow", 205);

    set_room(w, 2, "RINCON_DEMOBEDROOM01", "10.0.0.103", "Bedroom", 20, false, 60000);
    push_track(&w->rooms[2], "Stille Nat", "Aura Dione", 220);
    push_track(&w->rooms[2], "Dr\xc3\xb8mmeland", "Aura Dione", 240);

    set_room(w, 3, "RINCON_DEMOOFFICE01", "10.0.0.104", "Office", 55, true, 5000);
    push_track(&w->rooms[3], "Fokus", "Lukas Graham", 200);
    push_track(&w->rooms[3], "Deadline", "Lukas Graham", 215);

    set_room(w, 4, "RINCON_DEMOUTILITY01", "10.0.0.105", "Utility Room", 30, true, 20000);
    push_track(&w->rooms[4], "Vasket\xc3\xb8j", "Medina", 180);
    push_track(&w->rooms[4], "Centrifuge", "Medina", 195);
}

static void advance_track(sonos_demo_room_t *r) {
    uint32_t duration_ms = r->queue[r->track_index].duration_sec * 1000u;
    while (duration_ms > 0 && r->elapsed_ms >= duration_ms) {
        r->elapsed_ms -= duration_ms;
        r->track_index = (r->track_index + 1) % r->queue_len;
        duration_ms = r->queue[r->track_index].duration_sec * 1000u;
    }
}

void sonos_demo_world_tick(sonos_demo_world_t *w, uint32_t elapsed_ms) {
    for (size_t i = 0; i < SONOS_DEMO_ROOM_COUNT; i++) {
        sonos_demo_room_t *r = &w->rooms[i];
        if (r->coordinator != i || !r->playing) continue;  // follower or paused: no own clock
        r->elapsed_ms += elapsed_ms;
        advance_track(r);
    }
}

int sonos_demo_world_find(const sonos_demo_world_t *w, const char *uuid) {
    for (size_t i = 0; i < SONOS_DEMO_ROOM_COUNT; i++) {
        if (0 == strcmp(w->rooms[i].uuid, uuid)) return (int)i;
    }
    return -1;
}

void sonos_demo_world_set_volume(sonos_demo_world_t *w, size_t room, uint8_t volume) {
    w->rooms[room].volume = volume;
}

void sonos_demo_world_pause(sonos_demo_world_t *w, size_t room) {
    w->rooms[w->rooms[room].coordinator].playing = false;
}

void sonos_demo_world_resume(sonos_demo_world_t *w, size_t room) {
    w->rooms[w->rooms[room].coordinator].playing = true;
}

void sonos_demo_world_play_item(sonos_demo_world_t *w, size_t room) {
    sonos_demo_world_resume(w, room);  // no modeled item content; same as a resume
}

void sonos_demo_world_next(sonos_demo_world_t *w, size_t room) {
    sonos_demo_room_t *c = &w->rooms[w->rooms[room].coordinator];
    c->track_index = (c->track_index + 1) % c->queue_len;
    c->elapsed_ms = 0;
}

void sonos_demo_world_prev(sonos_demo_world_t *w, size_t room) {
    sonos_demo_room_t *c = &w->rooms[w->rooms[room].coordinator];
    c->track_index = (c->track_index + c->queue_len - 1) % c->queue_len;
    c->elapsed_ms = 0;
}

void sonos_demo_world_join(sonos_demo_world_t *w, size_t room, size_t coordinator) {
    w->rooms[room].coordinator = coordinator;
}

void sonos_demo_world_leave(sonos_demo_world_t *w, size_t room) {
    w->rooms[room].coordinator = room;
}

void sonos_demo_world_player(const sonos_demo_world_t *w, size_t room, sonos_player_t *out) {
    const sonos_demo_room_t *r = &w->rooms[room];
    const sonos_demo_room_t *c = &w->rooms[r->coordinator];
    const sonos_demo_track_t *t = &c->queue[c->track_index];

    memset(out, 0, sizeof(*out));
    set_str(out->uuid, SONOS_UUID_LEN, r->uuid);
    set_str(out->ip, SONOS_IP_LEN, r->ip);
    set_str(out->name, SONOS_NAME_LEN, r->name);
    set_str(out->coordinator, SONOS_UUID_LEN, c->uuid);
    out->volume = r->volume;
    out->volume_known = true;
    out->muted = false;
    out->muted_known = true;
    out->playing = c->playing;
    out->transport_known = true;
    set_str(out->track_title, SONOS_TRACK_TITLE_LEN, t->title);
    set_str(out->track_artist, SONOS_TRACK_ARTIST_LEN, t->artist);
    out->elapsed_sec = c->elapsed_ms / 1000u;
    out->duration_sec = t->duration_sec;
    out->track_known = true;
}
