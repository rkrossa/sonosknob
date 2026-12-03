// Sonos discovery over SSDP. See sonos_ssdp.h for the contract.
#include <stdio.h>
#include <string.h>
#include "sonos_ssdp.h"
#include "sonos_str.h"

static const char k_msearch_fmt[] =
    "M-SEARCH * HTTP/1.1\r\n"
    "HOST: 239.255.255.250:1900\r\n"
    "MAN: \"ssdp:discover\"\r\n"
    "MX: 1\r\n"
    "ST: %s\r\n"
    "\r\n";

int sonos_ssdp_build_msearch(char *buf, size_t cap) {
    int n = snprintf(buf, cap, k_msearch_fmt, SONOS_SSDP_ST);
    if (n < 0 || (size_t)n >= cap) { return -1; }
    return n;
}

// Finds a header's value within raw (headers are "Name: value\r\n").
// Returns a pointer to the first value byte and *len its length (no CRLF),
// or NULL if the header is absent. Case-sensitive on the header name, which
// is fine here: every header we read is sent by Sonos in canonical case.
static const char *find_header(const char *raw, const char *name, size_t *len) {
    size_t name_len = strlen(name);
    for (const char *line = raw; *line != '\0';) {
        const char *eol = strstr(line, "\r\n");
        size_t line_len = eol != NULL ? (size_t)(eol - line) : strlen(line);
        if (line_len > name_len && strncmp(line, name, name_len) == 0 && line[name_len] == ':') {
            const char *val = line + name_len + 1;
            while (*val == ' ') { val++; }
            *len = (size_t)((line + line_len) - val);
            return val;
        }
        if (eol == NULL) { break; }
        line = eol + 2;
    }
    return NULL;
}

// Copies a header value into a scratch buffer for substring tests, clamping to
// what fits. Only ever feeds strstr, never an output field, so losing the tail
// of an over-long header is harmless here.
static bool copy_clamped(const char *ptr, size_t len, char *out, size_t cap) {
    if (len > cap - 1) { len = cap - 1; }
    return sonos_copy_bounded(ptr, len, out, cap);
}

bool sonos_ssdp_parse_response(const char *raw, const char *sender_ip,
                                sonos_ssdp_response_t *out) {
    size_t st_len = 0;
    // M-SEARCH replies carry the device type in ST, ssdp:alive NOTIFYs in NT.
    const char *st = find_header(raw, "ST", &st_len);
    if (st == NULL) { st = find_header(raw, "NT", &st_len); }
    if (st == NULL) { return false; }
    char st_buf[128];
    if (!copy_clamped(st, st_len, st_buf, sizeof(st_buf))) { return false; }
    if (strstr(st_buf, "ZonePlayer") == NULL) { return false; }

    size_t loc_len = 0;
    const char *loc = find_header(raw, "LOCATION", &loc_len);
    if (loc == NULL) { return false; }

    size_t usn_len = 0;
    const char *usn = find_header(raw, "USN", &usn_len);
    if (usn == NULL) { return false; }
    char usn_buf[128];
    if (!copy_clamped(usn, usn_len, usn_buf, sizeof(usn_buf))) { return false; }
    const char *rincon = strstr(usn_buf, "RINCON_");
    if (rincon == NULL) { return false; }
    size_t uuid_len = strcspn(rincon, ":");

    if (!sonos_copy_bounded(loc, loc_len, out->location, sizeof(out->location))) { return false; }
    if (!sonos_copy_bounded(rincon, uuid_len, out->uuid, sizeof(out->uuid))) { return false; }
    if (!sonos_copy_bounded(sender_ip, strlen(sender_ip), out->ip, sizeof(out->ip))) {
        return false;
    }
    return true;
}
