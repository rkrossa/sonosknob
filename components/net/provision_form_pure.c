// provision_form_pure.c — see provision_form_pure.h.
#include "provision_form_pure.h"
#include <string.h>

static int hex_nibble(char c) {
    if (c >= '0' && c <= '9') return c - '0';
    if (c >= 'a' && c <= 'f') return c - 'a' + 10;
    if (c >= 'A' && c <= 'F') return c - 'A' + 10;
    return -1;
}

// Decodes src[0..src_len) into dst[cap] (NUL-terminated, truncated, never overflowed). A '%' not
// followed by two hex digits is copied through literally rather than consuming bytes it cannot
// decode — surviving malformed input matters more than decoding it.
static void urldecode(const char *src, size_t src_len, char *dst, size_t cap) {
    size_t o = 0;
    for (size_t i = 0; i < src_len && o + 1 < cap; i++) {
        char c = src[i];
        if (c == '+') {
            dst[o++] = ' ';
        } else if (c == '%' && i + 2 < src_len) {
            int hi = hex_nibble(src[i + 1]), lo = hex_nibble(src[i + 2]);
            if (hi >= 0 && lo >= 0) { dst[o++] = (char)((hi << 4) | lo); i += 2; }
            else { dst[o++] = c; }
        } else {
            dst[o++] = c;
        }
    }
    dst[o] = '\0';
}

// Finds field `name` in body[0..len) and decodes its value into dst[cap]. Returns true if the
// field was present (even if its decoded value is empty).
static bool find_field(const char *body, size_t len, const char *name, char *dst, size_t cap) {
    size_t name_len = strlen(name);
    size_t i = 0;
    while (i < len) {
        size_t amp = i;
        while (amp < len && body[amp] != '&') amp++;
        // This pair is body[i..amp); split it on the first '='.
        size_t eq = i;
        while (eq < amp && body[eq] != '=') eq++;
        if (eq - i == name_len && strncmp(body + i, name, name_len) == 0) {
            size_t vstart = (eq < amp) ? eq + 1 : amp;
            urldecode(body + vstart, amp - vstart, dst, cap);
            return true;
        }
        i = amp + 1;
    }
    dst[0] = '\0';
    return false;
}

static bool is_unreserved(char c) {
    return (c >= 'A' && c <= 'Z') || (c >= 'a' && c <= 'z') || (c >= '0' && c <= '9') ||
           c == '-' || c == '_' || c == '.' || c == '~';
}

size_t provision_url_escape(const char *in, char *out, size_t cap) {
    if (cap == 0) return 0;
    static const char hex[] = "0123456789ABCDEF";
    size_t o = 0;
    for (const char *p = in; in && *p != '\0'; p++) {
        unsigned char c = (unsigned char)*p;
        if (is_unreserved((char)c)) {
            if (o + 1 >= cap) { out[cap - 1] = '\0'; return o; }
            out[o++] = (char)c;
        } else {
            if (o + 3 >= cap) { out[cap - 1] = '\0'; return o; }
            out[o++] = '%';
            out[o++] = hex[c >> 4];
            out[o++] = hex[c & 0x0F];
        }
    }
    out[o] = '\0';
    return o;
}

provision_hidden_form_t provision_hidden_form_parse(const char *body, size_t len) {
    provision_hidden_form_t f = {0};
    if (!body || len == 0) { f.ok = false; return f; }
    find_field(body, len, "pass", f.pass, sizeof(f.pass));
    char sec[8];
    find_field(body, len, "sec", sec, sizeof(sec));
    f.open = (strcmp(sec, "open") == 0);   // anything else (missing, mangled): secured
    bool has_ssid = find_field(body, len, "ssid", f.ssid, sizeof(f.ssid));
    f.ok = has_ssid && f.ssid[0] != '\0';
    return f;
}

provision_form_t provision_form_parse(const char *body, size_t len) {
    provision_form_t f = {0};
    if (!body || len == 0) { f.ok = false; return f; }
    find_field(body, len, "pass", f.pass, sizeof(f.pass));
    bool has_ssid = find_field(body, len, "ssid", f.ssid, sizeof(f.ssid));
    f.ok = has_ssid && f.ssid[0] != '\0';
    return f;
}
