// touch_activity.c — see touch_activity.h. Pure: no ESP-IDF, no LVGL.
#include "touch_activity.h"

bool touch_activity_edge(bool pressed, bool *was_pressed)
{
    bool edge = pressed && !*was_pressed;
    *was_pressed = pressed;
    return edge;
}
