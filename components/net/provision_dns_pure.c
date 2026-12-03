// provision_dns_pure.c — see provision_dns_pure.h.
#include "provision_dns_pure.h"
#include <stdbool.h>
#include <string.h>

// Walks one DNS name starting at query[*pos), advancing *pos past it (including the root
// label). Rejects anything a plain captive-portal responder has no business resolving:
// compression pointers (top two bits of a length byte set) and a length that would run past
// qlen. `*pos` strictly increases every iteration, so this always terminates within qlen steps
// regardless of how the input is malformed.
static bool skip_name(const uint8_t *query, size_t qlen, size_t *pos) {
    size_t p = *pos;
    for (;;) {
        if (p >= qlen) return false;
        uint8_t label_len = query[p];
        if (label_len == 0) { p += 1; break; }
        if ((label_len & 0xC0) != 0) return false;   // compression pointer / reserved bits
        p += 1;
        if (p + label_len > qlen) return false;
        p += label_len;
    }
    *pos = p;
    return true;
}

size_t provision_dns_build_reply(const uint8_t *query, size_t qlen,
                                  const uint8_t ip[4], uint8_t *reply, size_t cap) {
    if (!query || !ip || !reply) return 0;
    if (qlen < 12 || qlen > PROVISION_DNS_MAX_QUERY) return 0;

    uint8_t qr     = (query[2] >> 7) & 0x01;
    uint8_t opcode = (query[2] >> 3) & 0x0F;
    if (qr != 0 || opcode != 0) return 0;   // must be a standard query, not a reply

    uint16_t qdcount = (uint16_t)((query[4] << 8) | query[5]);
    if (qdcount != 1) return 0;

    size_t pos = 12;
    size_t name_start = pos;
    if (!skip_name(query, qlen, &pos)) return 0;
    size_t name_len = pos - name_start;

    if (pos + 4 > qlen) return 0;   // qtype + qclass
    uint16_t qtype  = (uint16_t)((query[pos] << 8) | query[pos + 1]);
    uint16_t qclass = (uint16_t)((query[pos + 2] << 8) | query[pos + 3]);
    pos += 4;
    if (qtype != 1 || qclass != 1) return 0;   // only plain A/IN is ever answered

    size_t qsection_len = name_len + 4;   // name + qtype + qclass, copied verbatim into the reply
    size_t total = 12 + qsection_len + 2 /*name ptr*/ + 2 /*type*/ + 2 /*class*/
                   + 4 /*ttl*/ + 2 /*rdlength*/ + 4 /*rdata*/;
    if (total > cap) return 0;

    reply[0] = query[0];
    reply[1] = query[1];                         // transaction id, echoed
    reply[2] = (uint8_t)(0x80 | (query[2] & 0x01));  // QR=1, opcode 0, AA=0, TC=0, RD echoed
    reply[3] = 0x80;                              // RA=1, Z=0, RCODE=0 (no error)
    reply[4] = 0x00; reply[5] = 0x01;             // QDCOUNT=1
    reply[6] = 0x00; reply[7] = 0x01;             // ANCOUNT=1
    reply[8] = 0x00; reply[9] = 0x00;             // NSCOUNT=0
    reply[10] = 0x00; reply[11] = 0x00;           // ARCOUNT=0

    memcpy(reply + 12, query + 12, qsection_len);
    size_t p = 12 + qsection_len;
    reply[p++] = 0xC0; reply[p++] = 0x0C;         // name: pointer back to the question at offset 12
    reply[p++] = 0x00; reply[p++] = 0x01;         // TYPE A
    reply[p++] = 0x00; reply[p++] = 0x01;         // CLASS IN
    reply[p++] = 0x00; reply[p++] = 0x00; reply[p++] = 0x00; reply[p++] = 0x1E;   // TTL 30 s
    reply[p++] = 0x00; reply[p++] = 0x04;         // RDLENGTH 4
    reply[p++] = ip[0]; reply[p++] = ip[1]; reply[p++] = ip[2]; reply[p++] = ip[3];

    return p;
}
