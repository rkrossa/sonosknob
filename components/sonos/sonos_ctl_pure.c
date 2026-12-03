// Pure helpers behind the real sonos_ctl backend. See sonos_ctl_pure.h.
#include <string.h>
#include "sonos_ctl_pure.h"

#define RINCON_PREFIX "x-rincon:"
#define RINCON_QUEUE_PREFIX "x-rincon-queue:"
#define RINCON_QUEUE_SUFFIX "#0"

bool sonos_rincon_uri(const char *uuid, char *out, size_t cap) {
    size_t prefix_len = strlen(RINCON_PREFIX);
    size_t uuid_len = strlen(uuid);
    if (cap < prefix_len + uuid_len + 1) { return false; }
    memcpy(out, RINCON_PREFIX, prefix_len);
    memcpy(out + prefix_len, uuid, uuid_len);
    out[prefix_len + uuid_len] = '\0';
    return true;
}

bool sonos_rincon_queue_uri(const char *uuid, char *out, size_t cap) {
    size_t prefix_len = strlen(RINCON_QUEUE_PREFIX);
    size_t uuid_len = strlen(uuid);
    size_t suffix_len = strlen(RINCON_QUEUE_SUFFIX);
    if (cap < prefix_len + uuid_len + suffix_len + 1) { return false; }
    memcpy(out, RINCON_QUEUE_PREFIX, prefix_len);
    memcpy(out + prefix_len, uuid, uuid_len);
    memcpy(out + prefix_len + uuid_len, RINCON_QUEUE_SUFFIX, suffix_len);
    out[prefix_len + uuid_len + suffix_len] = '\0';
    return true;
}

// Shared by the ip and uuid lookups below: finds uuid in players[0..count), then that player's
// coordinator's own index in the same array. -1 (not SIZE_MAX, which is itself a valid index
// nowhere near SONOS_MAX_PLAYERS) when uuid is unknown or its coordinator is not.
static long resolve_coordinator_index(const sonos_player_t *players, size_t count,
                                       const char *uuid) {
    for (size_t i = 0; i < count; i++) {
        if (strcmp(players[i].uuid, uuid) != 0) { continue; }
        const char *coordinator = players[i].coordinator;
        for (size_t j = 0; j < count; j++) {
            if (strcmp(players[j].uuid, coordinator) == 0) { return (long)j; }
        }
        return -1;
    }
    return -1;
}

const char *sonos_ctl_resolve_coordinator_ip(const sonos_player_t *players, size_t count,
                                              const char *uuid) {
    long i = resolve_coordinator_index(players, count, uuid);
    return i < 0 ? NULL : players[i].ip;
}

const char *sonos_ctl_resolve_coordinator_uuid(const sonos_player_t *players, size_t count,
                                                const char *uuid) {
    long i = resolve_coordinator_index(players, count, uuid);
    return i < 0 ? NULL : players[i].uuid;
}

const char *sonos_ctl_transport_ip(const sonos_player_t *players, size_t count,
                                    const char *uuid) {
    for (size_t i = 0; i < count; i++) {
        if (strcmp(players[i].uuid, uuid) != 0) { continue; }
        const char *coordinator_ip = sonos_ctl_resolve_coordinator_ip(players, count, uuid);
        return coordinator_ip ? coordinator_ip : players[i].ip;
    }
    return NULL;
}

uint32_t sonos_ctl_retry_delay_ms(int attempt) {
    static const uint32_t k_delays[] = {150, 400, 800};
    size_t n = sizeof(k_delays) / sizeof(k_delays[0]);
    if (attempt < 1) { attempt = 1; }
    size_t idx = (size_t)attempt - 1;
    return k_delays[idx < n ? idx : n - 1];
}

bool sonos_ctl_has_more(uint32_t start_index, size_t count, uint32_t total_matches) {
    if (total_matches == SONOS_CTL_TOTAL_UNKNOWN) { return false; }
    return (uint64_t)start_index + (uint64_t)count < (uint64_t)total_matches;
}
