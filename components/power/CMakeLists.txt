# power_drain.c / power_drain_log.c are the unattended discharge rig (CONFIG_KNOB_POWER_DRAIN_RIG,
# see Kconfig): linked only for a measurement build, off by default so none of it reaches the
# shipped image.
set(power_srcs "power_idle.c" "power_cable.c" "power_deep.c" "power_idle_sleep.c" "power_battery.c")
if(CONFIG_KNOB_POWER_DRAIN_RIG)
    list(APPEND power_srcs "power_drain.c" "power_drain_log.c")
endif()

idf_component_register(
    SRCS ${power_srcs}
    INCLUDE_DIRS "include"
    REQUIRES board ui esp_driver_gpio esp_hw_support esp_timer nvs_flash esp_partition
)
