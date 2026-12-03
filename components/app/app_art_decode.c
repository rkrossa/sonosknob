// app_art_decode.c — see app_art_decode.h. Sniff, look up, call.
#include "app_art_decode.h"
#include "app_art_format.h"
#include "esp_log.h"

static const char *TAG = "app_art_decode";

static const struct {
    app_art_format_t format;
    const char *name;
    bool (*decode)(const uint8_t *data, size_t len, uint16_t *px, uint32_t dim);
} s_decoders[] = {
    { APP_ART_FORMAT_JPEG, "jpeg", app_art_jpeg_decode },
    { APP_ART_FORMAT_PNG, "png", app_art_png_decode },
};

bool app_art_decode(const uint8_t *data, size_t len, uint16_t *px, uint32_t dim) {
    app_art_format_t format = app_art_format_sniff(data, len);
    for (size_t i = 0; i < sizeof(s_decoders) / sizeof(s_decoders[0]); i++) {
        if (s_decoders[i].format == format) {
            return s_decoders[i].decode(data, len, px, dim);
        }
    }
    // Worth a line: this is the shape the PNG work started from — a body that fetched fine and
    // then drew nothing, with no way to tell what it had been.
    ESP_LOGW(TAG, "no decoder for this art: %u bytes starting %02X %02X %02X %02X", (unsigned)len,
             len > 0 ? data[0] : 0, len > 1 ? data[1] : 0, len > 2 ? data[2] : 0,
             len > 3 ? data[3] : 0);
    return false;
}
