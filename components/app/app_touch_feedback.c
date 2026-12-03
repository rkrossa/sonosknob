// app_touch_feedback.c — see app_touch_feedback.h. This file's variant table is pure (no
// LVGL); the LVGL-applying half (app_touch_feedback_ring/_invert) lives beside it but is not
// itself host-tested — there is nothing pure left to assert once the style calls are made.
#include "app_touch_feedback.h"

app_touch_variant_t app_touch_feedback_variant(app_touch_control_t ctrl) {
    switch (ctrl) {
    case APP_TOUCH_CTRL_DISC: return APP_TOUCH_INVERT;
    case APP_TOUCH_CTRL_PREV:
    case APP_TOUCH_CTRL_NEXT:
    case APP_TOUCH_CTRL_BACK:
    case APP_TOUCH_CTRL_MUSIC_SHORTCUT:
    case APP_TOUCH_CTRL_VOLUME_SHORTCUT:
    case APP_TOUCH_CTRL_ROOM_SELECTOR:
    case APP_TOUCH_CTRL_ROOM_CHECKBOX_ROW:
    case APP_TOUCH_CTRL_MUSIC_SERVICE_ROW:
    case APP_TOUCH_CTRL_PLAY_MUSIC_ROW:
    case APP_TOUCH_CTRL_SELECTED_VOLUME_TARGET:
    case APP_TOUCH_CTRL_APPLY_GROUP:
        return APP_TOUCH_RING;
    case APP_TOUCH_CTRL_COUNT: break;
    }
    return APP_TOUCH_RING;  // unreachable for a real control; keeps -Wreturn-type quiet
}
