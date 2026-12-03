#pragma once
// provision_dns_pure — build a captive-portal DNS reply for one UDP/53 query. No ESP-IDF
// includes; host-tested in test/host/test_provision_dns.c. The glue in provision.c owns the
// socket; this is the one place that touches the bytes, so it is also the one trust boundary
// for an unauthenticated client on the open AP.
#include <stddef.h>
#include <stdint.h>

// A UDP/53 datagram is far smaller in practice; this bounds both the receive buffer in
// provision.c and what this parser will ever walk.
#define PROVISION_DNS_MAX_QUERY 512
#define PROVISION_DNS_MAX_REPLY (PROVISION_DNS_MAX_QUERY + 16)

// Parses query[0..qlen) as a DNS message and, if (and only if) it is a well-formed standard
// query with exactly one question of class IN and type A, writes a reply into reply[cap]
// answering that question with `ip` (4 bytes) and returns the reply length. Returns 0 — write
// nothing, send nothing — for anything else: too short or too long, multiple/zero questions,
// a non-standard opcode, a reply (not a query), a malformed name (bad length byte, runs past
// the buffer), any query type other than A, or a reply that would not fit `cap`. Never
// allocates; bounded entirely by qlen and cap, never reads or writes outside either buffer.
size_t provision_dns_build_reply(const uint8_t *query, size_t qlen,
                                  const uint8_t ip[4], uint8_t *reply, size_t cap);
