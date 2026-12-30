idf_component_register(SRCS "main.c" "store.c" "power.c" "wifi.c" "sound.c" REQUIRES ui nvs_flash esp_app_format esp_timer esp_wifi esp_netif esp_event)
