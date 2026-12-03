#pragma once
// Placement for the scratch buffers the pure provision-page modules need at file scope.
// Same shape as components/sonos/include/sonos_scratch.h for the same reason: the httpd
// worker task (esp_http_server's one and only request-processing task — httpd_start() calls
// httpd_os_thread_create() exactly once) runs with HTTPD_DEFAULT_CONFIG()'s stack_size of
// 4096 B in internal RAM (task_caps MALLOC_CAP_INTERNAL), and this codebase's own page
// renderer builds its HTML through several hundred-byte-to-KB local buffers (style, escaped
// SSID, a row, a scan-result array) along one call chain. None is 32 KB on its own, but
// root_get -> provision_page_render -> append_row stacks them on top of each other on that
// one 4 KB stack and overflows it the moment the network list is non-empty. On target these
// go to PSRAM; under plain gcc, where the host tests build these modules, the attribute is
// nothing and the buffer is ordinary .bss.
#ifdef ESP_PLATFORM
#include "esp_attr.h"
#define PROVISION_SCRATCH_ATTR EXT_RAM_BSS_ATTR
#else
#define PROVISION_SCRATCH_ATTR
#endif
