# Embeds ui/portal/page.html as a C array, for solis_portal.c:
#
#   extern const char solis_portal_page[];        /* not NUL-terminated */
#   extern const unsigned solis_portal_page_size;
#
#   solis_portal_embed(OUT <generated .c>)
#
# Used by the firmware (firmware/main) and the simulator, so both serve the
# same page. Runs while CMake configures, and again whenever page.html changes.
set(SOLIS_PORTAL_PAGE "${CMAKE_CURRENT_LIST_DIR}/page.html")

function(solis_portal_embed)
    cmake_parse_arguments(ARG "" "OUT" "" ${ARGN})
    set_property(DIRECTORY APPEND PROPERTY CMAKE_CONFIGURE_DEPENDS "${SOLIS_PORTAL_PAGE}")
    file(READ "${SOLIS_PORTAL_PAGE}" hex HEX)
    string(LENGTH "${hex}" digits)
    math(EXPR size "${digits} / 2")
    string(REGEX REPLACE "([0-9a-f][0-9a-f])" "0x\\1," bytes "${hex}")
    # 16 bytes a line. CMake's regex has no {16}, so the pattern is spelled out.
    string(REPEAT "0x..," 16 line)
    string(REGEX REPLACE "(${line})" "\\1\n    " bytes "${bytes}")
    # Built with string(APPEND): expanding a list unquoted (as string(JOIN)
    # needs) splits it at every semicolon, including the C code's.
    set(content "/* Generated from ui/portal/page.html by ui/portal/embed.cmake. Don't edit. */\n")
    string(APPEND content "const char solis_portal_page[] = {\n    ${bytes}\n}")
    string(APPEND content ";\nconst unsigned solis_portal_page_size = ${size};\n")
    # Write only when it changed, so an unrelated reconfigure doesn't rebuild.
    if(EXISTS "${ARG_OUT}")
        file(READ "${ARG_OUT}" old)
    endif()
    if(NOT "${old}" STREQUAL "${content}")
        file(WRITE "${ARG_OUT}" "${content}")
    endif()
endfunction()
