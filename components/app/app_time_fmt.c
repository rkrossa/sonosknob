// app_time_fmt.c — see app_time_fmt.h.
#include "app_time_fmt.h"
#include <stdio.h>

static void mss(uint32_t seconds, const char *sign, char *out, size_t cap) {
    snprintf(out, cap, "%s%u.%02u", sign, (unsigned)(seconds / 60), (unsigned)(seconds % 60));
}

void app_time_fmt_elapsed(uint32_t seconds, char *out, size_t cap) {
    mss(seconds, "", out, cap);
}

void app_time_fmt_remaining(uint32_t elapsed_sec, uint32_t duration_sec, char *out, size_t cap) {
    uint32_t remaining = duration_sec > elapsed_sec ? duration_sec - elapsed_sec : 0;
    mss(remaining, "-", out, cap);
}
