#pragma once
// Builds the HTTP POST pieces for a UPnP SOAP action against a Sonos player.
// Pure string formatting: no sockets, no malloc. Caller owns every buffer.

#include "sonos_types.h"

typedef enum {
    SONOS_SVC_AVTRANSPORT = 0,
    SONOS_SVC_RENDERINGCONTROL,
    SONOS_SVC_CONTENTDIRECTORY,
    SONOS_SVC_ZONEGROUPTOPOLOGY,
} sonos_service_t;

// ContentDirectory ObjectIDs: Sonos favorites, Sonos (saved queue) playlists, and a room's own
// play queue — always AVTransport instance 0, so "Q:0" names it on every room alike.
#define SONOS_OBJECT_FAVORITES "FV:2"
#define SONOS_OBJECT_PLAYLISTS "SQ:"
#define SONOS_OBJECT_QUEUE "Q:0"

// The ObjectID to Browse for a list kind — the one place that mapping is made.
const char *sonos_soap_object_id(sonos_list_t kind);

// One SOAP argument: name/value pair placed inside the action element.
// value is XML-escaped by the builder; pass raw (unescaped) text here.
typedef struct {
    const char *name;
    const char *value;
} sonos_soap_arg_t;

// Generic UPnP SOAP action builder. Writes three independent outputs:
//   ctrl_path  - the HTTP control path for `service`, e.g. "/MediaRenderer/AVTransport/Control"
//   soapaction - the SOAPACTION header value including the quotes SOAP 1.1
//                requires, e.g. "urn:schemas-upnp-org:service:AVTransport:1#Play";
//                emit it verbatim after "SOAPACTION: "
//   body       - the full SOAP envelope, with every arg value XML-escaped
// Every named builder below calls this. Returns the written length of body
// (excluding NUL), or -1 if any one of the three buffers is too small; on
// -1 none of the buffers may be relied on (no silent truncation).
int sonos_soap_build(sonos_service_t service, const char *action,
                      const sonos_soap_arg_t *args, size_t n_args,
                      char *ctrl_path, size_t ctrl_cap,
                      char *soapaction, size_t soapaction_cap,
                      char *body, size_t body_cap);

// Below: thin named builders for the actions this firmware uses. Each takes
// the same trailing (ctrl_path/ctrl_cap, soapaction/soapaction_cap, body/body_cap)
// output triple and returns what sonos_soap_build returns.

int sonos_soap_set_volume(uint8_t volume,
                           char *ctrl_path, size_t ctrl_cap,
                           char *soapaction, size_t soapaction_cap,
                           char *body, size_t body_cap);

int sonos_soap_get_volume(char *ctrl_path, size_t ctrl_cap,
                           char *soapaction, size_t soapaction_cap,
                           char *body, size_t body_cap);

int sonos_soap_set_mute(bool mute,
                         char *ctrl_path, size_t ctrl_cap,
                         char *soapaction, size_t soapaction_cap,
                         char *body, size_t body_cap);

int sonos_soap_get_mute(char *ctrl_path, size_t ctrl_cap,
                         char *soapaction, size_t soapaction_cap,
                         char *body, size_t body_cap);

int sonos_soap_play(char *ctrl_path, size_t ctrl_cap,
                     char *soapaction, size_t soapaction_cap,
                     char *body, size_t body_cap);

int sonos_soap_pause(char *ctrl_path, size_t ctrl_cap,
                      char *soapaction, size_t soapaction_cap,
                      char *body, size_t body_cap);

int sonos_soap_next(char *ctrl_path, size_t ctrl_cap,
                     char *soapaction, size_t soapaction_cap,
                     char *body, size_t body_cap);

int sonos_soap_previous(char *ctrl_path, size_t ctrl_cap,
                         char *soapaction, size_t soapaction_cap,
                         char *body, size_t body_cap);

// uri/meta are the DIDL-Lite URI and metadata fragment (e.g. sonos_item_t.uri/.meta).
int sonos_soap_set_av_transport_uri(const char *uri, const char *meta,
                                     char *ctrl_path, size_t ctrl_cap,
                                     char *soapaction, size_t soapaction_cap,
                                     char *body, size_t body_cap);

// Loads a saved queue (SQ:) or any other enqueuable resource into the room's own queue at
// position 1 (DesiredFirstTrackNumberEnqueued=0 lets the player choose), not appended after
// whatever is already queued (EnqueueAsNext=0). SetAVTransportURI refuses a saved queue's own
// file:///jffs/settings/savedqueues.rsq#n uri outright (UPnP fault, not a playable resource);
// this is the action that accepts it, as EnqueuedURI. See sonos_ctl_action.c for the full
// sequence (AddURIToQueue, then SetAVTransportURI at x-rincon-queue:<uuid>#0, then Play).
int sonos_soap_add_uri_to_queue(const char *uri, const char *meta,
                                 char *ctrl_path, size_t ctrl_cap,
                                 char *soapaction, size_t soapaction_cap,
                                 char *body, size_t body_cap);

// Empties the whole queue outright — DESTRUCTIVE: wipes out whatever a room was already
// playing from its queue, not just the tapped playlist's own tracks. Not used by
// sonos_ctl_action.c's saved-queue play (it seeks to the newly enqueued track instead of
// clearing what came before it); kept only in case a future caller needs it, with this warning
// attached so it is never reached for again without saying so out loud first.
int sonos_soap_remove_all_tracks_from_queue(char *ctrl_path, size_t ctrl_cap,
                                             char *soapaction, size_t soapaction_cap,
                                             char *body, size_t body_cap);

// AVTransport#Seek, Unit=TRACK_NR: moves the room's current position to its queue's track_nr
// (1-based) without touching anything else already queued. Used after AddURIToQueue +
// SetAVTransportURI(x-rincon-queue:...) to start playback at the track(s) just enqueued,
// instead of wherever the queue's position happened to be left.
int sonos_soap_seek_track(uint32_t track_nr,
                           char *ctrl_path, size_t ctrl_cap,
                           char *soapaction, size_t soapaction_cap,
                           char *body, size_t body_cap);

// AVTransport#ReorderTracksInQueue: moves `num_tracks` contiguous tracks starting at
// `starting_index` (1-based, the row's real position before the move) to just before
// `insert_before` — in the ORIGINAL (pre-removal) 1-based numbering; see
// sonos_queue_reorder_insert_before (sonos_model.h) for the off-by-one that makes "before" mean
// what it says once the move is downward. `update_id` must be the queue's own current UpdateID
// (sonos_model_t.queue_update_id) or the player silently does nothing.
int sonos_soap_reorder_tracks_in_queue(uint32_t update_id, uint32_t starting_index,
                                        uint32_t num_tracks, uint32_t insert_before,
                                        char *ctrl_path, size_t ctrl_cap,
                                        char *soapaction, size_t soapaction_cap,
                                        char *body, size_t body_cap);

int sonos_soap_get_transport_info(char *ctrl_path, size_t ctrl_cap,
                                   char *soapaction, size_t soapaction_cap,
                                   char *body, size_t body_cap);

int sonos_soap_get_position_info(char *ctrl_path, size_t ctrl_cap,
                                  char *soapaction, size_t soapaction_cap,
                                  char *body, size_t body_cap);

// What's queued/enqueued: NrTracks, CurrentURI, CurrentURIMetaData (what a Sonos app calls
// EnqueuedTransportURIMetaData — the source's own metadata, e.g. a favorite's station name or a
// playlist's name) and NextURI/NextURIMetaData. Distinct from GetPositionInfo's TrackMetaData,
// which is the current item's own playback metadata and the only source for a stream's live
// now-playing text (r:streamContent).
int sonos_soap_get_media_info(char *ctrl_path, size_t ctrl_cap,
                               char *soapaction, size_t soapaction_cap,
                               char *body, size_t body_cap);

// Leave: makes this player stand alone again (the Leave side of join/leave).
int sonos_soap_become_coordinator(char *ctrl_path, size_t ctrl_cap,
                                   char *soapaction, size_t soapaction_cap,
                                   char *body, size_t body_cap);

int sonos_soap_browse(const char *object_id, uint32_t start_index, uint32_t requested_count,
                       char *ctrl_path, size_t ctrl_cap,
                       char *soapaction, size_t soapaction_cap,
                       char *body, size_t body_cap);

// The authoritative household read: every group, its coordinator, every member (uuid, zone
// name, ip via Location) and which members are invisible satellites of a bonded pair. No
// arguments. See sonos_topology.h for parsing the response this produces.
int sonos_soap_get_zone_group_state(char *ctrl_path, size_t ctrl_cap,
                                     char *soapaction, size_t soapaction_cap,
                                     char *body, size_t body_cap);
