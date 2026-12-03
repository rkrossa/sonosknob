/* knob-starter design tokens (Rev B) — round 360x360 panel, RGB565.
 * 24-bit hex (lv_color_hex) + pre-computed RGB565 for direct framebuffer use.
 * Token NAMES are stable: every UI element references a token, never a literal colour.
 */
#ifndef KNOB_TOKENS_H
#define KNOB_TOKENS_H

/* ---- Palette ---- */
#define HUD_REC      0xC0392B      /* 0xB9C5  Recording / arming / error — the consent state */
#define HUD_TEAL     0x008945      /* 0x0448  Idle / ready / neutral navigation (brand green) */
#define HUD_AMBER    0xE8A93C      /* 0xED47  Paused / low battery / caution */
#define HUD_BLUE     0x317766      /* 0x33AC  Uploading / syncing in progress (muted teal) */
#define HUD_GREEN    0xDAFDA3      /* 0xDFF4  Saved / synced / linked — success (lime) */
#define HUD_INK      0xF3EFEF      /* 0xF77D  Primary text on panel */
#define HUD_SUB      0xE4DFDF      /* 0xE6FB  Secondary text */
#define HUD_FAINT    0x317766      /* 0x33AC  Tertiary / mono labels */
#define HUD_OFF      0x2B2A2A      /* 0x2945  Disabled / off track (faded black) */
#define HUD_LINE     0x085945      /* 0x0AC8  Hairline dividers / borders */
#define HUD_PANEL    0x0A3A2D      /* 0x09C5  Card / panel surface */
#define HUD_BG       0x052D23      /* 0x0964  Deepest background */

/* ---- State -> color ---- */
#define HUD_ST_IDLE         HUD_TEAL
#define HUD_ST_ARMING       HUD_REC
#define HUD_ST_RECORDING    HUD_REC
#define HUD_ST_PAUSED       HUD_AMBER
#define HUD_ST_UPLOADING    HUD_BLUE
#define HUD_ST_SAVED        HUD_GREEN
#define HUD_ST_SYNCED       HUD_GREEN
#define HUD_ST_LINKED       HUD_GREEN
#define HUD_ST_ERROR        HUD_REC
#define HUD_ST_LOW_BATTERY  HUD_AMBER

/* ---- v2 palette (original design plan §1; see docs/design/figma/spec.md) — HOME ring only for now; the HUD_*
 * tokens above still own every other surface until they are rewritten in a later stage. */
#define KNOB_SKIFER   0x223039      /* 0x219C  Background. Cool slate, not black. */
#define KNOB_BROND    0x18242B      /* 0x1925  Recessed surfaces. */
#define KNOB_KALK     0xEDE4D6      /* 0xEF3A  Highlight fill, centre label. */
#define KNOB_DIS      0x7E8E99      /* 0x8473  Quiet icons, secondary text, hairlines. */
#define KNOB_MESSING  0xE8A93C      /* 0xED47  Sound is coming out. Only meaning. */

/* ---- Now Playing (screen 1, the new floor) — the owner's real Figma file, which supersedes
 * Figma design. Its background and secondary text are intentionally darker/cooler
 * than KNOB_SKIFER/KNOB_DIS, which MUSIK still uses unchanged. */
#define KNOB_SOD      0x111315      /* Now Playing background, near-black. */
#define KNOB_TAAGE    0x9DA4A6      /* Now Playing: 1:42/5:16 time labels (exact figma value). */
#define KNOB_ROEG     0x34383A      /* Now Playing track/progress-bar background. */

/* ---- Now Playing text colours, one per label per the spec's typography table (figma node
 * 2:125) — not consolidated, because the display is compared against the render pixel by
 * pixel. Each is only one grey/amber apart from its neighbours; do not merge them. */
#define KNOB_TAAGE_SONOS    0xAAAFAF  /* SONOS wordmark */
#define KNOB_KRIDT          0xF5F3EF  /* Living room, A Walk (track title) */
#define KNOB_TAAGE_PLAYING  0xC1C5C5  /* PLAYING/PAUSED */
#define KNOB_TAAGE_ARTIST   0xB5BABB  /* Tycho (artist) */
#define KNOB_SOLBRAENDT     0xE8AB76  /* "32" volume number */
#define KNOB_TAAGE_DOOR     0xA6ADB0  /* Music / Volumes door labels */
#define KNOB_TAAGE_TURN     0xA5ACAE  /* TURN TO ADJUST */

/* ---- Battery icon (README item 11, docs/design/figma/10-battery-icon.png) — border and
 * Medium segment reuse KNOB_TAAGE_TURN/KNOB_SOLBRAENDT (exact pixel match); Low and Full are
 * their own colours, sampled from the sheet, with no existing token close enough to reuse. */
#define KNOB_BATTERY_LOW    0xF0665E  /* Low segment (one red bar) */
#define KNOB_BATTERY_FULL   0x71C68A  /* Full segment (three green bars) */

/* ---- Room overlay (app_room_overlay.c), figma node "speaker picker touch", spec.md ---- */
#define KNOB_SKAAL          0x262A2D  /* Room overlay sheet background (exact figma value) */
#define KNOB_GLOD           0x413429  /* Room overlay: the selected row's amber-dimmed fill */

/* ---- Geometry ---- */
#define HUD_PANEL_DIA     360
#define HUD_SAFE_DIA      340
#define HUD_LED_COUNT     13

/* ---- Motion (ms; 0 = solid/static) ---- */
#define HUD_MS_IDLE_BREATHE   3800
#define HUD_MS_ARMING_PULSE    700
#define HUD_MS_RECORDING         0
#define HUD_MS_PAUSED_PULSE   1900
#define HUD_MS_STOPCONFIRM    1600
#define HUD_MS_SUCCESS_PULSE  2600
#define HUD_MS_UPLOAD_SPIN    1700
#define HUD_MS_REC_DOT        1400
#define HUD_MS_ERROR_BLINK     900

#endif /* KNOB_TOKENS_H */
