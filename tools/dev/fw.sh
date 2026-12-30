#!/bin/zsh
# Firmware tasks, for any editor or terminal (VS Code and Zed tasks call this).
#
#   tools/dev/fw.sh build           build the firmware
#   tools/dev/fw.sh flash           build if needed and flash the board
#   tools/dev/fw.sh monitor         show the board's logs (exit with Ctrl+])
#   tools/dev/fw.sh flash-monitor   both
#
# Sets up ESP-IDF itself (from $IDF_PATH, or ~/esp/esp-idf) with Homebrew's
# Python 3.12, and finds the board's port.
#
# SOLIS_DEBUG=1, in .env at the root or before the command, builds for debugging
# instead of for speed. The debug build has its own folder and sdkconfig, in
# firmware/build-debug, so switching rebuilds nothing.
set -euo pipefail
cd "${0:A:h}/../../firmware"

# Only this setting is read from .env; the file isn't run as a script.
if [[ -z ${SOLIS_DEBUG:-} && -f ../.env ]]; then
    SOLIS_DEBUG=$(sed -nE 's/^[[:space:]]*SOLIS_DEBUG[[:space:]]*=[[:space:]]*"?([^"#[:space:]]*).*/\1/p' ../.env | tail -1)
fi
case ${(L)SOLIS_DEBUG:-0} in
1 | true | yes | on)
    echo "Firmware: debug build (SOLIS_DEBUG=$SOLIS_DEBUG)"
    idf_args=(-B build-debug -DSDKCONFIG=build-debug/sdkconfig
        "-DSDKCONFIG_DEFAULTS=sdkconfig.defaults;sdkconfig.debug")
    ;;
0 | false | no | off)
    echo "Firmware: release build, for speed"
    idf_args=()
    ;;
*)
    echo "SOLIS_DEBUG is \"$SOLIS_DEBUG\": use 1 or 0 (see .env.example)." >&2
    exit 2
    ;;
esac

export PATH="/opt/homebrew/opt/python@3.12/libexec/bin:/opt/homebrew/bin:$PATH"
IDF_PATH=${IDF_PATH:-$HOME/esp/esp-idf}

set +u # export.sh reads variables that may be unset
source "$IDF_PATH/export.sh" >/dev/null
set -u

port() {
    local ports=(/dev/cu.usbmodem*(N))
    if (( ${#ports} == 0 )); then
        echo "No board found (no /dev/cu.usbmodem*). Plug it in over USB-C." >&2
        exit 1
    fi
    if lsof "${ports[1]}" >/dev/null 2>&1; then
        echo "${ports[1]} is in use, probably by a monitor. Close it (Ctrl+]) and try again." >&2
        exit 1
    fi
    echo "${ports[1]}"
}

case ${1:-build} in
build) idf.py "${idf_args[@]}" build ;;
flash) idf.py "${idf_args[@]}" -p "$(port)" flash ;;
monitor) idf.py "${idf_args[@]}" -p "$(port)" monitor ;;
flash-monitor) idf.py "${idf_args[@]}" -p "$(port)" flash monitor ;;
*)
    echo "usage: tools/dev/fw.sh build|flash|monitor|flash-monitor" >&2
    exit 2
    ;;
esac
