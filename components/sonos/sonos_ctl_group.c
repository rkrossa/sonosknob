// Group membership: join sets the follower's AVTransport to the
// coordinator's x-rincon uri; leave asks the player to stand alone again.
// Both are addressed to the player whose membership changes, never to the
// coordinator. See sonos_ctl_priv.h and sonos_ctl.h's join/leave contract.
#include "sonos_ctl_priv.h"
#include "sonos_ctl_pure.h"
#include "sonos_soap.h"
#include "esp_log.h"

static const char *TAG = "sonos_ctl_group";

void ctl_group_join(const char *uuid, const char *coordinator_uuid) {
    const char *ip = ctl_state_player_ip(uuid);
    if (!ip) { ESP_LOGW(TAG, "join: unknown player %s", uuid); return; }

    char rincon_uri[SONOS_URI_LEN];
    if (!sonos_rincon_uri(coordinator_uuid, rincon_uri, sizeof(rincon_uri))) {
        ESP_LOGE(TAG, "join: x-rincon uri did not fit for %s", coordinator_uuid);
        return;
    }
    ctl_soap_send(ip, sonos_soap_set_av_transport_uri(rincon_uri, "", CTL_SOAP_OUT),
                  CTL_SOAP_MAX_ATTEMPTS);
}

void ctl_group_leave(const char *uuid) {
    const char *ip = ctl_state_player_ip(uuid);
    if (!ip) { ESP_LOGW(TAG, "leave: unknown player %s", uuid); return; }
    ctl_soap_send(ip, sonos_soap_become_coordinator(CTL_SOAP_OUT), CTL_SOAP_MAX_ATTEMPTS);
}
