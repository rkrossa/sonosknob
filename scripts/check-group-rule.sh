#!/usr/bin/env bash
# Lint: sonos_group_uuid/sonos_same_group (components/sonos/sonos_model.c) are the one place
# that decides which group a player is in. The UI used to ask it twice — the Group rooms door
# compared a room's coordinator against the ANCHOR'S UUID, which is only true for a room that
# follows the anchor, so a group was invisible from any room that did not lead it. A screen
# that compares coordinator fields itself is that copy coming back. See sonos_model.h.
set -euo pipefail
FW="$(cd "$(dirname "${BASH_SOURCE[0]}")/.." && pwd)"

# No screen may compare a coordinator itself; membership is a question, not a string compare.
if hits="$(grep -rn 'strcmp([^;]*coordinator' --include='*.c' "$FW/components/app" || true)"; [ -n "$hits" ]; then
  echo "group membership compared by hand in components/app — ask sonos_same_group instead:"
  echo "$hits"
  exit 1
fi

# And both screens that ask the question must reach the one definition.
for f in app_nav.c app_volume_rooms.c; do
  if ! grep -q 'sonos_same_group(' "$FW/components/app/$f"; then
    echo "components/app/$f no longer asks sonos_same_group() — did the rule get inlined again?"
    exit 1
  fi
done

echo "group rule: one definition (sonos_group_uuid/sonos_same_group), both screens use it"
