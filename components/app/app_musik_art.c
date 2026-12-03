// app_musik_art.c — see app_musik_art.h. One worker task (sonos_ctl_task.c's own pattern): net
// fetch + decode, both off the LVGL thread, landing in app_art_cache.h under ui_lock().
// A failed fetch is remembered in app_art_decide.h's retry table (keyed on the wall clock via
// esp_timer, read here, never inside the pure decide logic) so app_musik_art_sweep() leaves a
// dead uri alone for APP_ART_RETRY_DELAY_MS instead of hammering it on every redraw.
//
// Which decoder the fetched bytes go to is not decided here: app_art_decode.h sniffs the body's
// own magic bytes and picks one. This file only ever holds the compressed body and the one
// small thumbnail it comes back as.
#include <string.h>
#include "app_musik_art.h"
#include "app_art_cache.h"
#include "app_art_decide.h"
#include "app_art_decode.h"
#include "sonos_art.h"
#include "ui.h"
#include "net.h"
#include "esp_heap_caps.h"
#include "esp_attr.h"
#include "esp_log.h"
#include "esp_timer.h"
#include "freertos/FreeRTOS.h"
#include "freertos/queue.h"
#include "freertos/task.h"

static const char *TAG = "app_musik_art";

// A real household's art (README item 9: a 600 px JPEG source) comfortably fits; generous
// headroom over that for a denser cover, never a whole screen's worth at once — one fetch in
// flight, freed the moment its decode finishes.
#define COMPRESSED_CAP (200 * 1024)
#define WORKER_STACK_BYTES (8 * 1024)
#define WORKER_PRIORITY 3  // below sonos_ctl's worker and the LVGL port task
#define QUEUE_LEN 1        // one fetch in flight ever — app_art_decide_next_fetch enforces it

typedef struct {
    char uri[SONOS_ART_URI_LEN];
    char ip[SONOS_IP_LEN];
} fetch_req_t;

static QueueHandle_t s_queue;
// ~2.8 KB of SONOS_ART_URI_LEN-sized keys (app_art_cache.h) — PSRAM, not internal .bss, same
// rule app.c's own s_nav/s_poll_* follow (CLAUDE.md: large buffers never in internal RAM).
EXT_RAM_BSS_ATTR static app_art_cache_t s_cache;
// ~15 KB of SONOS_ART_URI_LEN-sized keys (app_art_decide.h), same PSRAM rule as s_cache — a
// household with many dead art uris must not grow this past APP_ART_RETRY_CAP.
EXT_RAM_BSS_ATTR static app_art_retry_t s_retry;
// Guarded by ui_lock(): read/written from both the LVGL task (app_musik_art_lookup) and the
// worker task (worker_task, around the actual fetch).
EXT_RAM_BSS_ATTR static char s_in_flight_uri[SONOS_ART_URI_LEN];
static volatile bool s_dirty;

static uint32_t now_ms(void) {
    return (uint32_t)(esp_timer_get_time() / 1000);
}

// ------------------------------------------------------------------- decode wrapper --

// Decodes `data[0..len)` (a whole image body, in PSRAM, whatever format it turned out to be)
// into a freshly heap_caps_malloc'd lv_image_dsc_t + its RGB565 pixel buffer (both PSRAM), or
// NULL on any decode failure. The caller owns the result and must free both dsc and dsc->data.
static lv_image_dsc_t *decode_thumbnail(const uint8_t *data, size_t len) {
    uint16_t *px = heap_caps_malloc(APP_MUSIK_ART_DIM * APP_MUSIK_ART_DIM * sizeof(uint16_t),
                                     MALLOC_CAP_SPIRAM);
    if (!px) {
        ESP_LOGE(TAG, "decode: no PSRAM for the thumbnail");
        return NULL;
    }
    if (!app_art_decode(data, len, px, APP_MUSIK_ART_DIM)) {
        heap_caps_free(px);
        return NULL;
    }

    lv_image_dsc_t *dsc = heap_caps_malloc(sizeof(*dsc), MALLOC_CAP_SPIRAM);
    if (!dsc) { heap_caps_free(px); return NULL; }
    *dsc = (lv_image_dsc_t){
        .header = {
            .magic = LV_IMAGE_HEADER_MAGIC,
            .cf = LV_COLOR_FORMAT_RGB565,
            .w = APP_MUSIK_ART_DIM,
            .h = APP_MUSIK_ART_DIM,
            .stride = APP_MUSIK_ART_DIM * sizeof(uint16_t),
        },
        .data_size = APP_MUSIK_ART_DIM * APP_MUSIK_ART_DIM * sizeof(uint16_t),
        .data = (const uint8_t *)px,
    };
    return dsc;
}

static void free_thumbnail(void *bitmap) {
    if (!bitmap) { return; }
    lv_image_dsc_t *dsc = (lv_image_dsc_t *)bitmap;
    heap_caps_free((void *)dsc->data);
    heap_caps_free(dsc);
}

// ---------------------------------------------------------------------- worker task --

static void worker_task(void *arg) {
    (void)arg;
    uint8_t *compressed = heap_caps_malloc(COMPRESSED_CAP, MALLOC_CAP_SPIRAM);
    if (!compressed) { ESP_LOGE(TAG, "worker: no PSRAM for the fetch buffer"); vTaskDelete(NULL); }

    fetch_req_t req;
    for (;;) {
        if (xQueueReceive(s_queue, &req, portMAX_DELAY) != pdTRUE) { continue; }

        char url[SONOS_ART_URL_LEN];
        lv_image_dsc_t *dsc = NULL;
        if (sonos_art_url(req.uri, req.ip, url, sizeof(url))) {
            size_t len = 0;
            int status = net_http_get_bin(url, compressed, COMPRESSED_CAP, &len);
            if (status >= 200 && status < 300 && len > 0) {
                dsc = decode_thumbnail(compressed, len);
            } else {
                ESP_LOGW(TAG, "fetch failed: status=%d len=%u", status, (unsigned)len);
            }
        }

        if (ui_lock(1000)) {
            void *evicted = app_art_cache_put(&s_cache, req.uri, dsc);
            free_thumbnail(evicted);
            if (dsc) {
                app_art_retry_clear(&s_retry, req.uri);
            } else {
                app_art_retry_mark_failed(&s_retry, req.uri, now_ms());
            }
            s_in_flight_uri[0] = '\0';
            s_dirty = true;
            ui_unlock();
        } else {
            ESP_LOGE(TAG, "worker: no LVGL lock — dropping this result");
            free_thumbnail(dsc);
        }
    }
}

void app_musik_art_init(void) {
    if (s_queue) { return; }  // idempotent
    app_art_cache_init(&s_cache);
    app_art_retry_init(&s_retry);
    s_queue = xQueueCreate(QUEUE_LEN, sizeof(fetch_req_t));
    xTaskCreate(worker_task, "musik_art", WORKER_STACK_BYTES / sizeof(StackType_t), NULL,
                WORKER_PRIORITY, NULL);
}

const lv_image_dsc_t *app_musik_art_lookup(const char *art_uri) {
    if (!art_uri || art_uri[0] == '\0') { return NULL; }
    return (const lv_image_dsc_t *)app_art_cache_get(&s_cache, art_uri);
}

void app_musik_art_sweep(const char *const *uris, size_t count, const char *player_ip) {
    char next[SONOS_ART_URI_LEN];
    if (!app_art_decide_next_fetch(uris, count, &s_cache, s_in_flight_uri, &s_retry, now_ms(), next,
                                    sizeof(next))) {
        return;
    }

    fetch_req_t req;
    strncpy(req.uri, next, sizeof(req.uri) - 1);
    req.uri[sizeof(req.uri) - 1] = '\0';
    strncpy(req.ip, player_ip ? player_ip : "", sizeof(req.ip) - 1);
    req.ip[sizeof(req.ip) - 1] = '\0';
    if (s_queue && xQueueSend(s_queue, &req, 0) == pdTRUE) {
        strncpy(s_in_flight_uri, next, sizeof(s_in_flight_uri) - 1);
        s_in_flight_uri[sizeof(s_in_flight_uri) - 1] = '\0';
    }
}

bool app_musik_art_take_dirty(void) {
    if (!s_dirty) { return false; }
    s_dirty = false;
    return true;
}
