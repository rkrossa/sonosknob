idf_component_register(
    SRCS "testctl.c" "snap_blend.c"
    INCLUDE_DIRS "include"
    REQUIRES app ui board sonos power net esp_driver_usb_serial_jtag esp_driver_gpio mbedtls
)
