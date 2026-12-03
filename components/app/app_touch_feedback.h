#pragma once
// app_touch_feedback — docs/design/figma/09-touch-feedback.png's rule: a warm highlight
// confirms contact; selection and playback change only on release. Twelve named controls,
// three styles. app_touch_feedback_variant() (pure, host-tested) says which style a control
// gets; app_touch_feedback_ring()/_invert() (LVGL, below) apply it.
#include <stdint.h>

typedef enum {
    APP_TOUCH_CTRL_DISC,                  // play/pause — precedent, app_screen_now_playing_controls.c:54
    APP_TOUCH_CTRL_PREV,
    APP_TOUCH_CTRL_NEXT,
    APP_TOUCH_CTRL_BACK,
    APP_TOUCH_CTRL_MUSIC_SHORTCUT,
    APP_TOUCH_CTRL_VOLUME_SHORTCUT,
    APP_TOUCH_CTRL_ROOM_SELECTOR,
    APP_TOUCH_CTRL_ROOM_CHECKBOX_ROW,
    APP_TOUCH_CTRL_MUSIC_SERVICE_ROW,
    APP_TOUCH_CTRL_PLAY_MUSIC_ROW,
    APP_TOUCH_CTRL_SELECTED_VOLUME_TARGET,
    APP_TOUCH_CTRL_APPLY_GROUP,
    APP_TOUCH_CTRL_COUNT,
} app_touch_control_t;

typedef enum {
    APP_TOUCH_RING,    // round glyph or row/card: brass border + warmer fill while held
    APP_TOUCH_INVERT,  // disc only: solid brass fill while held
} app_touch_variant_t;

// Pure: no LVGL, no ESP-IDF. Host-tested in test/host/test_app_touch_feedback.c. The LVGL half
// that applies a variant (border/fill on LV_STATE_PRESSED) is app_touch_feedback_apply.h,
// mirroring app_marquee.c (pure) / app_marquee_label.c (LVGL glue)'s split.
app_touch_variant_t app_touch_feedback_variant(app_touch_control_t ctrl);
