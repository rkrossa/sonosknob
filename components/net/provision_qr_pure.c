// provision_qr_pure.c — see provision_qr_pure.h.
#include "provision_qr_pure.h"
#include <string.h>
#include <stdbool.h>

// Appends src to *pos within buf[cap), truncating (not overflowing) if it would not fit, and
// always keeping buf NUL-terminated. Same helper as provision_page_pure.c's own append(); not
// shared only because the two pure modules otherwise have nothing in common to link against.
static void append(char *buf, size_t cap, size_t *pos, const char *src, size_t n) {
    size_t room = (*pos < cap) ? cap - *pos : 0;
    if (room == 0) return;
    if (n >= room) n = room - 1;
    memcpy(buf + *pos, src, n);
    *pos += n;
    buf[*pos < cap ? *pos : cap - 1] = '\0';
}

static bool needs_escape(char c) {
    return c == '\\' || c == ';' || c == ',' || c == '"' || c == ':';
}

static void append_escaped(char *buf, size_t cap, size_t *pos, const char *s) {
    for (const char *p = s; s && *p != '\0'; p++) {
        if (needs_escape(*p)) append(buf, cap, pos, "\\", 1);
        append(buf, cap, pos, p, 1);
    }
}

size_t provision_qr_join_string(const char *ssid, const char *pass, char *out, size_t cap) {
    if (cap == 0) return 0;
    size_t pos = 0;
    append(out, cap, &pos, "WIFI:T:WPA;S:", strlen("WIFI:T:WPA;S:"));
    append_escaped(out, cap, &pos, ssid);
    append(out, cap, &pos, ";P:", 3);
    append_escaped(out, cap, &pos, pass);
    append(out, cap, &pos, ";;", 2);
    return pos;
}
