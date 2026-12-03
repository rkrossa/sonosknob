#include "sonos_selection.h"
#include <string.h>

size_t sonos_selection_track(bool had_old, const char *old_id, size_t old_index,
                              const char *const *new_ids, size_t new_count, size_t id_cap) {
    if (new_count == 0) { return 0; }
    if (!had_old) { return 0; }

    for (size_t i = 0; i < new_count; i++) {
        if (0 == strncmp(old_id, new_ids[i], id_cap)) { return i; }
    }
    return old_index < new_count ? old_index : new_count - 1;
}
