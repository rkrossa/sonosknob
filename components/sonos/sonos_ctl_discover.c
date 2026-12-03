// Discovery sweep: SSDP M-SEARCH finds one player to ask, ZoneGroupTopology#GetZoneGroupState
// on it builds the whole household (names, ips, groups, bonded-pair satellites filtered out),
// then a per-player state refresh. Runs on the worker task; CTL_CMD_DISCOVER dispatches here.
// See sonos_ctl_priv.h.
#include "sonos_ctl_priv.h"
#include "sonos_ctl_pure.h"
#include "sonos_soap.h"
#include "sonos_topology.h"
#include "esp_log.h"
#include "esp_attr.h"
#include <string.h>

static const char *TAG = "sonos_ctl_discover";

#define SSDP_WINDOW_MS 2000  // collect replies for ~2 s: the brief's own figure

// Off the task stack: a dozen SSDP replies plus a dozen players is a few KB,
// small enough for internal RAM but still "reused, never stack-local".
EXT_RAM_BSS_ATTR static sonos_ssdp_response_t s_replies[SONOS_MAX_PLAYERS];
EXT_RAM_BSS_ATTR static sonos_player_t s_players[SONOS_MAX_PLAYERS];

// <ZoneGroupState>'s content unescaped into here before being walked — a second PSRAM buffer
// the size of a SOAP response, same convention as sonos_ctl_browse.c's s_result_xml, never a
// task-local array.
EXT_RAM_BSS_ATTR static char s_topology_xml[CTL_HTTP_BUF_LEN];

void ctl_discover_run(void) {
    size_t n_replies = ctl_ssdp_search(s_replies, SONOS_MAX_PLAYERS, SSDP_WINDOW_MS);
    const char *ask_ip = n_replies > 0 ? s_replies[0].ip : ctl_state_any_player_ip();

    // One lossy sweep (a Wi-Fi hiccup, a busy AP) must not empty a list that
    // was right a moment ago. Nothing found with nothing known stays a valid
    // empty result.
    if (ask_ip == NULL) {
        if (n_replies == 0) {
            ESP_LOGW(TAG, "discovery: no SSDP replies and nothing known yet");
        }
        return;
    }

    int built = sonos_soap_get_zone_group_state(CTL_SOAP_OUT);
    if (!ctl_soap_send(ask_ip, built, CTL_SOAP_MAX_ATTEMPTS)) {
        ESP_LOGW(TAG, "discovery: GetZoneGroupState failed against %s, keeping previous snapshot",
                 ask_ip);
        return;
    }

    size_t n_players = sonos_topology_parse(g_ctl_http_buf, s_topology_xml,
                                             sizeof(s_topology_xml), s_players, SONOS_MAX_PLAYERS);
    if (n_players == 0) {
        ESP_LOGW(TAG, "discovery: %s's GetZoneGroupState did not parse, keeping previous snapshot",
                 ask_ip);
        return;
    }

    // Publish names/ips/groups before the slow part: the list is on screen
    // right away instead of after every player's three SOAP reads.
    ctl_state_publish_players(s_players, n_players);

    size_t n_live = 0;
    for (size_t i = 0; i < n_players; i++) {
        const char *transport_ip = sonos_ctl_transport_ip(s_players, n_players, s_players[i].uuid);
        if (ctl_refresh_player(&s_players[i], transport_ip)) { n_live++; }
        else { ESP_LOGW(TAG, "%s: refresh failed, keeping defaults", s_players[i].uuid); }
        // One line per player naming its group: makes a follower vs. coordinator visible on the
        // serial log without needing to touch a speaker to find out.
        ESP_LOGI(TAG, "  %-16s %-16s ip=%-15s coordinator=%s", s_players[i].name,
                 s_players[i].uuid, s_players[i].ip, s_players[i].coordinator);
    }

    ESP_LOGI(TAG, "discovery: %u player(s), %u refreshed (asked %s)", (unsigned)n_players,
             (unsigned)n_live, ask_ip);
    ctl_state_publish_players(s_players, n_players);
}

// Read-only diagnostic: the same GetZoneGroupState request above sends, but published verbatim
// instead of parsed — see components/testctl's "rawtopo" verb and sonos_ctl_priv.h.
void ctl_dump_topology_run(void) {
    const char *ip = ctl_state_any_player_ip();
    if (!ip) {
        ESP_LOGW(TAG, "dump_topology: no known player to ask");
        ctl_state_publish_dump_topology("", 0, false);
        return;
    }

    int built = sonos_soap_get_zone_group_state(CTL_SOAP_OUT);
    if (!ctl_soap_send(ip, built, CTL_SOAP_MAX_ATTEMPTS)) {
        ctl_state_publish_dump_topology("", 0, false);
        return;
    }

    size_t len = strlen(g_ctl_http_buf);
    if (len >= CTL_DUMP_TOPO_CAP) { len = CTL_DUMP_TOPO_CAP - 1; }
    ctl_state_publish_dump_topology(g_ctl_http_buf, len, true);
}
