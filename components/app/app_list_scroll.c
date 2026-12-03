// app_list_scroll.c — see app_list_scroll.h. Pure: no ESP-IDF, no LVGL.
#include "app_list_scroll.h"

size_t app_list_scroll_cursor(size_t cursor, int step, size_t count) {
    if (count == 0) { return 0; }
    long next = (long)cursor + step;
    if (next < 0) { next = 0; }
    if (next > (long)count - 1) { next = (long)count - 1; }
    return (size_t)next;
}

size_t app_list_scroll_offset(size_t cursor, size_t count, size_t visible) {
    if (visible == 0 || count <= visible) { return 0; }
    size_t max_offset = count - visible;
    // Anchor the window so its last row is `cursor` once the cursor has scrolled past the
    // first page; this is the minimal scroll that keeps the cursor inside the window, and it
    // never needs any state beyond the cursor itself.
    size_t offset = (cursor + 1 > visible) ? cursor + 1 - visible : 0;
    return offset > max_offset ? max_offset : offset;
}

bool app_list_scroll_more_above(size_t offset) {
    return offset > 0;
}

bool app_list_scroll_more_below(size_t offset, size_t count, size_t visible) {
    return offset + visible < count;
}

int app_list_scroll_drag_steps(int32_t delta_px, int32_t row_px) {
    if (row_px <= 0) { return 0; }
    return (int)(delta_px / row_px);  // truncates toward zero: a part-row drag counts as none yet
}

size_t app_list_scroll_fetch_order(size_t count, size_t offset, size_t visible, size_t *out,
                                    size_t cap) {
    size_t win_end = offset + visible;
    if (win_end > count) { win_end = count; }
    if (offset > win_end) { offset = win_end; }

    size_t n = 0;
    for (size_t i = offset; i < win_end && n < cap; i++) { out[n++] = i; }
    for (size_t i = 0; i < count && n < cap; i++) {
        if (i >= offset && i < win_end) { continue; }  // already emitted above
        out[n++] = i;
    }
    return n;
}

bool app_list_scroll_row_visible(size_t i, size_t offset, size_t visible) {
    return i >= offset && i - offset < visible;
}
