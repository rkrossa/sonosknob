#pragma once
// app_icon — the Material Symbols Rounded codepoints this firmware uses
// (original design plan §3; see docs/design/figma/spec.md; design/fonts/LICENSE-MaterialSymbolsRounded.md), plus the UTF-8
// encoder every screen needs to put one in an lv_label. Pure: no ESP-IDF, no LVGL.
#include <stdbool.h>
#include <stdint.h>

#define APP_ICON_SPEAKER       0xE32D  // one player
#define APP_ICON_SPEAKER_GROUP 0xE32E  // bonded stereo pair
#define APP_ICON_PLAY          0xE037
#define APP_ICON_PAUSE         0xE034
#define APP_ICON_BACK          0xE166  // "undo" — the return arrow
#define APP_ICON_PLAYLIST      0xE03D  // "queue_music" — Now Playing's Music door too
#define APP_ICON_FAVORITE      0xF09A  // "star"
#define APP_ICON_WIFI_FIND     0xEB31  // empty state only
#define APP_ICON_PREV          0xE045  // skip_previous — Now Playing
#define APP_ICON_NEXT          0xE044  // skip_next — Now Playing
#define APP_ICON_VOLUME        0xE050  // volume_up — Now Playing's volume row
#define APP_ICON_GRID          0xE9B0  // grid_view — Now Playing's Volumes door
#define APP_ICON_CHEVRON_DOWN  0xE5CF  // expand_more — Now Playing's room-selector dropdown
#define APP_ICON_CHECK         0xE5CA  // Room overlay: marks the currently selected room
#define APP_ICON_CHEVRON_RIGHT 0xE5CC  // chevron_right — Group rooms' back, top-right (see app_screen_group_rooms.h)
#define APP_ICON_MUSIC_NOTE    0xE405  // music_note — Browse music's art placeholder (no art yet)
#define APP_ICON_CHEVRON_LEFT  0xE5CB  // chevron_left — Browse music's back, on the heading's own line

// `cp` is always in 0x0800-0xFFFF (Private Use Area), i.e. always a 3-byte UTF-8 sequence.
void app_icon_glyph(uint32_t cp, char out[4]);

// The transport disc's glyph names the action a tap performs, not the current state: PAUSE
// while playing (tap pauses), PLAY while paused/stopped (tap resumes). One rule, one place —
// app_screen_now_playing.c calls this instead of repeating the ternary.
uint32_t app_icon_transport_glyph(bool playing);
