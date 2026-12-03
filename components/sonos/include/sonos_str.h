#pragma once
// The one bounded-copy used by every pure Sonos module. Header-only, so each
// host test can still build from a single .c file.

#include <stdbool.h>
#include <stddef.h>
#include <string.h>

// Copies len bytes of ptr into out as a NUL-terminated string. Returns false
// and writes nothing when out cannot hold len plus the NUL: callers get an
// explicit failure rather than a silently truncated field.
static inline bool sonos_copy_bounded(const char *ptr, size_t len, char *out, size_t cap) {
    if (cap == 0 || len > cap - 1) { return false; }
    memcpy(out, ptr, len);
    out[len] = '\0';
    return true;
}
