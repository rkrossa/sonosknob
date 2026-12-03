idf_component_register(
    SRCS "sonos_ssdp.c" "sonos_soap.c" "sonos_didl.c" "sonos_art.c" "sonos_topology.c" "sonos_model.c"
         "sonos_selection.c" "sonos_room_persist.c"
         "sonos_ctl_pure.c"
         "sonos_ctl_pending.c"
         "sonos_ctl_mux.c"
         "sonos_demo_world.c"
         "sonos_ctl_demo.c"
         "sonos_ctl_upnp.c" "sonos_ctl_task.c" "sonos_ctl_http.c" "sonos_ctl_ssdp_io.c"
         "sonos_ctl_discover.c" "sonos_ctl_refresh.c" "sonos_ctl_browse.c" "sonos_ctl_action.c"
         "sonos_ctl_group.c"
    INCLUDE_DIRS "include"
    REQUIRES net lwip esp_http_client esp_netif esp_timer
)
