// Shared HTTP primitives for the worker task: the GET used for device
// descriptions, and the SOAP POST used for every UPnP action. Both write
// into the one shared g_ctl_http_buf — peak heap stays independent of
// response size. See sonos_ctl_priv.h.
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include "sonos_ctl_priv.h"
#include "sonos_ctl_pure.h"
#include "sonos_didl.h"
#include "net.h"
#include "esp_log.h"
#include "esp_http_client.h"
#include "esp_heap_caps.h"
#include "esp_attr.h"
#include "freertos/FreeRTOS.h"
#include "freertos/task.h"

static const char *TAG = "sonos_ctl_http";

char *g_ctl_http_buf;
char *g_ctl_item_buf;
char *g_ctl_item_work;

EXT_RAM_BSS_ATTR char g_ctl_ctrl[64];
EXT_RAM_BSS_ATTR char g_ctl_sa[96];
EXT_RAM_BSS_ATTR char g_ctl_body[CTL_SOAP_BODY_LEN];

bool ctl_scratch_init(void) {
    g_ctl_http_buf = heap_caps_malloc(CTL_HTTP_BUF_LEN, MALLOC_CAP_SPIRAM);
    g_ctl_item_buf = heap_caps_malloc(sizeof(sonos_item_t), MALLOC_CAP_SPIRAM);
    g_ctl_item_work = heap_caps_malloc(sizeof(sonos_item_t), MALLOC_CAP_SPIRAM);
    if (!g_ctl_http_buf || !g_ctl_item_buf || !g_ctl_item_work) {
        ESP_LOGE(TAG, "scratch alloc failed (http=%p item=%p work=%p)", g_ctl_http_buf,
                 g_ctl_item_buf, g_ctl_item_work);
        return false;
    }
    return true;
}

bool ctl_http_get(const char *url, size_t *out_len) {
    int status = net_http_get(url, g_ctl_http_buf, CTL_HTTP_BUF_LEN);
    if (status < 200 || status >= 300) {
        ESP_LOGW(TAG, "GET %s -> %d", url, status);
        return false;
    }
    if (out_len) { *out_len = strlen(g_ctl_http_buf); }
    return true;
}

// Response body capture for the SOAP POST — mirrors net_http_get's own event
// handler, but net.h has no POST primitive, so this backend owns its HTTP
// client calls directly rather than growing net's public contract for one
// caller.
typedef struct { char *buf; size_t cap; size_t len; size_t dropped; } resp_ctx_t;

static esp_err_t soap_evt(esp_http_client_event_t *e) {
    resp_ctx_t *c = (resp_ctx_t *)e->user_data;
    if (!c || e->event_id != HTTP_EVENT_ON_DATA) return ESP_OK;
    size_t room = c->cap - 1 - c->len;
    size_t n = (size_t)e->data_len < room ? (size_t)e->data_len : room;
    memcpy(c->buf + c->len, e->data, n);
    c->len += n;
    c->dropped += (size_t)e->data_len - n;
    c->buf[c->len] = '\0';
    return ESP_OK;
}

// One attempt: fresh client, POST, bounded timeout. True on HTTP 2xx.
static bool soap_post_once(const char *ip, int attempt) {
    const char *soapaction = g_ctl_sa;
    const char *body = g_ctl_body;
    char url[96];
    int n = snprintf(url, sizeof(url), "http://%s:%d%s", ip, SONOS_PORT, g_ctl_ctrl);
    if (n < 0 || (size_t)n >= sizeof(url)) {
        ESP_LOGE(TAG, "soap[%d]: url too long for %s%s", attempt, ip, g_ctl_ctrl);
        return false;
    }

    resp_ctx_t resp = { .buf = g_ctl_http_buf, .cap = CTL_HTTP_BUF_LEN };
    g_ctl_http_buf[0] = '\0';
    esp_http_client_config_t cfg = {
        .url = url, .method = HTTP_METHOD_POST, .timeout_ms = CTL_HTTP_TIMEOUT_MS,
        .event_handler = soap_evt, .user_data = &resp,
        .buffer_size = 1024, .buffer_size_tx = 2048,
    };
    esp_http_client_handle_t cli = esp_http_client_init(&cfg);
    if (!cli) { return false; }
    esp_http_client_set_header(cli, "Content-Type", "text/xml; charset=\"utf-8\"");
    esp_http_client_set_header(cli, "SOAPACTION", soapaction);
    esp_http_client_set_post_field(cli, body, (int)strlen(body));

    int status = -1;
    if (esp_http_client_perform(cli) == ESP_OK) { status = esp_http_client_get_status_code(cli); }
    esp_http_client_cleanup(cli);

    if (resp.dropped) {
        ESP_LOGE(TAG, "soap[%d]: response truncated: %u B did not fit in %u B", attempt,
                 (unsigned)resp.dropped, (unsigned)CTL_HTTP_BUF_LEN);
        return false;
    }
    if (status < 200 || status >= 300) {
        // A UPnP fault's errorCode (714, 716, 402, 800...) is the whole reason, and it is in
        // the body, not the status line — every 500 is otherwise indistinguishable from any
        // other. g_ctl_http_buf already holds it (soap_evt captured the response above).
        ESP_LOGW(TAG, "soap[%d]: %s -> %d: %.300s", attempt, soapaction, status, g_ctl_http_buf);
        return false;
    }
    return true;
}

bool ctl_soap_send(const char *ip, int built, int max_attempts) {
    if (built < 0) {
        ESP_LOGE(TAG, "soap: %s did not fit its buffer, not sent", g_ctl_sa);
        return false;
    }
    for (int attempt = 1; attempt <= max_attempts; attempt++) {
        if (soap_post_once(ip, attempt)) { return true; }
        if (attempt < max_attempts) {
            vTaskDelay(pdMS_TO_TICKS(sonos_ctl_retry_delay_ms(attempt)));
        }
    }
    return false;
}

// Reads an unsigned counter back out of the last response left in g_ctl_http_buf by
// ctl_soap_send (Browse's NumberReturned/TotalMatches, AddURIToQueue's
// NumTracksAdded/NewQueueLength/FirstTrackNumberEnqueued) — the one place that parses one,
// so a caller never grows its own copy of "extract this tag, atol it". -1 when absent.
long ctl_soap_response_counter(const char *tag) {
    char v[12];
    if (!sonos_xml_extract_tag(g_ctl_http_buf, tag, v, sizeof(v))) { return -1; }
    return atol(v);
}
