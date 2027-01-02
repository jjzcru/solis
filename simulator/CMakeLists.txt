cmake_minimum_required(VERSION 3.20)
project(solis_simulator C CXX ASM)

set(CMAKE_C_STANDARD 11)
set(CMAKE_EXPORT_COMPILE_COMMANDS ON)
if(NOT CMAKE_BUILD_TYPE)
    set(CMAKE_BUILD_TYPE Debug)
endif()

# Off builds only the tests, which need no SDL, window or speakers. GitHub runs
# them that way, on Linux. The tests are the same code either way.
option(SOLIS_SIM_WINDOW "Build the simulators with a window (needs SDL2)" ON)

if(SOLIS_SIM_WINDOW)
    find_package(SDL2 REQUIRED)
    # Pass SDL's headers with -I, not -isystem. Apple clang searches /usr/local/include
    # before any -isystem path, so a stale Intel Homebrew SDL2 there would win.
    set(CMAKE_NO_SYSTEM_FROM_IMPORTED ON)
endif()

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
# LVGL's roller shifts negative numbers left, which the sanitizer build would stop
# at. Every compiler used here does what LVGL expects, so that one check is off
# for that one file.
set_source_files_properties("${lvgl_SOURCE_DIR}/src/widgets/roller/lv_roller.c"
    TARGET_DIRECTORY lvgl PROPERTIES COMPILE_OPTIONS "-fno-sanitize=shift-base")
if(SOLIS_SIM_WINDOW)
    target_link_libraries(lvgl PUBLIC SDL2::SDL2)
    target_compile_definitions(lvgl PUBLIC SOLIS_SIM_WINDOW) # for lv_conf.h
endif()

add_subdirectory(../ui ui)

# The build shown in Settings → My device (Firmware), as the firmware does it.
execute_process(COMMAND git describe --tags --always --dirty
    WORKING_DIRECTORY "${CMAKE_CURRENT_SOURCE_DIR}"
    OUTPUT_VARIABLE SOLIS_SIM_VERSION OUTPUT_STRIP_TRAILING_WHITESPACE ERROR_QUIET)
if(NOT SOLIS_SIM_VERSION)
    set(SOLIS_SIM_VERSION "unknown")
endif()
set_source_files_properties(platform.c PROPERTIES COMPILE_DEFINITIONS "SOLIS_SIM_VERSION=\"${SOLIS_SIM_VERSION}\"")

# Saved values (solis_store.h) live in this file, shared by both simulators.
set(SOLIS_SIM_STORE "${CMAKE_BINARY_DIR}/solis-store.txt")

# The setup page (ui/portal) is served by the platform, not drawn by the UI, so
# it's built into each simulator, outside the hot-reloaded UI library.
set(SOLIS_PORTAL_DIR "${CMAKE_CURRENT_LIST_DIR}/../ui/portal")
include_directories("${SOLIS_PORTAL_DIR}")
include("${SOLIS_PORTAL_DIR}/embed.cmake")
set(SOLIS_PORTAL_PAGE_C "${CMAKE_CURRENT_BINARY_DIR}/solis_portal_page.c")
solis_portal_embed(OUT "${SOLIS_PORTAL_PAGE_C}")

# The stand-ins every program shares. Each adds the host it runs on: host_sdl.c
# or host_headless.c (sim_host.h).
set(SOLIS_SIM_PLATFORM platform.c store.c "${SOLIS_PORTAL_DIR}/solis_portal.c" "${SOLIS_PORTAL_PAGE_C}")

if(SOLIS_SIM_WINDOW)
    add_executable(solis_sim main.c host_sdl.c ${SOLIS_SIM_PLATFORM})
    target_compile_definitions(solis_sim PRIVATE SOLIS_SIM_STORE="${SOLIS_SIM_STORE}")
    target_link_libraries(solis_sim PRIVATE solis_ui)

    # solis_sim with hot reload: loads ui/ from solis_ui_hot and reloads it whenever
    # it's rebuilt, without closing the window. It links all of LVGL (not only what
    # it uses itself), because the UI library may use any of it.
    # platform.c compares versions and names the hotspot, and the UI isn't there to
    # link to.
    add_executable(solis_sim_hot main.c host_sdl.c ${SOLIS_SIM_PLATFORM}
        ../ui/updates/solis_update_info.c ../ui/settings/solis_name.c)
    target_compile_definitions(solis_sim_hot PRIVATE SOLIS_HOT SOLIS_SIM_STORE="${SOLIS_SIM_STORE}"
        SOLIS_UI_HOT_PATH="$<TARGET_FILE:solis_ui_hot>")
    target_include_directories(solis_sim_hot PRIVATE $<TARGET_PROPERTY:solis_ui,INTERFACE_INCLUDE_DIRECTORIES>)
    target_link_libraries(solis_sim_hot PRIVATE "$<LINK_LIBRARY:WHOLE_ARCHIVE,lvgl>")
    add_dependencies(solis_sim_hot solis_ui_hot)
endif()

enable_testing()
include("${CMAKE_CURRENT_LIST_DIR}/../tools/version.cmake")
set_source_files_properties(test_ui.c PROPERTIES COMPILE_DEFINITIONS "SOLIS_VERSION=\"${SOLIS_VERSION}\"")
add_executable(test_ui test_ui.c host_headless.c ${SOLIS_SIM_PLATFORM})
target_link_libraries(test_ui PRIVATE solis_ui)
add_test(NAME ui COMMAND test_ui)

# The face's behaviour on its own: no display, no input.
add_executable(test_face test_face.c)
target_link_libraries(test_face PRIVATE solis_ui)
add_test(NAME face COMMAND test_face)

# The key-value store, including its file.
add_executable(test_store test_store.c store.c)
target_include_directories(test_store PRIVATE $<TARGET_PROPERTY:solis_ui,INTERFACE_INCLUDE_DIRECTORIES>)
add_test(NAME store COMMAND test_store)

# The text that describes an update, as the watch reads it, and comparing versions.
add_executable(test_update test_update.c)
target_link_libraries(test_update PRIVATE solis_ui)
add_test(NAME update COMMAND test_update)

# The clock chip's date conversion: firmware code with nothing of the board in it.
add_executable(test_rtc test_rtc.c ../firmware/main/rtc_time.c)
add_test(NAME rtc COMMAND test_rtc)

# The saved Wi-Fi networks, and loading older versions' lists.
add_executable(test_networks test_networks.c)
target_link_libraries(test_networks PRIVATE solis_ui)
add_test(NAME networks COMMAND test_networks)

# The watch's name, and its hotspot's.
add_executable(test_name test_name.c)
target_link_libraries(test_name PRIVATE solis_ui)
add_test(NAME name COMMAND test_name)

# A part of every day, such as 22:00 to 07:00.
add_executable(test_schedule test_schedule.c)
target_link_libraries(test_schedule PRIVATE solis_ui)
add_test(NAME schedule COMMAND test_schedule)

# When Do Not Disturb is on.
add_executable(test_dnd test_dnd.c)
target_link_libraries(test_dnd PRIVATE solis_ui)
add_test(NAME dnd COMMAND test_dnd)
