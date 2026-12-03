#pragma once
// provision_join_pure — the provisioning screen's join-progress state machine and the fixed
// vocabulary of state lines it shows (app_screen_provision.c, in place of the QR while a join
// is in flight). No ESP-IDF includes; host-tested in test/host/test_provision_join.c.
//
// provision.c is the only writer: a POST /join[-hidden] landing moves WAITING -> JOINING, the
// join attempt's own result moves it to JOINED or FAILED, and either a fresh POST or provision.c's
// own display-window timer moves it back to WAITING. The app's tick is the only reader, through
// provision_get_join_status() (provision.h) — same seam as provision_is_active() and
// provision_station_associated(). This module owns no timer, task or lock of its own; provision.c
// holds the one instance behind a mutex, since the writer runs on the httpd worker / its own join
// task and the reader runs on the app's tick.
#include <stdbool.h>
#include <stddef.h>
#include "provision_scan_pure.h"   // PROVISION_SSID_CAP

typedef enum {
    PROVISION_JOIN_WAITING,  // nothing in flight — the QR is what's on screen, not this module
    PROVISION_JOIN_JOINING,  // a POST landed; the join attempt (net_wifi_join() et al.) is running
    PROVISION_JOIN_JOINED,   // briefly, before the surface leaves PROVISION on its own
    PROVISION_JOIN_FAILED,   // reason set; reverts to WAITING on its own, or sooner if another
                             // POST lands first
} provision_join_state_t;

// Categories, not the raw esp_wifi reason code, so a wrong password reads as a wrong password
// everywhere this is shown rather than "reason 15" in one place and "reason 202" in another.
typedef enum {
    PROVISION_FAIL_NONE,             // state != FAILED
    PROVISION_FAIL_WRONG_PASSWORD,
    PROVISION_FAIL_NOT_FOUND,        // the network never answered — out of range or off the air
    PROVISION_FAIL_UNKNOWN,          // anything else — still plain words, never a raw code
} provision_fail_reason_t;

typedef struct {
    provision_join_state_t  state;
    char                    ssid[PROVISION_SSID_CAP];  // set for JOINING/JOINED/FAILED, empty
                                                        // for WAITING
    provision_fail_reason_t reason;                     // set for FAILED only
} provision_join_status_t;

// esp_wifi's wifi_err_reason_t values, passed as a plain int so this header stays free of
// esp_wifi includes (see net.h's net_last_disconnect_reason()). 15 (four-way handshake timeout)
// and 202 (AUTH_FAIL) are the two esp-idf reports for credentials the AP itself rejected — a
// wrong password is overwhelmingly the real-world cause of either, so that's what the screen
// says rather than "reason 15". 200 (beacon timeout) and 201/210-212 (NO_AP_FOUND and its
// authmode/RSSI-threshold variants) mean the SSID never answered at all. Anything else,
// including 0 (no disconnect event was ever seen — net_wait_connected() simply timed out),
// is honestly unknown rather than guessed at.
provision_fail_reason_t provision_join_reason_from_wifi(int wifi_disconnect_reason);

// The transitions provision.c drives this with. Pure: no global state, no I/O.
provision_join_status_t provision_join_waiting(void);
provision_join_status_t provision_join_start(const char *ssid);
provision_join_status_t provision_join_succeed(const char *ssid);
provision_join_status_t provision_join_fail(const char *ssid, provision_fail_reason_t reason);

// Every headline provision_join_headline() can ever return — a fixed, known-in-advance
// vocabulary (so the safe-circle guard, test/host/test_provision_safe_circle.c, can check the
// widest of them against the 170 px safe circle, not a runtime value). ASCII only: no glyph
// outside 0x20-0x7E/0x00C0-0x00FF is guaranteed by the generated fonts (see CLAUDE.md), so this
// spells out "..." rather than the single "…" character.
#define PROVISION_JOIN_TEXT_JOINING        "Joining..."
#define PROVISION_JOIN_TEXT_JOINED         "Joined"
#define PROVISION_JOIN_TEXT_WRONG_PASSWORD "Wrong password"
#define PROVISION_JOIN_TEXT_NOT_FOUND      "Network not found"
#define PROVISION_JOIN_TEXT_UNKNOWN        "Couldn't join"

// The state word app_screen_provision.c shows on the line the QR used to occupy, alongside
// `st->ssid` on its own line below. Returns "" for WAITING — that state shows the QR instead.
const char *provision_join_headline(const provision_join_status_t *st);

// Whether the provisioning surface has something of its own to show, independent of whether the
// AP is physically up: true for every state except WAITING. app_screen.c's tick ORs this with
// provision_is_active() so the screen survives the AP coming down mid-attempt (freeing the radio
// to follow the target network's channel — see provision.c's join_attempt_task) and the brief
// JOINED window right after a success, when the AP is already down for good.
bool provision_join_showing(const provision_join_status_t *st);
