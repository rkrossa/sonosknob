#!/usr/bin/env bash
# Lint: no touch target binds LV_EVENT_SHORT_CLICKED. SHORT_CLICKED is skipped by LVGL whenever
# a press crosses long_press_time (700 ms, set in components/ui/ui.c) — see lv_indev.c's
# indev_proc_release, which only fires LV_EVENT_CLICKED unconditionally on release. Nothing in
# this UI handles LV_EVENT_LONG_PRESSED, so SHORT_CLICKED silently swallows any press held a
# little long: a real bug (play/pause "worked at random"), not a style choice. Bind CLICKED.
set -euo pipefail
FW="$(cd "$(dirname "${BASH_SOURCE[0]}")/.." && pwd)"
if hits="$(grep -rn "LV_EVENT_SHORT_CLICKED" --include='*.c' --include='*.h' "$FW/components" "$FW/main")"; then
  echo "LV_EVENT_SHORT_CLICKED found (use LV_EVENT_CLICKED instead — see script header):"
  echo "$hits"
  exit 1
fi
echo "click events: no LV_EVENT_SHORT_CLICKED bindings"
