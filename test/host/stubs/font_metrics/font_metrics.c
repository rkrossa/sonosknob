#include "font_metrics.h"

// Stub bodies — font_muli_*.c only ever takes the address of these (for its static lv_font_t
// initialiser), the real glyph lookup below never calls through them.
bool lv_font_get_glyph_dsc_fmt_txt(const lv_font_t *font, lv_font_glyph_dsc_t *dsc_out,
                                   uint32_t letter, uint32_t letter_next) {
    (void)font; (void)dsc_out; (void)letter; (void)letter_next;
    return false;
}
const void *lv_font_get_bitmap_fmt_txt(lv_font_glyph_dsc_t *g_dsc, lv_draw_buf_t *draw_buf) {
    (void)g_dsc; (void)draw_buf;
    return NULL;
}

// Real glyph id lookup — FORMAT0_TINY only (every font_muli_*.c encodes 0x20-0x7E, the whole
// ASCII range this screen ever draws, as one contiguous FORMAT0_TINY range; see each font's own
// "CHARACTER MAPPING" section). Returns -1 if `letter` isn't in any FORMAT0_TINY range.
static int32_t glyph_id_for(const lv_font_fmt_txt_dsc_t *dsc, uint32_t letter) {
    for (uint16_t i = 0; i < dsc->cmap_num; i++) {
        const lv_font_fmt_txt_cmap_t *cm = &dsc->cmaps[i];
        if (letter < cm->range_start || letter >= cm->range_start + cm->range_length) continue;
        if (cm->type != LV_FONT_FMT_TXT_CMAP_FORMAT0_TINY) return -1;  // not needed here, not trusted
        return cm->glyph_id_start + (int32_t)(letter - cm->range_start);
    }
    return -1;
}

int32_t font_metrics_text_width(const lv_font_t *font, const char *text, int32_t letter_space) {
    const lv_font_fmt_txt_dsc_t *dsc = (const lv_font_fmt_txt_dsc_t *)font->dsc;
    int32_t width = 0;
    int32_t n = 0;
    for (const unsigned char *p = (const unsigned char *)text; *p; p++) {
        if (*p < 0x20 || *p > 0x7E) return -1;
        int32_t gid = glyph_id_for(dsc, *p);
        if (gid < 0) return -1;
        uint32_t adv_w = dsc->glyph_dsc[gid].adv_w;
        width += (int32_t)((adv_w + 8) >> 4);  // 8.4 fixed point -> px, same rounding as LVGL
        n++;
    }
    if (n > 0) width += letter_space * (n - 1);
    return width;
}
