// Host unit tests for provision_dns_pure.c — DNS query parse + reply build. Pure C.
//
// This parser takes bytes off the network from an unauthenticated client on the open setup AP:
// every malformed/truncated/oversized case here is a trust-boundary case, not an afterthought.
#include "unity.h"
#include "provision_dns_pure.h"
#include <string.h>

void setUp(void) {}
void tearDown(void) {}

static const uint8_t k_ip[4] = {192, 168, 4, 1};

// Builds a minimal standard DNS query for `name` (e.g. "captive.apple.com") of the given
// qtype/qclass into buf, returns its length. id/flags are fixed, RD=1, single question.
static size_t build_query(uint16_t id, const char *name, uint16_t qtype, uint16_t qclass,
                           uint8_t *buf, size_t cap) {
    size_t p = 0;
    buf[p++] = (uint8_t)(id >> 8); buf[p++] = (uint8_t)id;
    buf[p++] = 0x01; buf[p++] = 0x00;   // flags: standard query, RD=1
    buf[p++] = 0x00; buf[p++] = 0x01;   // QDCOUNT=1
    buf[p++] = 0x00; buf[p++] = 0x00;   // ANCOUNT=0
    buf[p++] = 0x00; buf[p++] = 0x00;   // NSCOUNT=0
    buf[p++] = 0x00; buf[p++] = 0x00;   // ARCOUNT=0

    const char *label = name;
    while (*label) {
        const char *dot = strchr(label, '.');
        size_t llen = dot ? (size_t)(dot - label) : strlen(label);
        TEST_ASSERT_TRUE(p + 1 + llen < cap);
        buf[p++] = (uint8_t)llen;
        memcpy(buf + p, label, llen);
        p += llen;
        label = dot ? dot + 1 : label + llen;
    }
    buf[p++] = 0x00;   // root label

    buf[p++] = (uint8_t)(qtype >> 8); buf[p++] = (uint8_t)qtype;
    buf[p++] = (uint8_t)(qclass >> 8); buf[p++] = (uint8_t)qclass;
    return p;
}

void test_answers_plain_a_query(void) {
    uint8_t q[128];
    size_t qlen = build_query(0x1234, "captive.apple.com", 1 /*A*/, 1 /*IN*/, q, sizeof(q));

    uint8_t reply[PROVISION_DNS_MAX_REPLY];
    size_t rlen = provision_dns_build_reply(q, qlen, k_ip, reply, sizeof(reply));

    TEST_ASSERT_TRUE(rlen > 12);
    TEST_ASSERT_EQUAL_HEX8(0x12, reply[0]);
    TEST_ASSERT_EQUAL_HEX8(0x34, reply[1]);
    TEST_ASSERT_BITS(0x80, 0x80, reply[2]);   // QR=1
    TEST_ASSERT_EQUAL_HEX8(0x00, reply[6]);   // ANCOUNT hi
    TEST_ASSERT_EQUAL_HEX8(0x01, reply[7]);   // ANCOUNT lo = 1
    // Question section echoed back verbatim right after the 12-byte header.
    TEST_ASSERT_EQUAL_MEMORY(q + 12, reply + 12, qlen - 12);
    // Answer RR follows: name pointer to offset 12, TYPE A, CLASS IN, then the IP in RDATA.
    size_t a = qlen;
    TEST_ASSERT_EQUAL_HEX8(0xC0, reply[a + 0]);
    TEST_ASSERT_EQUAL_HEX8(0x0C, reply[a + 1]);
    TEST_ASSERT_EQUAL_HEX8(0x00, reply[a + 2]);
    TEST_ASSERT_EQUAL_HEX8(0x01, reply[a + 3]);   // TYPE A
    TEST_ASSERT_EQUAL_HEX8(0x00, reply[a + 4]);
    TEST_ASSERT_EQUAL_HEX8(0x01, reply[a + 5]);   // CLASS IN
    TEST_ASSERT_EQUAL_HEX8(0x00, reply[a + 10]);
    TEST_ASSERT_EQUAL_HEX8(0x04, reply[a + 11]);  // RDLENGTH 4
    TEST_ASSERT_EQUAL_UINT8(192, reply[a + 12]);
    TEST_ASSERT_EQUAL_UINT8(168, reply[a + 13]);
    TEST_ASSERT_EQUAL_UINT8(4,   reply[a + 14]);
    TEST_ASSERT_EQUAL_UINT8(1,   reply[a + 15]);
    TEST_ASSERT_EQUAL_UINT32(a + 16, rlen);
}

void test_answers_root_name(void) {
    // A query for the root domain itself: name is a single zero-length root label.
    uint8_t q[16];
    size_t qlen = build_query(0x0001, "", 1, 1, q, sizeof(q));
    uint8_t reply[PROVISION_DNS_MAX_REPLY];
    size_t rlen = provision_dns_build_reply(q, qlen, k_ip, reply, sizeof(reply));
    TEST_ASSERT_TRUE(rlen > 0);
}

void test_rejects_non_a_qtype(void) {
    uint8_t q[128];
    size_t qlen = build_query(1, "example.com", 28 /*AAAA*/, 1, q, sizeof(q));
    uint8_t reply[PROVISION_DNS_MAX_REPLY];
    TEST_ASSERT_EQUAL(0, provision_dns_build_reply(q, qlen, k_ip, reply, sizeof(reply)));
}

void test_rejects_non_in_qclass(void) {
    uint8_t q[128];
    size_t qlen = build_query(1, "example.com", 1, 3 /*CH*/, q, sizeof(q));
    uint8_t reply[PROVISION_DNS_MAX_REPLY];
    TEST_ASSERT_EQUAL(0, provision_dns_build_reply(q, qlen, k_ip, reply, sizeof(reply)));
}

void test_rejects_reply_not_query(void) {
    uint8_t q[128];
    size_t qlen = build_query(1, "example.com", 1, 1, q, sizeof(q));
    q[2] |= 0x80;   // QR=1: this is already a reply, never a query we should answer
    uint8_t reply[PROVISION_DNS_MAX_REPLY];
    TEST_ASSERT_EQUAL(0, provision_dns_build_reply(q, qlen, k_ip, reply, sizeof(reply)));
}

void test_rejects_non_standard_opcode(void) {
    uint8_t q[128];
    size_t qlen = build_query(1, "example.com", 1, 1, q, sizeof(q));
    q[2] |= (1 << 3);   // opcode 1: not a standard query
    uint8_t reply[PROVISION_DNS_MAX_REPLY];
    TEST_ASSERT_EQUAL(0, provision_dns_build_reply(q, qlen, k_ip, reply, sizeof(reply)));
}

void test_rejects_zero_questions(void) {
    uint8_t q[128];
    size_t qlen = build_query(1, "example.com", 1, 1, q, sizeof(q));
    q[4] = 0x00; q[5] = 0x00;   // QDCOUNT=0
    uint8_t reply[PROVISION_DNS_MAX_REPLY];
    TEST_ASSERT_EQUAL(0, provision_dns_build_reply(q, qlen, k_ip, reply, sizeof(reply)));
}

void test_rejects_two_questions(void) {
    uint8_t q[128];
    size_t qlen = build_query(1, "example.com", 1, 1, q, sizeof(q));
    q[4] = 0x00; q[5] = 0x02;   // QDCOUNT=2, but only one question actually present
    uint8_t reply[PROVISION_DNS_MAX_REPLY];
    TEST_ASSERT_EQUAL(0, provision_dns_build_reply(q, qlen, k_ip, reply, sizeof(reply)));
}

void test_rejects_empty_query(void) {
    uint8_t reply[PROVISION_DNS_MAX_REPLY];
    TEST_ASSERT_EQUAL(0, provision_dns_build_reply((const uint8_t *)"", 0, k_ip, reply, sizeof(reply)));
}

void test_rejects_header_only(void) {
    // 11 bytes: one short of a full 12-byte header.
    uint8_t q[11] = {0};
    uint8_t reply[PROVISION_DNS_MAX_REPLY];
    TEST_ASSERT_EQUAL(0, provision_dns_build_reply(q, sizeof(q), k_ip, reply, sizeof(reply)));
}

void test_rejects_truncated_mid_name(void) {
    uint8_t q[128];
    (void)build_query(1, "captive.apple.com", 1, 1, q, sizeof(q));
    // Cut the query off partway through the name, before qtype/qclass or the terminator.
    uint8_t reply[PROVISION_DNS_MAX_REPLY];
    TEST_ASSERT_EQUAL(0, provision_dns_build_reply(q, 14, k_ip, reply, sizeof(reply)));
}

void test_rejects_label_length_running_past_buffer(void) {
    uint8_t q[13] = {
        0, 1, 0x01, 0x00, 0, 1, 0, 0, 0, 0, 0, 0,
        0x3F,   // label claims 63 bytes but the buffer ends right here
    };
    uint8_t reply[PROVISION_DNS_MAX_REPLY];
    TEST_ASSERT_EQUAL(0, provision_dns_build_reply(q, sizeof(q), k_ip, reply, sizeof(reply)));
}

void test_rejects_compression_pointer_in_question(void) {
    // A label length byte with the top two bits set is a compression pointer — never valid in
    // an incoming question, which this parser does not (and must not need to) resolve.
    uint8_t q[18] = {
        0, 1, 0x01, 0x00, 0, 1, 0, 0, 0, 0, 0, 0,
        0xC0, 0x0C,         // "pointer" to offset 12
        0x00, 0x01, 0x00, 0x01,
    };
    uint8_t reply[PROVISION_DNS_MAX_REPLY];
    TEST_ASSERT_EQUAL(0, provision_dns_build_reply(q, sizeof(q), k_ip, reply, sizeof(reply)));
}

void test_rejects_oversized_query(void) {
    uint8_t q[PROVISION_DNS_MAX_QUERY + 1] = {0};
    q[2] = 0x01; q[5] = 0x01;
    uint8_t reply[PROVISION_DNS_MAX_REPLY];
    TEST_ASSERT_EQUAL(0, provision_dns_build_reply(q, sizeof(q), k_ip, reply, sizeof(reply)));
}

void test_rejects_reply_cap_too_small(void) {
    uint8_t q[128];
    size_t qlen = build_query(1, "captive.apple.com", 1, 1, q, sizeof(q));
    uint8_t reply[8];   // far too small for a real reply
    TEST_ASSERT_EQUAL(0, provision_dns_build_reply(q, qlen, k_ip, reply, sizeof(reply)));
}

void test_null_args_do_not_crash(void) {
    uint8_t q[128];
    size_t qlen = build_query(1, "example.com", 1, 1, q, sizeof(q));
    uint8_t reply[PROVISION_DNS_MAX_REPLY];
    TEST_ASSERT_EQUAL(0, provision_dns_build_reply(NULL, qlen, k_ip, reply, sizeof(reply)));
    TEST_ASSERT_EQUAL(0, provision_dns_build_reply(q, qlen, NULL, reply, sizeof(reply)));
    TEST_ASSERT_EQUAL(0, provision_dns_build_reply(q, qlen, k_ip, NULL, sizeof(reply)));
}

int main(void) {
    UNITY_BEGIN();
    RUN_TEST(test_answers_plain_a_query);
    RUN_TEST(test_answers_root_name);
    RUN_TEST(test_rejects_non_a_qtype);
    RUN_TEST(test_rejects_non_in_qclass);
    RUN_TEST(test_rejects_reply_not_query);
    RUN_TEST(test_rejects_non_standard_opcode);
    RUN_TEST(test_rejects_zero_questions);
    RUN_TEST(test_rejects_two_questions);
    RUN_TEST(test_rejects_empty_query);
    RUN_TEST(test_rejects_header_only);
    RUN_TEST(test_rejects_truncated_mid_name);
    RUN_TEST(test_rejects_label_length_running_past_buffer);
    RUN_TEST(test_rejects_compression_pointer_in_question);
    RUN_TEST(test_rejects_oversized_query);
    RUN_TEST(test_rejects_reply_cap_too_small);
    RUN_TEST(test_null_args_do_not_crash);
    return UNITY_END();
}
