#pragma once
// font_metrics — reads real advance widths out of a compiled font_muli_*.c font (see lvgl.h in
// this same directory for how that's possible on host gcc) to answer "how wide is this text,
// really" for the safe-circle guard. ASCII only (codepoints 0x20-0x7E): every string the
// provisioning screen draws is ASCII, and every font_muli_*.c encodes that range as one
// contiguous FORMAT0_TINY cmap, so this doesn't need the sparse/full cmap search the real
// lv_font_fmt_txt.c supports.
#include "lvgl.h"
#include <stdint.h>

// Pixel width of `text` in `font`, letter_space pixels between each character (0 if none set),
// no kerning (the provisioning screen's labels don't request it either). Aborts (returns -1) on
// any non-ASCII or missing-glyph byte, so a guard using this never silently under-measures.
int32_t font_metrics_text_width(const lv_font_t *font, const char *text, int32_t letter_space);
