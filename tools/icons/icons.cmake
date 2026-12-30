# Icon fonts for ui/, generated at build time from Phosphor by generate.mjs.
# Shared by the ESP-IDF build and the host (simulator) build.
#
#   solis_icons_setup(SRC_DIR <ui> OUT_DIR <dir> SIZES 16 24 32 48)
#
# Sets, in the caller's scope:
#   SOLIS_ICONS_SOURCES      the generated font .c files (one per size)
#   SOLIS_ICONS_INCLUDE_DIR  where solis_icons.h is generated
# and creates the target solis_icons, which runs the generator. Make every
# target that compiles ui/ depend on it.
#
# Needs Node.js. The npm packages are installed into tools/icons/node_modules
# on first configure, from tools/icons/package-lock.json.

set(SOLIS_ICONS_TOOL_DIR "${CMAKE_CURRENT_LIST_DIR}")

function(solis_icons_setup)
    cmake_parse_arguments(ARG "" "SRC_DIR;OUT_DIR" "SIZES" ${ARGN})

    find_program(SOLIS_NODE node
        HINTS "$ENV{HOME}/.vite-plus/bin" /opt/homebrew/bin /usr/local/bin
        DOC "Node.js, used to generate the icon fonts")
    if(NOT SOLIS_NODE)
        message(FATAL_ERROR "solis icons: Node.js not found. Install it (brew install node), "
                            "or pass -DSOLIS_NODE=/path/to/node.")
    endif()

    if(NOT EXISTS "${SOLIS_ICONS_TOOL_DIR}/node_modules/lv_font_conv")
        get_filename_component(node_dir "${SOLIS_NODE}" DIRECTORY)
        find_program(SOLIS_NPM npm HINTS "${node_dir}" REQUIRED)
        message(STATUS "solis icons: installing npm packages in ${SOLIS_ICONS_TOOL_DIR}")
        execute_process(COMMAND "${SOLIS_NPM}" ci --no-audit --no-fund
            WORKING_DIRECTORY "${SOLIS_ICONS_TOOL_DIR}"
            RESULT_VARIABLE npm_result)
        if(NOT npm_result EQUAL 0)
            message(FATAL_ERROR "solis icons: npm ci failed in ${SOLIS_ICONS_TOOL_DIR}")
        endif()
    endif()

    # Re-run the generator whenever a ui/ source changes: it rescans for icon names.
    # The list of files is written out too (only when it changes), so adding or
    # deleting a file reruns it as well; a deleted input alone wouldn't.
    file(GLOB_RECURSE ui_sources CONFIGURE_DEPENDS "${ARG_SRC_DIR}/*.c" "${ARG_SRC_DIR}/*.h")
    list(JOIN ui_sources "\n" ui_listing)
    file(CONFIGURE OUTPUT "${ARG_OUT_DIR}/solis_icons.sources" CONTENT "${ui_listing}\n" @ONLY)

    set(fonts "")
    foreach(size IN LISTS ARG_SIZES)
        list(APPEND fonts "${ARG_OUT_DIR}/solis_icons_${size}.c")
    endforeach()
    list(JOIN ARG_SIZES "," sizes_arg)

    # The stamp is the declared output; the header and fonts are byproducts that
    # the generator only rewrites when they change, so Ninja recompiles nothing
    # when the set of icons stays the same.
    add_custom_command(
        OUTPUT "${ARG_OUT_DIR}/solis_icons.stamp"
        BYPRODUCTS "${ARG_OUT_DIR}/solis_icons.h" ${fonts}
        COMMAND "${SOLIS_NODE}" "${SOLIS_ICONS_TOOL_DIR}/generate.mjs"
                --src "${ARG_SRC_DIR}" --out "${ARG_OUT_DIR}" --sizes "${sizes_arg}"
        DEPENDS ${ui_sources} "${ARG_OUT_DIR}/solis_icons.sources" "${SOLIS_ICONS_TOOL_DIR}/generate.mjs" "${SOLIS_ICONS_TOOL_DIR}/package-lock.json"
        COMMENT "Generating icon fonts"
        VERBATIM)
    add_custom_target(solis_icons DEPENDS "${ARG_OUT_DIR}/solis_icons.stamp")

    set(SOLIS_ICONS_SOURCES ${fonts} PARENT_SCOPE)
    set(SOLIS_ICONS_INCLUDE_DIR "${ARG_OUT_DIR}" PARENT_SCOPE)
endfunction()
