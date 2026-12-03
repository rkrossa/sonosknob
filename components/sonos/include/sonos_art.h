#pragma once
// Turns a stored albumArtURI (sonos_item_t.art_uri / sonos_player_t.track_art_uri) into one
// absolute url a fetch can open. Pure: no sockets, no malloc — both the Musik rows and Now
// playing call this instead of each re-deriving the same rule.

#include <stdbool.h>
#include <stddef.h>
#include "sonos_types.h"

// "http://" (7) + an IPv4 address (SONOS_IP_LEN-1) + ":1400" (5) + art_uri's own bound, the
// longest shape this ever has to hold.
#define SONOS_ART_URL_LEN (SONOS_ART_URI_LEN + 7 + (SONOS_IP_LEN - 1) + 5)

// Real captures carry a host-relative path (e.g. "/getaa?u=...&v=1199"): resolved against
// player_ip's own port 1400, the same port every other control-point request already uses. A
// uri that already starts "http://" or "https://" (no shape seen in any capture so far, but
// nothing rules a service out) is copied through unchanged instead of double-prefixed.
//
// False, writing nothing to out, when art_uri is empty, player_ip is empty, or the resolved
// url would not fit cap — never a truncated url that would fetch the wrong thing.
bool sonos_art_url(const char *art_uri, const char *player_ip, char *out, size_t cap);
