#pragma once
// app_musik_browse_gate — README item 9's cold-boot gap: favorites/playlists used to be browsed
// only when Musik was opened, so the art sweep that fires on the household landing (app_screen.c's
// sweep_musik_art(), from app_screen_on_tick's poll_players branch) found an empty list on a cold
// boot. request_fresh_data(APP_SURFACE_MUSIK) does nothing but start that same browse chain, so the
// household-landed path calls it too (app_musik_start_musik_browse() in app_screen.c) — one rule,
// not a second browse trigger written beside it. This is the pure decision behind when that second
// call site may fire: once a player is known, and only once, so a repeat household landing (every
// discovery/refresh) never re-browses on top of Musik's own per-entry fetch.
// No ESP-IDF, no LVGL — host-unit-testable (test/host/test_app_musik_browse_gate.c).
#include <stddef.h>
#include <stdbool.h>

bool app_musik_browse_should_start(bool already_started, size_t player_count);
