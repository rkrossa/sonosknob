#pragma once
// Pure one-slot mailbox: haptic_click() posts from the LVGL task, a worker task takes. A post
// overwrites whatever was pending, so a burst of clicks collapses to the latest effect instead of
// queuing a trail of buzzes. No ESP-IDF includes; host-tested in test/host/test_haptic_slot.c.
// Caller (haptic.c) is responsible for the critical section around post/take — this struct alone
// is not thread-safe.
#include <stdbool.h>
#include <stdint.h>

typedef struct {
    uint8_t effect;
    bool full;
} haptic_slot_t;

void haptic_slot_init(haptic_slot_t *slot);

// Store effect, overwriting any pending one. Never blocks, never fails.
void haptic_slot_post(haptic_slot_t *slot, uint8_t effect);

// Take the pending effect, if any. Returns false and leaves *out_effect untouched when empty.
bool haptic_slot_take(haptic_slot_t *slot, uint8_t *out_effect);
