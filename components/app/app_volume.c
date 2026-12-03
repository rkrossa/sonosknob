// app_volume.c — see app_volume.h.
#include "app_volume.h"

void app_volume_reset(app_volume_t *v, uint8_t volume) {
    v->volume = volume;
    v->last_sent = volume;
    v->turned = false;
    v->since_detent_ms = 0;
}

void app_volume_knob(app_volume_t *v, uint8_t new_volume) {
    v->volume = new_volume;
    v->last_sent = new_volume;
    v->turned = true;
    v->since_detent_ms = 0;
}

void app_volume_tick(app_volume_t *v, uint32_t elapsed_ms) {
    if (v->turned) { v->since_detent_ms += elapsed_ms; }
}

void app_volume_poll(app_volume_t *v, uint8_t polled_volume) {
    if (v->turned && v->since_detent_ms < APP_VOLUME_GRACE_MS) { return; }  // predates/echoes
    if (polled_volume == v->last_sent) { return; }  // a late echo, not a real change
    v->volume = polled_volume;      // the owner's phone
    v->last_sent = polled_volume;   // the dial continues from here
    v->turned = false;
}

uint8_t app_volume_display(const app_volume_t *v) { return v->volume; }
