#!/usr/bin/env bash
# Regenerate the LVGL bitmap fonts in components/ui/fonts/ from design/fonts/. Needs node
# (lv_font_conv, via npx) and a python with fontTools installed to instance the variable icon
# font's FILL axis first — lv_font_conv has no variable-axis support.
# TEXT_RANGE: ASCII + U+00B7 MIDDLE DOT (the design's "Speaker · Idle" / "Playlist · 28
# tracks" separator, docs/design/figma/03-browse-music.png and 07-speaker-picker-touch.png) +
# the Latin-1 supplement (0x00C0-0x00FF, æøåÆØÅ and accents) + U+2013 EN DASH and U+2014 EM
# DASH (household playlist names and our own strings use either; without them they draw as a
# box). One range, every text face below shares it — 4 bpp = smooth edges.
# Add a size or face here, declare it in fonts/fonts.h and list the .c in components/ui/CMakeLists.txt.
set -euo pipefail
cd "$(dirname "$0")/.."
PY="${PY:-python3}"
"$PY" -c 'import fontTools' 2>/dev/null || {
  echo "gen-fonts.sh: $PY has no fontTools installed (pip install fonttools)" >&2
  exit 1
}
TMP="$(mktemp -d)"
trap 'rm -rf "$TMP"' EXIT

TEXT_RANGE="0x20-0x7E,0x00B7,0x00C0-0x00FF,0x2013-0x2014"

npx --yes lv_font_conv --font design/fonts/Muli-SemiBold.ttf \
  --size 28 --bpp 4 --format lvgl \
  --range "$TEXT_RANGE" \
  --force-fast-kern-format --no-compress \
  -o components/ui/fonts/font_muli_28.c

# Ring centre label (v2 type scale, design/mockups/v2/design-plan.md §2). 38 is GRUPPE's title
# size (app_screen_gruppe.c).
# "…" is the one non-Latin-1 character the plan allows, for last-resort title truncation.
npx --yes lv_font_conv --font design/fonts/Muli-SemiBold.ttf \
  --size 38 --bpp 4 --format lvgl \
  --range "$TEXT_RANGE" --symbols "…" \
  --force-fast-kern-format --no-compress \
  -o "components/ui/fonts/font_muli_38.c"

# CONTROL's volume value (v2 type scale §2: "86 px, off the type scale") and the small text
# shared by CONTROL/MUSIK/GRUPPE (door words, state line, speaker name on CONTROL).
for sz in 64 20; do
  npx --yes lv_font_conv --font design/fonts/Muli-SemiBold.ttf \
    --size "$sz" --bpp 4 --format lvgl \
    --range "$TEXT_RANGE" --symbols "…" \
    --force-fast-kern-format --no-compress \
    -o "components/ui/fonts/font_muli_$sz.c"
done

# Now Playing (screen 1, Figma file 1ASRt04NAaRBXAZ79MAQo7, node 2:125) text roles, consolidated
# from the design's 8-23px labels into one shared small size, one room/artist size, one volume
# number size and one track-title size — "one size per role", not one size per label.
for sz in 12 16 24 30; do
  npx --yes lv_font_conv --font design/fonts/Muli-SemiBold.ttf \
    --size "$sz" --bpp 4 --format lvgl \
    --range "$TEXT_RANGE" --symbols "…" \
    --force-fast-kern-format --no-compress \
    -o "components/ui/fonts/font_muli_$sz.c"
done

# Now Playing's exact-match round and the room overlay (app_room_overlay.c): Inter Regular/
# Medium/Semi Bold, one size per label per docs/design/figma/spec.md — not a shared role, so
# every size each face needs is listed here explicitly (the Opts: comment each .c file already
# carries is how these sizes/faces were reconstructed into this script).
for sz in 9 10 11 15; do
  npx --yes lv_font_conv --font design/fonts/Inter-Regular.ttf \
    --size "$sz" --bpp 4 --format lvgl \
    --range "$TEXT_RANGE" --symbols "…" \
    --force-fast-kern-format --no-compress \
    -o "components/ui/fonts/font_inter_reg_$sz.c"
done
for sz in 8 9 10 13 15 17 23; do
  npx --yes lv_font_conv --font design/fonts/Inter-Medium.ttf \
    --size "$sz" --bpp 4 --format lvgl \
    --range "$TEXT_RANGE" --symbols "…" \
    --force-fast-kern-format --no-compress \
    -o "components/ui/fonts/font_inter_med_$sz.c"
done
for sz in 11 14 21 30; do
  npx --yes lv_font_conv --font design/fonts/Inter-SemiBold.ttf \
    --size "$sz" --bpp 4 --format lvgl \
    --range "$TEXT_RANGE" --symbols "…" \
    --force-fast-kern-format --no-compress \
    -o "components/ui/fonts/font_inter_sb_$sz.c"
done

# Ring slot icons: Material Symbols Rounded subset, FILL 0 (quiet) and FILL 1 (highlighted).
for fill in 0 1; do
  "$PY" -m fontTools.varLib.instancer -o "$TMP/fill$fill.ttf" \
    design/fonts/MaterialSymbolsRounded-subset.ttf FILL="$fill" wght=500 opsz=48
done
ICON_RANGE=0xE32D,0xE32E,0xE037,0xE034,0xE166,0xE03D,0xF09A,0xEB31,0xE045,0xE044,0xE050,0xE9B0,0xE5CA,0xE5CF,0xE5CC,0xE405,0xE5CB
npx --yes lv_font_conv --font "$TMP/fill0.ttf" \
  --size 36 --bpp 4 --format lvgl \
  --range "$ICON_RANGE" \
  --force-fast-kern-format --no-compress \
  -o components/ui/fonts/font_icons_36_quiet.c
npx --yes lv_font_conv --font "$TMP/fill1.ttf" \
  --size 36 --bpp 4 --format lvgl \
  --range "$ICON_RANGE" \
  --force-fast-kern-format --no-compress \
  -o components/ui/fonts/font_icons_36_lit.c

# Now Playing's smaller icon sizes: FILL 0 only (no lit/quiet distinction needed — colour alone
# marks state there). 28 is the play/pause glyph in the centre disc, 24 the rest (prev/next,
# chevron, volume, Music/Volumes doors).
for sz in 24 28; do
  npx --yes lv_font_conv --font "$TMP/fill0.ttf" \
    --size "$sz" --bpp 4 --format lvgl \
    --range "$ICON_RANGE" \
    --force-fast-kern-format --no-compress \
    -o "components/ui/fonts/font_icons_$sz.c"
done
