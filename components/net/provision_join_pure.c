// provision_join_pure.c — see provision_join_pure.h. Pure C, no ESP-IDF includes.
#include "provision_join_pure.h"
#include <string.h>
#include <stdio.h>

static void set_ssid(provision_join_status_t *st, const char *ssid) {
    snprintf(st->ssid, sizeof(st->ssid), "%s", ssid ? ssid : "");
}

provision_join_status_t provision_join_waiting(void) {
    provision_join_status_t st = {0};
    st.state = PROVISION_JOIN_WAITING;
    st.reason = PROVISION_FAIL_NONE;
    return st;
}

provision_join_status_t provision_join_start(const char *ssid) {
    provision_join_status_t st = {0};
    st.state = PROVISION_JOIN_JOINING;
    st.reason = PROVISION_FAIL_NONE;
    set_ssid(&st, ssid);
    return st;
}

provision_join_status_t provision_join_succeed(const char *ssid) {
    provision_join_status_t st = {0};
    st.state = PROVISION_JOIN_JOINED;
    st.reason = PROVISION_FAIL_NONE;
    set_ssid(&st, ssid);
    return st;
}

provision_join_status_t provision_join_fail(const char *ssid, provision_fail_reason_t reason) {
    provision_join_status_t st = {0};
    st.state = PROVISION_JOIN_FAILED;
    st.reason = reason;
    set_ssid(&st, ssid);
    return st;
}

provision_fail_reason_t provision_join_reason_from_wifi(int wifi_disconnect_reason) {
    switch (wifi_disconnect_reason) {
    case 15:   // WIFI_REASON_4WAY_HANDSHAKE_TIMEOUT
    case 202:  // WIFI_REASON_AUTH_FAIL
        return PROVISION_FAIL_WRONG_PASSWORD;
    case 200:  // WIFI_REASON_BEACON_TIMEOUT
    case 201:  // WIFI_REASON_NO_AP_FOUND
    case 210:  // WIFI_REASON_NO_AP_FOUND_W_COMPATIBLE_SECURITY
    case 211:  // WIFI_REASON_NO_AP_FOUND_IN_AUTHMODE_THRESHOLD
    case 212:  // WIFI_REASON_NO_AP_FOUND_IN_RSSI_THRESHOLD
        return PROVISION_FAIL_NOT_FOUND;
    default:
        return PROVISION_FAIL_UNKNOWN;
    }
}

const char *provision_join_headline(const provision_join_status_t *st) {
    switch (st->state) {
    case PROVISION_JOIN_JOINING: return PROVISION_JOIN_TEXT_JOINING;
    case PROVISION_JOIN_JOINED:  return PROVISION_JOIN_TEXT_JOINED;
    case PROVISION_JOIN_FAILED:
        switch (st->reason) {
        case PROVISION_FAIL_WRONG_PASSWORD: return PROVISION_JOIN_TEXT_WRONG_PASSWORD;
        case PROVISION_FAIL_NOT_FOUND:      return PROVISION_JOIN_TEXT_NOT_FOUND;
        case PROVISION_FAIL_NONE:
        case PROVISION_FAIL_UNKNOWN:
        default:                            return PROVISION_JOIN_TEXT_UNKNOWN;
        }
    case PROVISION_JOIN_WAITING:
    default:
        return "";
    }
}

bool provision_join_showing(const provision_join_status_t *st) {
    return st->state != PROVISION_JOIN_WAITING;
}
