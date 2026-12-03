# Pin/capability headers are header-only: EVERY GPIO number in the firmware lives in
# include/board_*.h; board.h resolves the KNOB_BOARD Kconfig choice to exactly one of them.
# scripts/check-board-pins.sh fails the build if a pin literal appears anywhere else.
# board_power.c owns the one ADC peripheral (BOARD_BAT_ADC) that needs a driver, not just a macro.
idf_component_register(
    SRCS "board_power.c"
    INCLUDE_DIRS "include"
    REQUIRES esp_adc esp_timer
)
