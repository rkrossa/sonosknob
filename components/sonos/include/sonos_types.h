#pragma once
// Shared value types for the Sonos layer. No ESP-IDF, no LVGL — this header must
// compile under plain gcc so every pure module below it is host-testable.

#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>

#define SONOS_MAX_PLAYERS 12
#define SONOS_MAX_ITEMS 24

#define SONOS_UUID_LEN 28  // "RINCON_0123456789AB01400"
#define SONOS_IP_LEN 16
#define SONOS_NAME_LEN 32
#define SONOS_ID_LEN 48   // ContentDirectory object id, e.g. "FV:2/12"
#define SONOS_TITLE_LEN 96  // a real library filename, e.g. "...(Na Na Nah) [Vance Riley Video
                             // Edit].m4a", ran to 48 and dropped the whole entry at that bound
#define SONOS_URI_LEN 192
#define SONOS_META_LEN 768  // real favorites exceed 384 once r:resMD is included
#define SONOS_TRACK_TITLE_LEN 64
#define SONOS_TRACK_ARTIST_LEN 64
#define SONOS_ARTIST_LEN 64  // a queue row's own dc:creator, same bound as track_artist above
// A real household's longest captured upnp:albumArtURI (a saved-queue container's first
// <upnp:albumArtURI>, unescaped) ran to 245 bytes; 320 keeps headroom the way SONOS_TITLE_LEN
// does, without paying for the full 768 of SONOS_META_LEN a path like this never needs. An
// entry whose albumArtURI does not fit is dropped (left empty), same contract as every other
// bounded field here: never truncated into a path that would fetch the wrong file.
#define SONOS_ART_URI_LEN 320

// One physical speaker. `coordinator` is the uuid of the player whose queue this
// one follows; equal to `uuid` when the player stands alone or leads its group.
// track_*/elapsed_sec/duration_sec come from AVTransport#GetPositionInfo (Now Playing, screen
// 1), and playing from GetTransportInfo; both are group-wide, so a follower's refresh reads
// them from its coordinator rather than from itself — see sonos_ctl_refresh.c.
//
// Each `*_known` flag is true exactly when THIS refresh cycle successfully read that field —
// not whether the value is non-empty. A player discovered but not yet (or no longer)
// successfully queried for a field has that flag false; sonos_model_refresh() merges on this,
// keeping the model's last known value for any field a cycle could not read, rather than
// blanking it. False does not mean "empty"; empty is a value, read successfully, with the flag
// true (e.g. nothing queued: track_known true, track_title[0] == '\0').
//
// Every char array below, one place: terminate_player() (sonos_model.c) expands this to
// force-terminate each one on ingest, and its host test (test_sonos_model.c) expands the
// same list to check each one generically, so a field added to the struct without being
// added here is the only way to go unterminated — one line missed, not two definitions
// silently disagreeing.
#define SONOS_PLAYER_STR_FIELDS(X)         \
    X(uuid, SONOS_UUID_LEN)                \
    X(ip, SONOS_IP_LEN)                    \
    X(name, SONOS_NAME_LEN)                \
    X(coordinator, SONOS_UUID_LEN)         \
    X(track_title, SONOS_TRACK_TITLE_LEN)  \
    X(track_artist, SONOS_TRACK_ARTIST_LEN) \
    X(track_art_uri, SONOS_ART_URI_LEN)

typedef struct {
    char uuid[SONOS_UUID_LEN];
    char ip[SONOS_IP_LEN];
    char name[SONOS_NAME_LEN];
    char coordinator[SONOS_UUID_LEN];
    uint8_t volume;  // 0..100
    bool volume_known;
    bool muted;
    bool muted_known;
    bool playing;
    bool transport_known;
    char track_title[SONOS_TRACK_TITLE_LEN];
    char track_artist[SONOS_TRACK_ARTIST_LEN];
    // Host-relative (e.g. "/getaa?u=...&v=1199") straight off TrackMetaData's upnp:albumArtURI,
    // not yet resolved against the player's own ip — sonos_art_url() does that, once, for
    // whichever screen draws it. Empty when TrackMetaData carries none or it didn't fit.
    char track_art_uri[SONOS_ART_URI_LEN];
    uint32_t elapsed_sec;
    uint32_t duration_sec;
    bool track_known;  // title/artist/elapsed/duration/art_uri: one read (GetPositionInfo), known together
    // True when this member's own <ZoneGroupMember> carried a ChannelMapSet attribute — a
    // bonded stereo pair (two players, one LF/RF zone). Set once, in sonos_topology_parse(),
    // from the wire; never recomputed downstream. HTSatChanMapSet (a home-theatre Beam/Sub
    // satellite) does NOT set this — that is one zone with a satellite, not a stereo pair.
    bool is_pair;
} sonos_player_t;

// One entry of a browsed list: a Sonos favorite or a Sonos playlist. is_container is stamped by
// sonos_model_set_list (sonos_model.c) — the one place that knows which list an item came from —
// and read back by both app_nav's playable gate (app_nav.c) and the real backend's wire decision
// (sonos_ctl_action.c): a playlist (saved queue) is loaded into the room's own queue and played
// from there, a favorite is played by pointing the transport straight at its own uri/meta. The
// two must agree on which is which, so both read this one field instead of each recomputing it.
typedef struct {
    char id[SONOS_ID_LEN];
    char title[SONOS_TITLE_LEN];
    char uri[SONOS_URI_LEN];
    char meta[SONOS_META_LEN];
    bool is_container;
    char artist[SONOS_ARTIST_LEN];  // queue rows only (dc:creator); empty for favorites/playlists
    // The entry's own upnp:albumArtURI, host-relative and not yet resolved against any player's
    // ip (sonos_art_url() does that). A saved-queue container can carry several of these — see
    // sonos_didl.c's extract_res_md/sonos_didl_parse comments — and gets whichever one the first
    // <upnp:albumArtURI> in the entry names, the same "first tag wins" rule the underlying
    // bounded-search helpers already apply to every other field here. Empty when the entry has
    // none, or one that doesn't fit.
    char art_uri[SONOS_ART_URI_LEN];
} sonos_item_t;

typedef enum {
    SONOS_LIST_FAVORITES = 0,
    SONOS_LIST_PLAYLISTS,
    SONOS_LIST_QUEUE,  // Q:0 on a room, windowed separately — see sonos_model_t.queue
} sonos_list_t;

typedef enum {
    SONOS_TRANSPORT_STOPPED = 0,
    SONOS_TRANSPORT_PLAYING,
    SONOS_TRANSPORT_PAUSED,
} sonos_transport_t;
