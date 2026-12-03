// app_screen_provision.c — see app_screen_provision.h. QR code via LVGL 9's own lv_qrcode widget
// (CONFIG_LV_USE_QRCODE, sdkconfig.defaults) — no vendored encoder. The join string is
// provision_qr_join_string() (components/net/provision_qr_pure.c), built from PROVISION_AP_SSID
// and provision_get_password(); the address line is PROVISION_AP_URL; the password line under
// the QR prints that same provision_get_password() string for anyone who would rather type it.
// None of these three are retyped here — all read provision.h's own definitions.
#include "app_screen_provision.h"
#include "app_screen_provision_layout.h"
#include "app_screen_provision_qr.h"
#include "app_demo_button.h"
#include "app_icon.h"
#include "app_touch_feedback_apply.h"
#include "tokens.h"
#include "fonts.h"

// Mirrors every other screen's own back chevron (app_screen_musik.c/app_screen_queue.c/
// app_screen_volume.c): top-left "<", same spot, so scripts/check-safe-circle.sh covers this
// screen too.
#define BACK_X 70
#define BACK_Y 51

static lv_obj_t *s_qr_group;      // QR + "Then open..." + "Password: ..." (app_screen_provision_qr.c)
static lv_obj_t *s_scan_label;
static lv_obj_t *s_starting_label;  // AP/server bring-up still in flight (provision_is_starting())
static lv_obj_t *s_join_headline; // "Joining...", "Joined", or the failure reason, in its place
static lv_obj_t *s_join_ssid;     // the network name, below it — DOT-truncated to its own box
static lv_obj_t *s_demo;
static lv_obj_t *s_back;
static void (*s_on_demo)(void);
static void (*s_on_back)(void);

static void fire_demo(lv_event_t *e) { (void)e; s_on_demo(); }
static void fire_back(lv_event_t *e) { (void)e; s_on_back(); }

void app_screen_provision_build(lv_obj_t *parent, void (*on_demo)(void), void (*on_back)(void)) {
    s_on_demo = on_demo;
    s_on_back = on_back;

    lv_obj_set_style_bg_color(parent, lv_color_hex(KNOB_SKIFER), 0);
    lv_obj_set_style_bg_opa(parent, LV_OPA_COVER, 0);

    s_qr_group = app_screen_provision_qr_build(parent, PROVISION_QR_SIZE, PROVISION_QR_DY,
                                                PROVISION_ADDR_Y, PROVISION_PASS_Y);

    s_scan_label = lv_label_create(parent);
    lv_obj_set_style_text_font(s_scan_label, &font_muli_20, 0);
    lv_obj_set_style_text_color(s_scan_label, lv_color_hex(KNOB_KALK), 0);
    // Names the purpose, not the mechanism: "join Wi-Fi" reads as joining the knob's own
    // network, which is the step, not the point. "The knob" rather than "Wi-Fi" because this
    // screen is the whole first run, and Wi-Fi only happens to be all of it today.
    lv_label_set_text(s_scan_label, PROVISION_HEAD_TEXT);
    lv_obj_align(s_scan_label, LV_ALIGN_CENTER, 0, PROVISION_HEAD_Y);

    // The AP/server bring-up is not instant (warm scan + softAP + httpd) — this takes the QR
    // group's own place for as long as provision_is_starting() says so, before provision_is_
    // active() ever goes true, so nothing here is ever drawn for an AP that is not real yet.
    s_starting_label = lv_label_create(parent);
    lv_obj_set_style_text_font(s_starting_label, &font_muli_20, 0);
    lv_obj_set_style_text_color(s_starting_label, lv_color_hex(KNOB_KALK), 0);
    lv_label_set_text(s_starting_label, PROVISION_STARTING_TEXT);
    lv_obj_align(s_starting_label, LV_ALIGN_CENTER, 0, PROVISION_HEAD_Y);
    lv_obj_set_hidden(s_starting_label, true);

    // The join-in-progress state (provision_join_pure.h), in the QR's own place — built once,
    // hidden until app_screen_provision_tick() has something to show.
    s_join_headline = lv_label_create(parent);
    lv_obj_set_style_text_font(s_join_headline, &font_muli_20, 0);
    lv_obj_set_style_text_color(s_join_headline, lv_color_hex(KNOB_KALK), 0);
    lv_obj_align(s_join_headline, LV_ALIGN_CENTER, 0, PROVISION_JOIN_LINE1_Y);
    lv_obj_set_hidden(s_join_headline, true);

    s_join_ssid = lv_label_create(parent);
    lv_obj_set_style_text_font(s_join_ssid, &font_muli_16, 0);
    lv_obj_set_style_text_color(s_join_ssid, lv_color_hex(KNOB_DIS), 0);
    lv_obj_set_width(s_join_ssid, PROVISION_JOIN_SSID_BOX_W);
    lv_label_set_long_mode(s_join_ssid, LV_LABEL_LONG_DOT);
    lv_obj_set_style_text_align(s_join_ssid, LV_TEXT_ALIGN_CENTER, 0);
    lv_obj_align(s_join_ssid, LV_ALIGN_CENTER, 0, PROVISION_JOIN_SSID_Y);
    lv_obj_set_hidden(s_join_ssid, true);

    // Below the QR and its two lines (never competing with them for attention), hidden until
    // app_screen_provision_set_demo_offer(true) — see app_screen_provision.h.
    s_demo = app_demo_button_build(parent, PROVISION_DEMO_Y, fire_demo);

    s_back = lv_label_create(parent);
    lv_obj_set_style_text_font(s_back, &font_icons_24, 0);
    lv_obj_set_style_text_color(s_back, lv_color_hex(KNOB_TAAGE_TURN), 0);
    char glyph[4];
    app_icon_glyph(APP_ICON_CHEVRON_LEFT, glyph);
    lv_label_set_text(s_back, glyph);
    lv_obj_set_clickable(s_back, true);
    lv_obj_set_ext_click_area(s_back, 23);  // 20 px glyph box -> 70 px (CLAUDE.md)
    lv_obj_add_event_cb(s_back, fire_back, LV_EVENT_CLICKED, NULL);
    app_touch_feedback_round_label_at(s_back, BACK_X, BACK_Y, APP_TOUCH_FEEDBACK_ROUND_PAD);
}

void app_screen_provision_set_demo_offer(bool show) {
    lv_obj_set_hidden(s_demo, !show);
}

void app_screen_provision_reset(void) {
    app_screen_provision_set_demo_offer(false);
}

void app_screen_provision_tick(const provision_join_status_t *st, bool starting) {
    // Exactly one of the three groups is ever showing: a join in flight (or its brief result)
    // always wins — it already means the AP came down on purpose (provision.c's join_attempt_
    // task, commit 8a23b3b), not that it is merely "not up yet" the way `starting` means.
    bool showing_join = provision_join_showing(st);
    bool show_starting = starting && !showing_join;
    bool showing_qr = !starting && !showing_join;
    lv_obj_set_hidden(s_starting_label, !show_starting);
    lv_obj_set_hidden(s_qr_group, !showing_qr);
    lv_obj_set_hidden(s_scan_label, !showing_qr);
    lv_obj_set_hidden(s_join_headline, !showing_join);
    lv_obj_set_hidden(s_join_ssid, !showing_join || st->ssid[0] == '\0');
    if (showing_join) {
        lv_label_set_text(s_join_headline, provision_join_headline(st));
        lv_label_set_text(s_join_ssid, st->ssid);
    }
}
