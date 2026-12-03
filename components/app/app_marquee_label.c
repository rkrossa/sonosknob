// app_marquee_label.c — see app_marquee_label.h.
#include "app_marquee_label.h"
#include <stdio.h>
#include <string.h>

// lv_obj_set_width()/set_height() only write a pending style value — lv_obj_get_width()/
// get_height() keep reporting the OLD, still-laid-out size until LVGL actually runs a layout
// pass, which normally happens later, on its own render cycle. lv_obj_update_layout() forces
// that pass synchronously, so a refeed or a measurement taken right after it sees the real,
// current size instead of the previous form's. (Proven on-device for width; kept because the
// next person re-discovers this the hard way otherwise.)

// FITS: centred, whatever LVGL's own DOT mode draws (a no-op cut, since it fits).
static void apply_fits(app_marquee_label_t *m, int32_t line_h) {
    lv_obj_set_width(m->label, m->box_w);
    lv_obj_set_height(m->label, line_h);
    lv_label_set_long_mode(m->label, LV_LABEL_LONG_DOT);
    lv_obj_set_style_text_align(m->label, LV_TEXT_ALIGN_CENTER, 0);
    lv_obj_update_layout(m->label);
}

// FULL: left-anchored, the whole string at its natural width, sliding — CLIP so this label's
// own long mode never truncates it; the box alone clips what doesn't fit on screen. Refeeds
// m->text (never the label's own buffer) because the previous lap's REST may have left the
// label holding the dotted form — this is the handover back to the full string, step 6 of the
// mechanism, not just a restyle.
static void apply_full(app_marquee_label_t *m, int32_t text_w, int32_t line_h) {
    lv_label_set_text(m->label, m->text);
    lv_obj_set_width(m->label, text_w);
    lv_obj_set_height(m->label, line_h);
    lv_label_set_long_mode(m->label, LV_LABEL_LONG_CLIP);
    lv_obj_set_style_text_align(m->label, LV_TEXT_ALIGN_LEFT, 0);
    lv_obj_update_layout(m->label);
}

// SHORT: left-anchored, the shortened/dotted form — the one SCROLL_SHORT slides in and REST
// then holds, unchanged, so the swap away from the full string happens here, at the handover,
// never at the moment it lands. update_layout(), with DOT mode and the box's own width already
// set, is what makes LVGL cut the ellipsis into the label's text right now; the refeed right
// after forces LVGL to treat that cut as this form's own content, not a hangover from FULL's
// wider layout — it must stay fed from the label itself (never m->text here) because the whole
// point is to take the cut LVGL just computed, not to hand the full string back in its place.
static void apply_short(app_marquee_label_t *m, int32_t line_h) {
    lv_obj_set_width(m->label, m->box_w);
    lv_obj_set_height(m->label, line_h);
    lv_label_set_long_mode(m->label, LV_LABEL_LONG_DOT);
    lv_obj_set_style_text_align(m->label, LV_TEXT_ALIGN_LEFT, 0);
    lv_obj_update_layout(m->label);
    lv_label_set_text(m->label, lv_label_get_text(m->label));
}

void app_marquee_label_init(app_marquee_label_t *m, lv_obj_t *parent, const lv_font_t *font,
                             uint32_t color, int32_t box_w) {
    m->font = font;
    m->box_w = box_w;
    m->text[0] = '\0';
    app_marquee_init(&m->marquee);

    m->box = lv_obj_create(parent);
    lv_obj_remove_style_all(m->box);
    lv_obj_set_size(m->box, box_w, lv_font_get_line_height(font));

    m->label = lv_label_create(m->box);
    lv_obj_set_style_text_font(m->label, font, 0);
    lv_obj_set_style_text_color(m->label, lv_color_hex(color), 0);
    // The one and only positioning reference this label ever uses — see app_marquee_label.h's
    // layout rule. Every call below is lv_obj_set_pos() from this same top-left anchor, never
    // lv_obj_align()/lv_obj_center(), so a later width change has nothing to re-centre against.
    lv_obj_set_align(m->label, LV_ALIGN_TOP_LEFT);
    lv_obj_set_pos(m->label, 0, 0);
    lv_obj_set_width(m->label, box_w);
    lv_obj_update_layout(m->label);  // force coords to catch up before measuring, see above
    // What LVGL's own dot-truncation will measure against: this label's real content width
    // (box_w minus its own padding, whatever the theme gave it) and its real letter spacing —
    // read once from the style, used for every lv_text_get_size() call below, so the fit
    // decision and LVGL's own cut agree by construction instead of by coincidence.
    m->content_w = lv_obj_get_content_width(m->label);
    m->letter_space = lv_obj_get_style_text_letter_space(m->label, LV_PART_MAIN);
    // A freshly created label shows LVGL's own placeholder ("Text") until something sets real
    // content; m->text already starts at "" above, so without this the label and our own copy
    // would disagree from the very first tick, and an empty first set_text() (see
    // app_marquee_label_set_text's no-op-when-unchanged guard) would never clear it.
    lv_label_set_text(m->label, "");
    apply_fits(m, lv_font_get_line_height(font));
    m->applied_form = APP_MARQUEE_LABEL_FORM_FITS;
    m->has_applied = true;
}

void app_marquee_label_set_text(app_marquee_label_t *m, const char *text) {
    // Compares against our own stable copy, never lv_label_get_text() — once a lap has run,
    // that may hold the dotted form, which never matches an incoming full string and would
    // restart the lap on every refresh instead of only on an actual text change.
    if (0 == strcmp(m->text, text)) { return; }  // unchanged: leave the running lap alone
    snprintf(m->text, sizeof m->text, "%s", text);
    lv_label_set_text(m->label, m->text);
    app_marquee_init(&m->marquee);
    app_marquee_label_tick(m, 0, true);  // lay out the new text now, not on the next timer tick
}

static app_marquee_label_form_t form_for(app_marquee_draw_t d) {
    if (d.fits) { return APP_MARQUEE_LABEL_FORM_FITS; }
    if (d.mode == APP_MARQUEE_SCROLL_FULL) { return APP_MARQUEE_LABEL_FORM_FULL; }
    return APP_MARQUEE_LABEL_FORM_SHORT;  // SCROLL_SHORT and REST share the dotted form
}

void app_marquee_label_tick(app_marquee_label_t *m, uint32_t elapsed_ms, bool awake) {
    // m->text, never lv_label_get_text(m->label) — see the struct comment: once SHORT/REST
    // has applied, the label's own buffer holds the dotted form, which always "fits" its own
    // box and would make app_marquee_tick() think the text just got short enough to stop
    // scrolling, resetting the lap (and losing the rest) every tick it's read.
    lv_point_t sz;
    lv_text_get_size(&sz, m->text, m->font, m->letter_space, 0, LV_COORD_MAX,
                      LV_TEXT_FLAG_NONE);
    app_marquee_draw_t d = app_marquee_tick(&m->marquee, sz.x, m->content_w, elapsed_ms, awake);

    app_marquee_label_form_t form = form_for(d);
    if (!m->has_applied || form != m->applied_form) {
        switch (form) {
        case APP_MARQUEE_LABEL_FORM_FITS:  apply_fits(m, sz.y); break;
        case APP_MARQUEE_LABEL_FORM_FULL:  apply_full(m, sz.x, sz.y); break;
        case APP_MARQUEE_LABEL_FORM_SHORT: apply_short(m, sz.y); break;
        }
        m->applied_form = form;
        m->has_applied = true;
    }
    // Always just offset_x from the box's left edge — see app_marquee_label.h's layout rule.
    lv_obj_set_pos(m->label, d.offset_x, 0);
}
