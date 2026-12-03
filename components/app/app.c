// app.c — boot wiring for the kitchen Sonos remote. app_nav decides, app_screen renders and
// fires sonos_ctl side effects; this file only brings the pieces up and forwards hardware/
// testctl input into app_screen's handlers. See app_nav.h and app_screen.h for the real logic.
#include "app.h"
#include "app_nav.h"
#include "app_screen.h"
#include "app_musik_art.h"
#include "app_screen_now_playing.h"
#include "app_room_overlay.h"
#include "sonos_ctl.h"
#include "ui.h"
#include "knob.h"
#include "board_power.h"
#include "provision.h"
#include "esp_attr.h"
#include "esp_log.h"
#include "lvgl.h"

static const char *TAG = "app";

// 26 KB (sonos_model_t: 12 players + 24 items, each item carrying 768 B of DIDL metadata). Far too
// big for internal SRAM, and cold — touched once per 200 ms tick and per input, never per frame.
EXT_RAM_BSS_ATTR static app_nav_state_t s_nav;

#define TICK_MS 200
#define POWER_LOG_TICKS (5000 / TICK_MS)   // one BOARD_BAT_ADC log line every 5 s

static void on_tick(lv_timer_t *t) {
    (void)t;
    app_screen_on_tick(TICK_MS);

    static int s_power_ticks;
    if (++s_power_ticks >= POWER_LOG_TICKS) {
        s_power_ticks = 0;
        int mv;
        if (board_power_read_mv(&mv)) ESP_LOGI(TAG, "power: %d mV", mv);
    }
}

static void on_knob_step(int dir) { app_screen_on_knob(dir); }

// ---- test hooks (components/testctl): caller holds the LVGL lock ----

void app_inject_knob(int steps) {
    int dir = steps < 0 ? -1 : 1;
    for (int i = 0; i < (steps < 0 ? -steps : steps); i++) on_knob_step(dir);
}

void app_inject_tap(void)  { app_screen_on_tap(); }
void app_inject_hold(void) { app_screen_on_queue_hold(); }
void app_inject_door_musik(void)  { app_screen_on_door_musik(); }
void app_inject_back(void) { app_screen_on_back(); }
void app_inject_reset(void) { app_screen_reset(); }
void app_inject_play_pause(void)  { app_screen_on_play_pause(); }
void app_inject_track_prev(void) { app_screen_on_track_prev(); }
void app_inject_track_next(void) { app_screen_on_track_next(); }
void app_inject_stub(void) { app_screen_on_stub(); }
void app_inject_demo(void) { app_screen_on_demo(); }
void app_inject_provision_demo(void) { app_screen_on_provision_demo(); }
void app_inject_room_toggle(void)  { app_screen_on_room_toggle(); }
void app_inject_room_dismiss(void) { app_screen_on_room_dismiss(); }
void app_inject_room_tap_row(size_t player_index) { app_screen_on_room_tap_row(player_index); }
void app_inject_door_group(void) { app_screen_on_door_group_rooms(); }
void app_inject_group_tap_row(size_t player_index) { app_screen_on_group_tap_row(player_index); }
void app_inject_group_apply(void) { app_screen_on_group_apply(); }
void app_inject_door_queue(void) { app_screen_on_door_queue(); }
void app_inject_door_volume(void) { app_screen_on_door_volume(); }
void app_inject_volume_tap_group(void) { app_screen_on_volume_tap_group(); }
void app_inject_volume_tap_room(size_t slot) { app_screen_on_volume_tap_room(slot); }

void app_state_line(char *buf, size_t cap) { app_screen_state_line(buf, cap); }

void app_inject_touch_feedback_demo(bool pressed) {
    app_screen_now_playing_set_demo_pressed(pressed);
    app_room_overlay_set_demo_pressed(pressed);
}

void app_init(void) {
    if (!board_power_init()) {
        ESP_LOGW(TAG, "board_power_init failed — no power log/testctl reading");
    }
#ifdef CONFIG_KNOB_POWER_DRAIN_RIG
    else {
        board_power_log_start();
    }
#endif
    sonos_ctl_init();
    app_musik_art_init();
    if (!ui_lock(1000)) { ESP_LOGE(TAG, "no LVGL lock — no screen"); return; }
    app_nav_init(&s_nav);
    // provision_init() (main.c, before app_init()) may already have the AP up — start on that
    // screen rather than flashing HOME for one tick first.
    app_nav_provision_sync(&s_nav, provision_is_active());
    app_screen_build(&s_nav);
    lv_timer_create(on_tick, TICK_MS, NULL);
    ui_unlock();

    knob_init(on_knob_step);   // takes the lock itself
    sonos_ctl_discover();
    ESP_LOGI(TAG, "ready: HOME = Now Playing (turn = volume)");
}
