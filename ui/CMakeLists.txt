# Built two ways: as an ESP-IDF component, and as a plain library for the simulator.
if(ESP_PLATFORM)
    idf_component_register(SRCS "solis_ui.c" INCLUDE_DIRS "include" REQUIRES lvgl)
else()
    add_library(solis_ui STATIC solis_ui.c)
    target_include_directories(solis_ui PUBLIC include)
    target_link_libraries(solis_ui PUBLIC lvgl)
endif()
