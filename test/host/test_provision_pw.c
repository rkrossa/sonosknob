// Host unit tests for provision_pw_pure.c — mapping raw random bytes into the knob's own
// readable WPA2 passphrase alphabet via rejection sampling. Pure C.
#include "unity.h"
#include "provision_pw_pure.h"
#include <string.h>

void setUp(void) {}
void tearDown(void) {}

typedef struct {
    const uint8_t *bytes;
    size_t len;
    size_t pos;
} fake_rand_t;

// Cycles rather than stops, so a test can ask for more characters than it supplied canned
// bytes for without this callback running off the end.
static uint8_t fake_rand_next(void *ctx) {
    fake_rand_t *r = (fake_rand_t *)ctx;
    uint8_t b = r->bytes[r->pos % r->len];
    r->pos++;
    return b;
}

static const char ALPHABET[] = "23456789ABCDEFGHJKMNPQRSTUVWXYZ";

void test_length_is_fixed(void) {
    const uint8_t src[] = {1, 2, 3, 4, 5, 6, 7, 8, 9, 10};
    fake_rand_t r = {src, sizeof(src), 0};
    char out[PROVISION_PW_CAP];
    provision_pw_from_random(fake_rand_next, &r, out);
    TEST_ASSERT_EQUAL(PROVISION_PW_LEN, strlen(out));
}

// Every byte here is below PROVISION_PW_REJECT_LIMIT (248), so none is rejected and the
// mapping is byte % 31 straight through — pins down the exact derivation, not just its shape.
void test_accepted_bytes_map_byte_mod_alphabet(void) {
    const uint8_t src[PROVISION_PW_LEN] = {0, 1, 30, 31, 32, 61, 62, 100, 200, 247};
    fake_rand_t r = {src, PROVISION_PW_LEN, 0};
    char out[PROVISION_PW_CAP];
    provision_pw_from_random(fake_rand_next, &r, out);
    char expect[PROVISION_PW_CAP];
    for (size_t i = 0; i < PROVISION_PW_LEN; i++) expect[i] = ALPHABET[src[i] % 31];
    expect[PROVISION_PW_LEN] = '\0';
    TEST_ASSERT_EQUAL_STRING(expect, out);
}

// Bytes at/above the rejection limit must be thrown away whole, never folded in with %— a
// byte of 250 skipped means the NEXT accepted byte decides that character, not 250 % 31.
void test_biased_tail_bytes_are_skipped_not_reduced(void) {
    // Reference: a stream that is only ever the accepted byte 5, repeated.
    const uint8_t only_accepted[] = {5};
    fake_rand_t ref = {only_accepted, 1, 0};
    char reference[PROVISION_PW_CAP];
    provision_pw_from_random(fake_rand_next, &ref, reference);

    // Same first character expected once three rejected bytes (>= 248) are skipped ahead of it.
    const uint8_t with_rejects[] = {250, 251, 252, 5};
    fake_rand_t r = {with_rejects, sizeof(with_rejects), 0};
    char out[PROVISION_PW_CAP];
    provision_pw_from_random(fake_rand_next, &r, out);
    TEST_ASSERT_EQUAL(reference[0], out[0]);
}

void test_charset_excludes_look_alikes(void) {
    uint8_t src[256];
    for (size_t i = 0; i < 256; i++) src[i] = (uint8_t)i;
    fake_rand_t r = {src, 256, 0};
    char out[PROVISION_PW_CAP];
    provision_pw_from_random(fake_rand_next, &r, out);
    for (size_t i = 0; i < PROVISION_PW_LEN; i++) {
        char c = out[i];
        TEST_ASSERT_TRUE(c != '0' && c != 'O' && c != '1' && c != 'I' && c != 'L');
        TEST_ASSERT_TRUE((c >= '2' && c <= '9') || (c >= 'A' && c <= 'Z'));
    }
}

int main(void) {
    UNITY_BEGIN();
    RUN_TEST(test_length_is_fixed);
    RUN_TEST(test_accepted_bytes_map_byte_mod_alphabet);
    RUN_TEST(test_biased_tail_bytes_are_skipped_not_reduced);
    RUN_TEST(test_charset_excludes_look_alikes);
    return UNITY_END();
}
