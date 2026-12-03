// Parses ZoneGroupTopology#GetZoneGroupState. See sonos_topology.h for the contract.
#include <stdio.h>
#include <string.h>
#include "sonos_topology.h"
#include "sonos_didl.h"
#include "sonos_str.h"

// Pulls the bare host out of a Location URL, e.g.
// "http://203.0.113.11:1400/xml/device_description.xml" -> "203.0.113.11".
static bool location_ip(const char *location, char *out, size_t cap) {
    static const char prefix[] = "http://";
    size_t plen = sizeof(prefix) - 1;
    if (strncmp(location, prefix, plen) != 0) { return false; }
    const char *host = location + plen;
    size_t len = strcspn(host, ":/");
    if (len == 0) { return false; }
    return sonos_copy_bounded(host, len, out, cap);
}

// Fills one player from a <ZoneGroupMember .../> element's attribute span
// [member_start, open_end), tagged with its group's coordinator. False (out left unspecified)
// when a required attribute is missing or does not fit — the caller then skips this member.
static bool parse_member(const char *member_start, const char *open_end,
                          const char *coordinator, sonos_player_t *out) {
    char invisible[4];
    if (sonos_xml_extract_attr(member_start, open_end, "Invisible", invisible, sizeof(invisible))
        && invisible[0] == '1') {
        return false;  // the hidden satellite of a bonded stereo pair: not a zone of its own
    }

    char location[SONOS_URI_LEN];
    bool ok = sonos_xml_extract_attr(member_start, open_end, "UUID", out->uuid, sizeof(out->uuid))
        && sonos_xml_extract_attr(member_start, open_end, "ZoneName", out->name, sizeof(out->name))
        && sonos_xml_extract_attr(member_start, open_end, "Location", location, sizeof(location))
        && location_ip(location, out->ip, sizeof(out->ip));
    if (!ok) { return false; }

    char channel_map[SONOS_URI_LEN];
    out->is_pair = sonos_xml_extract_attr(member_start, open_end, "ChannelMapSet", channel_map,
                                           sizeof(channel_map));

    snprintf(out->coordinator, sizeof(out->coordinator), "%s", coordinator);
    out->volume = 0;
    out->volume_known = false;
    out->muted = false;
    out->muted_known = false;
    out->playing = false;
    out->transport_known = false;
    out->track_title[0] = '\0';
    out->track_artist[0] = '\0';
    out->elapsed_sec = 0;
    out->duration_sec = 0;
    out->track_known = false;
    return true;
}

// Walks every <ZoneGroupMember> strictly within [group_start, group_end) — the body of one
// <ZoneGroup> — appending visible members to out. Returns the number appended.
static size_t parse_group_members(const char *group_start, const char *group_end,
                                   const char *coordinator, sonos_player_t *out, size_t cap) {
    size_t n = 0;
    const char *p = group_start;
    while (n < cap) {
        const char *open_end, *end;
        const char *start = sonos_xml_find_element(p, "ZoneGroupMember", &open_end, &end);
        if (start == NULL || start >= group_end) { break; }
        if (parse_member(start, open_end, coordinator, &out[n])) { n++; }
        p = end;
    }
    return n;
}

size_t sonos_topology_parse(const char *response_xml, char *scratch, size_t scratch_cap,
                             sonos_player_t *out, size_t cap) {
    if (!sonos_xml_extract_tag(response_xml, "ZoneGroupState", scratch, scratch_cap)) {
        return 0;
    }

    size_t n = 0;
    const char *p = scratch;
    while (n < cap) {
        const char *group_open_end, *group_end;
        const char *group_start = sonos_xml_find_element(p, "ZoneGroup", &group_open_end, &group_end);
        if (group_start == NULL) { break; }

        char coordinator[SONOS_UUID_LEN];
        if (sonos_xml_extract_attr(group_start, group_open_end, "Coordinator", coordinator,
                                    sizeof(coordinator))) {
            n += parse_group_members(group_open_end, group_end, coordinator, &out[n], cap - n);
        }
        p = group_end;
    }
    return n;
}
