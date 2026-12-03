#!/usr/bin/env bash
# Lint: large buffers must not be function locals on a small task stack.
#
# Three checks, each catching a different shape of the same fault:
#
# 1. An array of sonos_player_t or sonos_item_t. app_screen_on_tick() runs on the
#    esp_lvgl_port task, whose stack is 7168 B (ESP_LVGL_PORT_INIT_CONFIG). sonos_player_t
#    is 572 B and sonos_item_t is 1489 B, so an array of either sized by SONOS_MAX_PLAYERS
#    (12) or SONOS_MAX_ITEMS (24) is 6.8 KB or 35 KB — it does not fit, and a frame that
#    large steps straight over the end-of-stack watchpoint into the neighbouring task's TCB.
#    The symptom is not a stack-overflow abort but a StoreProhibited/LoadProhibited inside
#    vTaskSwitchContext, several seconds after the poll that triggered it, which reads as a
#    scheduler bug rather than a model bug.
# 2. A single (non-array) sonos_item_t, 1489 B on its own.
# 3. Any char/uint8_t/int8_t function-local array >= 512 B anywhere under components/ (see
#    scripts/check-stack-buffers.py for exactly what this does and does not resolve). This
#    is the one that would have caught components/net/provision_page_pure.c's
#    style[1536]/row[1036]: esp_http_server's one worker task also runs with a small
#    (4096 B, internal-RAM) stack, and neither sonos_player_t nor sonos_item_t names that
#    buffer — checks 1 and 2 are blind to any type they don't name.
#
# These arrays belong in PSRAM: EXT_RAM_BSS_ATTR at file scope on target, which pure modules
# reach through SONOS_SCRATCH_ATTR (components/sonos/include/sonos_scratch.h) or
# PROVISION_SCRATCH_ATTR (components/net/include/provision_scratch.h).
set -euo pipefail
FW="$(cd "$(dirname "${BASH_SOURCE[0]}")/.." && pwd)"
fail=0

# A function local is indented (file-scope declarations start in column 1) and is neither
# static nor a pointer. Struct members live in headers and are not scanned.
if hits="$(grep -rnE '^[[:space:]]+(sonos_player_t|sonos_item_t)[[:space:]]+[A-Za-z_][A-Za-z0-9_]*\[' \
             --include='*.c' "$FW/components" | grep -v 'static')"; then
  echo "array of sonos_player_t/sonos_item_t declared as a function local:"
  echo "$hits"
  echo "these are KB-scale; the LVGL task stack is 7168 B. Give the module a file-scope"
  echo "SONOS_SCRATCH_ATTR buffer instead (see components/sonos/include/sonos_scratch.h)."
  fail=1
fi

# A single (non-array) sonos_item_t is 1489 B on its own — over a fifth of the 7168 B LVGL
# stack — so the hazard isn't only the array case. sonos_player_t at 572 B is not flagged
# here: it is a single-digit-percent of the stack and several existing locals (the sort's
# `key`, ctl_refresh's/testctl's `p`) already carry one with no incident; only sonos_item_t
# is large enough on its own to warrant the same rule as the array case above.
if hits="$(grep -rnE '^[[:space:]]+sonos_item_t[[:space:]]+[A-Za-z_][A-Za-z0-9_]*[[:space:]]*[;=]' \
             --include='*.c' "$FW/components" | grep -v 'static')"; then
  echo "sonos_item_t declared as a function local (1489 B, same stack):"
  echo "$hits"
  echo "give the module a file-scope SONOS_SCRATCH_ATTR buffer instead (see"
  echo "components/sonos/include/sonos_scratch.h)."
  fail=1
fi

python3 "$FW/scripts/check-stack-buffers.py" || fail=1

if [ "$fail" -ne 0 ]; then exit 1; fi
echo "stack structs: no sonos_player_t/sonos_item_t array, no bare sonos_item_t, and no"
echo "large char/uint8_t/int8_t array, is a function local"
