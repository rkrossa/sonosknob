# Icons

**Material Symbols Rounded**, variable font (axes: FILL, GRAD, opsz, wght).

- Licence: Apache License 2.0
- Source: https://github.com/google/material-design-icons — `variablefont/MaterialSymbolsRounded[FILL,GRAD,opsz,wght].ttf`
- Retrieved: 2026-11-18, from the `master` branch (the project ships no version tags; the
  upstream file is the one dated by that commit)
- Vendored here as `MaterialSymbolsRounded-subset.ttf`, cut with `pyftsubset` to the codepoints
  the design uses. The variable axes are preserved, so FILL still works.
- Extended 2026-11-18 for the Now Playing screen (screen 1): skip_previous, skip_next,
  chevron_right, volume_up, grid_view, re-subset from the same upstream `master` file.
- Extended 2026-11-18 for the room-selector overlay: expand_more (replaces chevron_right —
  Now Playing's room control opens a dropdown, not another screen) and check, re-subset from
  the same upstream `master` file.
- Extended 2026-11-18 for the Group rooms screen: chevron_right (e5cc), for the top-right back
  chevron — mirrored from the design's top-left "<" because this screen is reached and left by
  a horizontal swipe, not a dropdown. The earlier table below listed e5cc already but the
  subset command never actually included it (a doc/font mismatch from the dropdown rework);
  this is the first time it is really in the font.
- Extended 2026-11-20 for Browse music's back affordance and its art placeholder: chevron_left
  (e5cb, the missing left sibling of e5cc — the design puts "<" on the heading's own line, not
  at 6 o'clock) and music_note (e405 — `scripts/gen-fonts.sh`'s `ICON_RANGE` already listed
  e405 for `APP_ICON_MUSIC_NOTE`, but this subset was never actually re-cut for it, so that
  glyph has been tofu on the glass since the Music-door commit; re-subset from a freshly
  retrieved upstream `master` file fixes both). Neither codepoint was in the vendored subset
  before this change.

Apache-2.0 permits commercial use and requires no attribution inside the product UI.

Subset command:

```
pyftsubset MaterialSymbolsRounded.ttf \
  --unicodes=e32d,e32e,e037,e034,e166,e03d,f09a,eb31,e045,e044,e050,e9b0,e5ca,e5cf,e5cc,e5cb,e405 \
  --output-file=MaterialSymbolsRounded-subset.ttf --no-hinting --desubroutinize
```

| Codepoint | Name | Used for |
|---|---|---|
| `U+E32D` | `speaker` | one player |
| `U+E32E` | `speaker_group` | a bonded stereo pair — one zone, one icon |
| `U+E037` | `play_arrow` | paused, tap to play |
| `U+E034` | `pause` | playing, tap to pause |
| `U+E166` | `undo` | back, at 6 o'clock |
| `U+E03D` | `queue_music` | a playlist in Musik |
| `U+F09A` | `star` | a Sonos favourite in Musik |
| `U+EB31` | `wifi_find` | the empty state |
| `U+E045` | `skip_previous` | Now Playing: previous track |
| `U+E044` | `skip_next` | Now Playing: next track |
| `U+E5CC` | `chevron_right` | Now Playing: room selector chevron |
| `U+E050` | `volume_up` | Now Playing: volume row |
| `U+E9B0` | `grid_view` | Now Playing: Volumes door |
| `U+E5CA` | `check` | Room overlay: current room marker |
| `U+E5CF` | `expand_more` | Now Playing: room-selector dropdown chevron |
| `U+E5CB` | `chevron_left` | Browse music's back, on the heading's own line |
| `U+E405` | `music_note` | Browse music's art placeholder (no art yet) |
