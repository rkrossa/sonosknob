#pragma once
// provision_pw_pure — mapping raw random bytes into the knob's own readable WPA2 passphrase
// alphabet. No ESP-IDF includes; host-tested in test/host/test_provision_pw.c.
//
// The passphrase itself is NOT derived from anything public (the AP's MAC is its BSSID,
// broadcast in every beacon frame, so a value derived from it is not a secret at all — caught
// in review, see provision.c for the esp_fill_random() + NVS-persisted generation this maps
// output from). All this module owns is turning hardware-random bytes into characters.
//
// Alphabet: digits 2-9 and A-Z with I, L, O left out — the characters most often misread
// against 1, 1/1 and 0 respectively, either spoken aloud or squinted at on a 360 px screen.
// Uppercase only. 31 symbols; rejection sampling (not `%` alone) keeps every character
// uniformly distributed over those 31 rather than letting 256's remainder mod 31 bias the low
// end of the alphabet. log2(31) ~= 4.954 bits per character; PROVISION_PW_LEN of them is
// ~49.5 bits of entropy, drawn straight from the hardware RNG.
#include <stddef.h>
#include <stdint.h>

#define PROVISION_PW_LEN 10
#define PROVISION_PW_CAP (PROVISION_PW_LEN + 1)

// Supplies one more raw random byte each call (provision.c's is esp_fill_random, one byte at a
// time from a small buffer; a host test supplies a canned sequence instead).
typedef uint8_t (*provision_rand_byte_cb_t)(void *ctx);

// Writes PROVISION_PW_LEN characters + NUL into out[PROVISION_PW_CAP], drawing bytes from
// next_byte/ctx until PROVISION_PW_LEN of them land inside the rejection-sampling window
// (below PROVISION_PW_REJECT_LIMIT); a byte landing outside it is discarded, not reduced mod
// the alphabet size, so every surviving byte maps onto exactly one of the 31 symbols with
// equal probability.
#define PROVISION_PW_ALPHABET_LEN 31
#define PROVISION_PW_REJECT_LIMIT ((256 / PROVISION_PW_ALPHABET_LEN) * PROVISION_PW_ALPHABET_LEN)
void provision_pw_from_random(provision_rand_byte_cb_t next_byte, void *ctx,
                               char out[PROVISION_PW_CAP]);
