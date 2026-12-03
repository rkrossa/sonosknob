# sonosknob

See README.md for what this is. ESP-IDF 5.3, LVGL 9.6.

## Design

- `docs/design/figma/` is the design of record: the Figma MCP server may be called to export a
  sheet there, and the PNGs that land in it — 360x360, one pixel per panel pixel — are what gets
  measured.

## Rules

- Never copy a block of code; factor a helper. One rule, one place.
- Files short, lines short, functions small. Comments only where the WHY is non-obvious. English.
- Every LVGL label sets an explicit font; the default falls back to ASCII-only Montserrat and
  breaks Latin-1 accented characters. Fonts come from `scripts/gen-fonts.sh`, range
  `0x20-0x7E,0x00C0-0x00FF`.
- Every touch target at least 70 px of hit area. Nothing outside the 340 px safe circle.
- Nothing blocking inside an LVGL callback or while holding the LVGL lock.
- No GPIO literals outside `components/board`.
- Large buffers are `EXT_RAM_BSS_ATTR` or PSRAM heap, never internal `.bss` or task locals.
- Pure logic lives in its own `.c` with no ESP-IDF includes, tested under gcc + Unity in
  `test/host/`. Watch every test fail for the right reason before fixing it.
- Transport commands go to the group coordinator; volume and mute go to the room itself.

## Verifying

`scripts/test.sh` (host tests + pin/click-event/safe-circle/selection/stack lints),
`scripts/build.sh` (Docker), `scripts/flash.sh /dev/ttyACM0 app` (port first — `flash.sh app`
reads "app" as the port and fails),
`scripts/testctl.py` (`state`, `knob ±n`, `tap`, `snap out.png`). The board defaults to
`/dev/ttyACM0`: testctl drives a real Sonos household, so every command it sends is audible on
real speakers.
