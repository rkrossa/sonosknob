// app_art_jpeg.c — the JPEG decoder behind app_art_decode.h. TJpgDec (managed_components/
// lvgl__lvgl, CONFIG_LV_USE_TJPGD) driven directly through its own jd_prepare/jd_decomp, not
// LVGL's lv_image decoder path, which needs LV_USE_FS_MEMFS to read from memory and would
// still hand back a full-size RGB888 frame.
//
// Why this one needs no size gate while app_art_png.c does: TJpgDec streams, calling jpeg_out
// once per MCU, and each MCU is downsampled straight into the final thumbnail. A full-size
// frame never exists, so the source's own dimensions cost nothing.
#include <string.h>
#include "app_art_decode.h"
#include "app_art_px.h"
#include "libs/tjpgd/tjpgd.h"
#include "esp_heap_caps.h"
#include "esp_log.h"

static const char *TAG = "app_art_jpeg";

#define TJPGD_POOL_BYTES 4096  // same figure LVGL's own tjpgd binding uses; independent of image size

typedef struct {
    const uint8_t *data;
    size_t len;
    size_t pos;
    uint16_t *px;          // dim^2 RGB565, the only decode destination
    uint32_t dim;
    uint16_t src_w, src_h; // filled in once jd_prepare has parsed the header
} jpeg_ctx_t;

static size_t jpeg_in(JDEC *jd, uint8_t *buf, size_t ndata) {
    jpeg_ctx_t *c = (jpeg_ctx_t *)jd->device;
    size_t room = c->len - c->pos;
    size_t n = ndata < room ? ndata : room;
    if (buf) { memcpy(buf, c->data + c->pos, n); }
    c->pos += n;
    return n;
}

// Called once per decoded MCU with a tightly-packed RGB888 rect (JD_FORMAT 0, tjpgdcnf.h) at
// `rect`'s own pixel offset in the FULL source image. Nearest-neighbour maps every destination
// pixel that falls inside this rect straight into `px` — run once per MCU, so by the time
// jd_decomp returns every destination pixel has been visited exactly once.
static int jpeg_out(JDEC *jd, void *bitmap, JRECT *rect) {
    jpeg_ctx_t *c = (jpeg_ctx_t *)jd->device;
    const uint8_t *src = (const uint8_t *)bitmap;
    uint32_t rect_w = (uint32_t)(rect->right - rect->left + 1);
    for (uint32_t dy = 0; dy < c->dim; dy++) {
        uint32_t sy = app_art_src_index(dy, c->dim, c->src_h);
        if (sy < rect->top || sy > rect->bottom) { continue; }
        for (uint32_t dx = 0; dx < c->dim; dx++) {
            uint32_t sx = app_art_src_index(dx, c->dim, c->src_w);
            if (sx < rect->left || sx > rect->right) { continue; }
            const uint8_t *p = src + ((sy - rect->top) * rect_w + (sx - rect->left)) * 3;
            c->px[dy * c->dim + dx] = app_art_rgb565(p[0], p[1], p[2]);
        }
    }
    return 1;
}

bool app_art_jpeg_decode(const uint8_t *data, size_t len, uint16_t *px, uint32_t dim) {
    uint8_t *pool = heap_caps_malloc(TJPGD_POOL_BYTES, MALLOC_CAP_SPIRAM);
    if (!pool) {
        ESP_LOGE(TAG, "decode: no PSRAM for the work pool");
        return false;
    }

    jpeg_ctx_t ctx = { .data = data, .len = len, .px = px, .dim = dim };
    JDEC jd;
    JRESULT rc = jd_prepare(&jd, jpeg_in, pool, TJPGD_POOL_BYTES, &ctx);
    if (rc != JDR_OK) {
        ESP_LOGW(TAG, "decode: jd_prepare rc=%d", rc);
        heap_caps_free(pool);
        return false;
    }
    ctx.src_w = jd.width;
    ctx.src_h = jd.height;

    rc = jd_decomp(&jd, jpeg_out, 0);
    heap_caps_free(pool);
    if (rc != JDR_OK) {
        ESP_LOGW(TAG, "decode: jd_decomp rc=%d (%ux%u source)", rc, jd.width, jd.height);
        return false;
    }
    return true;
}
