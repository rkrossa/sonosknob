#pragma once
// provision_scan_pure — turn a raw Wi-Fi scan into the list a phone should see. No ESP-IDF
// includes; host-tested in test/host/test_provision_scan.c. The glue in provision.c converts
// wifi_ap_record_t into provision_net_t and calls provision_scan_reduce().
#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>

#define PROVISION_SSID_CAP 33   // 32 + NUL, matches wifi_ap_record_t.ssid
#define PROVISION_SCAN_MAX 24   // ample for a household's neighbourhood; caps the page size

// A household routinely gives its 2.4 and 5 GHz radios the same SSID; the knob can only ever
// join one, so the two must stay two rows. PROVISION_BAND_UNKNOWN is honest rather than a
// guess — provision_band_from_channel() returns it for any channel number it was not taught
// (6 GHz on a future board, say), rather than silently calling it 2.4 or 5 GHz.
typedef enum {
    PROVISION_BAND_2_4GHZ,
    PROVISION_BAND_5GHZ,
    PROVISION_BAND_UNKNOWN,
} provision_band_t;

typedef struct {
    char   ssid[PROVISION_SSID_CAP];
    int8_t rssi;     // dBm; less negative is stronger
    bool   secure;   // false only for an open AP (no password asked)
    provision_band_t band;
} provision_net_t;

// wifi_ap_record_t carries no band field in this ESP-IDF version — only the 802.11 channel
// number (`primary`) — so this is the one place that maps channel to band: 1-14 is 2.4 GHz,
// 36-165 is 5 GHz (the ranges ESP-IDF's scan can actually return), anything else unknown.
provision_band_t provision_band_from_channel(uint8_t channel);

// Reduce a raw scan to one entry per (SSID, band) pair (empties dropped, the strongest signal
// kept when a pair appears more than once), sorted strongest-first. Writes at most out_cap
// entries into out[] and returns how many. A raw entry with ssid[0] == '\0' (a hidden network's
// empty broadcast) is dropped, not shown as a nameless row. Two bands sharing one SSID are two
// rows — the knob can only join one radio, so folding them into one would hide which one a tap
// actually picks.
size_t provision_scan_reduce(const provision_net_t *raw, size_t raw_count,
                             provision_net_t *out, size_t out_cap);

// Whether the background network list should run another scan right now. A scan takes the
// knob's one radio off-channel for its whole duration; running it while a phone is already
// associated to the AP is what drops that association. False while any station is associated.
bool provision_scan_should_run(bool sta_associated);
