idf_component_register(
    SRCS "net.c" "net_http.c"
         "provision.c" "provision_scan_pure.c" "provision_form_pure.c" "provision_page_pure.c"
         "provision_qr_pure.c" "provision_dns_pure.c" "provision_captive_pure.c" "provision_pw_pure.c"
         "provision_join_pure.c"
    INCLUDE_DIRS "include"
    REQUIRES esp_wifi esp_netif esp_event nvs_flash esp_http_client esp_timer mbedtls esp_http_server
             lwip theme
)
