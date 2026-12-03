#pragma once
// app_marquee — pure decision for text that does not fit its box: one continuous lap — scroll
// left until the text clears the box entirely, re-enter from the right, travel until the
// text's start reaches the box's left edge, rest there (clipped with a trailing "…") — then
// wait, then lap again. No ESP-IDF, no LVGL, no malloc — host-tested in
// test/host/test_app_marquee.c. The LVGL binding (components/app/app_marquee_label.h)
// measures text width and applies the result; this file only decides.
//
// Text that fits (`text_w <= box_w`) never scrolls and is never marked "rest with ellipsis" —
// the caller leaves it alone entirely, exactly as asked.
//
// `awake` freezes the clock: a tick with `awake == false` does not advance phase_ms at all, so
// a pass paused mid-scroll resumes from the same offset once `awake` is true again, rather than
// restarting or jumping. The display's own on/off state (dim/dark, not yet built — see
// docs/superpowers/specs/2026-11-19-idle-dim-sleep-design.md) is the one thing that should ever
// decide this input; app_screen.c's on_tick is the only call site today and passes a literal
// `true` until that state machine exists.
#include <stdint.h>
#include <stdbool.h>

// Scroll speed, in px per second. Kept constant across the whole lap (exit and re-entry move
// at the same speed) — a longer lap (re-entry adds box_w of travel) just takes proportionally
// longer, which reads fine, so there was no reason to change this for the longer round trip.
#define APP_MARQUEE_SPEED_PX_PER_S 40
// Pause at rest, between the end of one lap and the start of the next.
#define APP_MARQUEE_REST_MS 8000

// Three states, not two — the content changes with the phase, not just the position, so a
// caller can never show the wrong string for where the lap is:
//   SCROLL_FULL  — exiting left (offset_x: 0 -> -text_w). The whole string, unclipped-by-this-
//                  decision, so it can be read all the way through as it goes.
//   SCROLL_SHORT — re-entering from the right (offset_x: box_w -> 0). The same shortened,
//                  "as much as fits plus an ellipsis" form that REST shows — never the full
//                  string — so nothing changes at the moment it lands; the swap away from the
//                  full string already happened at the handover below, while the box was
//                  empty and nothing was on screen to see it change.
//   REST         — settled (offset_x: 0, held for APP_MARQUEE_REST_MS). The same shortened
//                  form as SCROLL_SHORT, unchanged from the instant it arrived.
// Over one lap, offset_x counts down from 0 to -text_w (SCROLL_FULL: the text's right edge
// reaches the box's left edge, clearing it entirely), then from box_w down to 0 (SCROLL_SHORT,
// then REST at 0). The handover between SCROLL_FULL and SCROLL_SHORT (-text_w to +box_w) is a
// huge jump in the raw offset number but not a real one — the two values are the same point
// modulo (text_w + box_w), and the text is offscreen on both sides of it, which is exactly why
// that is also the only moment the content may safely change.
typedef enum {
    APP_MARQUEE_SCROLL_FULL,
    APP_MARQUEE_SCROLL_SHORT,
    APP_MARQUEE_REST,
} app_marquee_mode_t;

typedef struct {
    app_marquee_mode_t mode;
    int32_t offset_x;  // in [-text_w, box_w]; 0 when mode == APP_MARQUEE_REST
    // True exactly when text_w <= box_w — the same comparison that decides whether this tick
    // ever scrolls at all, also handed back here so the caller has one source for it instead
    // of a second copy: text that fits is centred in its box and never moves; text that
    // doesn't is left-anchored and scrolls. Always false while mode != REST (a lap only
    // happens because it didn't fit).
    bool fits;
} app_marquee_draw_t;

typedef struct {
    bool resting;       // internal: paused at the rest point vs. advancing around the lap
    uint32_t phase_ms;  // elapsed within the current phase (lap time, or time spent resting)
} app_marquee_t;

// Resets to the start of a fresh pass. Call once when the box is built, and again whenever the
// underlying text changes (a new track, a new room name) — never on every tick.
void app_marquee_init(app_marquee_t *m);

// Call once per UI tick with the real time elapsed (ms) since the previous call. `text_w`/
// `box_w` are measured fresh each call, so a caller never needs a second copy of "does this
// fit" — this function derives it from the two widths itself.
app_marquee_draw_t app_marquee_tick(app_marquee_t *m, int32_t text_w, int32_t box_w,
                                     uint32_t elapsed_ms, bool awake);
