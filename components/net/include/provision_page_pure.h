#pragma once
// provision_page_pure — renders the provisioning HTML. No ESP-IDF includes; host-tested in
// test/host/test_provision_page.c. Every SSID is attacker-controlled text reaching a browser, so
// it is HTML-escaped on the way in.
#include <stdbool.h>
#include <stddef.h>
#include "provision_scan_pure.h"

// HTML-escape `in` into out[cap] (NUL-terminated, truncated rather than overflowed). Returns the
// escaped length (== cap-1 if truncated), the same convention as snprintf's return would promise
// if it clamped instead of reporting the untruncated length.
size_t provision_html_escape(const char *in, char *out, size_t cap);

// The page listing networks found by the scan, strongest first, with band and a lock/unlock icon
// per row — nothing else. An open row's whole row is itself a form that POSTs straight to /join;
// a secured row's whole row is a link to GET /join?ssid=... (provision_join_view_render), step
// two of the flow. Ends with one more row, styled like the others, linking to GET /join-hidden —
// the hidden-network sub-flow's own step one (provision_hidden_form_view_render). No text input
// lives on this page: nothing for a browser to focus on load. Writes into out[cap]
// (NUL-terminated, truncated, never overflowed).
size_t provision_page_render(const provision_net_t *nets, size_t n, char *out, size_t cap);

// Step one of the hidden-network sub-flow, now its own view (reached by the list page's foot
// row): ssid + security type, GET to /join-hidden. Step two, reached once that GET carries a
// non-empty ssid, is provision_hidden_join_view_render below.
size_t provision_hidden_form_view_render(char *out, size_t cap);

// Step two for a listed, secured network: its name, a password field, a Join button that POSTs
// to /join with ssid carried in a hidden field. `ssid` is untrusted (round-tripped through a URL
// query by the caller) and is HTML-escaped here same as provision_page_render's rows.
size_t provision_join_view_render(const char *ssid, char *out, size_t cap);

// Step two of the hidden-network sub-flow: the typed name, a Join button, and a password field
// only when want_password is true (the chosen security type needs one) — an open hidden network
// never sees an empty password prompt. POSTs to /join-hidden with ssid and sec carried in hidden
// fields.
size_t provision_hidden_join_view_render(const char *ssid, bool want_password, char *out, size_t cap);

// The page shown after POST /join: ok=true says the AP is about to close and the knob is
// joining `ssid`; false says the join failed and the form is still open.
size_t provision_result_render(int ok, const char *ssid, char *out, size_t cap);

// The page shown the instant a join attempt starts (provision.c's join_attempt_task) — the LAST
// thing the phone will ever see, since the AP comes down to make the attempt before there is any
// way to know whether it succeeds (see provision.c). Nothing to tap: no back link, no button, no
// script. Its one job is to point at the knob's own screen (provision_get_join_status(),
// app_screen_provision.c), which is why that is the headline and everything else — the network
// name, the page going quiet on purpose — is the supporting line under it. `ssid` is
// attacker-controlled (the phone's own POST body) and HTML-escaped same as every other view.
size_t provision_join_attempt_view_render(const char *ssid, char *out, size_t cap);
