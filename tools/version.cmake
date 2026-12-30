# Sets SOLIS_VERSION, the release's version, from solis.json at the root: the one
# place to change it. Editing solis.json reruns CMake on the next build.
set(SOLIS_CONFIG "${CMAKE_CURRENT_LIST_DIR}/../solis.json")
file(READ "${SOLIS_CONFIG}" solis_config)
string(JSON SOLIS_VERSION GET "${solis_config}" version)
set_property(DIRECTORY APPEND PROPERTY CMAKE_CONFIGURE_DEPENDS "${SOLIS_CONFIG}")
