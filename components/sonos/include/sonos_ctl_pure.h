#pragma once
// Pure decisions the real sonos_ctl backend needs that do not touch a socket: the x-rincon
// group URI (used to join a player to a coordinator), resolving a player's coordinator ip out
// of a published snapshot, and the delay before a bounded retry. No ESP-IDF — host-tested in
// isolation (test/host/test_sonos_ctl_pure.c).

#include <stddef.h>
#include <stdint.h>
#include <stdbool.h>
#include "sonos_types.h"

// Builds "x-rincon:<uuid>" into out. False (out left unspecified) on overflow.
bool sonos_rincon_uri(const char *uuid, char *out, size_t cap);

// Builds "x-rincon-queue:<uuid>#0" into out: the transport uri for "play the room's own
// queue", once AddURIToQueue has loaded it (sonos_ctl_action.c's saved-queue play sequence).
// False (out left unspecified) on overflow.
bool sonos_rincon_queue_uri(const char *uuid, char *out, size_t cap);

// The lookup behind ctl_state_coordinator_ip, factored out pure so it is host-tested without a
// socket: finds uuid in players[0..count), then that player's coordinator's own ip in the same
// array. NULL when uuid is unknown, or its coordinator is not (a snapshot mid-rescan). Transport
// actions (Play/Pause/SetAVTransportURI) resolve through this; volume/mute stay addressed to
// uuid's own ip directly — see sonos_ctl_action.c for why the two differ.
const char *sonos_ctl_resolve_coordinator_ip(const sonos_player_t *players, size_t count,
                                              const char *uuid);

// Same lookup as sonos_ctl_resolve_coordinator_ip, but returns the coordinator's own uuid
// (a pointer into players[]) instead of its ip — x-rincon-queue needs the uuid, not the ip.
// NULL under the same conditions.
const char *sonos_ctl_resolve_coordinator_uuid(const sonos_player_t *players, size_t count,
                                                const char *uuid);

// The ip transport and position reads for uuid should go to: the coordinator's ip when known
// (built on sonos_ctl_resolve_coordinator_ip above); uuid's own ip when uuid is known but its
// coordinator is not (a snapshot mid-rescan — reading the follower's own state beats reading
// nothing); NULL when uuid itself is unknown. Volume/mute stay addressed to uuid's own ip
// directly, same split as sonos_ctl_action.c.
const char *sonos_ctl_transport_ip(const sonos_player_t *players, size_t count,
                                    const char *uuid);

// Delay in ms before retry attempt `attempt` (1-based: the delay taken
// before the 2nd try, etc). Grows then holds, so a dead speaker surrenders
// in a bounded time instead of hammering the socket.
uint32_t sonos_ctl_retry_delay_ms(int attempt);

// Sentinel total_matches for "the backend never reported a size" (a failed browse, or the stub
// backend's fixed-size fake list) — never a real Browse TotalMatches, so sonos_ctl_has_more()
// can tell it apart from a genuine small list.
#define SONOS_CTL_TOTAL_UNKNOWN UINT32_MAX

// Whether a browse window that started at start_index and returned count items leaves more of
// `kind`'s list unseen. False on an unknown total (SONOS_CTL_TOTAL_UNKNOWN): offering a "next"
// page on a total we never learned would let the UI page forever past a list that never grows.
bool sonos_ctl_has_more(uint32_t start_index, size_t count, uint32_t total_matches);
