#pragma once
#include "lvgl.h"

// LVGL bitmap fonts generated with lv_font_conv (scripts/gen-fonts.sh) — Latin-1 range, so æøå
// render. Add sizes/faces there, not by hand.
extern const lv_font_t font_muli_20;  // door words, state line
extern const lv_font_t font_muli_28;
extern const lv_font_t font_muli_38;  // unused since CONTROL/GRUPPE were deleted (git history)
extern const lv_font_t font_muli_64;  // unused since CONTROL/GRUPPE were deleted (git history)

// Now Playing (screen 1): one size per text role, not per label.
extern const lv_font_t font_muli_12;  // SONOS wordmark, PLAYING, time labels, doors, turn-to-adjust
extern const lv_font_t font_muli_16;  // room name, artist
extern const lv_font_t font_muli_24;  // volume number
extern const lv_font_t font_muli_30;  // track title

// Now Playing, exact-match round: Inter (Regular/Medium/Semi Bold), one face+size per label
// per docs/design/figma/spec.md's "Now playing" table — not a shared role. Other screens still
// use the Muli set above.
extern const lv_font_t font_inter_sb_11;   // SONOS
extern const lv_font_t font_inter_med_17;  // Living room
extern const lv_font_t font_inter_med_10;  // PLAYING
extern const lv_font_t font_inter_sb_30;   // A Walk (track title)
extern const lv_font_t font_inter_reg_15;  // Tycho (artist)
extern const lv_font_t font_inter_reg_10;  // 1:42 / 5:16
extern const lv_font_t font_inter_med_23;  // 32 (volume number)
extern const lv_font_t font_inter_reg_9;   // Music / Volumes
extern const lv_font_t font_inter_med_8;   // TURN TO ADJUST

// Room overlay (app_room_overlay.c), matched to the Figma "Group rooms" screen's type per
// docs/design/figma/spec.md: title, subtitle, row name.
extern const lv_font_t font_inter_sb_21;   // Choose room (title); Group rooms' title too
extern const lv_font_t font_inter_reg_11;  // Pick which room to control (subtitle); Group
                                            // rooms' subtitle too
extern const lv_font_t font_inter_med_15;  // room name per row

// Group rooms' Apply pill (app_screen_group_rooms.c) — generated alongside the sizes above but
// never declared here until this screen needed it.
extern const lv_font_t font_inter_sb_14;   // "Apply - N rooms"

// Browse music (app_screen_musik.c), docs/design/figma/03-browse-music.png / spec.md's
// "Browse music" table: row title and the footer microcopy.
extern const lv_font_t font_inter_med_13;  // row title ("Evening unwind")
extern const lv_font_t font_inter_med_9;   // "TURN TO BROWSE · TAP TO PLAY"

// Material Symbols Rounded, subset per design/fonts/LICENSE-MaterialSymbolsRounded.md. Two 36px faces, same
// glyphs, FILL 0 vs FILL 1 — quiet vs highlighted ring slot. 24/28 are Now Playing only, FILL 0.
extern const lv_font_t font_icons_36_quiet;
extern const lv_font_t font_icons_36_lit;
extern const lv_font_t font_icons_24;  // Now Playing: prev/next, chevron, volume, doors
extern const lv_font_t font_icons_28;  // Now Playing: play/pause in the centre disc
