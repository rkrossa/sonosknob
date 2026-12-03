idf_component_register(
    SRCS "ui.c" "knob.c" "knob_decode.c" "touch_activity.c" "backlight.c" "ui_panel_init_cmds.c"
         "fonts/font_muli_20.c" "fonts/font_muli_28.c" "fonts/font_muli_38.c"
         "fonts/font_muli_64.c"
         "fonts/font_muli_12.c" "fonts/font_muli_16.c" "fonts/font_muli_24.c" "fonts/font_muli_30.c"
         "fonts/font_icons_36_quiet.c" "fonts/font_icons_36_lit.c"
         "fonts/font_icons_24.c" "fonts/font_icons_28.c"
         "fonts/font_inter_sb_11.c" "fonts/font_inter_med_17.c" "fonts/font_inter_med_10.c"
         "fonts/font_inter_sb_30.c" "fonts/font_inter_reg_15.c" "fonts/font_inter_reg_10.c"
         "fonts/font_inter_med_23.c" "fonts/font_inter_reg_9.c" "fonts/font_inter_med_8.c"
         "fonts/font_inter_sb_21.c" "fonts/font_inter_reg_11.c" "fonts/font_inter_med_15.c"
         "fonts/font_inter_sb_14.c"
         "fonts/font_inter_med_13.c" "fonts/font_inter_med_9.c"
    INCLUDE_DIRS "include" "fonts"
    REQUIRES driver esp_lcd esp_timer board
)

# Generated LVGL fonts guard their include with LV_LVGL_H_INCLUDE_SIMPLE → use "lvgl.h".
target_compile_definitions(${COMPONENT_LIB} PRIVATE LV_LVGL_H_INCLUDE_SIMPLE)
