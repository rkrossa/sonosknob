// net.c — Wi-Fi lifecycle: driver init, STA join, reconnect-on-disconnect, RSSI, and the NVS-backed
// credential override. HTTP lives in net_http.c.
#include "net.h"
#include "esp_log.h"
#include "esp_wifi.h"
#include "esp_event.h"
#include "esp_netif.h"
#include "nvs_flash.h"
#include "nvs.h"
#include "freertos/FreeRTOS.h"
#include "freertos/event_groups.h"
#include <stdio.h>
#include <string.h>

static const char *TAG = "net";

#define WIFI_CONNECTED_BIT BIT0
static EventGroupHandle_t s_wifi_eg;

static bool s_has_creds;
static int  s_disconnect_streak;
static net_join_failing_cb_t s_join_failing_cb;
static volatile int s_last_disconnect_reason;  // see net_last_disconnect_reason()

// True once the configured network has been judged "not working" (NET_JOIN_FAIL_THRESHOLD
// disconnects, no IP) and provisioning's softAP has come up alongside it (WIFI_MODE_APSTA): the
// one radio is now shared, and retrying a network already known to be failing only takes it away
// from a phone trying to associate to the AP. Cleared the moment a specific network is dialled on
// purpose (apply_sta_config_ex — a fresh join request, or the dial-pick path, both say "try this
// one now") or provisioning ends (net_wifi_set_ap_active(false) — back to the normal forever-
// retry policy, nothing left to share the radio with).
static volatile bool s_sta_retry_suspended;

// Credentials saved by net_wifi_join() (NVS namespace "wifi"). True when a non-empty SSID exists.
static bool load_creds(char *ssid_out, size_t ssid_cap, char *pass_out, size_t pass_cap)
{
    nvs_handle_t h;
    if (nvs_open("wifi", NVS_READONLY, &h) != ESP_OK) return false;
    bool ok = (nvs_get_str(h, "ssid", ssid_out, &ssid_cap) == ESP_OK && ssid_out[0] != '\0');
    if (ok && nvs_get_str(h, "pass", pass_out, &pass_cap) != ESP_OK) pass_out[0] = '\0';
    nvs_close(h);
    return ok;
}

static void save_creds(const char *ssid, const char *pass)
{
    nvs_handle_t h;
    if (nvs_open("wifi", NVS_READWRITE, &h) != ESP_OK) return;
    nvs_set_str(h, "ssid", ssid);
    nvs_set_str(h, "pass", pass);
    nvs_commit(h);
    nvs_close(h);
}

// The whole reconnect policy: on start connect, on disconnect connect again. The Wi-Fi driver
// rate-limits this itself; for a battery device you would add a backoff here.
static void wifi_event_handler(void *arg, esp_event_base_t base, int32_t id, void *data)
{
    (void)arg;
    if (base == WIFI_EVENT && id == WIFI_EVENT_STA_START) {
        // With nothing configured, esp_wifi_connect() does not just no-op: it scans for ANY AP
        // matching an empty SSID, fails with WIFI_REASON_NO_AP_FOUND_W_COMPATIBLE_SECURITY (210),
        // and the DISCONNECTED branch below retries it forever — a continuous, pointless fight
        // for the one radio with whatever else needs it (provisioning's own warm-up scan, a
        // phone trying to associate). Nothing to connect to is not an event, so send nothing.
        if (s_has_creds && !s_sta_retry_suspended) esp_wifi_connect();
    } else if (base == WIFI_EVENT && id == WIFI_EVENT_STA_DISCONNECTED) {
        xEventGroupClearBits(s_wifi_eg, WIFI_CONNECTED_BIT);
        if (!s_has_creds) return;   // same reasoning as STA_START: nothing to retry
        // The reason separates a wrong password (15, four-way handshake timeout) from a name
        // that is not on the air (201) and from being kicked (2, 4). Without it every failure
        // reads the same and the first guess is always the network.
        const wifi_event_sta_disconnected_t *d = (const wifi_event_sta_disconnected_t *)data;
        s_last_disconnect_reason = d ? d->reason : 0;
        ESP_LOGW(TAG, "disconnected (reason %d) — reconnecting", d ? d->reason : -1);
        if (!s_sta_retry_suspended) esp_wifi_connect();
        if (++s_disconnect_streak >= NET_JOIN_FAIL_THRESHOLD) {
            s_disconnect_streak = 0;   // one callback per bad streak, not one per event after it
            ESP_LOGW(TAG, "%d disconnects in a row with no IP — this network is not working",
                     NET_JOIN_FAIL_THRESHOLD);
            // provision_init() arms this to bring the softAP up next (WIFI_MODE_APSTA): from
            // here on the radio is shared, so stop retrying a network already judged not working
            // rather than fight a phone trying to associate to the AP for it.
            if (s_join_failing_cb) { s_sta_retry_suspended = true; s_join_failing_cb(); }
        }
    } else if (base == IP_EVENT && id == IP_EVENT_STA_GOT_IP) {
        ip_event_got_ip_t *e = (ip_event_got_ip_t *)data;
        ESP_LOGI(TAG, "got IP " IPSTR, IP2STR(&e->ip_info.ip));
        s_disconnect_streak = 0;
        xEventGroupSetBits(s_wifi_eg, WIFI_CONNECTED_BIT);
    }
}

// `force_threshold` is net_wifi_join_hidden's own case (net.h): the visible join (force_
// threshold == false) leaves wc.sta.threshold at its zeroed default and lets the driver infer
// open-vs-WPA2 from the password, same as always.
static void apply_sta_config_ex(const char *ssid, const char *pass, wifi_scan_method_t method,
                                 bool force_threshold, wifi_auth_mode_t authmode)
{
    wifi_config_t wc = {0};
    snprintf((char *)wc.sta.ssid,     sizeof(wc.sta.ssid),     "%s", ssid);
    snprintf((char *)wc.sta.password, sizeof(wc.sta.password), "%s", pass);
    wc.sta.scan_method = method;
    if (force_threshold) wc.sta.threshold.authmode = authmode;
    ESP_ERROR_CHECK(esp_wifi_set_config(WIFI_IF_STA, &wc));
    s_sta_retry_suspended = false;   // a specific network was just dialled on purpose
}

static void apply_sta_config(const char *ssid, const char *pass)
{
    apply_sta_config_ex(ssid, pass, WIFI_FAST_SCAN, false, WIFI_AUTH_OPEN);
}

// The common tail of both net_wifi_join and net_wifi_join_hidden: disconnect (the event handler
// reconnects with whichever config was just applied), persist, and judge the new network on its
// own run rather than the old one's failures.
static bool finish_join(const char *ssid, const char *pass)
{
    s_last_disconnect_reason = 0;   // this attempt's own run judges itself, not the last one's
    if (esp_wifi_disconnect() != ESP_OK) return false;
    ESP_LOGI(TAG, "join: ssid='%s', reconnecting", ssid);  // password intentionally not logged
    save_creds(ssid, pass);
    s_has_creds = true;
    s_disconnect_streak = 0;
    return true;
}

void net_init(void)
{
    esp_err_t nv = nvs_flash_init();   // idempotent if app_main already did it
    if (nv == ESP_ERR_NVS_NO_FREE_PAGES || nv == ESP_ERR_NVS_NEW_VERSION_FOUND) {
        ESP_ERROR_CHECK(nvs_flash_erase());
        ESP_ERROR_CHECK(nvs_flash_init());
    }
    s_wifi_eg = xEventGroupCreate();
    ESP_ERROR_CHECK(esp_netif_init());
    ESP_ERROR_CHECK(esp_event_loop_create_default());
    esp_netif_create_default_wifi_sta();

    wifi_init_config_t cfg = WIFI_INIT_CONFIG_DEFAULT();
    ESP_ERROR_CHECK(esp_wifi_init(&cfg));
    ESP_ERROR_CHECK(esp_event_handler_instance_register(WIFI_EVENT, ESP_EVENT_ANY_ID, wifi_event_handler, NULL, NULL));
    ESP_ERROR_CHECK(esp_event_handler_instance_register(IP_EVENT, IP_EVENT_STA_GOT_IP, wifi_event_handler, NULL, NULL));

    char nv_ssid[33] = {0}, nv_pass[65] = {0};
    bool has_nv = load_creds(nv_ssid, sizeof(nv_ssid), nv_pass, sizeof(nv_pass));
    s_has_creds = has_nv;
    ESP_ERROR_CHECK(esp_wifi_set_mode(WIFI_MODE_STA));
    if (has_nv) apply_sta_config(nv_ssid, nv_pass);
    ESP_ERROR_CHECK(esp_wifi_start());
    // README item 5: association must survive the light-sleep excursions by DTIM rather than by
    // luck now that the CPU sleeps between uses. Nothing here holds a socket open (every SOAP
    // call and SSDP window opens and closes its own — sonos_ctl_http.c, sonos_ctl_ssdp_io.c), so
    // modem-sleep power saving costs nothing a fire-and-forget command would notice.
    ESP_ERROR_CHECK(esp_wifi_set_ps(WIFI_PS_MIN_MODEM));
    if (has_nv) {
        ESP_LOGI(TAG, "Wi-Fi STA starting (ssid=%s [NVS])", nv_ssid);
    } else {
        ESP_LOGI(TAG, "Wi-Fi STA: no stored credentials — provisioning should take over");
    }
}

bool net_is_connected(void)
{
    return s_wifi_eg && (xEventGroupGetBits(s_wifi_eg) & WIFI_CONNECTED_BIT);
}

bool net_wait_connected(uint32_t timeout_ms)
{
    if (!s_wifi_eg) return false;
    EventBits_t bits = xEventGroupWaitBits(s_wifi_eg, WIFI_CONNECTED_BIT, pdFALSE, pdTRUE,
                                           pdMS_TO_TICKS(timeout_ms));
    return (bits & WIFI_CONNECTED_BIT) != 0;
}

int net_rssi(void)
{
    wifi_ap_record_t ap;
    return (esp_wifi_sta_get_ap_info(&ap) == ESP_OK) ? ap.rssi : 0;
}

bool net_wifi_join(const char *ssid, const char *pass)
{
    if (!ssid || ssid[0] == '\0') { ESP_LOGE(TAG, "join: empty ssid"); return false; }
    if (!pass) pass = "";
    apply_sta_config(ssid, pass);
    return finish_join(ssid, pass);
}

bool net_wifi_join_hidden(const char *ssid, const char *pass, bool open)
{
    if (!ssid || ssid[0] == '\0') { ESP_LOGE(TAG, "join (hidden): empty ssid"); return false; }
    if (!pass) pass = "";
    apply_sta_config_ex(ssid, pass, WIFI_ALL_CHANNEL_SCAN, true,
                        open ? WIFI_AUTH_OPEN : WIFI_AUTH_WPA2_PSK);
    return finish_join(ssid, pass);
}

void net_wifi_set_ap_active(bool ap_active)
{
    ESP_ERROR_CHECK(esp_wifi_set_ps(ap_active ? WIFI_PS_NONE : WIFI_PS_MIN_MODEM));
    if (!ap_active) s_sta_retry_suspended = false;   // provisioning over: resume retrying forever
}

bool net_has_credentials(void) { return s_has_creds; }

void net_forget_credentials(void)
{
    nvs_handle_t h;
    if (nvs_open("wifi", NVS_READWRITE, &h) == ESP_OK) {
        nvs_erase_key(h, "ssid");   // ESP_ERR_NVS_NOT_FOUND if already gone — fine either way
        nvs_erase_key(h, "pass");
        nvs_commit(h);
        nvs_close(h);
    }
    s_has_creds = false;
}

void net_set_join_failing_cb(net_join_failing_cb_t cb) { s_join_failing_cb = cb; }

int net_last_disconnect_reason(void) { return s_last_disconnect_reason; }
