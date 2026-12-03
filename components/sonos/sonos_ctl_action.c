// Single-player actions: volume, transport, and "play this item". Each
// looks the uuid up in the last-published snapshot and fires one or two
// SOAP POSTs through the shared request scratch (CTL_SOAP_OUT); the outcome
// reaches the UI only through the next discovery refresh (sonos_ctl.h's
// contract — no per-call result here). See sonos_ctl_priv.h.
//
// Volume is per-speaker: each player renders its own channel, so SetVolume goes straight to
// the target's own ip (ctl_state_player_ip). Play/Pause/SetAVTransportURI are transport
// actions, which Sonos defines on the *group*: only the coordinator accepts them, a follower
// refuses or silently ignores them, and its GetTransportInfo only ever mirrors the
// coordinator's state anyway — so these go to ctl_state_coordinator_ip instead.
#include <inttypes.h>
#include <string.h>
#include "sonos_ctl_priv.h"
#include "sonos_ctl_pure.h"
#include "sonos_soap.h"
#include "sonos_didl.h"
#include "sonos_model.h"  // sonos_item_is_stream: the one defense-in-depth refusal below
#include "esp_log.h"
#include "freertos/FreeRTOS.h"
#include "freertos/task.h"

static const char *TAG = "sonos_ctl_action";

// Bounded confirmation that Seek(TRACK_NR) actually moved GetPositionInfo's Track to the
// target, read back rather than assumed. Measured on this household: Seek on a transport that
// was never played first (still STOPPED) moved Track on its very first attempt — the earlier
// "transport must be PLAYING before Seek" theory was wrong. This bound (1s) is a safety margin
// over that, not a number picked to fix a problem seen once; a Track that never reaches the
// target within it is left alone (no Play) rather than played from wherever it happened to be.
#define CTL_SEEK_CONFIRM_ATTEMPTS 5
#define CTL_SEEK_CONFIRM_POLL_MS 200

// Seek(track_nr) against `ip`'s transport, confirmed by reading GetPositionInfo's Track back
// rather than assumed (see the measured history above). The one place this loop is written —
// queue_playlist and ctl_action_play_queue_item both call it rather than each carrying their
// own copy. False when Track never reached track_nr within CTL_SEEK_CONFIRM_ATTEMPTS attempts;
// the caller must not Play on a false return (see queue_playlist's own OPEN ISSUE note on Play
// after a confirmed Seek).
static bool ctl_seek_confirm(const char *ip, uint32_t track_nr) {
    char want[12], track[12] = "";
    snprintf(want, sizeof(want), "%" PRIu32, track_nr);
    for (int attempt = 1; attempt <= CTL_SEEK_CONFIRM_ATTEMPTS; attempt++) {
        int built = sonos_soap_seek_track(track_nr, CTL_SOAP_OUT);
        bool seek_ok = ctl_soap_send(ip, built, CTL_SOAP_MAX_ATTEMPTS);
        track[0] = '\0';
        if (seek_ok) {
            int pos_built = sonos_soap_get_position_info(CTL_SOAP_OUT);
            if (ctl_soap_send(ip, pos_built, CTL_SOAP_MAX_ATTEMPTS)) {
                sonos_xml_extract_tag(g_ctl_http_buf, "Track", track, sizeof(track));
            }
        }
        if (0 == strcmp(track, want)) { return true; }
        if (attempt < CTL_SEEK_CONFIRM_ATTEMPTS) {
            vTaskDelay(pdMS_TO_TICKS(CTL_SEEK_CONFIRM_POLL_MS));
        }
    }
    ESP_LOGW(TAG, "seek_confirm: never reached track %" PRIu32 " within %d x %dms (last Track=%s)",
             track_nr, CTL_SEEK_CONFIRM_ATTEMPTS, CTL_SEEK_CONFIRM_POLL_MS, track);
    return false;
}

void ctl_action_set_volume(const char *uuid, uint8_t volume) {
    const char *ip = ctl_state_player_ip(uuid);
    if (!ip) { ESP_LOGW(TAG, "set_volume: unknown player %s", uuid); return; }
    ctl_soap_send(ip, sonos_soap_set_volume(volume, CTL_SOAP_OUT), CTL_SOAP_MAX_ATTEMPTS);
}

// A favorite IS a playable resource: point the transport straight at its own uri/meta.
static bool queue_favorite(const char *ip, const sonos_item_t *item) {
    int built = sonos_soap_set_av_transport_uri(item->uri, item->meta, CTL_SOAP_OUT);
    return ctl_soap_send(ip, built, CTL_SOAP_MAX_ATTEMPTS);
}

// A playlist (saved queue, SQ:) is not itself a resource SetAVTransportURI will accept — its
// own file:///jffs/settings/savedqueues.rsq#n uri is a 500 (UPnP fault) there. Sonos loads it
// into the room's own queue instead: AddURIToQueue the saved queue's uri/meta into it (never
// RemoveAllTracksFromQueue first — that destroys whatever the room already had queued, and
// proving this plays does not require destroying anything), point the transport at
// x-rincon-queue:<coordinator uuid>#0 — the room's own queue — then Seek to the track
// AddURIToQueue actually enqueued at (FirstTrackNumberEnqueued; never assumed to be track 1,
// since nothing here cleared whatever came before it), confirmed by reading GetPositionInfo
// back rather than assumed, then Play. This is the one place that owns the whole sequence and
// its order — nothing else decides any part of it.
//
// Ordering history, measured, not guessed: "Play, then wait for the transport to reach
// PLAYING, then Seek" does not work — Play can start on whatever track 1 already is (a
// leftover from an older queue) and the transport never leaves STOPPED, so there is nothing to
// wait for. "SetAVTransportURI, then Seek without playing first" DOES move Track to the
// target — confirmed on the very first attempt, refuting "the transport must be playing before
// Seek" outright.
//
// OPEN ISSUE: Play, issued right after a Seek confirmed to have moved Track to the target, has
// been observed to put the transport back at Track=1 instead of starting from there. The
// queue's own content is confirmed ordinary local library files (x-file-cifs://, upnp:class
// object.item — see README's existing 701 note on linked streaming services, which this is
// not), so that is not the explanation. Unresolved. Play is still issued here — withholding it
// leaves a confirmed-correct Seek with no way to prove itself at all — but a caller must not
// read a 2xx Play as "it is now playing the tapped playlist"; it may be playing the wrong track.
// AddURIToQueue alone, for an item/container's own uri+meta — the one place this call is made;
// queue_playlist (its own Play sequence) and ctl_action_add_to_queue (just this, nothing more)
// both call it rather than each carrying their own copy. A 2xx here does not mean a track was
// actually added — a player can accept AddURIToQueue and still enqueue nothing (e.g. for
// metadata it does not like) — so NumTracksAdded/FirstTrackNumberEnqueued are read back and
// *first_track left unset (caller must not read it) unless both are positive.
static bool enqueue_item(const char *ip, const sonos_item_t *item, long *first_track_out) {
    int built = sonos_soap_add_uri_to_queue(item->uri, item->meta, CTL_SOAP_OUT);
    if (!ctl_soap_send(ip, built, CTL_SOAP_MAX_ATTEMPTS)) { return false; }

    long added = ctl_soap_response_counter("NumTracksAdded");
    long first_track = ctl_soap_response_counter("FirstTrackNumberEnqueued");
    ESP_LOGI(TAG, "enqueue_item: AddURIToQueue %s -> NumTracksAdded=%ld FirstTrackNumberEnqueued=%ld",
             item->id, added, first_track);
    if (added <= 0 || first_track <= 0) {
        ESP_LOGW(TAG, "enqueue_item: %s enqueued nothing", item->id);
        return false;
    }
    *first_track_out = first_track;
    return true;
}

static bool queue_playlist(const char *ip, const char *coordinator_uuid,
                            const sonos_item_t *item) {
    long first_track;
    if (!enqueue_item(ip, item, &first_track)) {
        ESP_LOGW(TAG, "play_item: %s — not touching the transport", item->id);
        return false;
    }

    char queue_uri[SONOS_URI_LEN];
    if (!sonos_rincon_queue_uri(coordinator_uuid, queue_uri, sizeof(queue_uri))) { return false; }
    int built = sonos_soap_set_av_transport_uri(queue_uri, "", CTL_SOAP_OUT);
    if (!ctl_soap_send(ip, built, CTL_SOAP_MAX_ATTEMPTS)) { return false; }

    if (!ctl_seek_confirm(ip, (uint32_t)first_track)) {
        ESP_LOGW(TAG, "play_item: %s — not playing", item->id);
        return false;
    }

    return ctl_soap_send(ip, sonos_soap_play(CTL_SOAP_OUT), CTL_SOAP_MAX_ATTEMPTS);
}

void ctl_action_play_item(const char *uuid, const sonos_item_t *item) {
    const char *ip = ctl_state_coordinator_ip(uuid);
    if (!ip) { ESP_LOGW(TAG, "play_item: unknown player %s", uuid); return; }
    if (!item) { return; }

    // A playlist's sequence (AddURIToQueue, SetAVTransportURI, Play, Seek — in that order) is
    // one decision owned entirely by queue_playlist; nothing here splits it with a second
    // Play call of its own. A favorite needs only SetAVTransportURI(uri, meta) + Play.
    if (item->is_container) {
        const char *coordinator_uuid = ctl_state_coordinator_uuid(uuid);
        if (!coordinator_uuid) { ESP_LOGW(TAG, "play_item: unknown coordinator for %s", uuid); return; }
        queue_playlist(ip, coordinator_uuid, item);
        return;
    }

    if (!queue_favorite(ip, item)) { return; }
    ctl_soap_send(ip, sonos_soap_play(CTL_SOAP_OUT), CTL_SOAP_MAX_ATTEMPTS);
}

// The owner's "add to queue" choice: AddURIToQueue alone (enqueue_item), never the rest of
// queue_playlist's own sequence — the transport is left exactly where it was, playing or not.
// Works the same for a favorite or a playlist (both carry a uri/meta AddURIToQueue accepts);
// a stream carries neither a real resource nor a track list, so it is refused here too — the
// same field (sonos_item_is_stream) app_nav_item_queueable already gates the UI choice on,
// never trusted from the caller alone.
void ctl_action_add_to_queue(const char *uuid, const sonos_item_t *item) {
    const char *ip = ctl_state_coordinator_ip(uuid);
    if (!ip) { ESP_LOGW(TAG, "add_to_queue: unknown player %s", uuid); return; }
    if (!item) { return; }
    if (sonos_item_is_stream(item)) {
        ESP_LOGW(TAG, "add_to_queue: %s is a stream, refusing", item->id);
        return;
    }

    long first_track;
    (void)enqueue_item(ip, item, &first_track);
}

// A queue-row tap: the row is already a track inside the room's own queue, so this is a seek
// to its real position and a play — never AddURIToQueue (nothing to add, it is already there)
// and never SetAVTransportURI to the track's own uri (that would treat it as a standalone
// favorite, losing its place in the queue). The rule for "is the transport already pointed at
// this room's own queue" is "it does not matter": SetAVTransportURI(x-rincon-queue:...) is
// re-sent unconditionally before every seek, the same idempotent re-assert queue_playlist above
// always performs — one rule, not a guess per case, and it covers a transport parked on
// something else entirely (Sonos Radio, another room's queue) the same way it covers the
// ordinary case of already being on this room's queue.
void ctl_action_play_queue_item(const char *uuid, uint32_t track_nr) {
    const char *ip = ctl_state_coordinator_ip(uuid);
    if (!ip) { ESP_LOGW(TAG, "play_queue_item: unknown player %s", uuid); return; }
    const char *coordinator_uuid = ctl_state_coordinator_uuid(uuid);
    if (!coordinator_uuid) { ESP_LOGW(TAG, "play_queue_item: unknown coordinator for %s", uuid); return; }

    char queue_uri[SONOS_URI_LEN];
    if (!sonos_rincon_queue_uri(coordinator_uuid, queue_uri, sizeof(queue_uri))) { return; }
    int built = sonos_soap_set_av_transport_uri(queue_uri, "", CTL_SOAP_OUT);
    if (!ctl_soap_send(ip, built, CTL_SOAP_MAX_ATTEMPTS)) { return; }

    if (!ctl_seek_confirm(ip, track_nr)) {
        ESP_LOGW(TAG, "play_queue_item: track %" PRIu32 " — not playing", track_nr);
        return;
    }

    ctl_soap_send(ip, sonos_soap_play(CTL_SOAP_OUT), CTL_SOAP_MAX_ATTEMPTS);
}

// ReorderTracksInQueue goes to the room's own queue, so like play_queue_item above it addresses
// the group coordinator (the queue belongs to it, not to a follower) — not a SetAVTransportURI/
// Seek sequence, since the row is not being played, only moved; a 2xx here is the whole answer
// (no transport state to confirm), observed only through the next Browse re-reading the queue.
void ctl_action_reorder_queue_item(const char *uuid, uint32_t starting_index,
                                    uint32_t insert_before, uint32_t update_id) {
    const char *ip = ctl_state_coordinator_ip(uuid);
    if (!ip) { ESP_LOGW(TAG, "reorder_queue_item: unknown player %s", uuid); return; }

    int built = sonos_soap_reorder_tracks_in_queue(update_id, starting_index, 1, insert_before,
                                                    CTL_SOAP_OUT);
    if (!ctl_soap_send(ip, built, CTL_SOAP_MAX_ATTEMPTS)) {
        ESP_LOGW(TAG, "reorder_queue_item: %" PRIu32 " -> before %" PRIu32 " failed",
                 starting_index, insert_before);
        return;
    }
    ESP_LOGI(TAG, "reorder_queue_item: %" PRIu32 " -> before %" PRIu32 " (update_id=%" PRIu32 ")",
             starting_index, insert_before, update_id);
}

void ctl_action_pause(const char *uuid) {
    const char *ip = ctl_state_coordinator_ip(uuid);
    if (!ip) { ESP_LOGW(TAG, "pause: unknown player %s", uuid); return; }
    ESP_LOGI(TAG, "pause: %s -> coordinator ip %s", uuid, ip);
    ctl_soap_send(ip, sonos_soap_pause(CTL_SOAP_OUT), CTL_SOAP_MAX_ATTEMPTS);
}

void ctl_action_resume(const char *uuid) {
    const char *ip = ctl_state_coordinator_ip(uuid);
    if (!ip) { ESP_LOGW(TAG, "resume: unknown player %s", uuid); return; }
    ESP_LOGI(TAG, "resume: %s -> coordinator ip %s", uuid, ip);
    ctl_soap_send(ip, sonos_soap_play(CTL_SOAP_OUT), CTL_SOAP_MAX_ATTEMPTS);
}

void ctl_action_next(const char *uuid) {
    const char *ip = ctl_state_coordinator_ip(uuid);
    if (!ip) { ESP_LOGW(TAG, "next: unknown player %s", uuid); return; }
    ctl_soap_send(ip, sonos_soap_next(CTL_SOAP_OUT), CTL_SOAP_MAX_ATTEMPTS);
}

void ctl_action_prev(const char *uuid) {
    const char *ip = ctl_state_coordinator_ip(uuid);
    if (!ip) { ESP_LOGW(TAG, "prev: unknown player %s", uuid); return; }
    ctl_soap_send(ip, sonos_soap_previous(CTL_SOAP_OUT), CTL_SOAP_MAX_ATTEMPTS);
}
