# Built two ways: as an ESP-IDF component, and as a plain library for the simulator.
set(SOLIS_UI_SRCS
    solis_ui.c
    launcher/launcher.c
    launcher/launcher_home.c
    launcher/launcher_recents.c
    launcher/launcher_gesture.c
    apps/apps.c
    apps/counter/counter.c
    apps/about/about.c
)

if(ESP_PLATFORM)
    idf_component_register(SRCS ${SOLIS_UI_SRCS} INCLUDE_DIRS "include" REQUIRES lvgl)
else()
    add_library(solis_ui STATIC ${SOLIS_UI_SRCS})
    target_include_directories(solis_ui PUBLIC include)
    target_link_libraries(solis_ui PUBLIC lvgl)
endif()
