#pragma once
// safe_circle — the one place that decides whether a box someone drew lands inside the round
// panel's safe circle (tokens.h: HUD_PANEL_DIA/HUD_SAFE_DIA). A screen positions everything by
// LV_ALIGN_CENTER + (dx, dy) and a (w, h) size; this turns that into the box's own worst
// (farthest-from-centre) corner distance, so a host test or lint can compare it to the safe
// radius without re-deriving the geometry.
#include <stdint.h>

// Distance from panel centre of the corner of a `w` x `h` box, centred at offset (dx, dy) from
// that centre, that is farthest from it. (dx, dy) and (w, h) are in px, same units as
// HUD_PANEL_DIA. Pure integer arithmetic; the caller compares the result to a safe radius.
int32_t safe_circle_worst_corner_dist(int32_t dx, int32_t dy, int32_t w, int32_t h);
