#pragma once
// provision_captive_pure — which HTTP paths are the knob's own real routes vs. everything else,
// for the captive-portal redirect in provision.c. No ESP-IDF includes; host-tested in
// test/host/test_provision_captive.c.
#include <stdbool.h>
#include <stddef.h>

// Exact GET paths known captive-portal probes fetch to decide whether a network has internet
// access (iOS hotspot-detect, Android generate_204, Windows NCSI, ...). The precise path varies
// between OS versions, so provision.c registers exact handlers for these as a fast path and
// relies on its catch-all 404 handler — which redirects everything unregistered the same way —
// for anything not on this list.
extern const char *const PROVISION_PROBE_PATHS[];
extern const size_t PROVISION_PROBE_PATHS_COUNT;

// True only for the knob's own real routes ("/", "/join", "/join-hidden", "/rescan"): these,
// and only these, must be served normally. A known probe path or anything unrecognized is
// false — provision.c redirects it to "/" instead of serving or 404-ing it for real.
bool provision_is_real_route(const char *uri);
