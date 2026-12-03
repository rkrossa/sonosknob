// power_drain.c — see power_drain.h. Pure: no ESP-IDF, no LVGL.
#include "power_drain.h"

power_drain_record_t power_drain_make(uint32_t uptime_ms, int mv, bool on_cable) {
    uint16_t clamped = 0;
    if (mv > 0) {
        clamped = (mv > (int)POWER_DRAIN_MV_MAX) ? POWER_DRAIN_MV_MAX : (uint16_t)mv;
    }
    power_drain_record_t rec = {
        .uptime_ms = uptime_ms,
        .mv = clamped,
        .flags = on_cable ? POWER_DRAIN_FLAG_ON_CABLE : 0u,
    };
    return rec;
}

bool power_drain_on_cable(const power_drain_record_t *rec) {
    return (rec->flags & POWER_DRAIN_FLAG_ON_CABLE) != 0u;
}

// Byte-explicit rather than a struct copy: this layout is read back by scripts/testctl.py and
// outlives any compiler's padding or endianness.
void power_drain_encode(const power_drain_record_t *rec, uint8_t out[POWER_DRAIN_RECORD_BYTES]) {
    out[0] = (uint8_t)(rec->uptime_ms);
    out[1] = (uint8_t)(rec->uptime_ms >> 8);
    out[2] = (uint8_t)(rec->uptime_ms >> 16);
    out[3] = (uint8_t)(rec->uptime_ms >> 24);
    out[4] = (uint8_t)(rec->mv);
    out[5] = (uint8_t)(rec->mv >> 8);
    out[6] = (uint8_t)(rec->flags);
    out[7] = (uint8_t)(rec->flags >> 8);
}

bool power_drain_record_is_erased(const uint8_t in[POWER_DRAIN_RECORD_BYTES]) {
    for (size_t i = 0; i < POWER_DRAIN_RECORD_BYTES; i++) {
        if (in[i] != 0xFFu) { return false; }
    }
    return true;
}

bool power_drain_decode(const uint8_t in[POWER_DRAIN_RECORD_BYTES], power_drain_record_t *out) {
    if (power_drain_record_is_erased(in)) { return false; }
    uint16_t mv = (uint16_t)((uint16_t)in[4] | ((uint16_t)in[5] << 8));
    if (mv > POWER_DRAIN_MV_MAX) { return false; }   // torn mid-write: see POWER_DRAIN_MV_MAX
    out->uptime_ms = (uint32_t)in[0] | ((uint32_t)in[1] << 8) |
                     ((uint32_t)in[2] << 16) | ((uint32_t)in[3] << 24);
    out->mv = mv;
    out->flags = (uint16_t)((uint16_t)in[6] | ((uint16_t)in[7] << 8));
    return true;
}

bool power_drain_cadence_tick(power_drain_cadence_t *cadence, uint32_t elapsed_ms) {
    cadence->ms_since_sample += elapsed_ms;
    if (cadence->ms_since_sample < POWER_DRAIN_SAMPLE_MS) { return false; }
    // Reset rather than subtract: a tick long enough to cover several slots owes no backlog.
    cadence->ms_since_sample = 0;
    return true;
}

bool power_drain_should_record(bool armed, uint32_t records_written) {
    return armed && records_written < POWER_DRAIN_CAPACITY;
}

bool power_drain_inhibit_idle(bool armed, bool on_cable) {
    return armed && !on_cable;
}

uint32_t power_drain_find_cursor(uint32_t capacity, bool (*is_erased)(uint32_t index, void *ctx),
                                 void *ctx) {
    uint32_t lo = 0, hi = capacity;
    while (lo < hi) {
        uint32_t mid = lo + (hi - lo) / 2;
        if (is_erased(mid, ctx)) { hi = mid; } else { lo = mid + 1; }
    }
    return lo;
}
