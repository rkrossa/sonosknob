// app_nav.c — see components/app/include/app_nav.h for the contract. Pure: no ESP-IDF, no LVGL.
#include "app_nav.h"
#include "app_list_scroll.h"
#include "app_group_rooms.h"
#include "app_volume_rooms.h"
#include <string.h>

static sonos_intent_batch_t batch_none(void) {
    sonos_intent_batch_t b = { .count = 0 };
    return b;
}

static sonos_intent_batch_t batch_one(sonos_intent_t in) {
    sonos_intent_batch_t b = { .count = 1 };
    b.intents[0] = in;
    return b;
}

static void touch(app_nav_state_t *s) { s->idle_ms = 0; }

void app_nav_init(app_nav_state_t *s) {
    sonos_model_init(&s->model);
    s->surface = APP_SURFACE_HOME;
    s->room_open = false;
    s->room_cursor = 0;
    s->room_turned = false;
    s->room_ms = 0;
    s->idle_ms = 0;
    s->light_refresh_ms = 0;
    s->full_refresh_ms = 0;
    s->queue_held = false;
    s->queue_hold_origin = 0;
    s->musik_choice_open = false;
    s->musik_choice_cursor = APP_MUSIK_CHOICE_PLAY_NOW;
    s->vol_room_count = 0;
    s->vol_is_group = false;
    s->vol_target = 0;
}

app_nav_gesture_t app_nav_gesture_action(app_surface_t surface, app_nav_swipe_dir_t dir) {
    if (surface == APP_SURFACE_HOME && dir == APP_NAV_SWIPE_RIGHT) {
        return APP_NAV_GESTURE_DOOR_GROUP_ROOMS;
    }
    if (surface == APP_SURFACE_HOME && dir == APP_NAV_SWIPE_LEFT) {
        return APP_NAV_GESTURE_DOOR_QUEUE;
    }
    if (surface == APP_SURFACE_GROUP && dir == APP_NAV_SWIPE_LEFT) {
        return APP_NAV_GESTURE_BACK;
    }
    if (surface == APP_SURFACE_QUEUE && dir == APP_NAV_SWIPE_RIGHT) {
        return APP_NAV_GESTURE_BACK;
    }
    return APP_NAV_GESTURE_NONE;
}

static sonos_intent_batch_t knob_volume(app_nav_state_t *s, int dir) {
    sonos_intent_t in = sonos_knob_volume(&s->model, dir);
    return in.kind == SONOS_INTENT_NONE ? batch_none() : batch_one(in);
}

sonos_intent_batch_t app_nav_knob(app_nav_state_t *s, int dir) {
    touch(s);
    if (s->room_open) {  // modal: the knob drives the overlay, never whatever is behind it
        s->room_cursor = app_list_scroll_cursor(s->room_cursor, dir, s->model.player_count);
        s->room_turned = true;  // from here, app_nav_tick() commits instead of dismissing
        s->room_ms = 0;
        return batch_none();
    }
    if (s->musik_choice_open) {  // modal like the room overlay: the dial drives the sheet alone
        size_t count = app_nav_item_queueable(s, s->model.cursor) ? APP_MUSIK_CHOICE_COUNT : 1;
        s->musik_choice_cursor =
            (app_musik_choice_t)app_list_scroll_cursor((size_t)s->musik_choice_cursor, dir, count);
        return batch_none();
    }
    switch (s->surface) {
    case APP_SURFACE_HOME:
        return knob_volume(s, dir);
    case APP_SURFACE_MUSIK:
        // A browse list is not a ring (app_list_scroll.h): the cursor hard-stops at both ends
        // instead of sonos_knob_list()'s own wrap. The combined favorites+playlists list
        // (sonos_model_item_count) is what it hard-stops against, so turning past the last
        // favorite continues into the first playlist instead of stopping there.
        s->model.cursor =
            app_list_scroll_cursor(s->model.cursor, dir, sonos_model_item_count(&s->model));
        return batch_none();
    case APP_SURFACE_GROUP:
        s->rooms_cursor = app_list_scroll_cursor(s->rooms_cursor, dir, s->model.player_count);
        return batch_none();
    case APP_SURFACE_QUEUE:
        if (s->queue_held) {
            // The grab, not the cursor, is what the dial drives now: the row travels and the
            // list reorders under it (sonos_queue_move_row); a no-op at the loaded window's
            // edge rather than a hard stop that silently swaps the row's identity.
            sonos_queue_move_row(&s->model, dir);
            return batch_none();
        }
        // Same hard-stop-not-wrap rule as MUSIK's cursor above; the queue's own count, not
        // the favorites/playlists combined one (sonos_model_set_queue, untouched by either).
        s->model.queue_cursor =
            app_list_scroll_cursor(s->model.queue_cursor, dir, s->model.queue_count);
        return batch_none();
    case APP_SURFACE_VOLUME:
        // A volume is a value, not a choice: the dial always adjusts here, never steps a
        // cursor, so this generic knob entry point has nothing to do — the caller reaches
        // the Volume screen's own turn handler instead (app_nav_volume_knob), which needs a
        // bigger batch than this function returns (a group turn can touch every room at once).
        return batch_none();
    default:
        return batch_none();
    }
}

static sonos_intent_batch_t toggle_play_pause(app_nav_state_t *s) {
    const sonos_player_t *p = sonos_model_selected_player(&s->model);
    if (!p) return batch_none();
    sonos_intent_t in = { .kind = p->playing ? SONOS_INTENT_PAUSE : SONOS_INTENT_RESUME };
    __builtin_memcpy(in.uuid, p->uuid, SONOS_UUID_LEN);
    return batch_one(in);
}

bool app_nav_item_playable(const app_nav_state_t *s, size_t index) {
    // sonos_item_is_playable is the one definition of this (sonos_model.h): the browse
    // ingestion path (sonos_ctl_browse.c) already drops a favorite that fails it before it ever
    // reaches the model, so this gate now mostly catches a playlist with no uri of its own — but
    // it reads the same rule either way, never a second copy of it.
    return sonos_item_is_playable(sonos_model_item_at(&s->model, index));
}

bool app_nav_item_queueable(const app_nav_state_t *s, size_t index) {
    if (!app_nav_item_playable(s, index)) return false;
    const sonos_item_t *it = sonos_model_item_at(&s->model, index);
    return it && !sonos_item_is_stream(it);
}

// Commits whichever option the sheet's cursor highlights, then closes it. Falls back to
// PLAY_NOW's own commit (sonos_tap_commit) for ADD_TO_QUEUE too if the row somehow is not
// queueable (app_nav_knob never lets the cursor reach ADD_TO_QUEUE for one, but a stale cursor
// left over from a different row is not trusted silently) — sonos_add_to_queue_commit itself
// also refuses a stream, so this is never actually a play when ADD_TO_QUEUE was truly intended.
static sonos_intent_batch_t commit_musik_choice(app_nav_state_t *s) {
    s->musik_choice_open = false;
    if (s->musik_choice_cursor == APP_MUSIK_CHOICE_ADD_TO_QUEUE &&
        app_nav_item_queueable(s, s->model.cursor)) {
        sonos_intent_t in = sonos_add_to_queue_commit(&s->model);
        return in.kind == SONOS_INTENT_NONE ? batch_none() : batch_one(in);
    }
    sonos_intent_t in = sonos_tap_commit(&s->model);
    if (in.kind == SONOS_INTENT_NONE) return batch_none();
    s->surface = APP_SURFACE_HOME;
    return batch_one(in);
}

static sonos_intent_batch_t tap_musik(app_nav_state_t *s) {
    if (s->musik_choice_open) return commit_musik_choice(s);
    if (!app_nav_item_playable(s, s->model.cursor)) return batch_none();
    s->musik_choice_open = true;
    s->musik_choice_cursor = APP_MUSIK_CHOICE_PLAY_NOW;
    return batch_none();
}

static sonos_intent_batch_t tap_queue(app_nav_state_t *s) {
    if (s->queue_held) {
        // Drop: the grab always releases here, committed or not (dropped back where it
        // started is a real outcome — "nothing to send" — not a reason to stay held).
        sonos_intent_t in = sonos_queue_hold_commit(&s->model, s->queue_hold_origin);
        s->queue_held = false;
        return in.kind == SONOS_INTENT_NONE ? batch_none() : batch_one(in);
    }
    sonos_intent_t in = sonos_queue_tap_commit(&s->model);
    if (in.kind == SONOS_INTENT_NONE) return batch_none();
    s->surface = APP_SURFACE_HOME;
    return batch_one(in);
}

sonos_intent_batch_t app_nav_tap(app_nav_state_t *s) {
    touch(s);
    switch (s->surface) {
    case APP_SURFACE_HOME:
        return batch_none();  // Now Playing's controls are dedicated touch targets, not this
    case APP_SURFACE_MUSIK:
        return tap_musik(s);
    case APP_SURFACE_GROUP:
        app_nav_group_rooms_toggle_cursor(s);
        return batch_none();
    case APP_SURFACE_QUEUE:
        return tap_queue(s);
    default:
        return batch_none();
    }
}

sonos_intent_batch_t app_nav_play_pause(app_nav_state_t *s) {
    touch(s);
    return toggle_play_pause(s);
}

sonos_intent_batch_t app_nav_track(app_nav_state_t *s, int dir) {
    touch(s);
    const sonos_player_t *p = sonos_model_selected_player(&s->model);
    if (!p) { return batch_none(); }
    sonos_intent_t in = { .kind = dir > 0 ? SONOS_INTENT_NEXT : SONOS_INTENT_PREV };
    __builtin_memcpy(in.uuid, p->uuid, SONOS_UUID_LEN);
    return batch_one(in);
}

void app_nav_stub(app_nav_state_t *s) {
    touch(s);
}

void app_nav_door_musik(app_nav_state_t *s) {
    touch(s);
    if (s->surface == APP_SURFACE_HOME) s->surface = APP_SURFACE_MUSIK;
}

void app_nav_back(app_nav_state_t *s) {
    touch(s);
    if (s->musik_choice_open) { s->musik_choice_open = false; return; }  // leaves, commits nothing
    switch (s->surface) {
    // MUSIK is only ever reached from HOME, so its back arrow returns there directly.
    case APP_SURFACE_MUSIK: s->surface = APP_SURFACE_HOME; break;
    case APP_SURFACE_GROUP: s->surface = APP_SURFACE_HOME; break;  // came straight from HOME
    case APP_SURFACE_VOLUME: s->surface = APP_SURFACE_HOME; break;  // came straight from HOME
    case APP_SURFACE_QUEUE:
        if (s->queue_held) {
            // Leaving mid-drag would strand the window reordered with nothing committed and
            // no way back to it; cancel in place instead (same walk-back as a second hold) and
            // stay on QUEUE rather than silently losing the grab.
            app_nav_queue_hold(s);
            break;
        }
        s->surface = APP_SURFACE_HOME;  // came straight from HOME
        break;
    default: break;  // HOME has no back arrow; the room overlay has its own dismiss
    }
}

void app_nav_room_toggle(app_nav_state_t *s) {
    touch(s);
    if (s->room_open) { s->room_open = false; return; }
    if (s->surface == APP_SURFACE_HOME) {
        s->room_cursor = s->model.selected;
        s->room_open = true;
        s->room_turned = false;
        s->room_ms = 0;
    }
}

void app_nav_room_dismiss(app_nav_state_t *s) {
    touch(s);
    s->room_open = false;
}

sonos_intent_batch_t app_nav_room_select(app_nav_state_t *s, size_t player_index) {
    touch(s);
    if (player_index < s->model.player_count) {
        s->model.selected = player_index;
        s->room_open = false;
    }
    return batch_none();
}

app_nav_refresh_t app_nav_tick(app_nav_state_t *s, uint32_t elapsed_ms) {
    // The room overlay owns its own timeout outright: while it is open, APP_NAV_IDLE_MS below
    // never sees it (the `if` there no longer ORs in room_open), so a choice already in
    // progress can never be silently discarded by the generic idle-dismiss.
    if (s->room_open) {
        s->room_ms += elapsed_ms;
        uint32_t threshold = s->room_turned ? APP_NAV_ROOM_COMMIT_MS : APP_NAV_ROOM_DISMISS_MS;
        if (s->room_ms >= threshold) {
            if (s->room_turned) app_nav_room_select(s, s->room_cursor);
            else app_nav_room_dismiss(s);
        }
    }

    // PROVISION owns no clock of its own (unlike the room overlay above): it simply never
    // participates in this generic idle-dismiss, since app_nav_provision_sync() is the only
    // thing that ever moves it, driven by provision_is_active() rather than the owner's input.
    if (s->surface != APP_SURFACE_HOME && s->surface != APP_SURFACE_PROVISION) {
        s->idle_ms += elapsed_ms;
        if (s->idle_ms >= APP_NAV_IDLE_MS) {
            s->surface = APP_SURFACE_HOME;
            s->room_open = false;
            s->musik_choice_open = false;
            s->idle_ms = 0;
        }
    }

    app_nav_refresh_t r = { .light = false, .full = false };
    s->light_refresh_ms += elapsed_ms;
    if (s->light_refresh_ms >= APP_NAV_LIGHT_REFRESH_MS) {
        s->light_refresh_ms = 0;
        r.light = true;
    }
    s->full_refresh_ms += elapsed_ms;
    if (s->full_refresh_ms >= APP_NAV_FULL_REFRESH_MS) {
        s->full_refresh_ms = 0;
        r.full = true;
    }
    return r;
}

// ---- Group rooms (app_screen_group_rooms.h) ----

void app_nav_door_group_rooms(app_nav_state_t *s) {
    touch(s);
    if (s->surface != APP_SURFACE_HOME) return;
    s->rooms_anchor = s->model.selected;
    const sonos_player_t *anchor = sonos_model_selected_player(&s->model);
    for (size_t i = 0; i < s->model.player_count; i++) {
        bool joined = (i == s->rooms_anchor) ||
            (anchor && sonos_same_group(&s->model.players[i], anchor));
        s->rooms_initial[i] = joined;
        s->rooms_ticked[i] = joined;
    }
    s->rooms_cursor = s->rooms_anchor;
    s->surface = APP_SURFACE_GROUP;
}

// ---- The queue (app_screen_queue.h), reached by a swipe left on Now Playing ----

void app_nav_door_queue(app_nav_state_t *s) {
    touch(s);
    if (s->surface != APP_SURFACE_HOME) return;
    // Same pattern as app_nav_door_musik: just change surface. The caller (app_screen.c)
    // browses the selected room's Q:0 the moment it becomes current; sonos_model_set_queue's
    // own cursor-preservation rule decides where queue_cursor lands once that data arrives —
    // no second "start at the top" decision here.
    s->surface = APP_SURFACE_QUEUE;
}

void app_nav_queue_hold(app_nav_state_t *s) {
    touch(s);
    if (s->surface != APP_SURFACE_QUEUE) return;
    if (s->queue_held) {
        // Second hold: cancel. Each knob step was its own inverse (an adjacent swap), so
        // walking the same steps back in the opposite direction restores the original order
        // exactly, without keeping a second copy of the window around to restore from.
        while (s->model.queue_cursor != s->queue_hold_origin) {
            int dir = s->model.queue_cursor > s->queue_hold_origin ? -1 : 1;
            if (!sonos_queue_move_row(&s->model, dir)) break;  // paranoia: never spins forever
        }
        s->queue_held = false;
        return;
    }
    if (s->model.queue_count == 0) return;
    s->queue_held = true;
    s->queue_hold_origin = s->model.queue_cursor;
}

void app_nav_group_rooms_toggle_row(app_nav_state_t *s, size_t player_index) {
    touch(s);
    if (s->surface != APP_SURFACE_GROUP) return;
    if (player_index >= s->model.player_count) return;
    s->rooms_cursor = player_index;
    if (player_index == s->rooms_anchor) return;  // your own room: always in, not a toggle
    s->rooms_ticked[player_index] = !s->rooms_ticked[player_index];
}

void app_nav_group_rooms_toggle_cursor(app_nav_state_t *s) {
    touch(s);
    if (s->surface != APP_SURFACE_GROUP) return;
    app_nav_group_rooms_toggle_row(s, s->rooms_cursor);
}

size_t app_nav_group_rooms_count(const app_nav_state_t *s) {
    return app_group_rooms_count(s->rooms_ticked, s->model.player_count, s->rooms_anchor);
}

app_group_apply_batch_t app_nav_group_rooms_apply(app_nav_state_t *s) {
    touch(s);
    app_group_apply_batch_t out = { .count = 0 };
    if (s->surface != APP_SURFACE_GROUP) return out;

    for (size_t i = 0; i < s->model.player_count; i++) {
        if (i == s->rooms_anchor) continue;
        app_group_action_t action = app_group_room_action(s->rooms_initial[i], s->rooms_ticked[i]);
        sonos_intent_batch_t b;
        if (action == APP_GROUP_ACTION_JOIN) {
            b = sonos_join(&s->model, i);
        } else if (action == APP_GROUP_ACTION_LEAVE) {
            // Unticking the room that LEADS the anchor's group is the anchor saying "I stop
            // playing with you": the room that leaves is the anchor, since a coordinator
            // already stands alone and sonos_leave() on it is a no-op by its own contract.
            // Without this the group could only ever be broken from the coordinator's room.
            const sonos_player_t *anchor = &s->model.players[s->rooms_anchor];
            bool leads_the_anchor =
                0 == strcmp(s->model.players[i].uuid, sonos_group_uuid(anchor));
            sonos_intent_t in = sonos_leave(&s->model, leads_the_anchor ? s->rooms_anchor : i);
            b.count = (in.kind == SONOS_INTENT_NONE) ? 0 : 1;
            b.intents[0] = in;
        } else {
            continue;
        }
        for (size_t k = 0; k < b.count && out.count < APP_GROUP_APPLY_CAP; k++) {
            out.intents[out.count++] = b.intents[k];
        }
    }
    s->surface = APP_SURFACE_HOME;
    return out;
}

// ---- Volume (app_screen_volume.h) ----

void app_nav_door_volume(app_nav_state_t *s) {
    touch(s);
    if (s->surface != APP_SURFACE_HOME) return;
    s->vol_room_count = app_volume_rooms_list(s->model.players, s->model.player_count,
                                                s->model.selected, s->vol_rooms,
                                                SONOS_MAX_PLAYERS);
    s->vol_is_group = false;
    s->vol_target = 0;
    for (size_t i = 0; i < s->vol_room_count; i++) {
        if (s->vol_rooms[i] == s->model.selected) { s->vol_target = i; break; }
    }
    s->surface = APP_SURFACE_VOLUME;
}

void app_nav_volume_tap_row(app_nav_state_t *s, bool is_group, size_t room_slot) {
    touch(s);
    if (s->surface != APP_SURFACE_VOLUME) return;
    if (is_group) { s->vol_is_group = true; return; }
    if (room_slot >= s->vol_room_count) return;
    s->vol_is_group = false;
    s->vol_target = room_slot;
}

void app_nav_provision_sync(app_nav_state_t *s, bool provisioning_active) {
    if (provisioning_active) {
        s->surface = APP_SURFACE_PROVISION;
    } else if (s->surface == APP_SURFACE_PROVISION) {
        s->surface = APP_SURFACE_HOME;
    }
}

// Deliberately ignores station_associated: a phone mid-form is exactly the case this must not
// except, so the parameter exists to be tested against, not to change the answer.
bool app_nav_provision_ap_should_be_up(bool surface_is_provision, bool station_associated) {
    (void)station_associated;
    return surface_is_provision;
}

bool app_nav_home_qr_offer(app_list_load_state_t empty_state, bool waking) {
    if (waking) { return false; }
    return empty_state != APP_LIST_POPULATED;
}

void app_nav_door_provision(app_nav_state_t *s) {
    touch(s);
    if (s->surface != APP_SURFACE_HOME) return;
    s->surface = APP_SURFACE_PROVISION;
}

app_volume_turn_batch_t app_nav_volume_knob(app_nav_state_t *s, int dir) {
    touch(s);
    app_volume_turn_batch_t out = { .count = 0 };
    if (s->surface != APP_SURFACE_VOLUME) return out;

    uint8_t before[SONOS_MAX_PLAYERS], after[SONOS_MAX_PLAYERS];
    for (size_t i = 0; i < s->vol_room_count; i++) {
        before[i] = s->model.players[s->vol_rooms[i]].volume;
    }
    app_volume_rooms_turn(before, after, s->vol_room_count, s->vol_is_group, s->vol_target, dir);

    for (size_t i = 0; i < s->vol_room_count; i++) {
        if (after[i] == before[i]) continue;
        sonos_player_t *p = &s->model.players[s->vol_rooms[i]];
        p->volume = after[i];
        sonos_intent_t in = { .kind = SONOS_INTENT_SET_VOLUME, .volume = after[i] };
        __builtin_memcpy(in.uuid, p->uuid, SONOS_UUID_LEN);
        out.intents[out.count++] = in;
    }
    return out;
}
