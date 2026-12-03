// app_screen_provision_qr.c — see app_screen_provision_qr.h.
#include "app_screen_provision_qr.h"
#include "app_screen_provision_layout.h"
#include "provision.h"
#include "provision_qr_pure.h"
#include "tokens.h"
#include "fonts.h"
#include <stdio.h>

lv_obj_t *app_screen_provision_qr_build(lv_obj_t *parent, int32_t qr_size, int32_t qr_dy,
                                         int32_t addr_dy, int32_t pass_dy) {
    lv_obj_t *group = lv_obj_create(parent);
    lv_obj_remove_style_all(group);
    lv_obj_set_size(group, LV_PCT(100), LV_PCT(100));

    lv_obj_t *qr = lv_qrcode_create(group);
    lv_qrcode_set_size(qr, qr_size);
    lv_qrcode_set_dark_color(qr, lv_color_hex(0x000000));
    lv_qrcode_set_light_color(qr, lv_color_hex(0xFFFFFF));
    lv_qrcode_set_quiet_zone(qr, true);
    const char *pass = provision_get_password();
    char join[PROVISION_QR_CAP];
    provision_qr_join_string(PROVISION_AP_SSID, pass, join, sizeof(join));
    lv_qrcode_set_data(qr, join);
    lv_obj_align(qr, LV_ALIGN_CENTER, 0, qr_dy);

    char addr[80];
    snprintf(addr, sizeof(addr), PROVISION_ADDR_FMT, PROVISION_AP_URL);
    lv_obj_t *open_label = lv_label_create(group);
    lv_obj_set_style_text_font(open_label, &font_muli_12, 0);
    lv_obj_set_style_text_color(open_label, lv_color_hex(KNOB_DIS), 0);
    lv_label_set_text(open_label, addr);
    lv_obj_align(open_label, LV_ALIGN_CENTER, 0, addr_dy);

    // Small print for anyone who would rather type it than scan — the same passphrase the QR
    // carries (provision_get_password(), generated once and NVS-persisted, see provision.h).
    char passline[48];
    snprintf(passline, sizeof(passline), PROVISION_PASS_FMT, pass);
    lv_obj_t *pass_label = lv_label_create(group);
    lv_obj_set_style_text_font(pass_label, &font_muli_12, 0);
    lv_obj_set_style_text_color(pass_label, lv_color_hex(KNOB_DIS), 0);
    lv_label_set_text(pass_label, passline);
    lv_obj_align(pass_label, LV_ALIGN_CENTER, 0, pass_dy);

    return group;
}
