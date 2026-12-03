// provision_pw_pure.c — see provision_pw_pure.h.
#include "provision_pw_pure.h"

// Digits 2-9, A-Z minus I/L/O: 31 symbols, none that reads like another on a small screen or
// out loud.
static const char ALPHABET[] = "23456789ABCDEFGHJKMNPQRSTUVWXYZ";

void provision_pw_from_random(provision_rand_byte_cb_t next_byte, void *ctx,
                               char out[PROVISION_PW_CAP]) {
    size_t i = 0;
    while (i < PROVISION_PW_LEN) {
        uint8_t b = next_byte(ctx);
        if (b >= PROVISION_PW_REJECT_LIMIT) continue;   // biased tail: discarded, not reduced
        out[i++] = ALPHABET[b % PROVISION_PW_ALPHABET_LEN];
    }
    out[PROVISION_PW_LEN] = '\0';
}
