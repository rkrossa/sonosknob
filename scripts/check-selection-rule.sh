#!/usr/bin/env bash
# Lint: sonos_selection_track (components/sonos/sonos_selection.c) is the one place a selection
# survives a list reload by identity — the HOME ring's room and the browse list's row both go
# through it. A hand-rolled second copy of that search/clamp logic is exactly the bug it exists
# to prevent (one rule written twice, the copy drifts). See sonos_selection.h.
set -euo pipefail
FW="$(cd "$(dirname "${BASH_SOURCE[0]}")/.." && pwd)"

# The id/uuid comparison itself must only live in sonos_selection.c.
if hits="$(grep -rln "strncmp(old_id" --include='*.c' "$FW/components" | grep -v '/sonos_selection\.c$')"; then
  echo "selection-matching logic found outside sonos_selection.c:"
  echo "$hits"
  exit 1
fi

# Both callers — the player ring in sonos_model_refresh, the browse list in
# sonos_model_set_list — must reach it rather than reinvent it.
count="$(grep -c "sonos_selection_track(" "$FW/components/sonos/sonos_model.c" || true)"
if [ "$count" -lt 2 ]; then
  echo "expected sonos_model.c to call sonos_selection_track twice (refresh + set_list), found $count"
  exit 1
fi

echo "selection rule: one definition (sonos_selection_track), both callers use it"
