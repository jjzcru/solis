idf_component_register(SRCS "main.c" "store.c" "power.c" "wifi.c" "sound.c" "portal.c" "dns_server.c" "../../ui/portal/solis_portal.c"
    INCLUDE_DIRS "." "../../ui/portal"
    REQUIRES ui nvs_flash esp_app_format esp_timer esp_wifi esp_netif esp_event esp_http_server lwip)
