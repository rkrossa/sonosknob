# Figma spec

The six PNGs beside this file are the design of record (Figma 1ASRt04NAaRBXAZ79MAQo7).
They are exactly 360x360, the size of the panel, so measure them directly: one pixel in the
PNG is one pixel on the glass. Do not call the Figma MCP server to rebuild this.

Shared: near-black ground, light text, one amber accent for the live value and the primary
action. Rows are rounded cards on a slightly lighter fill. A back chevron sits top-left at
roughly 24,16 with a 44 px frame; give it 70 px of hit area on the device.

## Typography — exact, from the Figma file

Typeface is **Inter** (OFL) in Regular, Medium and Semi Bold. Generate every size below from
Inter with scripts/gen-fonts.sh over range 0x20-0x7E,0x00C0-0x00FF. Do not substitute Muli and
do not consolidate sizes: the owner compares the glass against the render.

Sizes used: 8, 9, 10, 11, 13, 14, 15, 17, 18, 21, 23, 30.
Letter-spacing is in pixels where given; LVGL's letter_space takes the same unit.

x,y is the text node's top-left in panel pixels; w,h is its box, so a label centred in its box
is centred on x + w/2.

### Now playing (node 2:125)

| text | style | px | tracking | colour | x | y | w | h |
|---|---|---|---|---|---|---|---|---|
| SONOS | Semi Bold | 11 | 3px | #AAAFAF | 125 | 27 | 110 | 13 |
| Living room | Medium | 17 | 0 | #F5F3EF | 91 | 50 | 160 | 21 |
| PLAYING | Medium | 10 | 1.5px | #C1C5C5 | 145 | 79 | 80 | 12 |
| A Walk | Semi Bold | 30 | 0 | #F5F3EF | 50 | 105 | 260 | 36 |
| Tycho | Regular | 15 | 0 | #B5BABB | 65 | 144 | 230 | 18 |
| 1:42 | Regular | 10 | 0 | #9DA4A6 | 72 | 190 | 50 | 12 |
| 5:16 | Regular | 10 | 0 | #9DA4A6 | 238 | 190 | 50 | 12 |
| 32 | Medium | 23 | 0 | #E8AB76 | 168 | 284 | 42 | 28 |
| Music | Regular | 9 | 0 | #A6ADB0 | 77 | 305 | 48 | 11 |
| Volumes | Regular | 9 | 0 | #A6ADB0 | 235 | 305 | 48 | 11 |
| TURN TO ADJUST | Medium | 8 | 1.1px | #A5ACAE | 110 | 320 | 140 | 10 |

### Group rooms (node 3:125)

| text | style | px | tracking | colour | x | y | w | h |
|---|---|---|---|---|---|---|---|---|
| Group rooms | Semi Bold | 21 | 0 | #F5F3EF | 104 | 49 | 160 | 25 |
| Choose where music plays | Regular | 11 | 0 | #A5ACAE | 65 | 80 | 230 | 13 |
| Living room | Medium | 15 | 0 | #F5F3EF | 67 | 112 | 180 | 18 |
| Stereo pair | Regular | 11 | 0 | #A5ACAE | 67 | 134 | 160 | 13 |
| Kitchen | Medium | 15 | 0 | #F5F3EF | 67 | 167 | 180 | 18 |
| Speaker | Regular | 11 | 0 | #A5ACAE | 67 | 189 | 160 | 13 |
| Bedroom | Medium | 15 | 0 | #F5F3EF | 67 | 222 | 180 | 18 |
| Stereo pair | Regular | 11 | 0 | #A5ACAE | 67 | 244 | 160 | 13 |
| Apply · 2 rooms | Semi Bold | 14 | 0 | #111315 | 101 | 294 | 158 | 17 |

### Room & pair volume (node 3:279)

| text | style | px | tracking | colour | x | y | w | h |
|---|---|---|---|---|---|---|---|---|
| Volume | Semi Bold | 21 | 0 | #F5F3EF | 104 | 49 | 160 | 25 |
| Living room + Kitchen | Regular | 11 | 0 | #A5ACAE | 65 | 80 | 230 | 13 |
| Whole group | Medium | 15 | 0 | #F5F3EF | 67 | 118 | 178 | 18 |
| 32 | Medium | 18 | 0 | #F5F3EF | 252 | 116 | 40 | 22 |
| Living room | Medium | 14 | 0 | #F5F3EF | 67 | 165 | 171 | 17 |
| Stereo pair · L + R | Regular | 10 | 0 | #A5ACAE | 67 | 184 | 160 | 12 |
| 32 | Medium | 21 | 0 | #F5F3EF | 256 | 166 | 35 | 25 |
| Kitchen | Medium | 14 | 0 | #E8AB76 | 67 | 232 | 171 | 17 |
| Speaker | Regular | 10 | 0 | #A5ACAE | 67 | 251 | 160 | 12 |
| 24 | Medium | 21 | 0 | #E8AB76 | 256 | 233 | 35 | 25 |
| TURN TO ADJUST KITCHEN | Medium | 9 | 0.7px | #E8AB76 | 70 | 299 | 220 | 11 |
| Tap a room or the whole group | Regular | 10 | 0 | #A5ACAE | 75 | 317 | 210 | 12 |

### Music services (node 3:433)

| text | style | px | tracking | colour | x | y | w | h |
|---|---|---|---|---|---|---|---|---|
| Music | Semi Bold | 21 | 0 | #F5F3EF | 101 | 49 | 167 | 25 |
| Your Sonos services | Regular | 11 | 0 | #A5ACAE | 52 | 80 | 256 | 13 |
| Spotify | Medium | 15 | 0 | #F5F3EF | 107 | 125 | 161 | 18 |
| Apple Music | Medium | 15 | 0 | #F5F3EF | 107 | 182 | 161 | 18 |
| Sonos Radio | Medium | 15 | 0 | #F5F3EF | 107 | 239 | 161 | 18 |
| ARTWORK FROM SONOS | Medium | 9 | 0.7px | #A5ACAE | 70 | 294 | 220 | 11 |
| Manage services on your phone | Regular | 10 | 0 | #A5ACAE | 65 | 313 | 230 | 12 |

### Browse music (node 3:587)

| text | style | px | tracking | colour | x | y | w | h |
|---|---|---|---|---|---|---|---|---|
| Spotify | Semi Bold | 21 | 0 | #F5F3EF | 101 | 49 | 167 | 25 |
| Play on Living room + Kitchen | Regular | 11 | 0 | #A5ACAE | 52 | 80 | 256 | 13 |
| Evening unwind | Medium | 13 | 0 | #F5F3EF | 106 | 117 | 162 | 16 |
| Playlist · 28 tracks | Regular | 10 | 0 | #A5ACAE | 106 | 137 | 165 | 12 |
| Daily rotation | Medium | 13 | 0 | #F5F3EF | 106 | 174 | 162 | 16 |
| Playlist · 50 tracks | Regular | 10 | 0 | #A5ACAE | 106 | 194 | 165 | 12 |
| Weekend favourites | Medium | 13 | 0 | #F5F3EF | 106 | 231 | 162 | 16 |
| Playlist · 36 tracks | Regular | 10 | 0 | #A5ACAE | 106 | 251 | 165 | 12 |
| TURN TO BROWSE · TAP TO PLAY | Medium | 9 | 0.3px | #E8AB76 | 58 | 295 | 244 | 11 |

The pressed state of Now playing (node 3:1047) has identical text; only the centre disc fill changes to the amber accent.

### Speaker picker touch (07-speaker-picker-touch.png, 08-speaker-picker-dial.png) — app_room_overlay.c

Sheet: x=48, y=85, w=264, h=219 (unchanged from the frame), radius 24, fill #262A2D
(KNOB_SKAAL). 08 is a 2x render cropped to the 360x360 panel area, so its measurements below
carry ±1 px from resampling; where it disagrees with the 1:1 export 07, 07 wins.

The design draws 3 rows; at the 70 px hit floor (CLAUDE.md), 3 rows plus the
title/subtitle/quiet line/bar do not fit this sheet height on a 360 px panel (CLAUDE.md
anticipated exactly this: "the device may only fit two"). APP_ROOM_OVERLAY_VISIBLE is 2 —
every room beyond that is reachable by scrolling (app_list_scroll.h), and the next room's
card peeks under the last visible row to say so (below).

**Rows filling the sheet, not leaving a hole in it.** Two 44 px rows with a loose 26 px gap
(the first cut of this screen) left a dead grey band the full width of the sheet below the
rows. Rows are now taller and the gap between them tighter, so the content — not empty sheet
— fills the space the hit-area floor bought:
- card: w=240 (x=12 within the sheet, unchanged), h=60 (was 44), radius 14.
- gap between cards: 8 px (was 26 px; the frame's own card-to-card gap, extrapolated from the
  single active card in 07, is closer to 5 px at its ~47 px row pitch — 8 px is deliberately a
  touch looser than that extrapolation, not a re-measurement of it).
- each card's clickable area still extends 5 px beyond the card on every side
  (`lv_obj_set_ext_click_area`), so the tap target stays the CLAUDE.md-floor 70 px tall
  (60 + 5 + 5) even though the drawn gap is 8 px — hit area is independent of the tightened
  visual gap, per CLAUDE.md "touch target ≥ 70 px" (that rule never required the gap itself to
  be 70 px, only the target).
- first row card top: y=51 within the sheet (row i's top is `51 + i*(60+8)`).

With the rows at this height/gap, the sheet's own 219 px already holds two rows, the quiet
line/bar and the peeking sliver below with nothing left over — no shrink needed.

**Focus vs. selection, drawn apart (08).** The first cut combined these into one "active row"
treatment; 08 shows them as two states that can differ:
- selected (the live room): fill #413429 (KNOB_GLOD), amber check (#E8AB76 KNOB_SOLBRAENDT),
  no border unless also focused. Name colour stays #F5F3EF (KNOB_KRIDT) — only the focused
  row's name goes amber.
- focused (the dial cursor): border #E8AB76 (KNOB_SOLBRAENDT, 2 px), amber name, no fill, no
  check unless also selected. Icon colour amber for focused or selected alike; quiet
  (#B5BABB KNOB_TAAGE_ARTIST) otherwise.
- both (07, the state before the first detent — cursor still on the selected room): fill +
  border + check + amber name together.

**The peeking sliver.** The next room's card (same style as the other rows, never clickable,
no `ext_click_area`) sits at y=199 within the sheet, clipped by the sheet's own bottom edge at
y=219 — 20 px of it visible, enough to read the icon's top edge and the start of the name,
not enough to read as a third full row. Shown only when
`app_list_scroll_more_below(offset, count, APP_ROOM_OVERLAY_VISIBLE)` is true; the symmetric
"more above" case (`app_list_scroll_more_above(offset)`) has no visual affordance of its own:
the gap above the first row (subtitle bottom to row 0's card top) is ~7 px, too tight for any
peek or for the vendored Material Symbols subset's smallest icon (24 px) — the subset also has
no "expand_less"/chevron-up glyph to fall back to (design/fonts/
MaterialSymbolsRounded-subset.ttf only carries the codepoints scripts/gen-fonts.sh's
ICON_RANGE already lists). The pure decision is implemented and host-tested for both
directions (test/host/test_app_list_scroll.c) at three, five, eight and twelve rooms; the
owner's own household (fewer rooms than the sheet holds) cannot show either affordance today,
so five-room and larger scrolling is verified by those host tests, not by a snapshot off the
glass.

| text | style | px | tracking | colour | x | y | w | h |
|---|---|---|---|---|---|---|---|---|
| Choose speaker | Semi Bold | 21 | 0 | #F5F3EF | 64 | 88 | 190 | 21 |
| Tap a speaker or turn the dial (cursor on selected room) | Regular | 11 | 0 | #A5ACAE | 64 | 119 | 220 | 8 |
| Turn to browse · pause 2s to select (cursor moved) | Regular | 11 | 0 | #A5ACAE | 64 | 119 | 220 | 8 |
| Living room (row name) | Medium | 15 | 0 | #F5F3EF or #E8AB76 (focused) | 110 | 152/220 | 142 | 15 |
| Stereo pair / Speaker · Playing/Idle (row 2nd line) | Regular | 11 | 0 | #A5ACAE | 110 | 168/236 | 142 | 14 |
| No selection? Now playing in 10s (not yet turned) | Regular | 10 | 0 | #A5ACAE | 64 | 268 | 232 | 10 |
| Pause 2s to select Kitchen (dwell, after a detent) | Regular | 10 | 0 | #E8AB76 | 64 | 268 | 232 | 10 |

Dwell-commit progress bar: x=64, y=280, w=232, h=2, track #34383A (KNOB_ROEG, reused from Now
Playing's own progress-bar background — one token, not a second grey invented for this bar),
fill #E8AB76 (KNOB_SOLBRAENDT), both radius 1 (fully rounded 2 px bar). Empty (0 width) while
the no-input dismiss clock is running (07); fills left-to-right as app_nav's room_ms — the
same clock the dwell line's "2s" reads, never a second copy of it — advances toward
APP_NAV_ROOM_COMMIT_MS (`app_room_overlay_dwell_pct()`, test/host/test_app_room_overlay_text.c).

The dwell line names `players[cursor]` and renders APP_NAV_ROOM_COMMIT_MS rounded to whole
seconds (`app_room_overlay_dwell_text()`) — never a literal "2s" — and never counts down: two
seconds is too short to read a ticking number, so the digit is static and the bar alone
animates. A room name long enough to overflow its buffer is truncated by `snprintf` (never
overruns, always null-terminated); the label itself sets `LV_LABEL_LONG_DOT`, so the glass
itself only ever shows "…", never a half-glyph or a wrap onto a second line.

Close X: no dedicated glyph — Material Symbols subset (scripts/gen-fonts.sh's ICON_RANGE) was
never generated with one, and the full icon font isn't vendored in this repo to add it from.
Reused Inter's "×" (U+00D7, already in every face's Latin-1 range) centred at panel (286,104),
colour #B5BABB (KNOB_TAAGE_ARTIST, exact match), 70 px hit area.

Row icon: Material Symbols speaker/speaker-group (font_icons_24, reused — the design draws it
closer to 28-39 px but AA inflated that measurement and 24 px is already generated), colour
#E8AB76 (focused or selected) / #B5BABB (KNOB_TAAGE_ARTIST, exact match) otherwise.

Row second line is never "Stereo pair" in this build: sonos_player_t carries no bonding bit
(app_room_icon.c's is_pair() is hard-coded false), so every row reads "Speaker · Playing" or
"Speaker · Idle" regardless of what the design frame shows for Living room/Bedroom
(app_room_overlay_text.c's app_room_overlay_line2(), test/host/test_app_room_overlay_text.c).
The separator is U+00B7 MIDDLE DOT — added to every generated font's range (scripts/
gen-fonts.sh's TEXT_RANGE) after a tofu box appeared here on the glass; it was below the old
0x00C0 Latin-1 floor.

No-selection line is dynamic, not the frame's static "10s": app_room_overlay_seconds_left()
reads app_nav's room_ms against APP_NAV_ROOM_DISMISS_MS and ticks down 10..1 once per second,
rounding so the first frame reads the full timeout and the last whole second shown is 1 —
never 0. The design's "Ns" abbreviation has no word to pluralise, so there is no singular/
plural form to get wrong here. Once a detent starts the 2 s dwell-commit clock (room_turned)
the same line switches to the dwell text above instead of going blank.

Swipe hints are gone: the frame's own "Swipe right -> Now playing" / "<- Swipe left Group
rooms" text was never meant for this sheet (it was help intended for the main screen, on an
unfinished frame) and is untrue here regardless — swipes do nothing at all while the overlay
is open (on_gesture's `room_open` guard). Removed outright, not moved to Now playing: there is
no room for them there today and the design needs another pass before that text lands
anywhere.
