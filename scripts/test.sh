#!/usr/bin/env bash
# Host unit tests for the portable C modules — no ESP-IDF, no hardware, no cmake. Each suite is
# compiled with gcc + the vendored Unity (test/host/unity) and run. Then the board-pin,
# click-event and safe-circle lints. The rule that makes this possible: pure logic lives in its
# own .c with no ESP-IDF includes.
set -euo pipefail
ROOT="$(cd "$(dirname "${BASH_SOURCE[0]}")/.." && pwd)"
HOST="$ROOT/test/host"
UNITY="$HOST/unity"
BUILD="$HOST/build"
mkdir -p "$BUILD"

CC="${CC:-gcc}"
CFLAGS="-std=c11 -Wall -Wextra -O0 -g -I$UNITY"

fail=0
run_suite() {
  local name="$1"; shift
  echo "── $name ──────────────────────────────────────────────"
  if "$CC" $CFLAGS "$@" "$UNITY/unity.c" -o "$BUILD/$name" -lm; then
    "$BUILD/$name" || fail=1
  else
    echo "BUILD FAILED: $name"; fail=1
  fi
  echo
}

# Board definition: unique, usable GPIOs + capability consistency (stubs/sdkconfig.h picks the board).
run_suite test_board \
  "$HOST/test_board.c" \
  -I"$HOST/stubs" -I"$ROOT/components/board/include"

# Rotary knob detent decoder: single-pulse direction + return-to-idle debounce.
run_suite test_knob_decode \
  "$HOST/test_knob_decode.c" \
  "$ROOT/components/ui/knob_decode.c" \
  -I"$ROOT/components/ui/include"

# Provisioning: scan-result ordering, de-duplication, dropped empties, lock state.
run_suite test_provision_scan \
  "$HOST/test_provision_scan.c" \
  "$ROOT/components/net/provision_scan_pure.c" \
  -I"$ROOT/components/net/include"

# Provisioning: urlencoded join-form parse, driver-size bounds, %XX/+ decoding.
run_suite test_provision_form \
  "$HOST/test_provision_form.c" \
  "$ROOT/components/net/provision_form_pure.c" \
  -I"$ROOT/components/net/include"

# Provisioning: page HTML, SSID escaping (trust boundary), heading, ordering, lock state,
# the knob's own palette (components/theme/include/tokens.h — no ESP-IDF in it, safe here).
run_suite test_provision_page \
  "$HOST/test_provision_page.c" \
  "$ROOT/components/net/provision_page_pure.c" \
  "$ROOT/components/net/provision_form_pure.c" \
  -I"$ROOT/components/net/include" -I"$ROOT/components/theme/include"

# Provisioning: the Wi-Fi-join QR string (ZXing WIFI: format), SSID + password escaping.
run_suite test_provision_qr \
  "$HOST/test_provision_qr.c" \
  "$ROOT/components/net/provision_qr_pure.c" \
  -I"$ROOT/components/net/include"

# Provisioning: the join-progress state machine (QR -> joining -> joined/failed) and the
# wifi_err_reason_t -> plain-words mapping behind the knob's own screen (never a bare code).
run_suite test_provision_join \
  "$HOST/test_provision_join.c" \
  "$ROOT/components/net/provision_join_pure.c" \
  -I"$ROOT/components/net/include"

# Provisioning: raw random bytes -> the knob's own readable WPA2 passphrase alphabet, via
# rejection sampling (not bare %) so the modulo bias never shaves entropy off a short secret.
run_suite test_provision_pw \
  "$HOST/test_provision_pw.c" \
  "$ROOT/components/net/provision_pw_pure.c" \
  -I"$ROOT/components/net/include"

# Provisioning screen's layout vs. the 170 px safe circle (CLAUDE.md, HUD_SAFE_DIA/2) — every
# element app_screen_provision.c positions by a constant (app_screen_provision_layout.h,
# app_demo_button_dims.h), checked with REAL font_muli_20/font_muli_12 advance widths (the
# actual glyph tables those fonts ship, via test/host/stubs/font_metrics), not an approximated
# char width. See check-safe-circle.sh below for the back-glyph-only lint this complements. Also
# covers Now Playing's own empty-state "No speakers" QR offer (app_screen_now_playing_empty_
# layout.h) — the same QR/address/password, a second screen, never a second layout guard.
run_suite test_provision_safe_circle \
  "$HOST/test_provision_safe_circle.c" \
  "$HOST/stubs/font_metrics/font_metrics.c" \
  "$ROOT/components/ui/fonts/font_muli_20.c" \
  "$ROOT/components/ui/fonts/font_muli_16.c" \
  "$ROOT/components/ui/fonts/font_muli_12.c" \
  "$ROOT/components/ui/fonts/font_muli_30.c" \
  "$ROOT/components/theme/safe_circle.c" \
  -I"$HOST/stubs/font_metrics" -I"$ROOT/components/theme/include" \
  -I"$ROOT/components/app" -I"$ROOT/components/net/include" \
  -DLV_LVGL_H_INCLUDE_SIMPLE

# Captive-portal DNS responder: parses one UDP/53 query and builds the A-record reply, or
# rejects it — the trust boundary for bytes from an unauthenticated client on the open AP.
run_suite test_provision_dns \
  "$HOST/test_provision_dns.c" \
  "$ROOT/components/net/provision_dns_pure.c" \
  -I"$ROOT/components/net/include"

# Captive-portal redirect: which paths are the knob's own real routes (served) vs. a known
# probe path or anything else (redirected).
run_suite test_provision_captive \
  "$HOST/test_provision_captive.c" \
  "$ROOT/components/net/provision_captive_pure.c" \
  -I"$ROOT/components/net/include"

# Sonos discovery: M-SEARCH request + SSDP response parsing.
run_suite test_sonos_ssdp \
  "$HOST/test_sonos_ssdp.c" \
  "$ROOT/components/sonos/sonos_ssdp.c" \
  -I"$ROOT/components/sonos/include"

# UPnP action encoding: control paths, SOAPACTION, envelope, argument escaping.
run_suite test_sonos_soap \
  "$HOST/test_sonos_soap.c" \
  "$ROOT/components/sonos/sonos_soap.c" \
  -I"$ROOT/components/sonos/include"

# XML and DIDL-Lite decoding: tag text, favorites/playlists items. sonos_didl_drop_unplayable
# reads sonos_item_is_playable (sonos_model.c), the one definition of "nothing to send" — same
# rule app_nav's gate uses — so sonos_model.c and its own deps are linked in here too.
run_suite test_sonos_didl \
  "$HOST/test_sonos_didl.c" \
  "$ROOT/components/sonos/sonos_didl.c" \
  "$ROOT/components/sonos/sonos_model.c" \
  "$ROOT/components/sonos/sonos_selection.c" \
  "$ROOT/components/sonos/sonos_ctl_pure.c" \
  -I"$ROOT/components/sonos/include"

# Album art: stored path -> absolute url against a player's ip. Pure, shared by the Musik rows
# and Now playing so neither re-derives the rule.
run_suite test_sonos_art_url \
  "$HOST/test_sonos_art_url.c" \
  "$ROOT/components/sonos/sonos_art.c" \
  -I"$ROOT/components/sonos/include"

# Album art thumbnail cache: lookup/insert/bounded LRU eviction, no LVGL/ESP-IDF — the Musik
# rows and app_musik_art.c's fetch worker share one definition of "what's cached".
run_suite test_app_art_cache \
  "$HOST/test_app_art_cache.c" \
  "$ROOT/components/app/app_art_cache.c" \
  -I"$ROOT/components/app/include" -I"$ROOT/components/sonos/include"

# Album art format: which decoder a fetched body belongs to (its own magic bytes, never the
# server's Content-Type), the PNG header's declared size, and whether that size may be decoded
# at all — the gate that keeps a full-size PNG from being unpacked into PSRAM it cannot afford.
run_suite test_app_art_format \
  "$HOST/test_app_art_format.c" \
  "$ROOT/components/app/app_art_format.c" \
  -I"$ROOT/components/app/include"

# Album art PNG: the chunk walk over a fetched body, the per-row filter undo, and the
# thumbnail written straight out of the unfiltered rows (no full-size frame). The inflate
# between those halves is the ROM's and is not host-testable; everything either side is.
run_suite test_app_art_png_pure \
  "$HOST/test_app_art_png_pure.c" \
  "$ROOT/components/app/app_art_png_pure.c" \
  "$ROOT/components/app/app_art_format.c" \
  -I"$ROOT/components/app" -I"$ROOT/components/app/include"

# Which art uri (if any) the Musik rows should fetch next, and the stale-row guard: a row
# scrolled past before its fetch landed must look up ITS OWN current uri, never the one that
# just finished.
run_suite test_app_art_decide \
  "$HOST/test_app_art_decide.c" \
  "$ROOT/components/app/app_art_decide.c" \
  "$ROOT/components/app/app_art_cache.c" \
  -I"$ROOT/components/app/include" -I"$ROOT/components/sonos/include"

# ZoneGroupTopology#GetZoneGroupState parsing: the household's groups, coordinators, ips and
# names, with bonded-pair/subwoofer satellites filtered by Invisible.
run_suite test_sonos_topology \
  "$HOST/test_sonos_topology.c" \
  "$ROOT/components/sonos/sonos_topology.c" \
  "$ROOT/components/sonos/sonos_didl.c" \
  "$ROOT/components/sonos/sonos_model.c" \
  "$ROOT/components/sonos/sonos_selection.c" \
  "$ROOT/components/sonos/sonos_ctl_pure.c" \
  -I"$ROOT/components/sonos/include"

# Real-backend pure helpers: x-rincon group uri, coordinator-ip resolution, retry delay.
run_suite test_sonos_ctl_pure \
  "$HOST/test_sonos_ctl_pure.c" \
  "$ROOT/components/sonos/sonos_ctl_pure.c" \
  -I"$ROOT/components/sonos/include"

# Worker-queue posting rules: at most one queue entry per room for the idempotent kinds
# (volume, refresh — a 1 Hz refresh slower than 1 s used to fill the queue and take the owner's
# own commands down with it), and the reserve that keeps the last slots for a turn or a tap.
run_suite test_sonos_ctl_pending \
  "$HOST/test_sonos_ctl_pending.c" \
  "$ROOT/components/sonos/sonos_ctl_pending.c" \
  -I"$ROOT/components/sonos/include" -I"$ROOT/components/sonos"

# Backend mux: sonos_ctl_* forwards to upnp by default, to demo once sonos_ctl_demo_enable()
# is called — against fake sonos_upnp_*/sonos_demo_* backends that record which was called.
run_suite test_sonos_ctl_mux \
  "$HOST/test_sonos_ctl_mux.c" \
  "$ROOT/components/sonos/sonos_ctl_mux.c" \
  -I"$ROOT/components/sonos/include" -I"$ROOT/components/sonos"

# Demo household: progress clock, queue rollover/wrap, join/leave coordinator mirroring.
run_suite test_sonos_demo_world \
  "$HOST/test_sonos_demo_world.c" \
  "$ROOT/components/sonos/sonos_demo_world.c" \
  -I"$ROOT/components/sonos/include" -I"$ROOT/components/sonos"

# Shared selection rule: where a selection lands after its list is replaced, keyed by identity
# not index. The one place the HOME ring and the browse list both go through.
run_suite test_sonos_selection \
  "$HOST/test_sonos_selection.c" \
  "$ROOT/components/sonos/sonos_selection.c" \
  -I"$ROOT/components/sonos/include"

# Flash-wear budget behind "remember the room across a repower": write due only after the
# selected uuid has held for SONOS_ROOM_PERSIST_DEBOUNCE_MS and differs from what is stored.
run_suite test_sonos_room_persist \
  "$HOST/test_sonos_room_persist.c" \
  "$ROOT/components/sonos/sonos_room_persist.c" \
  -I"$ROOT/components/sonos/include"

# Remote decision layer: selection, volume, list cursor, grouping intents.
run_suite test_sonos_model \
  "$HOST/test_sonos_model.c" \
  "$ROOT/components/sonos/sonos_model.c" \
  "$ROOT/components/sonos/sonos_selection.c" \
  "$ROOT/components/sonos/sonos_ctl_pure.c" \
  -I"$ROOT/components/sonos/include"

# Nav spine v2: HOME -> CONTROL -> MUSIK/GRUPPE/ROOM, knob/tap mapping, idle return to HOME.
run_suite test_app_nav \
  "$HOST/test_app_nav.c" \
  "$ROOT/components/app/app_nav.c" \
  "$ROOT/components/app/app_list_scroll.c" \
  "$ROOT/components/app/app_group_rooms.c" \
  "$ROOT/components/app/app_volume_rooms.c" \
  "$ROOT/components/sonos/sonos_model.c" \
  "$ROOT/components/sonos/sonos_selection.c" \
  -I"$ROOT/components/app/include" -I"$ROOT/components/app" -I"$ROOT/components/sonos/include"

# HOME ring icon choice: single-speaker vs bonded-pair, from sonos_player_t.is_pair.
run_suite test_app_room_icon \
  "$HOST/test_app_room_icon.c" \
  "$ROOT/components/app/app_room_icon.c" \
  -I"$ROOT/components/app/include" -I"$ROOT/components/sonos/include"

# Transport disc glyph: names the action a tap performs, not the current state.
run_suite test_app_icon \
  "$HOST/test_app_icon.c" \
  "$ROOT/components/app/app_icon.c" \
  -I"$ROOT/components/app/include" -I"$ROOT/components/app"

# Now Playing's local progress-bar arithmetic: hold/advance, duration clamp, track-change
# reset, converge-vs-snap on a post-refresh disagreement.
run_suite test_app_position \
  "$HOST/test_app_position.c" \
  "$ROOT/components/app/app_position.c" \
  -I"$ROOT/components/app" -I"$ROOT/components/sonos/include"

# Room selector's list cursor/window math: hard-stop ends, minimal-scroll window.
run_suite test_app_list_scroll \
  "$HOST/test_app_list_scroll.c" \
  "$ROOT/components/app/app_list_scroll.c" \
  -I"$ROOT/components/app"

# Room selector's text: each row's second line (never a faked stereo pair) and the no-input
# dismiss countdown read from app_nav's own clock.
run_suite test_app_room_overlay_text \
  "$HOST/test_app_room_overlay_text.c" \
  "$ROOT/components/app/app_room_overlay_text.c" \
  "$ROOT/components/app/app_room_icon.c" \
  -I"$ROOT/components/app/include" -I"$ROOT/components/app" -I"$ROOT/components/sonos/include"

# Queue screen's text: the subtitle says playing vs. paused, and a row with no dc:creator says
# nothing rather than repeating the list's own kind.
run_suite test_app_queue_text \
  "$HOST/test_app_queue_text.c" \
  "$ROOT/components/app/app_queue_text.c" \
  -I"$ROOT/components/app/include" -I"$ROOT/components/app"

# Now Playing's local volume arithmetic: local input owns the display during/just after a
# turn, an echo is dropped, a genuine phone change is adopted immediately.
run_suite test_app_volume \
  "$HOST/test_app_volume.c" \
  "$ROOT/components/app/app_volume.c" \
  -I"$ROOT/components/app"

# Now Playing's time labels: a dot instead of a colon, remaining time with a leading minus.
run_suite test_app_time_fmt \
  "$HOST/test_app_time_fmt.c" \
  "$ROOT/components/app/app_time_fmt.c" \
  -I"$ROOT/components/app"

# Group rooms' Apply decision: per-room join/leave/none, and the live room count.
run_suite test_app_group_rooms \
  "$HOST/test_app_group_rooms.c" \
  "$ROOT/components/app/app_group_rooms.c" \
  -I"$ROOT/components/app"

# Volume screen's room list and turn arithmetic: the selected room's own group, in household
# order, and what a turn commits to one room vs. the whole-group row.
run_suite test_app_volume_rooms \
  "$HOST/test_app_volume_rooms.c" \
  "$ROOT/components/app/app_volume_rooms.c" \
  "$ROOT/components/sonos/sonos_model.c" \
  "$ROOT/components/sonos/sonos_selection.c" \
  "$ROOT/components/sonos/sonos_ctl_pure.c" \
  -I"$ROOT/components/app" -I"$ROOT/components/sonos/include"

# Touch feedback (09-touch-feedback.png): which of the three styles each named control gets.
run_suite test_app_touch_feedback \
  "$HOST/test_app_touch_feedback.c" \
  "$ROOT/components/app/app_touch_feedback.c" \
  -I"$ROOT/components/app"

# Touch feedback round-label positioning: the glyph's drawn origin must equal the position its
# screen asked for (BACK_X/BACK_Y or an align offset), never a stale lv_obj_get_x/y read-back —
# against a fake LVGL (test/host/stubs/lvgl_touch_fake) that reproduces real LVGL's coords
# staying stale until a layout pass.
run_suite test_app_touch_feedback_position \
  "$HOST/test_app_touch_feedback_position.c" \
  "$ROOT/components/app/app_touch_feedback_apply.c" \
  "$HOST/stubs/lvgl_touch_fake/lvgl_touch_fake.c" \
  -I"$HOST/stubs/lvgl_touch_fake" -I"$ROOT/components/app" -I"$ROOT/components/theme/include"

# Now Playing's empty-state decision: which controls are live given the room count, and (via
# app_list_load_state.h's loading/empty/populated split) the Waking-up-versus-No-speakers title.
run_suite test_app_now_playing_visibility \
  "$HOST/test_app_now_playing_visibility.c" \
  "$ROOT/components/app/app_now_playing_visibility.c" \
  "$ROOT/components/app/app_list_load_state.c" \
  -I"$ROOT/components/app"

# Rising-edge detector behind ui.c's raw touch-indev poll (any touch counts as activity, even
# one that lands on a widget with no click handler and no bubble — see app_screen_provision.c's
# s_qr_group).
run_suite test_touch_activity \
  "$HOST/test_touch_activity.c" \
  "$ROOT/components/ui/touch_activity.c" \
  -I"$ROOT/components/ui/include"

# Idle dim/dark level decision (README item 5): both power sources, every threshold, and the
# swallow rule that only DARK applies to an input.
run_suite test_power_idle \
  "$HOST/test_power_idle.c" \
  "$ROOT/components/power/power_idle.c" \
  -I"$ROOT/components/power/include"

# Battery-dark escalation: light sleep keeps re-arming until POWER_DEEP_SLEEP_AFTER_MS of
# continuous dark, a gpio wake resets the stretch, only a timer wake can reach deep sleep.
run_suite test_power_deep \
  "$HOST/test_power_deep.c" \
  "$ROOT/components/power/power_deep.c" \
  -I"$ROOT/components/power/include"

# The cable-vs-battery predicate: "on cable" until spec Open item 1 is measured, and the testctl
# bench override that forces either answer.
run_suite test_power_cable \
  "$HOST/test_power_cable.c" \
  "$ROOT/components/power/power_cable.c" \
  -I"$ROOT/components/power/include"

# Battery LEVEL (README item 11): provisional Low/Medium/Full split off the one measured
# battery/cable anchor, not a datasheet curve — see power_battery.h.
run_suite test_power_battery \
  "$HOST/test_power_battery.c" \
  "$ROOT/components/power/power_battery.c" \
  -I"$ROOT/components/power/include"

# Battery icon (README item 11, docs/design/figma/10-battery-icon.png): which of the six
# segments/bolt states is drawn, given a level and a cable state.
run_suite test_app_battery_icon \
  "$HOST/test_app_battery_icon.c" \
  "$ROOT/components/app/app_battery_icon.c" \
  -I"$ROOT/components/app/include" -I"$ROOT/components/power/include"

# Unattended discharge recorder (README item 11 follow-up): the 8-byte record's layout, the
# 1 Hz cadence, the "armed on battery never sleeps" rule, and the binary-search cursor recovery
# that lets a run ended by a brownout still be read back whole. The case the owner cannot afford
# is a run that stops early — so the end-of-run sentinel (erased, and torn mid-write) is what
# most of these aim at.
run_suite test_power_drain \
  "$HOST/test_power_drain.c" \
  "$ROOT/components/power/power_drain.c" \
  -I"$ROOT/components/power/include"

# HOME's empty-state Demo button: hidden until "No speakers" has held for a full
# APP_DEMO_GATE_MS, resetting the clock whenever a room reappears.
run_suite test_app_demo_gate \
  "$HOST/test_app_demo_gate.c" \
  "$ROOT/components/app/app_demo_gate.c" \
  -I"$ROOT/components/app"

# List surface loading/empty/populated: the one decision behind every list screen's "nothing
# here" text, so a browse still in flight says so instead of looking empty.
run_suite test_app_list_load_state \
  "$HOST/test_app_list_load_state.c" \
  "$ROOT/components/app/app_list_load_state.c" \
  -I"$ROOT/components/app"

# Cold-boot Musik browse gate (README item 9): starts the favorites/playlists chain once a
# player is known, never before, never twice.
run_suite test_app_musik_browse_gate \
  "$HOST/test_app_musik_browse_gate.c" \
  "$ROOT/components/app/app_musik_browse_gate.c" \
  -I"$ROOT/components/app"

# Marquee scroll decision: fit vs. overflow, one pass start to end, the five-second rest, and
# the awake freeze.
run_suite test_app_marquee \
  "$HOST/test_app_marquee.c" \
  "$ROOT/components/app/app_marquee.c" \
  -I"$ROOT/components/app"

# Marquee LVGL binding: which text it measures and which buffer it refeeds, against a fake
# LVGL (test/host/stubs/lvgl_fake) that reproduces LV_LABEL_LONG_DOT's own-buffer mutation.
run_suite test_app_marquee_label \
  "$HOST/test_app_marquee_label.c" \
  "$ROOT/components/app/app_marquee_label.c" \
  "$ROOT/components/app/app_marquee.c" \
  "$HOST/stubs/lvgl_fake/lvgl_fake.c" \
  -I"$HOST/stubs/lvgl_fake" -I"$ROOT/components/app"

# Haptic one-slot mailbox: a burst of posts collapses to one take of the latest effect, no
# trail of queued clicks.
run_suite test_haptic_slot \
  "$HOST/test_haptic_slot.c" \
  "$ROOT/components/haptic/haptic_slot.c" \
  -I"$ROOT/components/haptic/include"

# "snap" command's per-pixel compositor: opaque top replaces base, alpha 0 leaves base
# untouched, half-alpha mixes strictly between the two.
run_suite test_snap_blend \
  "$HOST/test_snap_blend.c" \
  "$ROOT/components/testctl/snap_blend.c" \
  -I"$ROOT/components/testctl/include"

echo "── board pin lint ──────────────────────────────────────────"
bash "$ROOT/scripts/check-board-pins.sh" || fail=1
echo

echo "── click event lint ──────────────────────────────────────────"
bash "$ROOT/scripts/check-click-events.sh" || fail=1
echo

echo "── safe circle lint ──────────────────────────────────────────"
bash "$ROOT/scripts/check-safe-circle.sh" || fail=1
echo

echo "── selection rule lint ──────────────────────────────────────────"
bash "$ROOT/scripts/check-selection-rule.sh" || fail=1
echo

echo "── group rule lint ──────────────────────────────────────────"
bash "$ROOT/scripts/check-group-rule.sh" || fail=1
echo

echo "── stack struct lint ──────────────────────────────────────────"
bash "$ROOT/scripts/check-stack-structs.sh" || fail=1
echo

if [ "$fail" -ne 0 ]; then echo "HOST TESTS FAILED"; exit 1; fi
echo "ALL HOST TESTS PASSED"
