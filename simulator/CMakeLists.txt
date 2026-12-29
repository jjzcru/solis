cmake_minimum_required(VERSION 3.20)
project(solis_simulator C CXX ASM)

set(CMAKE_C_STANDARD 11)
set(CMAKE_EXPORT_COMPILE_COMMANDS ON)
if(NOT CMAKE_BUILD_TYPE)
    set(CMAKE_BUILD_TYPE Debug)
endif()

find_package(SDL2 REQUIRED)
# Pass SDL's headers with -I, not -isystem. Apple clang searches /usr/local/include
# before any -isystem path, so a stale Intel Homebrew SDL2 there would win.
set(CMAKE_NO_SYSTEM_FROM_IMPORTED ON)

set(LV_BUILD_CONF_PATH "${CMAKE_CURRENT_SOURCE_DIR}/lv_conf.h" CACHE STRING "" FORCE)
set(CONFIG_LV_BUILD_EXAMPLES OFF CACHE BOOL "" FORCE)
set(CONFIG_LV_BUILD_DEMOS OFF CACHE BOOL "" FORCE)

include(FetchContent)
# Keep in step with ui/idf_component.yml.
FetchContent_Declare(lvgl
    GIT_REPOSITORY https://github.com/lvgl/lvgl.git
    GIT_TAG v9.5.0
    GIT_SHALLOW TRUE)
FetchContent_MakeAvailable(lvgl)
target_link_libraries(lvgl PUBLIC SDL2::SDL2)

add_subdirectory(../ui ui)

add_executable(solis_sim main.c platform.c)
target_link_libraries(solis_sim PRIVATE solis_ui)

enable_testing()
add_executable(test_ui test_ui.c platform.c)
target_link_libraries(test_ui PRIVATE solis_ui)
add_test(NAME ui COMMAND test_ui)
