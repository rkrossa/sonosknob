// net_http.c — one HTTP primitive built on esp_http_client: a buffered GET for small bodies (JSON,
// SOAP replies, album art).
#include "net.h"
#include "esp_log.h"
#include "esp_http_client.h"
#include "esp_crt_bundle.h"
#include <string.h>

static const char *TAG = "net";

#define GET_TIMEOUT_MS        8000

// ------------------------------------------------------------------- GET --

typedef struct { char *buf; size_t cap; size_t len; size_t dropped; } body_ctx_t;

// Event handler: append body bytes while they fit and COUNT the ones that do not. A body cut to
// fit still looks like an answer (a 200 and a JSON parse error with no log), so net_http_get()
// turns a non-zero count into a failure.
static esp_err_t get_evt(esp_http_client_event_t *e)
{
    body_ctx_t *c = (body_ctx_t *)e->user_data;
    if (!c || e->event_id != HTTP_EVENT_ON_DATA) return ESP_OK;
    size_t room = c->cap - 1 - c->len;
    size_t n = (size_t)e->data_len < room ? (size_t)e->data_len : room;
    memcpy(c->buf + c->len, e->data, n);
    c->len += n;
    c->dropped += (size_t)e->data_len - n;
    c->buf[c->len] = '\0';
    return ESP_OK;
}

// Shared by net_http_get/net_http_get_bin: one GET, body collected into `body` by get_evt.
// Returns the HTTP status, or -1 on transport failure or a body that didn't fit `body->cap`.
static int http_get_into(const char *url, body_ctx_t *body)
{
    esp_http_client_config_t cfg = {
        .url = url, .method = HTTP_METHOD_GET, .timeout_ms = GET_TIMEOUT_MS,
        .event_handler = get_evt, .user_data = body,
        .crt_bundle_attach = esp_crt_bundle_attach,   // https validated against the built-in bundle
    };
    esp_http_client_handle_t cli = esp_http_client_init(&cfg);
    if (!cli) return -1;
    int status = -1;
    if (esp_http_client_perform(cli) == ESP_OK) status = esp_http_client_get_status_code(cli);
    esp_http_client_cleanup(cli);
    if (body->dropped) {   // didn't fit = failed, never "a shorter answer"
        ESP_LOGE(TAG, "GET body truncated: %u B did not fit in a %u B buffer (status %d)",
                 (unsigned)body->dropped, (unsigned)body->cap, status);
        return -1;
    }
    return status;
}

int net_http_get(const char *url, char *buf, size_t cap)
{
    if (!buf || cap == 0) return -1;
    body_ctx_t body = { .buf = buf, .cap = cap };
    buf[0] = '\0';
    return http_get_into(url, &body);
}

int net_http_get_bin(const char *url, uint8_t *buf, size_t cap, size_t *out_len)
{
    if (out_len) { *out_len = 0; }
    if (!buf || cap == 0) return -1;
    body_ctx_t body = { .buf = (char *)buf, .cap = cap };
    int status = http_get_into(url, &body);
    if (status < 0) return -1;
    if (out_len) { *out_len = body.len; }
    return status;
}
