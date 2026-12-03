// provision_captive_pure.c — see provision_captive_pure.h.
#include "provision_captive_pure.h"
#include <string.h>

static const char *const k_real_routes[] = { "/", "/join", "/join-hidden", "/rescan" };
#define K_REAL_ROUTES_COUNT (sizeof(k_real_routes) / sizeof(k_real_routes[0]))

const char *const PROVISION_PROBE_PATHS[] = {
    "/hotspot-detect.html",          // iOS/macOS
    "/library/test/success.html",    // older iOS/macOS
    "/generate_204",                 // Android
    "/gen_204",                      // Android (older)
    "/ncsi.txt",                     // Windows NCSI
    "/connecttest.txt",              // Windows NCSI companion check
};
const size_t PROVISION_PROBE_PATHS_COUNT =
    sizeof(PROVISION_PROBE_PATHS) / sizeof(PROVISION_PROBE_PATHS[0]);

bool provision_is_real_route(const char *uri) {
    if (!uri) return false;
    for (size_t i = 0; i < K_REAL_ROUTES_COUNT; i++) {
        if (strcmp(uri, k_real_routes[i]) == 0) return true;
    }
    return false;
}
