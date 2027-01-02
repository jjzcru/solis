# Built two ways: as an ESP-IDF component, and as a plain library for the simulator.
set(SOLIS_UI_SRCS
    solis_ui.c
    launcher/launcher.c
    launcher/launcher_home.c
    launcher/launcher_recents.c
    launcher/launcher_gesture.c
    settings/solis_settings.c
    settings/solis_cities.c
    settings/solis_networks.c
    settings/solis_name.c
    settings/solis_schedule.c
    settings/solis_dnd.c
    battery/solis_battery.c
    battery/solis_battery_alert.c
    battery/solis_battery_charging.c
    updates/solis_updates.c
    updates/solis_update_info.c
    screen/solis_screen.c
    screen/solis_power_off.c
    screen/solis_action.c
    apps/apps.c
    apps/settings/settings_app.c
    apps/settings/settings_ui.c
    apps/settings/page_home.c
    apps/settings/page_wifi.c
    apps/settings/page_wifi_setup.c
    apps/settings/page_battery.c
    apps/settings/page_display.c
    apps/settings/page_sound.c
    apps/settings/page_dnd.c
    apps/settings/page_general.c
    apps/settings/page_name.c
    apps/settings/page_update.c
    apps/settings/page_date_time.c
    apps/settings/page_time.c
    apps/settings/page_reset.c
    apps/face/face.c
    apps/face/face_model.c
    apps/counter/counter.c
    apps/about/about.c
    apps/hello/hello.c
)

# Icon fonts: generated from Phosphor, holding only the SOLIS_ICON_* names used in
# ui/ (see tools/icons). One font per size; a size nobody uses is dropped by the linker.
# 21 is for the lock beside a 24 px Wi-Fi icon: Phosphor's lock is taller in its
# box (864 of 1024 units against the Wi-Fi fan's 768), so 21 px makes them the
# same height (about 18 px).
set(SOLIS_ICON_SIZES 12 16 21 24 32 48)
include("${CMAKE_CURRENT_LIST_DIR}/../tools/icons/icons.cmake")

# The version in solis.json, shown in Settings and compared with an update's. Not in ESP-IDF's
# first pass over this file, in script mode, where properties can't be set.
if(NOT CMAKE_BUILD_EARLY_EXPANSION)
    include("${CMAKE_CURRENT_LIST_DIR}/../tools/version.cmake")
    set_source_files_properties(updates/solis_updates.c PROPERTIES COMPILE_DEFINITIONS "SOLIS_VERSION=\"${SOLIS_VERSION}\"")
endif()

if(ESP_PLATFORM)
    idf_component_register(SRCS ${SOLIS_UI_SRCS} INCLUDE_DIRS "include" REQUIRES lvgl)
    # ESP-IDF first evaluates this file in script mode to collect requirements,
    # where custom commands aren't allowed.
    if(NOT CMAKE_BUILD_EARLY_EXPANSION)
        solis_icons_setup(SRC_DIR "${CMAKE_CURRENT_LIST_DIR}" OUT_DIR "${CMAKE_CURRENT_BINARY_DIR}/icons"
                          SIZES ${SOLIS_ICON_SIZES})
        target_sources(${COMPONENT_LIB} PRIVATE ${SOLIS_ICONS_SOURCES})
        target_include_directories(${COMPONENT_LIB} PUBLIC "${SOLIS_ICONS_INCLUDE_DIR}")
        add_dependencies(${COMPONENT_LIB} solis_icons)
    endif()
else()
    solis_icons_setup(SRC_DIR "${CMAKE_CURRENT_LIST_DIR}" OUT_DIR "${CMAKE_CURRENT_BINARY_DIR}/icons"
                      SIZES ${SOLIS_ICON_SIZES})

    add_library(solis_ui STATIC ${SOLIS_UI_SRCS} ${SOLIS_ICONS_SOURCES})
    target_include_directories(solis_ui PUBLIC include "${SOLIS_ICONS_INCLUDE_DIR}")
    target_link_libraries(solis_ui PUBLIC lvgl m)
    add_dependencies(solis_ui solis_icons)

    # The same UI as a loadable library, for the simulator's hot reload. It takes
    # LVGL's headers but not its code: LVGL lives once, in solis_sim_hot, and the
    # library's references to it are resolved when it's loaded.
    # Only built along with solis_sim_hot.
    add_library(solis_ui_hot MODULE EXCLUDE_FROM_ALL ${SOLIS_UI_SRCS} ${SOLIS_ICONS_SOURCES})
    target_include_directories(solis_ui_hot PRIVATE include "${SOLIS_ICONS_INCLUDE_DIR}"
        $<TARGET_PROPERTY:lvgl,INTERFACE_INCLUDE_DIRECTORIES>)
    target_compile_definitions(solis_ui_hot PRIVATE
        $<TARGET_PROPERTY:lvgl,INTERFACE_COMPILE_DEFINITIONS>)
    add_dependencies(solis_ui_hot solis_icons)
    if(APPLE)
        target_link_options(solis_ui_hot PRIVATE -undefined dynamic_lookup)
    endif()
endif()
