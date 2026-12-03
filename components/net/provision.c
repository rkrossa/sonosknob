// provision.c — the knob's own open AP + a one-page Wi-Fi setup server, for when there is
// nothing usable to join. ESP-IDF glue, not host-tested; the decisions it calls out to
// (provision_scan_reduce, provision_form_parse, provision_page_render) are pure and are.
//
// Lifecycle: provision_init() (called once after net_init()) starts the AP immediately if
// net_has_credentials() is false, or arms net's join-failing callback to start it later if the
// configured network keeps failing. STA keeps running alongside the AP (WIFI_MODE_APSTA) so an
// existing network coming back does not need the phone.
//
// Teardown's authority is the screen, not this file: APP_SURFACE_PROVISION being current is what
// is allowed to keep the AP up (app_nav_provision_ap_should_be_up, app_screen.c's tick calls
// provision_stop() the moment that goes false) — a security requirement, not a tidy-up, since the
// AP+server must never sit up in a kitchen with nobody mid-setup. A successful POST /join and the
// provisioning screen's own Demo offer both still call provision_stop() directly the moment they
// know the surface is about to leave (a POST reply must reach the phone before the socket that
// carried it closes; the one tick-boundary gap that leaves is what the tick's own backstop check
// exists to catch, not either of these two call sites) — both reach the same one function, and
// the tick re-asserts the invariant regardless of why or whether either one ran.
#include "provision.h"
#include "net.h"
#include "provision_scan_pure.h"
#include "provision_form_pure.h"
#include "provision_page_pure.h"
#include "provision_dns_pure.h"
#include "provision_captive_pure.h"
#include "provision_scratch.h"
#include "esp_wifi.h"
#include "esp_netif.h"
#include "esp_http_server.h"
#include "esp_heap_caps.h"
#include "esp_attr.h"
#include "esp_log.h"
#include "esp_timer.h"
#include "esp_random.h"
#include "nvs.h"
#include "freertos/FreeRTOS.h"
#include "freertos/task.h"
#include "freertos/semphr.h"
#include "lwip/sockets.h"
#include "lwip/ip4_addr.h"
#include <string.h>
#include <stdio.h>

static const char *TAG = "provision";

// PROVISION_SCAN_MAX (24) max-length, open-SSID rows (the two-step rework's largest case: an
// open row's whole row is its own <form>, which runs longer than a secured row's plain <a>) at
// the styled page's own per-row size is about 17 KB worst case; every other view this buffer is
// reused for (the per-network join view, both hidden-network views) is under 3 KB. 32768 is
// PSRAM against 8 MB — free margin, not a measurement — so this stays well clear of the edge
// even if a row size grows again. provision_page_render() truncates rather than overflows if it
// is ever wrong anyway, and root_get() logs it when it does (see below) — the size is checked at
// runtime, not just claimed in this comment.
#define PAGE_BUF_CAP  32768
// "ssid=<32 B, %-escaped worst case 96 B>&pass=<64 B, escaped 192 B>" plus margin.
#define JOIN_BODY_CAP 512
// How long a POST /join waits for net_wifi_join() to resolve before answering "failed". Blocks
// the one httpd worker for up to this long; acceptable because provisioning expects one phone at
// a time, not concurrent traffic. Reuses sonos_ctl_task.c's WAIT_FOR_WIFI_MS: the one existing
// "how long is it reasonable to wait for a join" number in this codebase.
#define JOIN_WAIT_MS  15000
// Scan results beyond this are still deduped/sorted by the pure layer but never make it off the
// device into provision_net_t: a generous multiple of PROVISION_SCAN_MAX bounds the PSRAM scratch.
#define RAW_SCAN_MAX (PROVISION_SCAN_MAX * 3)

// Captive-portal DNS: a UDP/53 responder that answers every plain A query with our own address,
// so a phone joined to "Knob-setup" resolves any hostname to us without typing an address — see
// provision_dns_pure.h for the (host-tested) query parse/reply build this task calls into. The
// recv timeout is how often the stop flag is polled, not an expected request rate.
#define DNS_PORT          53
#define DNS_POLL_MS       200
#define DNS_STOP_WAIT_MS  500

static httpd_handle_t   s_server;
static uint8_t         *s_page_buf;    // PSRAM, freed in provision_stop()
static bool              s_active;
static bool              s_starting;    // provisioning_start_task is mid-flight (warm scan, AP, httpd)
static bool              s_ap_netif_created;
static esp_netif_t      *s_ap_netif;

// ------------------------------------------------------------------------- join status --

// How long JOINED/FAILED stays on screen before reverting to WAITING. For a success the AP is
// already down for good by the time this fires, so provision_is_active() is already false and
// WAITING lets the surface leave PROVISION for Now Playing. For a failure, start_provisioning()
// has already brought the AP back up (see join_attempt_task) before this fires, so WAITING shows
// the QR again — "briefly" rather than instantly, so the word on screen is actually readable.
#define PROVISION_JOIN_RESULT_MS 2200

static SemaphoreHandle_t      s_join_mutex;
static provision_join_status_t s_join_status;   // {0} == PROVISION_JOIN_WAITING, correct at boot
static esp_timer_handle_t     s_join_result_timer;

static void ensure_join_mutex(void) {
    if (!s_join_mutex) s_join_mutex = xSemaphoreCreateMutex();
}

static void set_join_status(provision_join_status_t st) {
    ensure_join_mutex();
    xSemaphoreTake(s_join_mutex, portMAX_DELAY);
    s_join_status = st;
    xSemaphoreGive(s_join_mutex);
}

provision_join_status_t provision_get_join_status(void) {
    ensure_join_mutex();
    xSemaphoreTake(s_join_mutex, portMAX_DELAY);
    provision_join_status_t st = s_join_status;
    xSemaphoreGive(s_join_mutex);
    return st;
}

// Fires PROVISION_JOIN_RESULT_MS after a JOINED/FAILED is set — reverts to WAITING, unless a
// fresh POST already moved it on to another JOINING in the meantime (checked, not assumed). A
// FAILED revert is held off while s_active is still false: start_provisioning()'s own warm-up
// scan can run longer than the display window, and WAITING with the AP not back up yet would
// let the surface leave PROVISION before there is a QR to show — this just re-checks shortly
// rather than busy-waiting.
static void join_result_timer_cb(void *arg) {
    (void)arg;
    ensure_join_mutex();
    xSemaphoreTake(s_join_mutex, portMAX_DELAY);
    provision_join_state_t state = s_join_status.state;
    xSemaphoreGive(s_join_mutex);

    if (state == PROVISION_JOIN_FAILED && !s_active) {
        esp_timer_start_once(s_join_result_timer, 300 * 1000);
        return;
    }
    xSemaphoreTake(s_join_mutex, portMAX_DELAY);
    if (s_join_status.state == PROVISION_JOIN_JOINED || s_join_status.state == PROVISION_JOIN_FAILED) {
        s_join_status = provision_join_waiting();
    }
    xSemaphoreGive(s_join_mutex);
}

static void ensure_join_result_timer(void) {
    if (s_join_result_timer) return;
    const esp_timer_create_args_t targs = {
        .callback = join_result_timer_cb, .name = "prov_join_res", .dispatch_method = ESP_TIMER_TASK,
    };
    esp_timer_create(&targs, &s_join_result_timer);
}

static void arm_join_result_timer(void) {
    ensure_join_result_timer();
    if (s_join_result_timer) esp_timer_start_once(s_join_result_timer, PROVISION_JOIN_RESULT_MS * 1000);
}

// Defined down in the lifecycle section; join_attempt_task (below) needs to bring the AP back
// up on a failed attempt, same call provision_init()/provision_start() make.
static void start_provisioning(void);

// ------------------------------------------------------------------------- AP password --

// Own NVS namespace, deliberately not "wifi" (net.c's, cleared by net_forget_credentials()):
// this passphrase belongs to the knob's own AP, not to a household network, so forgetting one
// must never change how someone gets back onto the other.
#define PW_NVS_NAMESPACE "provision"
#define PW_NVS_KEY       "ap_pass"

static char s_ap_password[PROVISION_PW_CAP];
static bool s_ap_password_ready;

// provision_pw_from_random's byte source: esp_fill_random() into a small buffer, one byte
// handed out per call — esp_fill_random is the hardware RNG (RNG peripheral mixed with the
// Wi-Fi/BT radio noise source, per the ESP-IDF TRNG docs), not a PRNG seeded from anything
// guessable like the MAC.
typedef struct { uint8_t buf[32]; size_t pos; } rand_src_t;

static uint8_t next_random_byte(void *ctx)
{
    rand_src_t *r = (rand_src_t *)ctx;
    if (r->pos >= sizeof(r->buf)) r->pos = 0;
    if (r->pos == 0) esp_fill_random(r->buf, sizeof(r->buf));
    return r->buf[r->pos++];
}

// Generates a fresh password only the first time this ever runs on this device (no stored
// value in NVS yet), otherwise reuses exactly what is already there — a password that changed
// every boot would invalidate a QR someone is mid-scan of. One nvs_set_str()+commit() total,
// for the device's whole life, not one per boot.
static void load_or_generate_password(void)
{
    nvs_handle_t h;
    if (nvs_open(PW_NVS_NAMESPACE, NVS_READWRITE, &h) != ESP_OK) {
        ESP_LOGE(TAG, "AP password: nvs_open failed, generating in RAM only (will not survive reboot)");
        rand_src_t r = {.pos = 0};
        provision_pw_from_random(next_random_byte, &r, s_ap_password);
        return;
    }
    size_t cap = sizeof(s_ap_password);
    if (nvs_get_str(h, PW_NVS_KEY, s_ap_password, &cap) == ESP_OK && s_ap_password[0] != '\0') {
        ESP_LOGI(TAG, "AP password: reusing stored passphrase");
    } else {
        rand_src_t r = {.pos = 0};
        provision_pw_from_random(next_random_byte, &r, s_ap_password);
        nvs_set_str(h, PW_NVS_KEY, s_ap_password);
        nvs_commit(h);
        ESP_LOGI(TAG, "AP password: generated and stored a new passphrase");
    }
    nvs_close(h);
}

static void ensure_ap_password(void)
{
    if (s_ap_password_ready) return;
    load_or_generate_password();
    s_ap_password_ready = true;
}

const char *provision_get_password(void)
{
    ensure_ap_password();
    return s_ap_password;
}

// The knob's own network list (README item 4 loop 3): a background task refreshes this cache
// while provisioning is active, well away from the LVGL lock (app_screen_provision.c only ever
// reads it through provision_get_networks()). A scan takes the one radio off-channel for its
// whole duration, so it is kept rare and is skipped outright once a phone is associated —
// provision_scan_should_run() is the (host-tested) decision, s_sta_associated the evidence for
// it, kept current by the WIFI_EVENT_AP_STACONNECTED/STADISCONNECTED handler below.
#define KNOB_SCAN_PERIOD_MS 12000
static SemaphoreHandle_t s_net_mutex;
static TaskHandle_t      s_scan_task;
static provision_net_t   s_cached_nets[PROVISION_SCAN_MAX];
static size_t            s_cached_count;
static volatile bool     s_sta_associated;
static bool              s_ap_event_handler_registered;

static TaskHandle_t      s_dns_task;
static volatile bool     s_dns_stop;
static SemaphoreHandle_t s_dns_done;
// Off dns_task's own stack per the board's own rule for network receive buffers (see
// sonos_ctl_ssdp_io.c's s_ssdp_buf) — small, but still never a task-local array.
EXT_RAM_BSS_ATTR static uint8_t s_dns_query[PROVISION_DNS_MAX_QUERY];
EXT_RAM_BSS_ATTR static uint8_t s_dns_reply[PROVISION_DNS_MAX_REPLY];

// ------------------------------------------------------------------------- scan --

static size_t scan_and_reduce(provision_net_t *out, size_t out_cap)
{
    wifi_scan_config_t cfg = {0};
    // Blocking: the httpd worker calling this has nothing else to do until it has an answer.
    esp_err_t err = esp_wifi_scan_start(&cfg, true);
    if (err != ESP_OK) {
        ESP_LOGW(TAG, "scan_start failed: %d", err);
        return 0;
    }

    uint16_t num = 0;
    esp_wifi_scan_get_ap_num(&num);
    if (num == 0) return 0;
    if (num > RAW_SCAN_MAX) num = RAW_SCAN_MAX;

    wifi_ap_record_t *raw = heap_caps_malloc(num * sizeof(wifi_ap_record_t), MALLOC_CAP_SPIRAM);
    if (!raw) { ESP_LOGE(TAG, "scan: raw alloc failed"); return 0; }
    uint16_t got = num;
    esp_wifi_scan_get_ap_records(&got, raw);

    provision_net_t *pure = heap_caps_malloc(got * sizeof(provision_net_t), MALLOC_CAP_SPIRAM);
    if (!pure) { heap_caps_free(raw); ESP_LOGE(TAG, "scan: pure alloc failed"); return 0; }
    for (uint16_t i = 0; i < got; i++) {
        snprintf(pure[i].ssid, sizeof(pure[i].ssid), "%s", (const char *)raw[i].ssid);
        pure[i].rssi = raw[i].rssi;
        pure[i].secure = raw[i].authmode != WIFI_AUTH_OPEN;
        // wifi_ap_record_t carries no band field in this ESP-IDF version — only the 802.11
        // channel number (`primary`) — so provision_band_from_channel() is the only source.
        pure[i].band = provision_band_from_channel(raw[i].primary);
    }
    heap_caps_free(raw);
    size_t n = provision_scan_reduce(pure, got, out, out_cap);
    heap_caps_free(pure);
    return n;
}

// File scope, not a function local: PROVISION_SCAN_MAX (24) provision_net_t entries is
// ~960 B, which on its own looks affordable, but it is one of several buffers stacked along
// the httpd worker's one 4096 B, internal-RAM task (esp_http_server creates exactly one
// worker task; see provision_scratch.h) the moment a request chain reaches it — see
// s_root_nets below for the one that actually overflowed. This one (run_scan_into_cache's
// own scratch) is only ever touched by one caller at a time in practice — scan_task's
// periodic refill, the warm-up before the AP comes up, and POST /rescan's on-demand refresh
// all go through esp_wifi_scan_start(), which is itself not reentrant across callers, so two
// genuinely concurrent calls here were never safe regardless of this buffer.
static PROVISION_SCRATCH_ATTR provision_net_t s_scan_scratch[PROVISION_SCAN_MAX];

// One blocking scan, straight into the cache. The one place that does that — scan_task's periodic
// refill, the warm-up before the AP ever comes up, and POST /rescan's on-demand refresh all call
// this rather than each keeping their own copy of "scan, then take the lock and store it".
static void run_scan_into_cache(void)
{
    size_t n = scan_and_reduce(s_scan_scratch, PROVISION_SCAN_MAX);
    xSemaphoreTake(s_net_mutex, portMAX_DELAY);
    memcpy(s_cached_nets, s_scan_scratch, n * sizeof(provision_net_t));
    s_cached_count = n;
    xSemaphoreGive(s_net_mutex);
}

static void scan_task(void *arg)
{
    (void)arg;
    for (;;) {
        if (provision_scan_should_run(s_sta_associated)) run_scan_into_cache();
        vTaskDelay(pdMS_TO_TICKS(KNOB_SCAN_PERIOD_MS));
    }
}

// A phone that leaves the radio alone can still associate and get a lease during the gap
// between two scans; one that lands mid-scan sees the AP vanish and iOS calls that "cannot
// join". Tracking association state (rather than reacting to only the first attempt) also
// covers "connects, then drops" — the scan that follows a successful join is the one case that
// would have torn it straight back down.
static void ap_sta_event_handler(void *arg, esp_event_base_t base, int32_t id, void *data)
{
    (void)arg; (void)data;
    if (base != WIFI_EVENT) return;
    if (id == WIFI_EVENT_AP_STACONNECTED) {
        s_sta_associated = true;
        ESP_LOGI(TAG, "AP: station associated");
    } else if (id == WIFI_EVENT_AP_STADISCONNECTED) {
        s_sta_associated = false;
        ESP_LOGI(TAG, "AP: station left");
    }
}

size_t provision_get_networks(provision_net_t *out, size_t cap)
{
    if (!s_net_mutex || !out) return 0;
    xSemaphoreTake(s_net_mutex, portMAX_DELAY);
    size_t n = s_cached_count < cap ? s_cached_count : cap;
    memcpy(out, s_cached_nets, n * sizeof(provision_net_t));
    xSemaphoreGive(s_net_mutex);
    return n;
}

// ------------------------------------------------------------------------- captive DNS --

// One UDP/53 socket, bound for as long as provisioning is up. Every datagram goes through
// provision_dns_build_reply() (host-tested, bounded, allocation-free) — a malformed, truncated,
// oversized or simply non-A query is answered with nothing rather than guessed at, since the
// client on the open AP is by definition unauthenticated. recv uses a short timeout purely so
// the loop notices s_dns_stop promptly; it is not a retry or backoff of any kind.
static void dns_task(void *arg) {
    (void)arg;
    // PROVISION_AP_IP_* (provision.h) — the one place these octets are written.
    const uint8_t ip[4] = {PROVISION_AP_IP_A, PROVISION_AP_IP_B, PROVISION_AP_IP_C, PROVISION_AP_IP_D};

    int fd = lwip_socket(AF_INET, SOCK_DGRAM, IPPROTO_UDP);
    if (fd < 0) {
        ESP_LOGE(TAG, "dns: socket() failed");
        xSemaphoreGive(s_dns_done);
        vTaskDelete(NULL);
        return;
    }
    struct timeval tv = { .tv_sec = 0, .tv_usec = DNS_POLL_MS * 1000 };
    lwip_setsockopt(fd, SOL_SOCKET, SO_RCVTIMEO, &tv, sizeof(tv));
    struct sockaddr_in addr = {
        .sin_family = AF_INET, .sin_port = htons(DNS_PORT), .sin_addr.s_addr = htonl(INADDR_ANY),
    };
    if (lwip_bind(fd, (struct sockaddr *)&addr, sizeof(addr)) != 0) {
        ESP_LOGE(TAG, "dns: bind(:%d) failed", DNS_PORT);
        lwip_close(fd);
        xSemaphoreGive(s_dns_done);
        vTaskDelete(NULL);
        return;
    }

    ESP_LOGI(TAG, "dns: answering captive queries on :%d", DNS_PORT);
    while (!s_dns_stop) {
        struct sockaddr_in src;
        socklen_t src_len = sizeof(src);
        int got = lwip_recvfrom(fd, s_dns_query, sizeof(s_dns_query), 0,
                                 (struct sockaddr *)&src, &src_len);
        if (got <= 0) continue;   // poll timeout or a dropped datagram: loop back to the stop check
        size_t rlen = provision_dns_build_reply(s_dns_query, (size_t)got, ip,
                                                 s_dns_reply, sizeof(s_dns_reply));
        if (rlen == 0) continue;   // not a plain A query, or malformed: ignore it, not a real resolver
        lwip_sendto(fd, s_dns_reply, rlen, 0, (struct sockaddr *)&src, src_len);
    }
    lwip_close(fd);
    ESP_LOGI(TAG, "dns: stopped");
    xSemaphoreGive(s_dns_done);
    vTaskDelete(NULL);
}

static void start_captive_dns(void) {
    if (!s_dns_done) s_dns_done = xSemaphoreCreateBinary();
    s_dns_stop = false;
    if (xTaskCreate(dns_task, "prov_dns", 4096, NULL, tskIDLE_PRIORITY + 1, &s_dns_task) != pdPASS) {
        ESP_LOGE(TAG, "dns: task create failed");
        s_dns_task = NULL;
    }
}

static void stop_captive_dns(void) {
    if (!s_dns_task) return;
    s_dns_stop = true;
    xSemaphoreTake(s_dns_done, pdMS_TO_TICKS(DNS_STOP_WAIT_MS));
    s_dns_task = NULL;
}

// ------------------------------------------------------------------------- routes --

// Safari's HTTPS-First rewrites a plain http:// address before the user ever sees it, and a
// self-signed cert here would put a full-page warning in front of every visitor — so instead of
// serving a page over https, every plain-HTTP request that is not one of the real routes below
// gets redirected to the one page we do serve (GET /, over http). Used both by the named probe
// handlers (iOS/Android/Windows's well-known check URLs) and the catch-all 404 handler (any
// other host or path, since the exact probe URL changes between OS versions).
static esp_err_t redirect_to_root(httpd_req_t *req) {
    httpd_resp_set_status(req, "302 Found");
    httpd_resp_set_hdr(req, "Location", "/");
    return httpd_resp_send(req, NULL, 0);
}

static esp_err_t probe_get(httpd_req_t *req) { return redirect_to_root(req); }

static esp_err_t not_found_handler(httpd_req_t *req, httpd_err_code_t err) {
    (void)err;
    return redirect_to_root(req);
}

// A request esp_http_server's own parser rejects (URI/headers over CONFIG_HTTPD_MAX_URI_LEN /
// CONFIG_HTTPD_MAX_REQ_HDR_LEN, or any other unexpected parse state) never reaches a route handler
// of ours, so without this it is invisible here — the phone sees "a problem occurred" and nothing
// is logged with enough detail to tell why. req->uri is a fixed-size array embedded in httpd_req_t
// (safe to print even when, per esp_http_server's own doc on httpd_err_handler_func_t, its content
// is not guaranteed complete for a request parsed only partway). Registered for the three codes
// httpd_parse.c's parse_block can hand back before any handler runs; httpd_resp_send_err still has
// to be called explicitly once a handler is registered, or the client gets no response at all.
static esp_err_t parse_err_handler(httpd_req_t *req, httpd_err_code_t err) {
    ESP_LOGW(TAG, "request rejected before a handler ran: code=%d uri='%s'", (int)err, req->uri);
    return httpd_resp_send_err(req, err, NULL);
}

// File scope: root_get runs on esp_http_server's one worker task, HTTPD_DEFAULT_CONFIG()'s
// 4096 B internal-RAM stack (stack_size/task_caps, unchanged by this file — see
// provision_scratch.h). This array alone (~960 B) was affordable; combined with
// provision_page_render's own style/row/esc scratch (now also file scope — see
// provision_page_pure.c) it was not. That combination, on one request's call chain on one
// 4 KB stack, is what tripped the canary the moment the cached scan list was non-empty — the
// captured panic's "GEGuru Meditation Error" is this function's own "GET /: ..." ESP_LOGI
// line cut off mid-write by the overflow, the two sharing one UART.
static PROVISION_SCRATCH_ATTR provision_net_t s_root_nets[PROVISION_SCAN_MAX];

static esp_err_t root_get(httpd_req_t *req)
{
    // Reads scan_task's cache rather than blocking on its own esp_wifi_scan_start(): a phone
    // loading this page is, by definition, freshly associated — exactly the moment a multi-
    // second off-channel scan of its own would be most likely to drop it.
    size_t n = provision_get_networks(s_root_nets, PROVISION_SCAN_MAX);
    ESP_LOGI(TAG, "GET /: %u network(s) from cache", (unsigned)n);
    size_t len = provision_page_render(s_root_nets, n, (char *)s_page_buf, PAGE_BUF_CAP);
    // provision_page_render's own contract: truncated rather than overflowed, == cap-1 means it
    // ran out of room. A silently short page is worse than a buffer that costs nothing (PSRAM) —
    // log it so a cut-off list shows up here instead of just looking like the list ended.
    if (len == PAGE_BUF_CAP - 1) {
        ESP_LOGW(TAG, "page truncated: %u network(s) did not fit PAGE_BUF_CAP=%u",
                 (unsigned)n, (unsigned)PAGE_BUF_CAP);
    }
    httpd_resp_set_type(req, "text/html");
    return httpd_resp_sendstr(req, (char *)s_page_buf);
}

// See provision.h: root_get's own call chain, worst-case synthetic data, no phone/AP/scan
// needed since the fault this proves against (the httpd worker's 4096 B internal-RAM stack
// overflowing under root_get -> provision_page_render -> append_row) is in rendering, not in
// the network.
size_t provision_render_page_for_test(void)
{
    if (!s_page_buf) {
        s_page_buf = heap_caps_malloc(PAGE_BUF_CAP, MALLOC_CAP_SPIRAM);
        if (!s_page_buf) return 0;
    }
    for (size_t i = 0; i < PROVISION_SCAN_MAX; i++) {
        // Every byte a HTML-escape worst case (&quot;), locked so append_row takes its longer
        // branch — the same worst case test_provision_page.c's test_page_render_never_overflows
        // already proves on the host; this proves it again on the real target's real stack.
        memset(s_root_nets[i].ssid, '&', PROVISION_SSID_CAP - 1);
        s_root_nets[i].ssid[PROVISION_SSID_CAP - 1] = '\0';
        s_root_nets[i].rssi = -40;
        s_root_nets[i].secure = true;
        s_root_nets[i].band = PROVISION_BAND_2_4GHZ;
    }
    return provision_page_render(s_root_nets, PROVISION_SCAN_MAX, (char *)s_page_buf, PAGE_BUF_CAP);
}

// Deliberate, on-demand refresh (POST so a page reload can't accidentally repeat it): runs one
// blocking scan — off-channel for its whole duration, same cost scan_task always had — then
// redirects back to "/" (303, not 200: a reload of this response must re-GET the page, not
// re-POST the scan). A phone that is the one asking may itself drop mid-scan; that is the
// deliberate brief pause this button is honest about, unlike the old 4 s background sweep.
static esp_err_t rescan_post(httpd_req_t *req)
{
    run_scan_into_cache();
    httpd_resp_set_status(req, "303 See Other");
    httpd_resp_set_hdr(req, "Location", "/");
    return httpd_resp_send(req, NULL, 0);
}

// File scope rather than a join_post/hidden_join_post local: both run on esp_http_server's
// one worker task (4096 B, internal RAM), serially, so sharing one buffer is safe, and the
// house rule (components/sonos/include/sonos_scratch.h) is "never a task local" without a
// size exception.
static PROVISION_SCRATCH_ATTR char s_join_body[JOIN_BODY_CAP];

// Reads the whole body into body[cap) (NUL-terminated) and returns how many bytes, or -1 on a
// bad/oversized/truncated request (caller has already answered 400 in that case). Shared by
// join_post and hidden_join_post: the two forms differ only in what they do with the bytes.
static int read_join_body(httpd_req_t *req, char *body, size_t cap)
{
    size_t total = req->content_len;
    if (total == 0 || total >= cap) {
        httpd_resp_send_err(req, HTTPD_400_BAD_REQUEST, "bad body");
        return -1;
    }
    size_t got = 0;
    while (got < total) {
        int n = httpd_req_recv(req, body + got, total - got);
        if (n <= 0) return -1;
        got += (size_t)n;
    }
    body[got] = '\0';
    return (int)got;
}

// ---- the join attempt itself: off the httpd worker, with the AP already down ----
//
// An ESP32 has one radio for both the softAP and the station. The setup AP sits on its own
// fixed channel (start_softap()'s ap.ap.channel); the household network the owner is joining
// can be on any other. With the AP still up, the station cannot be moved off the AP's channel to
// go find and authenticate to the target network — on the real board this is exactly what was
// observed: a join to a real household network (correct SSID, WPA2-length password) times out at
// the full JOIN_WAIT_MS every time, with POST /join logging "-> failed". net_last_disconnect_
// reason() below is what tells WRONG_PASSWORD (15/202) apart from the station never even finding
// the target (200/201/210-212) — watch for which one actually shows up on the next real attempt,
// now that the AP comes down first; that is the live confirmation this fix still needs. Either
// way, the AP must come down BEFORE the attempt, not after a success — which also means the
// phone's own page can never carry the final result; the knob's own screen (app_screen_
// provision.c, via provision_get_join_status()) is the only place it can still appear, exactly
// the progress display this feature already builds.
//
// One attempt in flight at a time, same as every other provisioning request (one phone at a
// time by design) — this scratch copy exists so the attempt survives past read_join_body()
// reusing s_join_body for whatever request comes next.
typedef struct {
    char ssid[PROVISION_SSID_MAX + 1];
    char pass[PROVISION_PASS_MAX + 1];
    bool hidden;
    bool open;   // hidden_join_post's own hand-picked security; ignored unless hidden
} join_attempt_t;
static PROVISION_SCRATCH_ATTR join_attempt_t s_join_attempt;

static void join_attempt_task(void *arg)
{
    (void)arg;
    join_attempt_t a = s_join_attempt;   // local copy: safe the instant this task starts, since
                                          // nothing else writes s_join_attempt until the NEXT
                                          // POST, which cannot reach this httpd worker until the
                                          // AP this call is about to tear down comes back up
    set_join_status(provision_join_start(a.ssid));
    provision_stop();   // AP down: the radio is STA-only now, free to follow the target's channel

    bool ok = a.hidden ? net_wifi_join_hidden(a.ssid, a.pass, a.open)
                        : net_wifi_join(a.ssid, a.pass);
    ok = ok && net_wait_connected(JOIN_WAIT_MS);

    if (ok) {
        ESP_LOGI(TAG, "join: ssid='%s' -> joined", a.ssid);
        set_join_status(provision_join_succeed(a.ssid));
    } else {
        int reason = net_last_disconnect_reason();
        provision_fail_reason_t category = provision_join_reason_from_wifi(reason);
        ESP_LOGW(TAG, "join: ssid='%s' -> failed (wifi reason %d)", a.ssid, reason);
        set_join_status(provision_join_fail(a.ssid, category));
        start_provisioning();   // the QR must come back for another attempt — see provision.h
    }
    arm_join_result_timer();
    vTaskDelete(NULL);
}

static esp_err_t join_post(httpd_req_t *req)
{
    int got = read_join_body(req, s_join_body, sizeof(s_join_body));
    if (got < 0) return ESP_OK;

    provision_form_t f = provision_form_parse(s_join_body, (size_t)got);
    if (!f.ok) {
        ESP_LOGW(TAG, "POST /join: bad form, no attempt made");
        provision_result_render(false, f.ssid, (char *)s_page_buf, PAGE_BUF_CAP);
        httpd_resp_set_type(req, "text/html");
        return httpd_resp_sendstr(req, (char *)s_page_buf);
    }

    s_join_attempt = (join_attempt_t){ .hidden = false };
    snprintf(s_join_attempt.ssid, sizeof(s_join_attempt.ssid), "%s", f.ssid);
    snprintf(s_join_attempt.pass, sizeof(s_join_attempt.pass), "%s", f.pass);
    ESP_LOGI(TAG, "POST /join: ssid='%s' — taking the AP down to attempt it", f.ssid);

    provision_join_attempt_view_render(f.ssid, (char *)s_page_buf, PAGE_BUF_CAP);
    httpd_resp_set_type(req, "text/html");
    esp_err_t send_err = httpd_resp_sendstr(req, (char *)s_page_buf);
    // Only after the response is fully out: provision_stop() (inside the task) stops this very
    // httpd server, which an httpd handler must never do to itself.
    xTaskCreate(join_attempt_task, "prov_join", 4096, NULL, tskIDLE_PRIORITY + 1, NULL);
    return send_err;
}

// A hidden network answers no probe, so it is never one of the rows GET / lists — this is the
// one form where the SSID is typed and the security is hand-picked (provision_hidden_form_parse)
// rather than read off a scan record. net_wifi_join_hidden sets the esp_wifi fields that choice
// implies (net.h); everything else — the attempt itself, persistence, the AP teardown — is the
// same as the listed-network path above.
static esp_err_t hidden_join_post(httpd_req_t *req)
{
    int got = read_join_body(req, s_join_body, sizeof(s_join_body));
    if (got < 0) return ESP_OK;

    provision_hidden_form_t f = provision_hidden_form_parse(s_join_body, (size_t)got);
    if (!f.ok) {
        ESP_LOGW(TAG, "POST /join-hidden: bad form, no attempt made");
        provision_result_render(false, f.ssid, (char *)s_page_buf, PAGE_BUF_CAP);
        httpd_resp_set_type(req, "text/html");
        return httpd_resp_sendstr(req, (char *)s_page_buf);
    }

    s_join_attempt = (join_attempt_t){ .hidden = true, .open = f.open };
    snprintf(s_join_attempt.ssid, sizeof(s_join_attempt.ssid), "%s", f.ssid);
    snprintf(s_join_attempt.pass, sizeof(s_join_attempt.pass), "%s", f.pass);
    ESP_LOGI(TAG, "POST /join-hidden: ssid='%s' open=%d — taking the AP down to attempt it",
             f.ssid, f.open);

    provision_join_attempt_view_render(f.ssid, (char *)s_page_buf, PAGE_BUF_CAP);
    httpd_resp_set_type(req, "text/html");
    esp_err_t send_err = httpd_resp_sendstr(req, (char *)s_page_buf);
    xTaskCreate(join_attempt_task, "prov_join", 4096, NULL, tskIDLE_PRIORITY + 1, NULL);
    return send_err;
}

// Reads the request's query string into body[cap) (NUL-terminated) and returns how many bytes,
// or -1 if there is none or it does not fit. A GET's query string is the same
// application/x-www-form-urlencoded shape as a POST body (ssid=...&sec=...), so the existing
// provision_form_parse/provision_hidden_form_parse read it with no new parsing logic of its own.
static int read_query(httpd_req_t *req, char *body, size_t cap)
{
    size_t qlen = httpd_req_get_url_query_len(req);
    if (qlen == 0 || qlen >= cap) return -1;
    if (httpd_req_get_url_query_str(req, body, qlen + 1) != ESP_OK) return -1;
    return (int)qlen;
}

// GET /join?ssid=... : step two of the listed-network flow, reached by tapping a secured row —
// a real GET route rather than JavaScript show/hide, so it survives a phone's captive-portal
// browser (a restricted WebView). The ssid comes back as untrusted input from the query string:
// provision_form_parse bounds it to PROVISION_SSID_MAX same as a POST body would, and
// provision_join_view_render HTML-escapes it same as every row on "/".
static esp_err_t join_get(httpd_req_t *req)
{
    int got = read_query(req, s_join_body, sizeof(s_join_body));
    provision_form_t f = (got >= 0) ? provision_form_parse(s_join_body, (size_t)got)
                                     : (provision_form_t){0};
    if (!f.ok) return redirect_to_root(req);

    provision_join_view_render(f.ssid, (char *)s_page_buf, PAGE_BUF_CAP);
    httpd_resp_set_type(req, "text/html");
    return httpd_resp_sendstr(req, (char *)s_page_buf);
}

// GET /join-hidden[?ssid=...&sec=...] : the hidden-network sub-flow's own two steps, both behind
// one route so "/" need only ever link to "/join-hidden" once (its foot row) — no query string
// means step one (the ssid+type picker, provision_hidden_form_view_render); a non-empty ssid
// means step two (provision_hidden_join_view_render). Reuses provision_hidden_form_parse for step
// two (sec defaults to secured same as the final POST does) so "what does this sec value mean" is
// answered in exactly one place.
static esp_err_t hidden_join_get(httpd_req_t *req)
{
    int got = read_query(req, s_join_body, sizeof(s_join_body));
    provision_hidden_form_t f = (got >= 0) ? provision_hidden_form_parse(s_join_body, (size_t)got)
                                            : (provision_hidden_form_t){0};
    if (!f.ok) {
        provision_hidden_form_view_render((char *)s_page_buf, PAGE_BUF_CAP);
    } else {
        provision_hidden_join_view_render(f.ssid, !f.open, (char *)s_page_buf, PAGE_BUF_CAP);
    }
    httpd_resp_set_type(req, "text/html");
    return httpd_resp_sendstr(req, (char *)s_page_buf);
}

// -------------------------------------------------------------------------- lifecycle --

// Static IP/gateway/netmask on the AP netif, derived from the same PROVISION_AP_IP_* octets
// (provision.h) as the DNS responder's answer — no second copy of the address. Must run before
// the first association: stop/reconfigure/restart the DHCP server so its pool is offered out of
// 10.10.99.0/24 rather than whatever esp_netif_create_default_wifi_ap()'s own 192.168.4.0/24
// default would otherwise hand out.
static void configure_ap_ip(esp_netif_t *netif)
{
    esp_netif_ip_info_t ip = {0};
    IP4_ADDR(&ip.ip, PROVISION_AP_IP_A, PROVISION_AP_IP_B, PROVISION_AP_IP_C, PROVISION_AP_IP_D);
    ip.gw = ip.ip;
    IP4_ADDR(&ip.netmask, 255, 255, 255, 0);
    ESP_ERROR_CHECK(esp_netif_dhcps_stop(netif));
    ESP_ERROR_CHECK(esp_netif_set_ip_info(netif, &ip));
    ESP_ERROR_CHECK(esp_netif_dhcps_start(netif));
}

static void start_softap(void)
{
    ensure_ap_password();
    if (!s_ap_netif_created) {
        s_ap_netif = esp_netif_create_default_wifi_ap();
        configure_ap_ip(s_ap_netif);
        s_ap_netif_created = true;
    }
    if (!s_ap_event_handler_registered) {
        ESP_ERROR_CHECK(esp_event_handler_instance_register(
            WIFI_EVENT, ESP_EVENT_ANY_ID, ap_sta_event_handler, NULL, NULL));
        s_ap_event_handler_registered = true;
    }
    wifi_config_t ap = {0};
    snprintf((char *)ap.ap.ssid, sizeof(ap.ap.ssid), "%s", PROVISION_AP_SSID);
    ap.ap.ssid_len = (uint8_t)strlen(PROVISION_AP_SSID);
    ap.ap.authmode = WIFI_AUTH_WPA2_PSK;   // never WPA3 — every phone, not just recent ones, must join
    snprintf((char *)ap.ap.password, sizeof(ap.ap.password), "%s", s_ap_password);
    ap.ap.max_connection = 4;
    ap.ap.channel = 1;
    ESP_ERROR_CHECK(esp_wifi_set_mode(WIFI_MODE_APSTA));
    ESP_ERROR_CHECK(esp_wifi_set_config(WIFI_IF_AP, &ap));
    // Modem-sleep power save (net_init's WIFI_PS_MIN_MODEM, README item 5) is a station concern:
    // it delays the receive window, which a softAP cannot afford while it is trying to answer an
    // association in progress. Off for as long as the AP is up.
    net_wifi_set_ap_active(true);
    s_sta_associated = false;
    ESP_LOGI(TAG, "AP up: ssid='%s' (WPA2) ip=%s", PROVISION_AP_SSID, PROVISION_AP_IP);
}

// The warm-up scan, the AP coming up, and the httpd/scan_task start-up all happen on this one
// dedicated task rather than inline in start_provisioning() — the blocking scan alone can take
// several seconds, and start_provisioning() is sometimes called from net.c's Wi-Fi event handler
// (net_set_join_failing_cb), which net.h documents must stay short and non-blocking.
static void provisioning_start_task(void *arg)
{
    (void)arg;
    // Scans while the driver is still plain STA — before start_softap() switches to APSTA and
    // configures "Knob-setup" — so the SSID does not exist yet during the scan: there is no
    // window where a phone could associate before the cache is warm, by construction rather
    // than by timing.
    run_scan_into_cache();

    start_softap();

    httpd_config_t cfg = HTTPD_DEFAULT_CONFIG();
    // +1 socket over the default: a captive-portal OS sometimes fires its probe request
    // alongside the page load rather than strictly after it; still one phone at a time.
    cfg.max_open_sockets = 4;
    // Default (8) covers the 6 real routes (/, /join GET+POST, /join-hidden GET+POST, /rescan)
    // but not the probe paths on top of them; each extra handler is a small fixed struct
    // (httpd_uri.c mallocs one per registration) — negligible next to PAGE_BUF_CAP's 32 KB.
    cfg.max_uri_handlers = 6 + (uint16_t)PROVISION_PROBE_PATHS_COUNT;
    cfg.lru_purge_enable = true;
    if (httpd_start(&s_server, &cfg) != ESP_OK) {
        ESP_LOGE(TAG, "httpd_start failed");
        heap_caps_free(s_page_buf);
        s_page_buf = NULL;
        s_starting = false;
        vTaskDelete(NULL);
        return;
    }
    static const httpd_uri_t root = { .uri = "/",       .method = HTTP_GET,  .handler = root_get };
    // GET and POST both register against "/join" and "/join-hidden" — esp_http_server keys its
    // handler table on (uri, method), so the two methods on one path are two independent
    // handlers, not a collision: GET is step two's view, POST is the join itself.
    static const httpd_uri_t join_view = { .uri = "/join", .method = HTTP_GET, .handler = join_get };
    static const httpd_uri_t join = { .uri = "/join",   .method = HTTP_POST, .handler = join_post };
    static const httpd_uri_t join_hidden_view = {
        .uri = "/join-hidden", .method = HTTP_GET, .handler = hidden_join_get,
    };
    static const httpd_uri_t join_hidden = {
        .uri = "/join-hidden", .method = HTTP_POST, .handler = hidden_join_post,
    };
    static const httpd_uri_t rescan = { .uri = "/rescan", .method = HTTP_POST, .handler = rescan_post };
    httpd_register_uri_handler(s_server, &root);
    httpd_register_uri_handler(s_server, &join_view);
    httpd_register_uri_handler(s_server, &join);
    httpd_register_uri_handler(s_server, &join_hidden_view);
    httpd_register_uri_handler(s_server, &join_hidden);
    httpd_register_uri_handler(s_server, &rescan);

    // Named handlers for the known captive-probe paths (exact match against the path only —
    // esp_http_server strips the query string before comparing, so e.g. Android's
    // "/generate_204?..." still matches "/generate_204"). httpd_register_uri_handler copies the
    // struct and strdup's the uri, so a stack-local httpd_uri_t per loop iteration is fine; no
    // uri_match_fn/wildcard needed since every path here is an exact, known-in-advance string —
    // that mechanism (and its per-request matching cost) is reserved for the one thing an exact
    // list cannot cover: a probe path this list does not know about, which is the 404 handler's
    // job below, registered once for the whole server rather than per-path.
    for (size_t i = 0; i < PROVISION_PROBE_PATHS_COUNT; i++) {
        // Guards the one thing that must never happen: a probe path that is secretly one of
        // the real routes, which would redirect "/join" et al. instead of serving them.
        if (provision_is_real_route(PROVISION_PROBE_PATHS[i])) {
            ESP_LOGE(TAG, "probe path '%s' collides with a real route — not registering",
                     PROVISION_PROBE_PATHS[i]);
            continue;
        }
        httpd_uri_t probe = { .uri = PROVISION_PROBE_PATHS[i], .method = HTTP_GET, .handler = probe_get };
        httpd_register_uri_handler(s_server, &probe);
    }
    httpd_register_err_handler(s_server, HTTPD_404_NOT_FOUND, not_found_handler);
    httpd_register_err_handler(s_server, HTTPD_500_INTERNAL_SERVER_ERROR, parse_err_handler);
    httpd_register_err_handler(s_server, HTTPD_414_URI_TOO_LONG, parse_err_handler);
    httpd_register_err_handler(s_server, HTTPD_431_REQ_HDR_FIELDS_TOO_LARGE, parse_err_handler);

    start_captive_dns();

    xTaskCreate(scan_task, "prov_scan", 4096, NULL, tskIDLE_PRIORITY + 1, &s_scan_task);

    s_active = true;
    s_starting = false;
    ESP_LOGI(TAG, "provisioning up: join '%s' and open %s", PROVISION_AP_SSID, PROVISION_AP_URL);
    vTaskDelete(NULL);
}

static void start_provisioning(void)
{
    if (s_active || s_starting) return;
    s_page_buf = heap_caps_malloc(PAGE_BUF_CAP, MALLOC_CAP_SPIRAM);
    if (!s_page_buf) { ESP_LOGE(TAG, "page buffer alloc failed"); return; }
    if (!s_net_mutex) s_net_mutex = xSemaphoreCreateMutex();

    s_starting = true;
    if (xTaskCreate(provisioning_start_task, "prov_start", 4096, NULL, tskIDLE_PRIORITY + 1, NULL)
        != pdPASS) {
        heap_caps_free(s_page_buf);
        s_page_buf = NULL;
        s_starting = false;
    }
}

void provision_stop(void)
{
    if (!s_active) return;
    if (s_scan_task) { vTaskDelete(s_scan_task); s_scan_task = NULL; }
    stop_captive_dns();
    httpd_stop(s_server);
    s_server = NULL;
    ESP_ERROR_CHECK(esp_wifi_set_mode(WIFI_MODE_STA));   // closes the AP interface
    net_wifi_set_ap_active(false);
    s_sta_associated = false;
    heap_caps_free(s_page_buf);
    s_page_buf = NULL;
    s_active = false;
    ESP_LOGI(TAG, "provisioning down");
}

void provision_init(void)
{
    if (!net_has_credentials()) {
        start_provisioning();
    } else {
        net_set_join_failing_cb(start_provisioning);
    }
}

bool provision_is_active(void) { return s_active; }

bool provision_is_starting(void) { return s_starting; }

void provision_start(void) { start_provisioning(); }

bool provision_station_associated(void) { return s_sta_associated; }
