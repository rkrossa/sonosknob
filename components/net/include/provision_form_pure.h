#pragma once
// provision_form_pure — parse the provisioning page's urlencoded POST body. No ESP-IDF
// includes; host-tested in test/host/test_provision_form.c.
#include <stdbool.h>
#include <stddef.h>

#define PROVISION_SSID_MAX 32   // wifi_sta_config_t.ssid cap (net.c's apply_sta_config)
#define PROVISION_PASS_MAX 64   // wifi_sta_config_t.password cap

typedef struct {
    char ssid[PROVISION_SSID_MAX + 1];   // NUL-terminated, truncated to the driver's own limit
    char pass[PROVISION_PASS_MAX + 1];
    bool ok;   // false when the body carries no non-empty ssid
} provision_form_t;

// Parse an application/x-www-form-urlencoded body (e.g. "ssid=My+Caf%C3%A9&pass=hunter2") for
// its "ssid" and "pass" fields, in any order, either absent. Decodes %XX and '+' -> space. A
// value longer than its field's cap is truncated, never overflowed or read out of bounds; `len`
// need not be NUL-terminated input.
provision_form_t provision_form_parse(const char *body, size_t len);

typedef struct {
    char ssid[PROVISION_SSID_MAX + 1];
    char pass[PROVISION_PASS_MAX + 1];
    bool open;   // the hand-picked security: true = join as open (pass ignored), false = secured
    bool ok;     // false when the body carries no non-empty ssid
} provision_hidden_form_t;

// Percent-encodes `in` into out[cap] (NUL-terminated, truncated rather than overflowed) for safe
// use inside a URL query value or href — the href/query counterpart to urldecode above. Leaves
// unreserved characters (A-Z a-z 0-9 - _ . ~) untouched; everything else becomes %XX. Returns the
// escaped length (== cap-1 if truncated), same convention as provision_html_escape.
size_t provision_url_escape(const char *in, char *out, size_t cap);

// Parse the hidden-network form's body (ssid, pass, and "sec" = "open" | anything else). A
// hidden network never appears in the scan, so its security cannot be read off a scan record
// the way a listed row's can — this is the one place it is hand-picked instead, and the
// unrecognized-or-missing case defaults to secured (requires a password), the safer of the two
// wrong guesses. Same bounds/decoding/truncation rules as provision_form_parse.
provision_hidden_form_t provision_hidden_form_parse(const char *body, size_t len);
