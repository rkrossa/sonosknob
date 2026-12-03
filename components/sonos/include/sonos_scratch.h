#pragma once
// Placement for the scratch buffers the pure Sonos modules need at file scope.
//
// A sonos_player_t array of SONOS_MAX_PLAYERS is 6.8 KB and a sonos_item_t array of
// SONOS_MAX_ITEMS is 35 KB. Neither fits the esp_lvgl_port task's 7168 B stack, which is
// where the whole app tick (and so sonos_model_refresh) runs, and neither belongs in
// internal .bss. On target they go to PSRAM; under plain gcc, where the host tests build
// these modules, the attribute is nothing and the buffer is ordinary .bss.
#ifdef ESP_PLATFORM
#include "esp_attr.h"
#define SONOS_SCRATCH_ATTR EXT_RAM_BSS_ATTR
#else
#define SONOS_SCRATCH_ATTR
#endif
