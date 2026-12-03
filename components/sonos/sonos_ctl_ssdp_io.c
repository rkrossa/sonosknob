// SSDP M-SEARCH over a UDP multicast socket. The only file in this backend
// that touches a raw socket; everything else goes through esp_http_client.
// See sonos_ctl_priv.h.
#include <string.h>
#include "sonos_ctl_priv.h"
#include "esp_log.h"
#include "esp_attr.h"
#include "esp_timer.h"
#include "lwip/sockets.h"

static const char *TAG = "sonos_ctl_ssdp";

#define SSDP_ADDR "239.255.255.250"
#define SSDP_PORT 1900
#define SSDP_POLL_MS 200    // one recv slice; the search loops these until window_ms elapses
#define SSDP_RESEND_MS 700  // multicast is lossy on Wi-Fi: one probe per sweep loses speakers

// Receive scratch: one SSDP datagram is well under 1500 B, but it is read in
// a loop for up to ~2 s, so it stays off the worker task's stack regardless.
EXT_RAM_BSS_ATTR static char s_ssdp_buf[CTL_SSDP_BUF_LEN];

static int open_search_socket(void) {
    int fd = lwip_socket(AF_INET, SOCK_DGRAM, IPPROTO_UDP);
    if (fd < 0) { ESP_LOGE(TAG, "socket() failed"); return -1; }
    struct timeval tv = { .tv_sec = 0, .tv_usec = SSDP_POLL_MS * 1000 };
    lwip_setsockopt(fd, SOL_SOCKET, SO_RCVTIMEO, &tv, sizeof(tv));
    return fd;
}

static bool send_msearch(int fd) {
    char req[256];
    int n = sonos_ssdp_build_msearch(req, sizeof(req));
    if (n < 0) { ESP_LOGE(TAG, "M-SEARCH did not fit %u B", (unsigned)sizeof(req)); return false; }

    struct sockaddr_in dst = { .sin_family = AF_INET, .sin_port = htons(SSDP_PORT) };
    dst.sin_addr.s_addr = inet_addr(SSDP_ADDR);
    int sent = lwip_sendto(fd, req, (size_t)n, 0, (struct sockaddr *)&dst, sizeof(dst));
    if (sent != n) { ESP_LOGE(TAG, "sendto: %d/%d", sent, n); return false; }
    return true;
}

static bool already_seen(const sonos_ssdp_response_t *out, size_t count, const char *uuid) {
    for (size_t i = 0; i < count; i++) {
        if (strcmp(out[i].uuid, uuid) == 0) { return true; }
    }
    return false;
}

size_t ctl_ssdp_search(sonos_ssdp_response_t *out, size_t cap, uint32_t window_ms) {
    int fd = open_search_socket();
    if (fd < 0) { return 0; }

    size_t count = 0;
    size_t probes = 0;
    int64_t next_send = 0;
    int64_t deadline = esp_timer_get_time() + (int64_t)window_ms * 1000;
    while (count < cap && esp_timer_get_time() < deadline) {
        if (esp_timer_get_time() >= next_send) {
            if (send_msearch(fd)) { probes++; }
            else if (probes == 0) { break; }  // the first probe failing means no route out
            next_send = esp_timer_get_time() + (int64_t)SSDP_RESEND_MS * 1000;
        }
        struct sockaddr_in src;
        socklen_t src_len = sizeof(src);
        int got = lwip_recvfrom(fd, s_ssdp_buf, sizeof(s_ssdp_buf) - 1, 0,
                                 (struct sockaddr *)&src, &src_len);
        if (got <= 0) { continue; }  // timeout slice or a dropped datagram: keep polling
        s_ssdp_buf[got] = '\0';

        char ip[SONOS_IP_LEN];
        snprintf(ip, sizeof(ip), "%s", inet_ntoa(src.sin_addr));
        sonos_ssdp_response_t resp;
        if (!sonos_ssdp_parse_response(s_ssdp_buf, ip, &resp)) { continue; }
        if (already_seen(out, count, resp.uuid)) { continue; }
        out[count++] = resp;
    }
    lwip_close(fd);
    ESP_LOGI(TAG, "SSDP sweep: %u player(s) from %u probe(s) in %u ms", (unsigned)count,
             (unsigned)probes, (unsigned)window_ms);
    return count;
}
