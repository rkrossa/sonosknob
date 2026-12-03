#pragma once
// provision — the knob's own WPA2 Wi-Fi AP + a one-page setup server, for when there is nothing
// to join yet. Depends on: esp_wifi (AP mode + scan), esp_http_server, esp_fill_random, nvs,
// net.h. The pure decisions (scan reduce, form parse, page render, password alphabet) live in
// provision_scan_pure / provision_form_pure / provision_page_pure / provision_pw_pure and are
// host-tested; this file is the ESP-IDF glue and is not.
#include <stdbool.h>
#include <stddef.h>
#include "provision_scan_pure.h"
#include "provision_pw_pure.h"
#include "provision_join_pure.h"

// SSID of the knob's own AP while unprovisioned.
#define PROVISION_AP_SSID "Knob-setup"

// The knob's own AP address — the ONLY place any of its four octets are written. Everything
// else (the static netif IP/gateway/netmask, the DHCP pool, the captive-DNS answer,
// PROVISION_AP_URL below) is provision.c deriving from these four macros, never a second
// literal. 10.x rather than 192.168.x: home routers essentially never hand out 10.x, where a
// 192.168.x range (including the esp_netif default, 192.168.4.1) can collide with a network a
// phone already has a route to and gets confused about which one to actually talk to.
#define PROVISION_AP_IP_A 10
#define PROVISION_AP_IP_B 10
#define PROVISION_AP_IP_C 99
#define PROVISION_AP_IP_D 1

#define PROVISION_STR_(x) #x
#define PROVISION_STR(x) PROVISION_STR_(x)
#define PROVISION_AP_IP PROVISION_STR(PROVISION_AP_IP_A) "." PROVISION_STR(PROVISION_AP_IP_B) \
                         "." PROVISION_STR(PROVISION_AP_IP_C) "." PROVISION_STR(PROVISION_AP_IP_D)

// Where the setup page is served, once joined to PROVISION_AP_SSID. The provisioning screen's
// own text (app_screen_provision.c) reads this, not a second copy of the address.
#define PROVISION_AP_URL "http://" PROVISION_AP_IP "/"

// The AP's own WPA2-PSK passphrase (never WPA3 — every phone, not just recent ones, must be
// able to join). Generated once from the hardware RNG the first time provisioning ever runs on
// this device and persisted to NVS (namespace "provision", key "ap_pass" — separate from the
// "wifi" namespace net_forget_credentials() clears: this passphrase is not a household
// credential, it is the knob's own, and forgetting a joined network must not change how someone
// gets back onto this AP). Stable across reboots so a QR someone is mid-scan of never goes
// stale; valid any time this is called, since it is generated lazily on first use rather than
// only inside start_softap(). Never logged.
const char *provision_get_password(void);

// Call once after net_init(): starts the AP + server immediately if net_has_credentials() is
// false, and arms provisioning to start later if the configured network keeps failing to join
// (net_set_join_failing_cb). A no-op if already provisioning.
void provision_init(void);

// True while the AP + setup server are up.
bool provision_is_active(void);

// True between a start request (provision_init()'s own two triggers, or provision_start() below)
// and provision_is_active() going true — the warm scan + AP + httpd bring-up
// (provisioning_start_task) runs on its own task and is not instant. The provisioning screen
// (app_screen_provision.c) reads this to avoid drawing a QR for an AP that is not up yet: while
// this is true and provision_is_active() is still false, it shows a plain "Starting…" state
// instead.
bool provision_is_starting(void);

// Bring the AP + setup server up right now, same call provision_init() makes on its own two
// triggers — idempotent, a no-op if already active or mid-start (provision_init()'s own guard,
// start_provisioning()). STA keeps running alongside it (WIFI_MODE_APSTA, unchanged). The one
// other caller of this is HOME's own "Set up" door (app_nav_door_provision): pressing it is what
// brings the AP up, not the button merely appearing — app_screen.c's tick still owns the
// matching provision_stop() through the one AP-up invariant (app_nav_provision_ap_should_be_up),
// keyed only on APP_SURFACE_PROVISION being current, whichever door got it there.
void provision_start(void);

// True while a phone is associated to the knob's own AP (WIFI_EVENT_AP_STACONNECTED until the
// matching _STADISCONNECTED). Purely informational — the screen's own should-be-up decision
// (app_nav_provision_ap_should_be_up) deliberately does not let this buy the AP an exception: a
// phone mid-form still comes down the moment the surface leaves PROVISION.
bool provision_station_associated(void);

// Tear the AP + server down and hand the radio back to STA alone. Called the moment a POST
// /join[-hidden] is about to attempt a real join (an ESP32 has one radio for both interfaces —
// the AP must come down first so the station is free to follow the target network's own channel
// rather than fight the AP for the one the radio is already on), and on every other path that
// already called this before this feature existed; exposed for a bench override (e.g. a testctl
// verb).
void provision_stop(void);

// Join-in-progress status for the provisioning screen (app_screen_provision.c) — the stages of
// a join as they happen: WAITING (showing the QR — nothing in flight), JOINING (a POST landed,
// ssid set, the AP is already down for the attempt), JOINED (briefly, before the surface leaves
// PROVISION on its own), FAILED (reason set, the AP is back up by the time this is read). One
// writer (the httpd worker's join handlers and the join attempt's own task, behind a mutex), any
// number of readers — the app's tick is the only one today, same seam as provision_is_active()
// and provision_station_associated().
provision_join_status_t provision_get_join_status(void);

// The knob's own on-device network list (README item 4 loop 3): a background task scans and
// caches results while provisioning is active, independent of (and at a slower cadence than) the
// blocking scan a phone's GET / triggers — the display must never block the LVGL lock waiting on
// esp_wifi_scan_start(). Copies up to `cap` entries (provision_scan_reduce's own output: strongest
// first, de-duplicated) into `out` and returns how many; 0 before the first scan has landed.
size_t provision_get_networks(provision_net_t *out, size_t cap);

// Diagnostic verb (testctl "provrender"): exercises root_get's own call chain — fill a
// worst-case (PROVISION_SCAN_MAX max-length, locked) network list and render it through
// provision_page_render() into a real PAGE_BUF_CAP/PSRAM page buffer — without a phone, an AP,
// or a scan, since the fault this proves against is in rendering, not in the network. Lazily
// allocates the page buffer if provisioning has never run this boot (freed by provision_stop()
// same as always; harmless to call before or during real provisioning). Returns the rendered
// length, or 0 on allocation failure.
size_t provision_render_page_for_test(void);
