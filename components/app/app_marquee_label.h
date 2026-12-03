#pragma once
// app_marquee_label — the LVGL binding for app_marquee.h's pure scroll decision: wraps a label
// in a fixed-width clipping box, measures the text each tick, and moves/clips/retexts the
// label to match app_marquee_tick()'s result. One mechanism for any text that might not fit
// its box — Now Playing's title/artist today (components/app/app_screen_now_playing.c); the
// browse list and long room names should reuse this rather than growing a second copy.
//
// Layout rule, stated once so it can't become two competing ones: the label's object position
// is ALWAYS `(offset_x, 0)` relative to the box's left edge — every tick, in every form, never
// compensated for whatever width was just set. Centring (for text that fits and never scrolls)
// is done separately, by the label's own text-align style, not by moving the object — so a
// width change (switching between the full string and the shortened one) never moves anything,
// because the anchor doesn't depend on the width at all.
#include <stdint.h>
#include <stdbool.h>
#include "lvgl.h"
#include "app_marquee.h"

// Recommended period (ms) for the LVGL timer that drives app_marquee_label_tick(): the app's
// own ~200 ms tick is 8 px per update at APP_MARQUEE_SPEED_PX_PER_S (40 px/s) — visible
// stepping, not sliding. 25 ms is a round 1 px/update at that speed instead (1000/40). LVGL's
// own tick granularity (esp_lvgl_port's timer_period_ms, components/ui/ui.c) is 5 ms — a
// finer period than that buys nothing, since draws only happen when something's invalidated.
#define APP_MARQUEE_LABEL_TICK_MS 25

// Largest text this binding stores a copy of — covers SONOS_TRACK_TITLE_LEN/
// SONOS_TRACK_ARTIST_LEN (64, the longest callers today) with room to spare for a room name.
#define APP_MARQUEE_LABEL_TEXT_MAX 64

// The three on-screen forms a tick can resolve to — see app_marquee_label_tick(). Distinct
// from app_marquee_mode_t: FITS and SHORT both map to app_marquee_draw_t's REST/SCROLL_SHORT
// depending on `fits`, but need different styling (centred vs. left-anchored).
typedef enum {
    APP_MARQUEE_LABEL_FORM_FITS,   // centred, never moves, whatever LVGL's own DOT mode shows
    APP_MARQUEE_LABEL_FORM_FULL,   // left-anchored, the whole string, sliding
    APP_MARQUEE_LABEL_FORM_SHORT,  // left-anchored, the shortened/dotted form, sliding or rested
} app_marquee_label_form_t;

typedef struct {
    lv_obj_t *box;    // fixed box_w x line-height clipping container — hide/show this, not
                      // the label, to hide the whole thing
    lv_obj_t *label;  // may be wider than box_w while scrolling; box clips it
    const lv_font_t *font;
    int32_t box_w;
    // Our own stable copy of the text we were last given. LVGL's own LV_LABEL_LONG_DOT mode
    // writes the "…" cut into the label's OWN text buffer, so lv_label_get_text() stops being
    // the full string the instant the shortened form is applied — this is what every tick
    // measures instead, so "does it fit" never answers against a form this binding itself
    // shortened. See app_marquee_label_tick().
    char text[APP_MARQUEE_LABEL_TEXT_MAX];
    // What the label's own style actually gives it to draw text in — its content width (the
    // box minus its own left/right padding) and its letter spacing — measured once from the
    // label itself, so the fit decision and the on-screen rendering share one number instead
    // of two that nearly agree. LVGL's own dot-truncation uses these two values, not whatever
    // this binding assumes box_w/letter-space to be.
    int32_t content_w;
    int32_t letter_space;
    app_marquee_t marquee;
    app_marquee_label_form_t applied_form;  // form last actually laid out; a change re-lays it
    bool has_applied;                       // false until the first layout — forces that one
} app_marquee_label_t;

// Creates `m->box` as a child of `parent` and `m->label` inside it, styled with `font`/`color`.
// Caller positions/sizes the result by aligning `m->box` (e.g. with place_centered()), not the
// label directly.
void app_marquee_label_init(app_marquee_label_t *m, lv_obj_t *parent, const lv_font_t *font,
                             uint32_t color, int32_t box_w);

// Sets the text, restarting at the beginning of a fresh pass. A no-op (no restart) if `text`
// already matches what's shown — this runs on every refresh of the surrounding state, most of
// which don't actually change the text, and a pass must not be restarted just because the
// screen redrew.
void app_marquee_label_set_text(app_marquee_label_t *m, const char *text);

// Call once per UI tick with the real elapsed time (ms) and whether the display is awake (see
// app_marquee.h). Measures the current text, runs the pure decision, and applies it.
void app_marquee_label_tick(app_marquee_label_t *m, uint32_t elapsed_ms, bool awake);
