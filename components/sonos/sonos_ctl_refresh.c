// Per-player state refresh: volume, mute and transport. Group membership comes from
// ZoneGroupTopology#GetZoneGroupState instead (sonos_ctl_discover.c, sonos_topology.c) — one
// household-wide call replaces what used to be one GetMediaInfo read per player per sweep. One
// player at a time, called from sonos_ctl_discover.c after a player is known. Volume and mute
// are per-speaker and go to the player's own ip; transport and position are group-wide and go
// to transport_ip (the coordinator's ip), same rule sonos_ctl_action.c's commands already
// follow — a follower's GetTransportInfo/GetPositionInfo only ever mirror the coordinator
// anyway. See sonos_ctl_priv.h.
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include "sonos_ctl_priv.h"
#include "sonos_soap.h"
#include "sonos_didl.h"
#include "esp_log.h"

static const char *TAG = "sonos_ctl_refresh";

// A refresh is repeated on the next sweep anyway, so one attempt is enough.
// Three would make a speaker that went off between the SSDP reply and this
// call cost ~50 s of the worker task instead of one 4 s timeout.
#define REFRESH_ATTEMPTS 1

// Posts the request a builder just wrote into CTL_SOAP_OUT and extracts
// `tag`'s text into out[cap]. False on any failure along the way (soap, HTTP,
// missing tag, or the tag not fitting).
static bool get_tag(const char *ip, int built, const char *tag, char *out, size_t cap) {
    if (!ctl_soap_send(ip, built, REFRESH_ATTEMPTS)) { return false; }
    if (!sonos_xml_extract_tag(g_ctl_http_buf, tag, out, cap)) {
        ESP_LOGW(TAG, "%s: missing from the response, or longer than %u B", tag, (unsigned)cap);
        return false;
    }
    return true;
}

static bool refresh_volume(const char *ip, sonos_player_t *p) {
    char v[8];
    if (!get_tag(ip, sonos_soap_get_volume(CTL_SOAP_OUT), "CurrentVolume", v, sizeof(v))) {
        p->volume_known = false;
        return false;
    }
    int n = atoi(v);
    p->volume = (n < 0) ? 0 : (n > 100 ? 100 : (uint8_t)n);
    p->volume_known = true;
    return true;
}

static bool refresh_mute(const char *ip, sonos_player_t *p) {
    char v[4];
    if (!get_tag(ip, sonos_soap_get_mute(CTL_SOAP_OUT), "CurrentMute", v, sizeof(v))) {
        p->muted_known = false;
        return false;
    }
    p->muted = (v[0] == '1');
    p->muted_known = true;
    return true;
}

static bool refresh_transport(const char *ip, sonos_player_t *p) {
    char v[24];
    int built = sonos_soap_get_transport_info(CTL_SOAP_OUT);
    if (!get_tag(ip, built, "CurrentTransportState", v, sizeof(v))) {
        p->transport_known = false;
        return false;
    }
    p->playing = (strcmp(v, "PLAYING") == 0);
    p->transport_known = true;
    return true;
}

// The source's own chosen name — GetMediaInfo's CurrentURIMetaData dc:title, e.g. a favorite's
// station name or a playlist's name — fetched only when sonos_track_title_from_meta() (below)
// says TrackMetaData itself has nothing to show. A second HTTP round trip, so it must never run
// on the common path (a real track or an active stream announcement already has a title).
static bool refresh_source_title(const char *ip, char *out, size_t cap) {
    out[0] = '\0';
    int built = sonos_soap_get_media_info(CTL_SOAP_OUT);
    if (!ctl_soap_send(ip, built, REFRESH_ATTEMPTS)) { return false; }
    const char *open_end, *end;
    if (!sonos_xml_find_element(g_ctl_http_buf, "CurrentURIMetaData", &open_end, &end)) {
        return false;
    }
    return sonos_xml_extract_escaped_tag(open_end + 1, end, "dc:title", out, cap);
}

// TrackMetaData is itself a whole DIDL-Lite document, escaped once inside the SOAP response —
// exactly like sonos_item_t.meta (sonos_didl.c). A real household's metadata can run well past
// what any fixed scratch buffer holds, and dc:title/dc:creator can sit anywhere in it (after
// res, albumArtURI, ...), so un-escaping the whole document first to then search it — what this
// used to do — ties correctness to how big that document gets. sonos_xml_extract_escaped_tag
// instead matches dc:title/dc:creator's own escaped delimiters directly inside TrackMetaData's
// still-escaped span, and un-escapes only the small value found: the size of the document never
// decides the outcome, and no document-sized scratch is kept here at all.
static bool refresh_position(const char *ip, sonos_player_t *p) {
    char rel[24], dur[24];
    int built = sonos_soap_get_position_info(CTL_SOAP_OUT);
    if (!ctl_soap_send(ip, built, REFRESH_ATTEMPTS)) {
        p->track_known = false;
        return false;
    }

    // The request itself succeeded, so from here every field below is a known value — a
    // missing tag means "nothing loaded", not "could not read", and is recorded as such.
    // track_title is the one exception: sonos_track_title_from_meta() returning NEEDS_SOURCE
    // (a stream between announcements, including one of its transport-status sentinels —
    // sonos_is_transport_placeholder()) means this sweep has no title to show at all, not that
    // the previous one was wrong, so the held value is only ever replaced once something real
    // lands — the title it builds into, never cleared up front like the fields below it.
    char new_title[sizeof p->track_title];
    new_title[0] = '\0';
    p->track_artist[0] = '\0';
    p->track_art_uri[0] = '\0';
    p->elapsed_sec = 0;
    p->duration_sec = 0;
    p->track_known = true;

    // needs_source: sonos_track_title_from_meta() found nothing TrackMetaData itself can show
    // (a stream between announcements) — resolved below, after every read of this response
    // (g_ctl_http_buf) is done, since refresh_source_title() makes a second request that
    // overwrites it.
    bool needs_source = false;
    const char *meta_open_end, *meta_end;
    if (sonos_xml_find_element(g_ctl_http_buf, "TrackMetaData", &meta_open_end, &meta_end)) {
        const char *meta_begin = meta_open_end + 1;
        needs_source = sonos_track_title_from_meta(meta_begin, meta_end, new_title,
                                                     sizeof(new_title), p->track_artist,
                                                     sizeof(p->track_artist)) ==
                        SONOS_TRACK_TITLE_NEEDS_SOURCE;
        sonos_xml_extract_escaped_tag(meta_begin, meta_end, "dc:creator", p->track_artist,
                                       sizeof(p->track_artist));
        sonos_xml_extract_escaped_tag(meta_begin, meta_end, "upnp:albumArtURI", p->track_art_uri,
                                       sizeof(p->track_art_uri));
    }
    if (sonos_xml_extract_tag(g_ctl_http_buf, "RelTime", rel, sizeof(rel))) {
        sonos_hms_to_seconds(rel, &p->elapsed_sec);
    }
    if (sonos_xml_extract_tag(g_ctl_http_buf, "TrackDuration", dur, sizeof(dur))) {
        sonos_hms_to_seconds(dur, &p->duration_sec);
    }

    if (needs_source) {
        refresh_source_title(ip, new_title, sizeof(new_title));
    }
    if (new_title[0]) { snprintf(p->track_title, sizeof(p->track_title), "%s", new_title); }
    return true;
}

// Read-only diagnostic: the same request refresh_position() sends, but published verbatim
// instead of parsed — see components/testctl's "rawpos" verb and sonos_ctl_priv.h.
void ctl_dump_position_run(const char *uuid) {
    const char *ip = ctl_state_transport_ip(uuid);
    if (!ip) {
        ESP_LOGW(TAG, "dump_position: unknown player %s", uuid);
        ctl_state_publish_dump("", 0, false);
        return;
    }

    int built = sonos_soap_get_position_info(CTL_SOAP_OUT);
    if (!ctl_soap_send(ip, built, REFRESH_ATTEMPTS)) {
        ctl_state_publish_dump("", 0, false);
        return;
    }

    size_t len = strlen(g_ctl_http_buf);
    if (len >= CTL_DUMP_CAP) { len = CTL_DUMP_CAP - 1; }
    ctl_state_publish_dump(g_ctl_http_buf, len, true);
}

bool ctl_refresh_player(sonos_player_t *p, const char *transport_ip) {
    const char *t_ip = transport_ip ? transport_ip : p->ip;
    return refresh_volume(p->ip, p) && refresh_mute(p->ip, p) && refresh_transport(t_ip, p) &&
           refresh_position(t_ip, p);
}

// The light path (sonos_ctl.h's sonos_ctl_refresh_player): one player, its own known ip, no
// SSDP, no ZoneGroupTopology re-read. ctl_refresh_player() already sets each field's *_known
// flag only on success, so a mid-sweep failure here degrades to "kept the old value" the same
// way a full discover() sweep's per-field merge does (sonos_model_refresh) — not to zero.
void ctl_refresh_run(const char *uuid) {
    sonos_player_t p;
    if (!ctl_state_get_player(uuid, &p)) {
        ESP_LOGW(TAG, "refresh_player: unknown player %s", uuid);
        return;
    }
    ctl_refresh_player(&p, ctl_state_transport_ip(uuid));
    ctl_state_update_player(&p);
}
