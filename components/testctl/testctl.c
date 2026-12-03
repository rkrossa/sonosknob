// testctl.c — reads lines from the USB Serial/JTAG driver on its own task and injects events into
// the app under the LVGL lock, so the app's real handlers run exactly as they do for hardware input.
#include "testctl.h"
#include "app.h"
#include "ui.h"
#include "board.h"
#include "board_power.h"
#include "power_idle_sleep.h"
#ifdef CONFIG_KNOB_POWER_DRAIN_RIG
#include "power_drain.h"
#include "power_drain_log.h"
#endif
#include "net.h"
#include "provision.h"
#include "snap_blend.h"
#include "sonos_ctl.h"
#include "esp_log.h"
#include "esp_attr.h"
#include "esp_heap_caps.h"
#include "driver/gpio.h"
#include "driver/usb_serial_jtag.h"
#include "driver/usb_serial_jtag_vfs.h"
#include "freertos/FreeRTOS.h"
#include "freertos/task.h"
#include "freertos/semphr.h"
#include "lvgl.h"
#include "mbedtls/base64.h"
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

static const char *TAG = "testctl";

#define CMD_LINE_MAX   64
#define LOCK_MS    500

// Write the whole buffer as one blocking call into the driver's own tx ring buffer, bypassing
// libc stdio. printf/fwrite on this port go through a libc FILE buffer much smaller than one
// row, so a single fwrite() of a row is actually several write() syscalls; another task's whole
// log line can land between them. usb_serial_jtag_write_bytes() takes the driver's tx mutex for
// the entire call, so one row is one atomic transfer with nothing able to interleave.
static void write_all(const uint8_t *buf, size_t len)
{
    while (len) {
        int n = usb_serial_jtag_write_bytes(buf, len, portMAX_DELAY);
        if (n <= 0) break;
        buf += n; len -= (size_t)n;
    }
}

static void reply_state(void)
{
    char line[160];  // surface= + a SONOS_NAME_LEN name + cursor= + room_open=/room_cursor=
    app_state_line(line, sizeof(line));
    printf("> %s\n", line);
    fflush(stdout);
}

// Everything the model holds about the room Now Playing currently shows, read through
// sonos_ctl_peek_selected() (components/sonos) rather than reaching into app's own state — see
// sonos_ctl.h. track_known covers title/artist/elapsed/duration together (sonos_player_t's own
// contract): true with an empty title means nothing queued, false means the read failed —
// an empty value and an unread value are never printed the same way.
static void reply_track(void)
{
    sonos_player_t p;
    if (!sonos_ctl_peek_selected(&p)) {
        printf("> error no room selected\n");
        fflush(stdout);
        return;
    }
    char line[400];
    snprintf(line, sizeof(line),
             "room=%s uuid=%s coordinator=%s playing=%d transport_known=%d "
             "title=%s artist=%s track_known=%d elapsed=%u duration=%u "
             "volume=%u volume_known=%d muted=%d muted_known=%d",
             p.name, p.uuid, p.coordinator, p.playing ? 1 : 0, p.transport_known ? 1 : 0,
             p.track_title, p.track_artist, p.track_known ? 1 : 0,
             (unsigned)p.elapsed_sec, (unsigned)p.duration_sec,
             (unsigned)p.volume, p.volume_known ? 1 : 0, p.muted ? 1 : 0, p.muted_known ? 1 : 0);
    printf("> %s\n", line);
    fflush(stdout);
}

// Read-only probe: GetPositionInfo's raw SOAP response for the room "track" currently tracks,
// streamed verbatim (base64, framed like "snap"'s rows) so the shape of what the speaker
// actually sent — not a theory about it — can be read off the wire. Never touches playback,
// volume or any published player state; see sonos_ctl_dump_position()'s contract.
#define RAWPOS_BUF_LEN 8192
#define RAWPOS_WAIT_MS 5000
#define RAWPOS_CHUNK 180  // raw bytes per base64 line

static void do_rawpos(void)
{
    static char s_dump_buf[RAWPOS_BUF_LEN];

    sonos_player_t p;
    if (!sonos_ctl_peek_selected(&p)) {
        printf("> error no room selected\n");
        fflush(stdout);
        return;
    }
    sonos_ctl_dump_position(p.uuid);

    size_t len = 0;
    bool ok = false, fired = false;
    for (int waited = 0; waited < RAWPOS_WAIT_MS; waited += 100) {
        if (sonos_ctl_poll_dump_position(s_dump_buf, sizeof(s_dump_buf), &len, &ok)) {
            fired = true;
            break;
        }
        vTaskDelay(pdMS_TO_TICKS(100));
    }
    if (!fired) { printf("> error no reply from speaker\n"); fflush(stdout); return; }
    if (!ok) { printf("> error position read failed\n"); fflush(stdout); return; }

    char hdr[48];
    int hdr_len = snprintf(hdr, sizeof(hdr), "RAWPOS BEGIN %u\n", (unsigned)len);
    write_all((const uint8_t *)hdr, (size_t)hdr_len);

    unsigned char row[2 + ((RAWPOS_CHUNK + 2) / 3) * 4 + 2];
    for (size_t off = 0; off < len; off += RAWPOS_CHUNK) {
        size_t n = len - off < RAWPOS_CHUNK ? len - off : RAWPOS_CHUNK;
        size_t olen = 0;
        row[0] = 'D'; row[1] = ':';
        mbedtls_base64_encode(row + 2, sizeof(row) - 2, &olen, (const unsigned char *)(s_dump_buf + off), n);
        row[2 + olen] = '\n';
        write_all(row, 3 + olen);
    }
    static const char end[] = "RAWPOS END\n";
    write_all((const uint8_t *)end, sizeof(end) - 1);
}

// Read-only probe: ZoneGroupTopology#GetZoneGroupState's raw SOAP response, streamed verbatim
// the same way "rawpos" streams GetPositionInfo — household-wide, no selected room needed.
// Never touches playback, volume or any published player state; see
// sonos_ctl_dump_topology()'s contract.
#define RAWTOPO_BUF_LEN 16384
#define RAWTOPO_WAIT_MS 5000
#define RAWTOPO_CHUNK 180  // raw bytes per base64 line

static void do_rawtopo(void)
{
    static char s_topo_buf[RAWTOPO_BUF_LEN];

    sonos_ctl_dump_topology();

    size_t len = 0;
    bool ok = false, fired = false;
    for (int waited = 0; waited < RAWTOPO_WAIT_MS; waited += 100) {
        if (sonos_ctl_poll_dump_topology(s_topo_buf, sizeof(s_topo_buf), &len, &ok)) {
            fired = true;
            break;
        }
        vTaskDelay(pdMS_TO_TICKS(100));
    }
    if (!fired) { printf("> error no reply from speaker\n"); fflush(stdout); return; }
    if (!ok) { printf("> error topology read failed\n"); fflush(stdout); return; }

    char hdr[48];
    int hdr_len = snprintf(hdr, sizeof(hdr), "RAWTOPO BEGIN %u\n", (unsigned)len);
    write_all((const uint8_t *)hdr, (size_t)hdr_len);

    unsigned char row[2 + ((RAWTOPO_CHUNK + 2) / 3) * 4 + 2];
    for (size_t off = 0; off < len; off += RAWTOPO_CHUNK) {
        size_t n = len - off < RAWTOPO_CHUNK ? len - off : RAWTOPO_CHUNK;
        size_t olen = 0;
        row[0] = 'D'; row[1] = ':';
        mbedtls_base64_encode(row + 2, sizeof(row) - 2, &olen, (const unsigned char *)(s_topo_buf + off), n);
        row[2 + olen] = '\n';
        write_all(row, 3 + olen);
    }
    static const char end[] = "RAWTOPO END\n";
    write_all((const uint8_t *)end, sizeof(end) - 1);
}

// Composite lv_layer_top()'s ARGB8888 pixels over the screen's RGB565 pixels, in place in
// `base`. Row strides can differ (each buffer is padded to its own format's alignment), so
// this walks both by stride rather than assuming a packed w*bpp row.
static void composite_top_layer(uint8_t *base, uint32_t base_stride, const uint8_t *top,
                                 uint32_t top_stride, uint32_t w, uint32_t h)
{
    for (uint32_t y = 0; y < h; y++) {
        uint16_t *base_row = (uint16_t *)(base + (size_t)y * base_stride);
        const uint8_t *top_row = top + (size_t)y * top_stride;
        for (uint32_t x = 0; x < w; x++) {
            const uint8_t *px = top_row + (size_t)x * 4;  // ARGB8888: blue,green,red,alpha
            uint8_t a = px[3];
            if (a == 0) continue;  // fully transparent: base pixel already correct
            base_row[x] = snap_blend_pixel(base_row[x], px[2], px[1], px[0], a);
        }
    }
}

// Snapshot the active screen into a PSRAM buffer and stream it as base64 rows. The room
// selector (and any future overlay) draws on lv_layer_top(), composited by LVGL at render time
// but invisible to a snapshot of the screen alone — so a second snapshot of the top layer,
// which carries alpha, is blended over the first before streaming.
static void do_snap(void)
{
    static uint8_t *s_pixels;
    static uint8_t *s_top_pixels;
    const lv_color_format_t cf = LV_COLOR_FORMAT_RGB565;
    lv_obj_t *scr = lv_screen_active();
    lv_obj_t *top = lv_layer_top();
    uint32_t w = lv_obj_get_width(scr), h = lv_obj_get_height(scr);
    uint32_t stride = lv_draw_buf_width_to_stride(w, cf);
    size_t size = (size_t)stride * h;

    const lv_color_format_t top_cf = LV_COLOR_FORMAT_ARGB8888;
    uint32_t top_stride = lv_draw_buf_width_to_stride(w, top_cf);
    size_t top_size = (size_t)top_stride * h;

    if (!s_pixels) s_pixels = heap_caps_aligned_alloc(64, size, MALLOC_CAP_SPIRAM);
    if (!s_pixels) { printf("> error no memory for snapshot\n"); fflush(stdout); return; }

    lv_draw_buf_t buf;
    lv_draw_buf_init(&buf, w, h, cf, stride, s_pixels, size);
    lv_draw_buf_set_flag(&buf, LV_IMAGE_FLAGS_MODIFIABLE);

    if (!ui_lock(LOCK_MS)) { printf("> error lvgl lock\n"); fflush(stdout); return; }
    lv_result_t r = lv_snapshot_take_to_draw_buf(scr, cf, &buf);

    // Cheap skip: an ordinary screen with nothing on the top layer costs exactly what it did
    // before — no second allocation, no second snapshot, no blend pass.
    bool has_overlay = r == LV_RESULT_OK && lv_obj_get_child_count(top) > 0;
    lv_draw_buf_t top_buf;
    lv_result_t top_r = LV_RESULT_INVALID;
    if (has_overlay) {
        if (!s_top_pixels) s_top_pixels = heap_caps_aligned_alloc(64, top_size, MALLOC_CAP_SPIRAM);
        if (s_top_pixels) {
            lv_draw_buf_init(&top_buf, w, h, top_cf, top_stride, s_top_pixels, top_size);
            lv_draw_buf_set_flag(&top_buf, LV_IMAGE_FLAGS_MODIFIABLE);
            top_r = lv_snapshot_take_to_draw_buf(top, top_cf, &top_buf);
        }
    }
    ui_unlock();

    if (r != LV_RESULT_OK) { printf("> error snapshot failed\n"); fflush(stdout); return; }
    if (has_overlay) {
        if (!s_top_pixels) { printf("> error no memory for overlay snapshot\n"); fflush(stdout); return; }
        if (top_r != LV_RESULT_OK) { printf("> error overlay snapshot failed\n"); fflush(stdout); return; }
        composite_top_layer(s_pixels, stride, s_top_pixels, top_stride, w, h);
    }

    // One base64 row per line, each sent in ONE atomic write_all() call (see above) so a log
    // line from another task cannot land inside it. Muting is kept to cut log volume during the
    // dump, but correctness no longer depends on its timing.
    size_t b64_cap = ((stride + 2) / 3) * 4 + 1;
    unsigned char *row = malloc(2 + b64_cap + 2);
    if (!row) { printf("> error no memory for base64\n"); fflush(stdout); return; }
    esp_log_level_t saved = esp_log_level_get("*");
    esp_log_level_set("*", ESP_LOG_NONE);
    char hdr[32];
    int hdr_len = snprintf(hdr, sizeof(hdr), "SNAP BEGIN %u %u RGB565\n", (unsigned)w, (unsigned)h);
    write_all((const uint8_t *)hdr, (size_t)hdr_len);
    for (uint32_t y = 0; y < h; y++) {
        size_t olen = 0;
        row[0] = 'S'; row[1] = ':';
        mbedtls_base64_encode(row + 2, b64_cap, &olen, s_pixels + (size_t)y * stride, w * 2);
        row[2 + olen] = '\n';
        write_all(row, 3 + olen);
    }
    // Headroom check runs after muting is lifted so the ESP_LOGI below is visible. The number is
    // the measured worst case for the richest screen snapshotted so far on this boot, not a bound
    // — a future screen can still recurse deeper than this one did.
    esp_log_level_set("*", saved);
    UBaseType_t headroom = uxTaskGetStackHighWaterMark(NULL);
    ESP_LOGI(TAG, "testctl task stack headroom after snapshot: %u bytes", (unsigned)headroom);
    char end[48];
    int end_len = snprintf(end, sizeof(end), "SNAP END headroom=%u\n", (unsigned)headroom);
    write_all((const uint8_t *)end, (size_t)end_len);
    free(row);
}

// Measurement rig only (CONFIG_KNOB_POWER_DRAIN_RIG, README item 11) — the drain partition dump,
// the board_power ring buffer dump and the verbs that arm/clear them do not exist in a shipped
// image; `handle()` answers all four the unknown-command way when the option is off.
#ifdef CONFIG_KNOB_POWER_DRAIN_RIG

// Dumps the board_power ring buffer (components/board/board_power.c) so the unplugged stretch can
// be read back once the cable is back in: "POWERLOG BEGIN n", one "L:<uptime_ms> <mv>" line per
// sample oldest-first, "POWERLOG END".
static void do_powerlog(void)
{
    static board_power_log_entry_t s_entries[BOARD_POWER_LOG_CAPACITY];
    size_t n = board_power_log_dump(s_entries, BOARD_POWER_LOG_CAPACITY);

    char hdr[32];
    int hdr_len = snprintf(hdr, sizeof(hdr), "POWERLOG BEGIN %u\n", (unsigned)n);
    write_all((const uint8_t *)hdr, (size_t)hdr_len);

    char row[48];
    for (size_t i = 0; i < n; i++) {
        int row_len = snprintf(row, sizeof(row), "L:%u %d\n",
                                (unsigned)s_entries[i].uptime_ms, s_entries[i].mv);
        write_all((const uint8_t *)row, (size_t)row_len);
    }
    static const char end[] = "POWERLOG END\n";
    write_all((const uint8_t *)end, sizeof(end) - 1);
}

// Dumps the `drain` partition (components/power/power_drain_log.c) so a whole charge-and-
// discharge run can be read after the cable goes back in: "POWERDRAIN BEGIN <n> armed=<0|1>",
// one "D:<uptime_ms> <mv> <flags>" line per record oldest-first, "POWERDRAIN END".
//
// A full run is 65536 records. Nothing here holds them all: the partition is read a chunk at a
// time into one PSRAM buffer and each chunk streamed straight out. This runs on the testctl
// task, which never takes the LVGL lock, so a dump of any length leaves the display alone.
#define DRAIN_CHUNK 128
EXT_RAM_BSS_ATTR static power_drain_record_t s_drain_chunk[DRAIN_CHUNK];

static void do_powerdrain(void)
{
    char hdr[48];
    int hdr_len = snprintf(hdr, sizeof(hdr), "POWERDRAIN BEGIN %u armed=%d\n",
                            (unsigned)power_drain_log_count(), power_drain_log_armed() ? 1 : 0);
    write_all((const uint8_t *)hdr, (size_t)hdr_len);

    char row[64];
    for (uint32_t first = 0; first < POWER_DRAIN_CAPACITY; first += DRAIN_CHUNK) {
        size_t n = power_drain_log_read(first, s_drain_chunk, DRAIN_CHUNK);
        for (size_t i = 0; i < n; i++) {
            int row_len = snprintf(row, sizeof(row), "D:%u %u %u\n",
                                    (unsigned)s_drain_chunk[i].uptime_ms,
                                    (unsigned)s_drain_chunk[i].mv,
                                    (unsigned)s_drain_chunk[i].flags);
            write_all((const uint8_t *)row, (size_t)row_len);
        }
        if (n < DRAIN_CHUNK) { break; }   // short chunk: the run ended inside it
    }
    static const char end[] = "POWERDRAIN END\n";
    write_all((const uint8_t *)end, sizeof(end) - 1);
}

#endif // CONFIG_KNOB_POWER_DRAIN_RIG

// "provrender": renders the provisioning page's own worst case (provision_render_page_for_test,
// components/net/provision.c) on a short-lived task sized to match esp_http_server's real
// worker task — HTTPD_DEFAULT_CONFIG()'s stack_size, 4096 B, internal RAM — rather than on this
// task's own 16384 B stack, which would prove nothing about the httpd worker that actually
// crashed. Reports the rendered length and that task's own stack headroom
// (uxTaskGetStackHighWaterMark), the same evidence do_snap() already reports after its own
// worst-case recursion.
#define PROVRENDER_TASK_STACK 4096   // matches HTTPD_DEFAULT_CONFIG()'s stack_size exactly
static SemaphoreHandle_t s_provrender_done;
static size_t s_provrender_len;
static UBaseType_t s_provrender_headroom;

static void provrender_task(void *arg)
{
    (void)arg;
    s_provrender_len = provision_render_page_for_test();
    s_provrender_headroom = uxTaskGetStackHighWaterMark(NULL);
    xSemaphoreGive(s_provrender_done);
    vTaskDelete(NULL);
}

static void do_provrender(void)
{
    if (!s_provrender_done) s_provrender_done = xSemaphoreCreateBinary();
    if (xTaskCreate(provrender_task, "provrender", PROVRENDER_TASK_STACK, NULL,
                     tskIDLE_PRIORITY + 1, NULL) != pdPASS) {
        printf("> error provrender task create failed\n");
        fflush(stdout);
        return;
    }
    xSemaphoreTake(s_provrender_done, portMAX_DELAY);
    printf("> provrender len=%u headroom=%u stack=%u\n", (unsigned)s_provrender_len,
           (unsigned)s_provrender_headroom, (unsigned)PROVRENDER_TASK_STACK);
    fflush(stdout);
}

static void handle(char *line)
{
    while (*line == ' ') line++;
    size_t n = strlen(line);
    while (n && (line[n - 1] == '\r' || line[n - 1] == ' ')) line[--n] = '\0';
    if (!n) return;

    if (!strcmp(line, "ping")) { printf("> pong\n"); fflush(stdout); return; }
    if (!strcmp(line, "snap")) { do_snap(); return; }
    if (!strcmp(line, "provrender")) { do_provrender(); return; }
    if (!strcmp(line, "state")) { reply_state(); return; }
    if (!strcmp(line, "track")) { reply_track(); return; }
    if (!strcmp(line, "rawpos")) { do_rawpos(); return; }
    if (!strcmp(line, "rawtopo")) { do_rawtopo(); return; }
    if (!strcmp(line, "power")) {
        int mv;
        if (board_power_read_mv(&mv)) printf("> mv=%d\n", mv);
        else printf("> error power read failed\n");
        fflush(stdout);
        return;
    }
#ifdef CONFIG_KNOB_POWER_DRAIN_RIG
    if (!strcmp(line, "power log")) { do_powerlog(); return; }
    if (!strcmp(line, "power drain")) { do_powerdrain(); return; }
    if (!strcmp(line, "power drain arm") || !strcmp(line, "power drain clear")) {
        // Erases 512 KB, which takes seconds. It happens on this task, never under the LVGL
        // lock. `arm` is the whole of the owner's part in a run: charge, send this, pull the
        // cable, walk away. The flag it sets outlives the brownout that ends the run, so a
        // later boot can still tell a real run from bench noise.
        bool arm = !strcmp(line, "power drain arm");
        bool ok = arm ? power_drain_log_arm() : power_drain_log_clear();
        if (!ok) printf("> error drain partition unavailable\n");
        else if (arm) printf("> ok armed room=%u samples=%us\n",
                             (unsigned)POWER_DRAIN_CAPACITY,
                             (unsigned)(POWER_DRAIN_CAPACITY * POWER_DRAIN_SAMPLE_MS / 1000u));
        else printf("> ok cleared\n");
        fflush(stdout);
        return;
    }
#endif
    if (!strcmp(line, "power idle")) {
        static const char *const NAMES[] = { "lit", "dim", "dark" };
        printf("> level=%s\n", NAMES[power_idle_sleep_level()]);
        fflush(stdout);
        return;
    }
    if (!strcmp(line, "power cable auto") || !strcmp(line, "power cable on") ||
        !strcmp(line, "power cable off")) {
        // Bench override (idle-dim-sleep spec, Open item 1): drives the battery timings without
        // physically unplugging, since the cable-vs-battery threshold itself is still unmeasured.
        power_cable_override_t mode = !strcmp(line, "power cable on")  ? POWER_CABLE_OVERRIDE_ON
                                     : !strcmp(line, "power cable off") ? POWER_CABLE_OVERRIDE_OFF
                                                                        : POWER_CABLE_OVERRIDE_AUTO;
        power_idle_sleep_cable_override(mode);
        printf("> ok\n");
        fflush(stdout);
        return;
    }
    if (!strcmp(line, "net forget")) {
        // Deletes only the "wifi" namespace's ssid/pass keys (net_forget_credentials's own
        // contract) — the drain log and the remembered room live in other namespaces and are
        // untouched. Does not reboot; the owner resets the board to see provisioning take over.
        net_forget_credentials();
        printf("> ok\n");
        fflush(stdout);
        return;
    }
    if (!strcmp(line, "knobpins")) {
        printf("> a=%d b=%d\n", gpio_get_level(BOARD_KNOB_A), gpio_get_level(BOARD_KNOB_B));
        fflush(stdout);
        return;
    }

    if (!strcmp(line, "presstest on") || !strcmp(line, "presstest off")) {
        if (!ui_lock(LOCK_MS)) { printf("> error lvgl lock\n"); fflush(stdout); return; }
        app_inject_touch_feedback_demo(!strcmp(line, "presstest on"));
        ui_unlock();
        reply_state();
        return;
    }

    if (!strcmp(line, "tap") || !strcmp(line, "hold") || !strcmp(line, "reset") ||
        !strcmp(line, "back") || !strcmp(line, "door musik") ||
        !strcmp(line, "door group") || !strcmp(line, "door queue") || !strcmp(line, "door volume") ||
        !strcmp(line, "group apply") || !strcmp(line, "volume tap group") ||
        !strcmp(line, "room toggle") || !strcmp(line, "room dismiss") ||
        !strcmp(line, "playpause") || !strcmp(line, "next") || !strcmp(line, "prev") ||
        !strcmp(line, "stub") || !strcmp(line, "demo") || !strcmp(line, "provision demo") ||
        !strncmp(line, "knob ", 5) ||
        !strncmp(line, "room tap ", 9) || !strncmp(line, "group tap ", 10) ||
        !strncmp(line, "volume tap room ", 16)) {
        if (!ui_lock(LOCK_MS)) { printf("> error lvgl lock\n"); fflush(stdout); return; }
        if (!strcmp(line, "tap"))             app_inject_tap();
        else if (!strcmp(line, "hold"))       app_inject_hold();
        else if (!strcmp(line, "reset"))      app_inject_reset();
        else if (!strcmp(line, "back"))       app_inject_back();
        else if (!strcmp(line, "door musik")) app_inject_door_musik();
        else if (!strcmp(line, "door group")) app_inject_door_group();
        else if (!strcmp(line, "door queue")) app_inject_door_queue();
        else if (!strcmp(line, "door volume")) app_inject_door_volume();
        else if (!strcmp(line, "volume tap group")) app_inject_volume_tap_group();
        else if (!strcmp(line, "group apply")) app_inject_group_apply();
        else if (!strcmp(line, "room toggle")) app_inject_room_toggle();
        else if (!strcmp(line, "room dismiss")) app_inject_room_dismiss();
        else if (!strcmp(line, "playpause"))  app_inject_play_pause();
        else if (!strcmp(line, "next"))       app_inject_track_next();
        else if (!strcmp(line, "prev"))       app_inject_track_prev();
        else if (!strcmp(line, "stub"))       app_inject_stub();
        else if (!strcmp(line, "demo"))       app_inject_demo();
        else if (!strcmp(line, "provision demo")) app_inject_provision_demo();
        else if (!strncmp(line, "room tap ", 9))
            app_inject_room_tap_row((size_t)strtol(line + 9, NULL, 10));
        else if (!strncmp(line, "group tap ", 10))
            app_inject_group_tap_row((size_t)strtol(line + 10, NULL, 10));
        else if (!strncmp(line, "volume tap room ", 16))
            app_inject_volume_tap_room((size_t)strtol(line + 16, NULL, 10));
        else                                  app_inject_knob((int)strtol(line + 5, NULL, 10));
        ui_unlock();
        reply_state();
        return;
    }
    printf("> error unknown command '%s'\n", line);
    fflush(stdout);
}

static void testctl_task(void *arg)
{
    (void)arg;
    char line[CMD_LINE_MAX];
    size_t len = 0;
    uint8_t buf[32];
    for (;;) {
        int n = usb_serial_jtag_read_bytes(buf, sizeof(buf), pdMS_TO_TICKS(100));
        for (int i = 0; i < n; i++) {
            char c = (char)buf[i];
            if (c == '\n') { line[len] = '\0'; handle(line); len = 0; }
            else if (len < CMD_LINE_MAX - 1) line[len++] = c;
            else len = 0;   // overlong line: drop it
        }
    }
}

void testctl_init(void)
{
    usb_serial_jtag_driver_config_t cfg = { .rx_buffer_size = 1024, .tx_buffer_size = 4096 };
    esp_err_t err = usb_serial_jtag_driver_install(&cfg);
    if (err != ESP_OK) { ESP_LOGE(TAG, "usb_serial_jtag driver: %s", esp_err_to_name(err)); return; }
    usb_serial_jtag_vfs_use_driver();   // stdout now goes through the driver too (blocking, ordered)
    // This stack must hold do_snap()'s lv_snapshot_take_to_draw_buf() call, which recurses one
    // C stack frame per widget over the ENTIRE tree — a snapshot forces a full traversal where a
    // normal LVGL refresh clips most subtrees away. It is not sized to any buffer; it has to beat
    // the deepest widget tree any screen builds, and that has already grown once (8192 wasn't
    // enough once Group rooms added another screen's worth of objects) and can grow again. A
    // "snap" with an overlay open (components/app/app_room_overlay.c, drawn on lv_layer_top())
    // takes this same recursive snapshot a SECOND time, over the overlay's own tree, before
    // either call returns — so the worst case is now whichever of the two trees is deeper, not
    // just the active screen's. Watch the "testctl task stack headroom after snapshot" log
    // after snapshotting the richest screen with the overlay open; raise this number again if
    // that headroom gets uncomfortably small.
    xTaskCreate(testctl_task, "testctl", 16384, NULL, 3, NULL);
    ESP_LOGI(TAG, "serial test console up: knob <±N> | tap | door musik | "
                  "door group | door queue | door volume | group tap <N> | group apply | "
                  "volume tap group | volume tap room <N> | "
                  "room toggle | room dismiss | room tap <N> | back | hold | reset | demo | "
                  "provision demo | "
                  "state | track | rawpos | rawtopo | power | "
#ifdef CONFIG_KNOB_POWER_DRAIN_RIG
                  "power log | power drain | power drain arm | power drain clear | "
#endif
                  "power idle | power cable auto|on|off | net forget | knobpins | snap | "
                  "provrender | ping");
}
