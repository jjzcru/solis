# The phone setup page, embedded as a C array (see ui/portal/embed.cmake).
include("${CMAKE_CURRENT_LIST_DIR}/../../ui/portal/embed.cmake")
set(SOLIS_PORTAL_PAGE_C "${CMAKE_CURRENT_BINARY_DIR}/solis_portal_page.c")
solis_portal_embed(OUT "${SOLIS_PORTAL_PAGE_C}")

idf_component_register(SRCS "main.c" "store.c" "power.c" "clock_chip.c" "rtc_time.c" "wifi.c" "update.c" "zone.c" "sound.c" "portal.c" "dns_server.c" "../../ui/portal/solis_portal.c" "${SOLIS_PORTAL_PAGE_C}"
    INCLUDE_DIRS "." "../../ui/portal"
    WHOLE_ARCHIVE # ui/ calls into here, and zone.c is only used from there
    REQUIRES ui nvs_flash app_update bootloader_support esp_partition spi_flash esp_app_format esp_timer esp_pm esp_wifi esp_netif esp_event esp_http_server esp_http_client mbedtls lwip)

# The public half of this Mac's key, if it has one (tools/dev/fw.sh makes it):
# the watch then takes updates from this Mac over Wi-Fi. Not in GitHub's builds.
set(SOLIS_UPDATE_KEY_FILE "${CMAKE_CURRENT_LIST_DIR}/../update-key.pub")
if(NOT CMAKE_BUILD_EARLY_EXPANSION AND EXISTS "${SOLIS_UPDATE_KEY_FILE}")
    file(STRINGS "${SOLIS_UPDATE_KEY_FILE}" solis_update_key LIMIT_COUNT 1)
    set_source_files_properties(update.c PROPERTIES COMPILE_DEFINITIONS "SOLIS_UPDATE_KEY=\"${solis_update_key}\"")
    set_property(DIRECTORY APPEND PROPERTY CMAKE_CONFIGURE_DEPENDS "${SOLIS_UPDATE_KEY_FILE}")
endif()
