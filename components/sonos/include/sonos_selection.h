#pragma once
// Where a selection lands after the list it points into gets replaced — the one rule both the
// HOME ring (room selection, keyed by uuid) and the browse list (row selection, keyed by
// sonos_item_t.id) use, so a reload never silently moves either one. No ESP-IDF, no LVGL —
// host-testable in isolation (test/host/test_sonos_selection.c).

#include <stdbool.h>
#include <stddef.h>

// had_old      - whether there was a selection before the list was replaced. False means a
//                genuinely fresh list (nothing to anchor on): always lands at the top.
// old_id       - the previous selection's identity (a NUL-terminated string within id_cap
//                bytes). Ignored when !had_old.
// old_index    - where that selection sat before. Used only as the fallback anchor when old_id
//                no longer appears in the new list.
// new_ids      - the replacement list's identities, in order, one pointer per row.
// new_count    - how many entries new_ids holds. 0 always yields 0.
// id_cap       - capacity of each identity buffer, for a bounded compare.
//
// Rule: old_id still present (reload-identical, or the list grew) -> its new index, wherever
// that is now. old_id gone but had_old (the list shrank past it) -> old_index clamped into the
// new list, a sane neighbour rather than a jump to the top or an out-of-bounds index. !had_old,
// or new_count == 0 -> 0.
size_t sonos_selection_track(bool had_old, const char *old_id, size_t old_index,
                              const char *const *new_ids, size_t new_count, size_t id_cap);
