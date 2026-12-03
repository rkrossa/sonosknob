#!/usr/bin/env bash
# Lint: every screen's back affordance must sit inside the 340 px safe circle (CLAUDE.md) — the
# part of the 360 px round panel the glass can actually show. Reads each screen's own BACK_X/
# BACK_Y #define (the top-left of the 20x20 back-glyph box LVGL draws — see
# app_screen_now_playing.c's ensure_touch_floor(obj, 20, 20) for that box size), evaluates the
# glyph's centre and checks it against the circle. Same shape of check as check-board-pins.sh/
# check-click-events.sh: grep the source for its own literals, do not duplicate the geometry.
set -euo pipefail
FW="$(cd "$(dirname "${BASH_SOURCE[0]}")/.." && pwd)"
TOKENS="$FW/components/theme/include/tokens.h"

panel_dia="$(grep -oP '^#define\s+HUD_PANEL_DIA\s+\K[0-9]+' "$TOKENS")"
safe_dia="$(grep -oP '^#define\s+HUD_SAFE_DIA\s+\K[0-9]+' "$TOKENS")"
center=$(( panel_dia / 2 ))
radius=$(( safe_dia / 2 ))
glyph_half=10  # 20x20 back-glyph box, per app_screen_now_playing.c's ensure_touch_floor call

fail=0
files="$(grep -rl '^#define BACK_X' --include='*.c' "$FW/components" "$FW/main" 2>/dev/null || true)"
for f in $files; do
  xexpr="$(grep -oP '^#define\s+BACK_X\s+\K[^/]*' "$f" | head -1 | sed 's/[[:space:]]*$//')"
  yexpr="$(grep -oP '^#define\s+BACK_Y\s+\K[^/]*' "$f" | head -1 | sed 's/[[:space:]]*$//')"
  rel="${f#"$FW"/}"
  if [[ -z "$xexpr" || -z "$yexpr" ]]; then
    echo "safe-circle: $rel defines BACK_X without a readable BACK_Y (or vice versa) — cannot check mechanically"
    fail=1; continue
  fi
  if [[ ! "$xexpr" =~ ^[0-9+*/\ ()-]+$ || ! "$yexpr" =~ ^[0-9+*/\ ()-]+$ ]]; then
    echo "safe-circle: $rel's BACK_X/BACK_Y is not a plain numeric expression (BACK_X='$xexpr' BACK_Y='$yexpr') — cannot evaluate mechanically without resolving other macros"
    fail=1; continue
  fi
  x=$(( xexpr )); y=$(( yexpr ))
  cx=$(( x + glyph_half )); cy=$(( y + glyph_half ))
  dx=$(( cx - center )); dy=$(( cy - center ))
  dist_sq=$(( dx*dx + dy*dy ))
  radius_sq=$(( radius * radius ))
  if (( dist_sq > radius_sq )); then
    dist=$(awk "BEGIN{printf \"%d\", sqrt($dist_sq)}")
    echo "safe-circle: $rel back glyph centre ($cx,$cy) is ${dist}px from panel centre ($center,$center), outside the ${radius}px safe radius (BACK_X=$x BACK_Y=$y)"
    fail=1
  fi
done

if [ "$fail" -ne 0 ]; then exit 1; fi
echo "safe circle: every screen's BACK_X/BACK_Y glyph centre is inside the ${radius}px safe radius"
