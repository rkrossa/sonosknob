#pragma once
// Vendored icon markup for the provisioning page (provision_page_pure.c) — lock, lock-open, eye,
// eye-off, wifi and chevron-left (back) — replacing hand-drawn SVG paths the owner rejected
// ("the icons you use are crap").
//
// Source: Lucide (https://github.com/lucide-icons/lucide), the maintained successor to Feather.
// Retrieved 2026-11-25 from the `main` branch (tag v0.265.0, the latest release at that date) —
// icons/lock.svg, icons/lock-open.svg, icons/eye.svg, icons/eye-off.svg, icons/wifi.svg,
// icons/chevron-left.svg. Licence: ISC (lucide-icons/lucide/LICENSE), permitting redistribution
// with no attribution required in the product UI; full text vendored beside this file at
// provision_icons/LICENSE.
//
// Each `d` path/circle attribute below is byte-identical to the upstream SVG. Only the wrapper
// (class=ic, no quotes on bare numeric attributes, aria-hidden=true instead of the full
// xmlns/width/height/fill/stroke* attribute list) is reformatted to this file's own compact
// house style — those attributes are carried once for every icon via build_style()'s `.ic` CSS
// rule and PAGE_HEAD_OPEN's charset, not per-icon markup, so repeating them here would only cost
// bytes in a PAGE_BUF_CAP-capped buffer.
//
// Do not hand-edit path data: it is not ours to vary, and a future redraw-by-hand is exactly what
// this file replaces. Add a new icon the same way: fetch the upstream svg, keep its `d`/circle
// attributes verbatim, re-wrap in this house style, update the citation above.

static const char *ICON_LOCK =
    "<svg class=ic viewBox=\"0 0 24 24\" aria-hidden=true>"
    "<rect x=3 y=11 width=18 height=11 rx=2/><path d=\"M7 11V7a5 5 0 0 1 10 0v4\"/></svg>";

static const char *ICON_OPEN =    // Lucide "lock-open"
    "<svg class=ic viewBox=\"0 0 24 24\" aria-hidden=true>"
    "<rect x=3 y=11 width=18 height=11 rx=2/><path d=\"M7 11V7a5 5 0 0 1 9.9-1\"/></svg>";

static const char *ICON_EYE =
    "<svg class=ic viewBox=\"0 0 24 24\" aria-hidden=true>"
    "<path d=\"M2.062 12.348a1 1 0 0 1 0-.696 10.75 10.75 0 0 1 19.876 0 "
    "1 1 0 0 1 0 .696 10.75 10.75 0 0 1-19.876 0\"/><circle cx=12 cy=12 r=3/></svg>";

static const char *ICON_EYE_OFF =
    "<svg class=ic viewBox=\"0 0 24 24\" aria-hidden=true>"
    "<path d=\"M10.733 5.076a10.744 10.744 0 0 1 11.205 6.575 1 1 0 0 1 0 .696 "
    "10.747 10.747 0 0 1-1.444 2.49\"/>"
    "<path d=\"M14.084 14.158a3 3 0 0 1-4.242-4.242\"/>"
    "<path d=\"M17.479 17.499a10.75 10.75 0 0 1-15.417-5.151 1 1 0 0 1 0-.696 "
    "10.75 10.75 0 0 1 4.446-5.143\"/>"
    "<path d=\"m2 2 20 20\"/></svg>";

// Marks the hidden-network row as a row like any other (it previously carried no icon at all).
static const char *ICON_WIFI =
    "<svg class=ic viewBox=\"0 0 24 24\" aria-hidden=true>"
    "<path d=\"M12 20h.01\"/><path d=\"M2 8.82a15 15 0 0 1 20 0\"/>"
    "<path d=\"M5 12.859a10 10 0 0 1 14 0\"/><path d=\"M8.5 16.429a5 5 0 0 1 7 0\"/></svg>";

// Lucide "chevron-left" — the back link on both step-two views (provision_join_view_render,
// provision_hidden_join_view_render). A real <a href> rather than onclick=history.back(): a
// captive-portal WebView's JS history is unreliable and can leave the sheet stuck.
static const char *ICON_BACK =
    "<svg class=ic viewBox=\"0 0 24 24\" aria-hidden=true><path d=\"m15 18-6-6 6-6\"/></svg>";
