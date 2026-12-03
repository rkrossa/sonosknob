// lvgl_fake.c — see lvgl.h in this directory.
#include "lvgl.h"
#include <stdlib.h>
#include <string.h>

#define TEXT_CAP 128

struct lv_obj_t {
    int32_t w, h;
    const lv_font_t *font;
    lv_label_long_mode_t long_mode;
    char text[TEXT_CAP];
};

static int32_t measure(const lv_font_t *font, const char *text) {
    return font->char_w * (int32_t)strlen(text);
}

lv_obj_t *lv_obj_create(lv_obj_t *parent) {
    (void)parent;
    return calloc(1, sizeof(lv_obj_t));
}

lv_obj_t *lv_label_create(lv_obj_t *parent) {
    (void)parent;
    lv_obj_t *obj = calloc(1, sizeof(lv_obj_t));
    obj->long_mode = LV_LABEL_LONG_CLIP;
    // Real LVGL's lv_label_create() leaves a freshly created label showing its own built-in
    // placeholder, "Text", until something sets real content — reproduced here because a
    // binding that forgets to clear it is exactly the bug app_marquee_label_init() must not
    // have (Now Playing's empty-artist fine tune).
    strcpy(obj->text, "Text");
    return obj;
}

void lv_obj_remove_style_all(lv_obj_t *obj) { (void)obj; }
void lv_obj_set_size(lv_obj_t *obj, int32_t w, int32_t h) { obj->w = w; obj->h = h; }
void lv_obj_set_width(lv_obj_t *obj, int32_t w) { obj->w = w; }
void lv_obj_set_height(lv_obj_t *obj, int32_t h) { obj->h = h; }
void lv_obj_set_align(lv_obj_t *obj, int32_t align) { (void)obj; (void)align; }
void lv_obj_set_pos(lv_obj_t *obj, int32_t x, int32_t y) { (void)obj; (void)x; (void)y; }

void lv_obj_set_style_text_font(lv_obj_t *obj, const lv_font_t *font, uint32_t part) {
    (void)part;
    obj->font = font;
}

void lv_obj_set_style_text_color(lv_obj_t *obj, lv_color_t color, uint32_t part) {
    (void)obj; (void)color; (void)part;
}

void lv_obj_set_style_text_align(lv_obj_t *obj, int32_t align, uint32_t part) {
    (void)obj; (void)align; (void)part;
}

// The one behaviour under test: lv_obj_update_layout(), with long_mode DOT, cuts the ellipsis
// into the label's OWN text buffer in place whenever the current text overflows the current
// width — mirroring real LVGL's lv_label_refr_text()/lv_label_set_dots(), which this binding's
// own explicit lv_obj_update_layout() calls are written to trigger synchronously (see the
// "Proven on-device for width" comment in app_marquee_label.c). CLIP never cuts; this mutation
// is what makes a later lv_label_get_text() stop being the full string.
void lv_obj_update_layout(lv_obj_t *obj) {
    if (obj->long_mode != LV_LABEL_LONG_DOT || !obj->font) { return; }
    size_t len = strlen(obj->text);
    if (measure(obj->font, obj->text) <= obj->w) { return; }
    while (len > 0 && obj->font->char_w * (int32_t)(len + 3) > obj->w) { len--; }
    if (len + 3 < TEXT_CAP) {
        obj->text[len] = obj->text[len + 1] = obj->text[len + 2] = '.';
        obj->text[len + 3] = '\0';
    }
}

int32_t lv_obj_get_content_width(lv_obj_t *obj) { return obj->w; }

int32_t lv_obj_get_style_text_letter_space(lv_obj_t *obj, uint32_t part) {
    (void)obj; (void)part;
    return 0;
}

lv_color_t lv_color_hex(uint32_t hex) { return hex; }

int32_t lv_font_get_line_height(const lv_font_t *font) { return font->line_h; }

void lv_label_set_long_mode(lv_obj_t *obj, lv_label_long_mode_t mode) { obj->long_mode = mode; }

void lv_label_set_text(lv_obj_t *obj, const char *text) {
    size_t n = strlen(text);
    if (n >= TEXT_CAP) { n = TEXT_CAP - 1; }
    memcpy(obj->text, text, n);
    obj->text[n] = '\0';
}

char *lv_label_get_text(lv_obj_t *obj) { return obj->text; }

void lv_text_get_size(lv_point_t *size_res, const char *text, const lv_font_t *font,
                       int32_t letter_space, int32_t line_space, int32_t max_width,
                       lv_text_flag_t flag) {
    (void)letter_space; (void)line_space; (void)max_width; (void)flag;
    size_res->x = measure(font, text);
    size_res->y = font->line_h;
}
