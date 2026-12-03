#pragma once
// net — Wi-Fi station + a small HTTP client that is honest about memory. Depends on: esp_wifi,
// esp_http_client, mbedtls (cert bundle), nvs_flash. Every function is blocking and must be
// called from your own task — never from an LVGL callback (the UI would freeze for seconds).
#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>

// ------------------------------------------------------------------ Wi-Fi --

// Start Wi-Fi STA with credentials from NVS (saved by net_wifi_join), if any, and keep
// reconnecting in the background. Returns immediately; poll net_is_connected().
void net_init(void);

// True once the station has an IP.
bool net_is_connected(void);

// Block until connected or `timeout_ms` elapses; true when connected.
bool net_wait_connected(uint32_t timeout_ms);

// Current AP signal strength in dBm (0 if not connected).
int net_rssi(void);

// Switch to another network: reconfigures the driver, reconnects, persists the credentials to NVS
// (namespace "wifi") for the next boot. The result is observable via net_is_connected() over the
// following seconds. Never logs the password.
bool net_wifi_join(const char *ssid, const char *pass);

// Join a network that answers no probe (so it never appears in a scan): same persistence and
// reconnect as net_wifi_join, but two fields esp_wifi needs set by hand because there is no scan
// record to read them from —
//   - scan_method: WIFI_ALL_CHANNEL_SCAN rather than the (default) WIFI_FAST_SCAN. Either finds
//     a hidden AP the same way — esp_wifi_connect()'s internal scan always sends a directed probe
//     for the configured SSID, which a hidden AP does answer, independent of scan_method
//     (ESP-IDF's "Scan for Specific AP on All Channels"). FAST_SCAN only risks stopping at the
//     first match if more than one AP answers that SSID; ALL_CHANNEL_SCAN is the conservative
//     choice for credentials typed by hand rather than picked off a scan record naming one AP.
//   - threshold.authmode: the visible join leaves this at its zero value and lets the driver
//     infer WPA2 vs. open from whether a password was given (esp_wifi_types_generic.h's own
//     documented behaviour) — fine when the scan already reported the real security. A hand-typed
//     hidden network has no such record, so `open` sets the threshold explicitly instead of
//     trusting that inference, which is undefined for anything the owner might pick that is not
//     a plain WPA2 passphrase.
// bssid_set stays false either way (matches by SSID, not a specific AP's MAC) — unchanged from
// the visible path, already correct for a hidden network too.
bool net_wifi_join_hidden(const char *ssid, const char *pass, bool open);

// A softAP cannot afford the station's modem-sleep power save (net_init's own WIFI_PS_MIN_MODEM,
// README item 5): sleeping between receive windows delays the AP's response to an association or
// probe in progress, which is what a phone reports as "cannot join". provision.c calls this true
// for as long as its AP is up and false the moment it tears it back down; nothing else should
// touch esp_wifi_set_ps so there is one owner of the current mode. Also resumes the station's
// normal forever-retry policy on the way back to false, undoing whatever the join-failing path
// (net.c's own WIFI_EVENT_STA_DISCONNECTED handler) suspended while the AP was up.
void net_wifi_set_ap_active(bool ap_active);

// True once net_init() had an SSID to try at all — NVS, from a prior net_wifi_join, is the only
// source. False means there is nothing to join; provisioning should start immediately rather than
// waiting to see it fail.
bool net_has_credentials(void);

// Deletes the stored Wi-Fi credentials (NVS namespace "wifi", keys "ssid"/"pass" — the only two
// save_creds() ever writes there) so the next boot has none and provisioning starts fresh. Leaves
// every other NVS namespace (the battery drain log, the remembered room, ...) untouched. Does not
// itself reboot or disconnect the current session.
void net_forget_credentials(void);

// Consecutive disconnects without an intervening IP_EVENT_STA_GOT_IP before the current network
// is judged "not working" (net.c itself has no cap otherwise — it reconnects forever).
#define NET_JOIN_FAIL_THRESHOLD 3

// Fires once from the Wi-Fi event handler when NET_JOIN_FAIL_THRESHOLD disconnects in a row
// never reach an IP. Re-armed by the next net_wifi_join() or a successful connection. Runs on
// the event loop task: keep it short and non-blocking.
typedef void (*net_join_failing_cb_t)(void);
void net_set_join_failing_cb(net_join_failing_cb_t cb);

// The reason the station last disconnected — a wifi_err_reason_t value, passed back as a plain
// int so this header needs no esp_wifi include. 0 if no WIFI_EVENT_STA_DISCONNECTED has been
// seen since the most recent net_wifi_join()/net_wifi_join_hidden() call: both clear this before
// reconnecting, so a stale reason from the previous network is never misread as this attempt's.
// provision.c's join handlers read this once net_wait_connected() gives up, turning a failed
// join into plain words (provision_join_pure.h) instead of a bare number.
int net_last_disconnect_reason(void);

// ------------------------------------------------------------------- HTTP --

// GET `url` into buf[cap] (NUL-terminated). Returns the HTTP status, or -1 on transport failure
// AND when the body did not fit: the overflow is logged with both sizes and buf holds only the
// part that fitted, so do not parse it. 8 s timeout. Good for small JSON; never for a file.
int net_http_get(const char *url, char *buf, size_t cap);

// Same GET, for a binary body (e.g. album art JPEG) that may contain any byte including 0x00 —
// buf is NOT a C string, so the exact length actually received is written to *out_len instead of
// being left for strlen() to guess wrong. Same truncation/timeout contract as net_http_get
// otherwise. *out_len is left at 0 on any failure.
int net_http_get_bin(const char *url, uint8_t *buf, size_t cap, size_t *out_len);
