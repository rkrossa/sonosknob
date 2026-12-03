// board_power.c — ADC oneshot read of BOARD_BAT_ADC (board.h). Measurement only: see
// board_power.h for why this never classifies "USB" vs "battery".
#include "board_power.h"
#include "board.h"
#include "esp_adc/adc_oneshot.h"
#include "esp_adc/adc_cali.h"
#include "esp_adc/adc_cali_scheme.h"
#include "esp_log.h"
#include "esp_timer.h"

static const char *TAG = "board_power";

#define SAMPLE_COUNT 8
#define ATTEN        ADC_ATTEN_DB_12   // widest range: fits the full divider output

static adc_oneshot_unit_handle_t s_adc;
static adc_cali_handle_t s_cali;
static adc_channel_t s_channel;
static bool s_cali_ok;
static bool s_ready;

bool board_power_init(void)
{
    adc_unit_t unit;
    if (adc_oneshot_io_to_channel(BOARD_BAT_ADC, &unit, &s_channel) != ESP_OK) {
        ESP_LOGE(TAG, "BOARD_BAT_ADC is not an ADC-capable pin");
        return false;
    }

    adc_oneshot_unit_init_cfg_t unit_cfg = { .unit_id = unit };
    if (adc_oneshot_new_unit(&unit_cfg, &s_adc) != ESP_OK) {
        ESP_LOGE(TAG, "adc_oneshot_new_unit failed");
        return false;
    }

    adc_oneshot_chan_cfg_t chan_cfg = { .atten = ATTEN, .bitwidth = ADC_BITWIDTH_DEFAULT };
    if (adc_oneshot_config_channel(s_adc, s_channel, &chan_cfg) != ESP_OK) {
        ESP_LOGE(TAG, "adc_oneshot_config_channel failed");
        return false;
    }

    adc_cali_curve_fitting_config_t cali_cfg = {
        .unit_id = unit, .chan = s_channel, .atten = ATTEN, .bitwidth = ADC_BITWIDTH_DEFAULT,
    };
    s_cali_ok = (adc_cali_create_scheme_curve_fitting(&cali_cfg, &s_cali) == ESP_OK);
    if (!s_cali_ok) ESP_LOGW(TAG, "no ADC calibration scheme available — reading raw mV");

    s_ready = true;
    return true;
}

bool board_power_read_mv(int *out_mv)
{
    if (!s_ready) return false;

    long sum_mv = 0;
    for (int i = 0; i < SAMPLE_COUNT; i++) {
        int raw;
        if (adc_oneshot_read(s_adc, s_channel, &raw) != ESP_OK) return false;
        int mv;
        if (s_cali_ok && adc_cali_raw_to_voltage(s_cali, raw, &mv) == ESP_OK) {
            sum_mv += mv;
        } else {
            sum_mv += raw;   // uncalibrated fallback: raw counts, not true mV
        }
    }
    *out_mv = (int)(sum_mv / SAMPLE_COUNT);
    return true;
}

// ---- ring buffer: see board_power.h for why (USB disappears exactly when unplugged) ----
// Measurement rig only (CONFIG_KNOB_POWER_DRAIN_RIG) — see board_power.h.
#ifdef CONFIG_KNOB_POWER_DRAIN_RIG

static board_power_log_entry_t s_log[BOARD_POWER_LOG_CAPACITY];
static size_t s_log_count;   // caps at BOARD_POWER_LOG_CAPACITY, then s_log_next wraps
static size_t s_log_next;    // index the next sample lands at

static void log_timer_cb(void *arg)
{
    (void)arg;
    int mv;
    if (!board_power_read_mv(&mv)) return;
    s_log[s_log_next] = (board_power_log_entry_t){
        .uptime_ms = (uint32_t)(esp_timer_get_time() / 1000),
        .mv = mv,
    };
    s_log_next = (s_log_next + 1) % BOARD_POWER_LOG_CAPACITY;
    if (s_log_count < BOARD_POWER_LOG_CAPACITY) s_log_count++;
}

void board_power_log_start(void)
{
    static esp_timer_handle_t timer;
    const esp_timer_create_args_t args = { .callback = log_timer_cb, .name = "power_log" };
    if (esp_timer_create(&args, &timer) != ESP_OK) {
        ESP_LOGE(TAG, "power log timer create failed");
        return;
    }
    esp_timer_start_periodic(timer, BOARD_POWER_LOG_PERIOD_MS * 1000ULL);
}

size_t board_power_log_dump(board_power_log_entry_t *out, size_t cap)
{
    size_t n = s_log_count < cap ? s_log_count : cap;
    // Oldest entry is s_log_next when the buffer has wrapped (full); otherwise it's index 0.
    size_t start = (s_log_count == BOARD_POWER_LOG_CAPACITY) ? s_log_next : 0;
    for (size_t i = 0; i < n; i++) {
        out[i] = s_log[(start + i) % BOARD_POWER_LOG_CAPACITY];
    }
    return n;
}

#endif // CONFIG_KNOB_POWER_DRAIN_RIG
