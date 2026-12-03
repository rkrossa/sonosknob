#pragma once
// provision_qr_pure — the Wi-Fi-join string the provisioning screen's QR code encodes. No
// ESP-IDF includes; host-tested in test/host/test_provision_qr.c.
//
// Format verified against the ZXing "WIFI:" convention: the one both platforms' stock camera
// apps decode (iOS Camera since iOS 11; Android's own Settings -> Wi-Fi -> Share QR generator,
// which emits the same syntax, since Android 10). `T` is the security type ("WPA" covers both
// WPA/WPA2-PSK in this convention — the knob's own AP is WPA2-PSK specifically, never WPA3, so
// every phone can join), `S` the SSID, `P` the password, terminated by a double `;;`.
// Characters `\`, `;`, `,`, `"` and `:` in either the SSID or the password are
// backslash-escaped per spec so a literal `;` or `:` can't be read as a field separator — the
// knob's own derived password (provision_pw_pure.h) never contains one, but this function does
// not assume that of its caller.
#include <stddef.h>

// Worst case: every one of PROVISION_SSID_CAP-1 SSID bytes doubles under escaping, same again
// for a password of similar length, plus the fixed "WIFI:T:WPA;S:" + ";P:" + ";;" wrapper and a
// NUL.
#define PROVISION_QR_CAP 160

// Writes into out[cap] (NUL-terminated, truncated rather than overflowed, same convention as
// provision_page_render). Returns the encoded length (== cap-1 if truncated).
size_t provision_qr_join_string(const char *ssid, const char *pass, char *out, size_t cap);
