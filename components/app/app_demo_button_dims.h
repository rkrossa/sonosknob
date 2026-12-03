#pragma once
// app_demo_button_dims — the Demo pill's drawn size, split out of app_demo_button.h because
// that header pulls in real LVGL types; the safe-circle guard (test/host/
// test_provision_safe_circle.c) needs just these two numbers on host, with no LVGL at all.
#define APP_DEMO_BUTTON_W 120
#define APP_DEMO_BUTTON_H  44
