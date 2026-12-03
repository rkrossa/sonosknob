#pragma once
// Sonos discovery over SSDP (UDP multicast to 239.255.255.250:1900).
// Pure string in / struct out: no sockets here, the net layer owns the UDP socket.

#include "sonos_types.h"

#define SONOS_SSDP_ST "urn:schemas-upnp-org:device:ZonePlayer:1"

// One parsed SSDP response from a candidate Sonos player.
typedef struct {
    char location[SONOS_URI_LEN];  // LOCATION header value (device description URL)
    char uuid[SONOS_UUID_LEN];     // "RINCON_..." taken out of the USN header
    char ip[SONOS_IP_LEN];         // sender IP, passed in by the caller
} sonos_ssdp_response_t;

// Builds the M-SEARCH request body for SONOS_SSDP_ST into buf.
// Returns the written length (excluding the terminating NUL), or -1 if buf
// is too small; buf is left unmodified (not truncated) on overflow.
int sonos_ssdp_build_msearch(char *buf, size_t cap);

// Parses one raw SSDP response (headers separated by "\r\n") into *out,
// stamping sender_ip into out->ip. Accepts both an M-SEARCH reply (device type
// in ST) and an ssdp:alive NOTIFY (device type in NT).
// Returns false, leaving *out unspecified,
// when: the response is not a Sonos ZonePlayer (ST/NT lacks "ZonePlayer"),
// LOCATION or USN is missing, USN has no "RINCON_" id, or any field would
// overflow its destination buffer.
bool sonos_ssdp_parse_response(const char *raw, const char *sender_ip,
                                sonos_ssdp_response_t *out);
