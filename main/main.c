// main.c — boot order for the knob-starter. Each init owns one piece of hardware; app_init wires
// them together. NVS first (Wi-Fi credentials live there), display before anything that draws,
// backlight right after the display (the panel is dark until the LEDC channel drives it).
#include "esp_log.h"
#include "esp_heap_caps.h"
#include "esp_sleep.h"
#include "nvs_flash.h"
#include "ui.h"
#include "backlight.h"
#include "haptic.h"
#include "net.h"
#include "provision.h"
#include "app.h"
#include "power_idle_sleep.h"
#ifdef CONFIG_KNOB_TESTCTL
#include "testctl.h"
#endif

static const char *TAG = "main";

static void nvs_init(void)
{
    esp_err_t ret = nvs_flash_init();
    if (ret == ESP_ERR_NVS_NO_FREE_PAGES || ret == ESP_ERR_NVS_NEW_VERSION_FOUND) {
        ESP_ERROR_CHECK(nvs_flash_erase());
        ESP_ERROR_CHECK(nvs_flash_init());
    }
}

static void log_heap(const char *phase)
{
    ESP_LOGI(TAG, "heap[%s]: internal free=%u min=%u, psram free=%u", phase,
             (unsigned)heap_caps_get_free_size(MALLOC_CAP_INTERNAL),
             (unsigned)heap_caps_get_minimum_free_size(MALLOC_CAP_INTERNAL),
             (unsigned)heap_caps_get_free_size(MALLOC_CAP_SPIRAM));
}

void app_main(void)
{
    log_heap("boot");
    nvs_init();
    ui_init();                     // ST77916 + CST816 + LVGL (owns the lock from here on)
    backlight_init();              // panel visible
    haptic_init(ui_i2c_bus());     // DRV2605L on the touch bus; no-op if absent
    net_init();                    // Wi-Fi STA in the background
    provision_init();              // README item 4: knob's own AP when nothing is usable to join
    app_init();                    // screen + inputs + state machine
    if (esp_sleep_get_wakeup_cause() == ESP_SLEEP_WAKEUP_EXT1) {
        // Deep-sleep boot, woken by the same knob/touch pins light sleep wakes on — swallow this
        // input exactly once, same latch as the light-sleep wake (power_idle_sleep.h).
        power_idle_sleep_notify_deep_wake();
    }
#ifdef CONFIG_KNOB_TESTCTL
    testctl_init();                // dev-only serial console (verify-on-device skill)
#endif
    log_heap("after init");
}
