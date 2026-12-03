// Pure one-slot mailbox. See haptic_slot.h for the contract.
#include "haptic_slot.h"

void haptic_slot_init(haptic_slot_t *slot) {
    slot->effect = 0;
    slot->full = false;
}

void haptic_slot_post(haptic_slot_t *slot, uint8_t effect) {
    slot->effect = effect;
    slot->full = true;
}

bool haptic_slot_take(haptic_slot_t *slot, uint8_t *out_effect) {
    if (!slot->full) return false;
    *out_effect = slot->effect;
    slot->full = false;
    return true;
}
