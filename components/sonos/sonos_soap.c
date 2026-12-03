// Builds UPnP SOAP action requests for a Sonos player. See sonos_soap.h.
#include <inttypes.h>
#include <stdio.h>
#include <string.h>
#include "sonos_soap.h"
#include "sonos_str.h"

// Every builder below shares the same trailing (ctrl_path/soapaction/body,
// each with its capacity) output triple.
#define OUT_PARAMS \
    char *ctrl_path, size_t ctrl_cap, char *soapaction, size_t soapaction_cap, \
    char *body, size_t body_cap
#define OUT_ARGS ctrl_path, ctrl_cap, soapaction, soapaction_cap, body, body_cap

typedef struct {
    const char *path;
    const char *type;  // urn:schemas-upnp-org:service:<Type>:1
} service_info_t;

static const service_info_t k_services[] = {
    [SONOS_SVC_AVTRANSPORT] = {"/MediaRenderer/AVTransport/Control", "AVTransport"},
    [SONOS_SVC_RENDERINGCONTROL] = {"/MediaRenderer/RenderingControl/Control", "RenderingControl"},
    [SONOS_SVC_CONTENTDIRECTORY] = {"/MediaServer/ContentDirectory/Control", "ContentDirectory"},
    [SONOS_SVC_ZONEGROUPTOPOLOGY] = {"/ZoneGroupTopology/Control", "ZoneGroupTopology"},
};

// Appends the XML-escaped form of val to buf[*pos..cap). Returns false
// (leaving *pos unspecified-but-safe) the moment it would overflow.
static bool append_escaped(char *buf, size_t cap, size_t *pos, const char *val) {
    for (const char *p = val; *p != '\0'; p++) {
        const char *rep;
        switch (*p) {
            case '&': rep = "&amp;"; break;
            case '<': rep = "&lt;"; break;
            case '>': rep = "&gt;"; break;
            case '"': rep = "&quot;"; break;
            case '\'': rep = "&apos;"; break;
            default:
                if (*pos + 1 >= cap) { return false; }
                buf[(*pos)++] = *p;
                continue;
        }
        size_t len = strlen(rep);
        if (*pos + len >= cap) { return false; }
        memcpy(buf + *pos, rep, len);
        *pos += len;
    }
    return true;
}

static bool append_raw(char *buf, size_t cap, size_t *pos, const char *s) {
    size_t len = strlen(s);
    if (*pos + len >= cap) { return false; }
    memcpy(buf + *pos, s, len);
    *pos += len;
    return true;
}

int sonos_soap_build(sonos_service_t service, const char *action,
                      const sonos_soap_arg_t *args, size_t n_args, OUT_PARAMS) {
    if ((size_t)service >= sizeof(k_services) / sizeof(k_services[0])) { return -1; }
    const service_info_t *svc = &k_services[service];

    if (!sonos_copy_bounded(svc->path, strlen(svc->path), ctrl_path, ctrl_cap)) { return -1; }

    // The quotes are part of the header value: SOAP 1.1 requires SOAPAction to
    // be a quoted string and Sonos rejects the bare URN.
    int sa_n = snprintf(soapaction, soapaction_cap,
                         "\"urn:schemas-upnp-org:service:%s:1#%s\"", svc->type, action);
    if (sa_n < 0 || (size_t)sa_n >= soapaction_cap) { return -1; }

    size_t pos = 0;
    bool ok = append_raw(body, body_cap, &pos,
        "<?xml version=\"1.0\" encoding=\"utf-8\"?>"
        "<s:Envelope xmlns:s=\"http://schemas.xmlsoap.org/soap/envelope/\" "
        "s:encodingStyle=\"http://schemas.xmlsoap.org/soap/encoding/\"><s:Body>")
        && append_raw(body, body_cap, &pos, "<u:")
        && append_raw(body, body_cap, &pos, action)
        && append_raw(body, body_cap, &pos, " xmlns:u=\"urn:schemas-upnp-org:service:")
        && append_raw(body, body_cap, &pos, svc->type)
        && append_raw(body, body_cap, &pos, ":1\">");
    if (!ok) { return -1; }

    for (size_t i = 0; i < n_args && ok; i++) {
        ok = append_raw(body, body_cap, &pos, "<")
             && append_raw(body, body_cap, &pos, args[i].name)
             && append_raw(body, body_cap, &pos, ">")
             && append_escaped(body, body_cap, &pos, args[i].value)
             && append_raw(body, body_cap, &pos, "</")
             && append_raw(body, body_cap, &pos, args[i].name)
             && append_raw(body, body_cap, &pos, ">");
    }
    if (!ok) { return -1; }

    ok = append_raw(body, body_cap, &pos, "</u:")
         && append_raw(body, body_cap, &pos, action)
         && append_raw(body, body_cap, &pos, ">")
         && append_raw(body, body_cap, &pos, "</s:Body></s:Envelope>");
    if (!ok) { return -1; }

    body[pos] = '\0';
    return (int)pos;
}

// Every named builder below funnels through sonos_soap_build; none duplicates
// the envelope/escaping logic above.
#define BUILD(service, action, args, n_args) \
    sonos_soap_build((service), (action), (args), (n_args), OUT_ARGS)

int sonos_soap_set_volume(uint8_t volume, OUT_PARAMS) {
    char vol_str[4];
    snprintf(vol_str, sizeof(vol_str), "%u", volume);
    sonos_soap_arg_t args[] = {{"InstanceID", "0"}, {"Channel", "Master"}, {"DesiredVolume", vol_str}};
    return BUILD(SONOS_SVC_RENDERINGCONTROL, "SetVolume", args, 3);
}

int sonos_soap_get_volume(OUT_PARAMS) {
    sonos_soap_arg_t args[] = {{"InstanceID", "0"}, {"Channel", "Master"}};
    return BUILD(SONOS_SVC_RENDERINGCONTROL, "GetVolume", args, 2);
}

int sonos_soap_set_mute(bool mute, OUT_PARAMS) {
    sonos_soap_arg_t args[] = {
        {"InstanceID", "0"}, {"Channel", "Master"}, {"DesiredMute", mute ? "1" : "0"}};
    return BUILD(SONOS_SVC_RENDERINGCONTROL, "SetMute", args, 3);
}

int sonos_soap_get_mute(OUT_PARAMS) {
    sonos_soap_arg_t args[] = {{"InstanceID", "0"}, {"Channel", "Master"}};
    return BUILD(SONOS_SVC_RENDERINGCONTROL, "GetMute", args, 2);
}

int sonos_soap_play(OUT_PARAMS) {
    sonos_soap_arg_t args[] = {{"InstanceID", "0"}, {"Speed", "1"}};
    return BUILD(SONOS_SVC_AVTRANSPORT, "Play", args, 2);
}

// Shared by every AVTransport action whose only argument is InstanceID.
static int build_instance_only(const char *action, OUT_PARAMS) {
    sonos_soap_arg_t args[] = {{"InstanceID", "0"}};
    return BUILD(SONOS_SVC_AVTRANSPORT, action, args, 1);
}

int sonos_soap_pause(OUT_PARAMS) { return build_instance_only("Pause", OUT_ARGS); }
int sonos_soap_next(OUT_PARAMS) { return build_instance_only("Next", OUT_ARGS); }
int sonos_soap_previous(OUT_PARAMS) { return build_instance_only("Previous", OUT_ARGS); }
int sonos_soap_get_transport_info(OUT_PARAMS) {
    return build_instance_only("GetTransportInfo", OUT_ARGS);
}
int sonos_soap_get_position_info(OUT_PARAMS) {
    return build_instance_only("GetPositionInfo", OUT_ARGS);
}
int sonos_soap_get_media_info(OUT_PARAMS) {
    return build_instance_only("GetMediaInfo", OUT_ARGS);
}
int sonos_soap_become_coordinator(OUT_PARAMS) {
    return build_instance_only("BecomeCoordinatorOfStandaloneGroup", OUT_ARGS);
}

int sonos_soap_set_av_transport_uri(const char *uri, const char *meta, OUT_PARAMS) {
    sonos_soap_arg_t args[] = {
        {"InstanceID", "0"}, {"CurrentURI", uri}, {"CurrentURIMetaData", meta}};
    return BUILD(SONOS_SVC_AVTRANSPORT, "SetAVTransportURI", args, 3);
}

int sonos_soap_add_uri_to_queue(const char *uri, const char *meta, OUT_PARAMS) {
    sonos_soap_arg_t args[] = {
        {"InstanceID", "0"}, {"EnqueuedURI", uri}, {"EnqueuedURIMetaData", meta},
        {"DesiredFirstTrackNumberEnqueued", "0"}, {"EnqueueAsNext", "0"}};
    return BUILD(SONOS_SVC_AVTRANSPORT, "AddURIToQueue", args, 5);
}

int sonos_soap_remove_all_tracks_from_queue(OUT_PARAMS) {
    return build_instance_only("RemoveAllTracksFromQueue", OUT_ARGS);
}

int sonos_soap_seek_track(uint32_t track_nr, OUT_PARAMS) {
    char track_str[12];
    snprintf(track_str, sizeof(track_str), "%" PRIu32, track_nr);
    sonos_soap_arg_t args[] = {
        {"InstanceID", "0"}, {"Unit", "TRACK_NR"}, {"Target", track_str}};
    return BUILD(SONOS_SVC_AVTRANSPORT, "Seek", args, 3);
}

int sonos_soap_reorder_tracks_in_queue(uint32_t update_id, uint32_t starting_index,
                                        uint32_t num_tracks, uint32_t insert_before,
                                        OUT_PARAMS) {
    char update_str[12], start_str[12], count_str[12], before_str[12];
    snprintf(update_str, sizeof(update_str), "%" PRIu32, update_id);
    snprintf(start_str, sizeof(start_str), "%" PRIu32, starting_index);
    snprintf(count_str, sizeof(count_str), "%" PRIu32, num_tracks);
    snprintf(before_str, sizeof(before_str), "%" PRIu32, insert_before);
    sonos_soap_arg_t args[] = {
        {"InstanceID", "0"}, {"UpdateID", update_str}, {"StartingIndex", start_str},
        {"NumberOfTracks", count_str}, {"InsertBefore", before_str}};
    return BUILD(SONOS_SVC_AVTRANSPORT, "ReorderTracksInQueue", args, 5);
}

int sonos_soap_get_zone_group_state(OUT_PARAMS) {
    return BUILD(SONOS_SVC_ZONEGROUPTOPOLOGY, "GetZoneGroupState", NULL, 0);
}

const char *sonos_soap_object_id(sonos_list_t kind) {
    switch (kind) {
    case SONOS_LIST_PLAYLISTS: return SONOS_OBJECT_PLAYLISTS;
    case SONOS_LIST_QUEUE:     return SONOS_OBJECT_QUEUE;
    default:                   return SONOS_OBJECT_FAVORITES;
    }
}

int sonos_soap_browse(const char *object_id, uint32_t start_index, uint32_t requested_count,
                       OUT_PARAMS) {
    char start_str[16], count_str[16];
    snprintf(start_str, sizeof(start_str), "%" PRIu32, start_index);
    snprintf(count_str, sizeof(count_str), "%" PRIu32, requested_count);
    sonos_soap_arg_t args[] = {
        {"ObjectID", object_id},
        {"BrowseFlag", "BrowseDirectChildren"},
        {"Filter", "*"},
        {"StartingIndex", start_str},
        {"RequestedCount", count_str},
        {"SortCriteria", ""},
    };
    return BUILD(SONOS_SVC_CONTENTDIRECTORY, "Browse", args, 6);
}
