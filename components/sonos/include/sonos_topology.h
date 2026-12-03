#pragma once
// Parses ZoneGroupTopology#GetZoneGroupState's response into the household's player list: one
// entry per visible zone member, its coordinator, name and ip. The single source of group
// truth — replaces reading each player's own GetMediaInfo. Pure string parsing, no sockets, no
// malloc: host-tested in isolation (test/host/test_sonos_topology.c).

#include "sonos_types.h"

// response_xml is the raw GetZoneGroupStateResponse SOAP body. Its <ZoneGroupState> tag holds
// the whole household as XML text escaped exactly one level (like DIDL's <r:resMD>) — this
// unescapes it into `scratch` before walking it, so scratch must be at least as large as that
// unescaped text; caller owns it (reuse the existing PSRAM response buffer, never a stack
// array: a large household's topology is sizeable).
//
// Fills out[0..cap) with one sonos_player_t per visible ZoneGroupMember — a member whose
// Invisible attribute is "1" (the hidden satellite of a bonded stereo pair) is skipped — each
// stamped with its ip (from its Location URL) and its ZoneGroup's Coordinator as `coordinator`.
// is_pair is true exactly when the member's own element carries a ChannelMapSet attribute (a
// bonded stereo pair); HTSatChanMapSet (a home-theatre Beam/Sub satellite, nested as a
// <Satellite> child rather than a sibling member) does not set it. volume/muted/playing are
// left zero; a later per-player refresh fills those in. Stops at cap.
// Returns the number written, 0 when <ZoneGroupState> is missing or unescaping overflows
// scratch, or no complete ZoneGroup/ZoneGroupMember is found (a malformed payload).
size_t sonos_topology_parse(const char *response_xml, char *scratch, size_t scratch_cap,
                             sonos_player_t *out, size_t cap);
