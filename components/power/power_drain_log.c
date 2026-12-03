// power_drain_log.c — see include/power_drain_log.h. Partition and NVS only; every decision
// (cadence, record layout, the cursor search, the armed/sleep-inhibit rule) is power_drain.c's,
// pure and host-tested.
#include "power_drain_log.h"
#include "esp_partition.h"
#include "esp_log.h"
#include "nvs.h"

static const char *TAG = "power_drain_log";

#define PARTITION_LABEL "drain"
#define NVS_NAMESPACE   "drain"
#define NVS_KEY_ARMED   "armed"

static const esp_partition_t *s_part;
static bool                   s_armed;
static uint32_t               s_cursor;          // records written so far this run
static power_drain_cadence_t  s_cadence;

// Reads one record at `index`. False on a read error, which is reported as "erased" so the
// cursor search terminates rather than walking a failing partition.
static bool read_record(uint32_t index, uint8_t out[POWER_DRAIN_RECORD_BYTES])
{
    size_t offset = (size_t)index * POWER_DRAIN_RECORD_BYTES;
    return esp_partition_read(s_part, offset, out, POWER_DRAIN_RECORD_BYTES) == ESP_OK;
}

static bool index_is_erased(uint32_t index, void *ctx)
{
    (void)ctx;
    uint8_t raw[POWER_DRAIN_RECORD_BYTES];
    if (!read_record(index, raw)) { return true; }
    return power_drain_record_is_erased(raw);
}

static bool store_armed(bool armed)
{
    nvs_handle_t h;
    if (nvs_open(NVS_NAMESPACE, NVS_READWRITE, &h) != ESP_OK) { return false; }
    esp_err_t err = nvs_set_u8(h, NVS_KEY_ARMED, armed ? 1 : 0);
    if (err == ESP_OK) { err = nvs_commit(h); }
    nvs_close(h);
    return err == ESP_OK;
}

static bool load_armed(void)
{
    nvs_handle_t h;
    if (nvs_open(NVS_NAMESPACE, NVS_READONLY, &h) != ESP_OK) { return false; }
    uint8_t armed = 0;
    if (nvs_get_u8(h, NVS_KEY_ARMED, &armed) != ESP_OK) { armed = 0; }
    nvs_close(h);
    return armed != 0;
}

void power_drain_log_init(void)
{
    s_armed = false;
    s_cursor = 0;
    s_cadence = (power_drain_cadence_t){0};

    s_part = esp_partition_find_first(ESP_PARTITION_TYPE_DATA, ESP_PARTITION_SUBTYPE_ANY,
                                      PARTITION_LABEL);
    if (!s_part) {
        ESP_LOGE(TAG, "no '%s' partition — this build was flashed over an old partition table",
                 PARTITION_LABEL);
        return;
    }
    if (s_part->size < POWER_DRAIN_PARTITION_BYTES) {
        ESP_LOGE(TAG, "'%s' is %u B, expected %u", PARTITION_LABEL,
                 (unsigned)s_part->size, (unsigned)POWER_DRAIN_PARTITION_BYTES);
        s_part = NULL;
        return;
    }

    s_armed = load_armed();
    s_cursor = power_drain_find_cursor(POWER_DRAIN_CAPACITY, index_is_erased, NULL);
    ESP_LOGI(TAG, "%s, %u of %u records on flash", s_armed ? "ARMED" : "disarmed",
             (unsigned)s_cursor, (unsigned)POWER_DRAIN_CAPACITY);
}

bool power_drain_log_armed(void) { return s_armed; }

uint32_t power_drain_log_count(void) { return s_cursor; }

void power_drain_log_tick(int mv, uint32_t uptime_ms, bool on_cable, uint32_t elapsed_ms)
{
    if (!s_part || !s_armed) { return; }
    if (!power_drain_cadence_tick(&s_cadence, elapsed_ms)) { return; }
    if (!power_drain_should_record(s_armed, s_cursor)) { return; }

    power_drain_record_t rec = power_drain_make(uptime_ms, mv, on_cable);
    uint8_t raw[POWER_DRAIN_RECORD_BYTES];
    power_drain_encode(&rec, raw);

    // Incremental write into an already-erased region: no erase, no read-modify-write. Eight
    // bytes once a second — far below the millisecond budget an LVGL callback has, and two
    // orders of magnitude cheaper than the nvs_set_blob + nvs_commit this replaced.
    size_t offset = (size_t)s_cursor * POWER_DRAIN_RECORD_BYTES;
    esp_err_t err = esp_partition_write(s_part, offset, raw, POWER_DRAIN_RECORD_BYTES);
    if (err != ESP_OK) {
        ESP_LOGW(TAG, "write at %u: %s", (unsigned)offset, esp_err_to_name(err));
        return;
    }
    s_cursor++;
    if (s_cursor == POWER_DRAIN_CAPACITY) {
        ESP_LOGW(TAG, "partition full at %u records — recording stops here", (unsigned)s_cursor);
    }
}

// Erasing 512 KB takes seconds. Both callers run on the testctl task, never on LVGL's.
static bool erase_all(void)
{
    if (!s_part) { return false; }
    esp_err_t err = esp_partition_erase_range(s_part, 0, POWER_DRAIN_PARTITION_BYTES);
    if (err != ESP_OK) {
        ESP_LOGE(TAG, "erase: %s", esp_err_to_name(err));
        return false;
    }
    s_cursor = 0;
    s_cadence = (power_drain_cadence_t){0};
    return true;
}

bool power_drain_log_arm(void)
{
    if (!erase_all()) { return false; }
    if (!store_armed(true)) { return false; }
    s_armed = true;
    ESP_LOGI(TAG, "armed: %u records of room", (unsigned)POWER_DRAIN_CAPACITY);
    return true;
}

bool power_drain_log_clear(void)
{
    if (!erase_all()) { return false; }
    if (!store_armed(false)) { return false; }
    s_armed = false;
    ESP_LOGI(TAG, "cleared and disarmed");
    return true;
}

size_t power_drain_log_read(uint32_t first, power_drain_record_t *out, size_t max)
{
    if (!s_part) { return 0; }
    size_t n = 0;
    while (n < max && first + n < POWER_DRAIN_CAPACITY) {
        uint8_t raw[POWER_DRAIN_RECORD_BYTES];
        if (!read_record(first + (uint32_t)n, raw)) { break; }
        if (!power_drain_decode(raw, &out[n])) { break; }   // erased or torn: end of the run
        n++;
    }
    return n;
}
