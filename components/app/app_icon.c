// app_icon.c — see app_icon.h. Pure: no ESP-IDF, no LVGL.
#include "app_icon.h"

void app_icon_glyph(uint32_t cp, char out[4]) {
    out[0] = (char)(0xE0 | (cp >> 12));
    out[1] = (char)(0x80 | ((cp >> 6) & 0x3F));
    out[2] = (char)(0x80 | (cp & 0x3F));
    out[3] = '\0';
}

uint32_t app_icon_transport_glyph(bool playing) {
    return playing ? APP_ICON_PAUSE : APP_ICON_PLAY;
}
