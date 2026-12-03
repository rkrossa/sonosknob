// app_demo_gate.c — see app_demo_gate.h. Pure: no ESP-IDF, no LVGL.
#include "app_demo_gate.h"

void app_demo_gate_init(app_demo_gate_t *g) {
    g->empty_ms = 0;
}

bool app_demo_gate_tick(app_demo_gate_t *g, bool empty, uint32_t elapsed_ms) {
    if (!empty) {
        g->empty_ms = 0;
        return false;
    }
    g->empty_ms += elapsed_ms;
    return g->empty_ms >= APP_DEMO_GATE_MS;
}
