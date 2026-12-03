// provision_scan_pure.c — see provision_scan_pure.h.
#include "provision_scan_pure.h"
#include <string.h>

provision_band_t provision_band_from_channel(uint8_t channel) {
    if (channel >= 1 && channel <= 14) return PROVISION_BAND_2_4GHZ;
    if (channel >= 36 && channel <= 165) return PROVISION_BAND_5GHZ;
    return PROVISION_BAND_UNKNOWN;
}

size_t provision_scan_reduce(const provision_net_t *raw, size_t raw_count,
                             provision_net_t *out, size_t out_cap) {
    size_t n = 0;
    for (size_t i = 0; i < raw_count && raw; i++) {
        if (raw[i].ssid[0] == '\0') continue;   // hidden network's empty broadcast: not a row

        size_t existing = n;   // index of an already-kept (SSID, band) entry, if any
        for (size_t j = 0; j < n; j++) {
            if (out[j].band == raw[i].band &&
                strncmp(out[j].ssid, raw[i].ssid, sizeof(out[j].ssid)) == 0) { existing = j; break; }
        }
        if (existing < n) {
            if (raw[i].rssi > out[existing].rssi) out[existing] = raw[i];   // keep the strongest
            continue;
        }
        if (n < out_cap) out[n++] = raw[i];
    }

    // Strongest first (descending rssi). n is small (a household's neighbourhood); insertion
    // sort is simplest and plenty fast.
    for (size_t i = 1; i < n; i++) {
        provision_net_t key = out[i];
        size_t j = i;
        while (j > 0 && out[j - 1].rssi < key.rssi) { out[j] = out[j - 1]; j--; }
        out[j] = key;
    }
    return n;
}

bool provision_scan_should_run(bool sta_associated) {
    return !sta_associated;
}
