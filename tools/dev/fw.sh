#!/bin/zsh
# Firmware tasks, for any editor or terminal (VS Code and Zed tasks call this).
#
#   tools/dev/fw.sh build           build the firmware
#   tools/dev/fw.sh flash           build if needed and flash the board
#   tools/dev/fw.sh monitor         show the board's logs (exit with Ctrl+])
#   tools/dev/fw.sh flash-monitor   both
#   tools/dev/fw.sh serve           build, and offer it to the watch over Wi-Fi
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

# This Mac's key, made once. The watch learns the public half from a build flashed
# over the cable, and then takes updates signed with the private one.
update_key() {
    if [[ ! -f update-key.pem ]]; then
        (umask 077; openssl ecparam -name prime256v1 -genkey -noout -out update-key.pem)
    fi
    if [[ ! -f update-key.pub ]]; then
        openssl ec -in update-key.pem -pubout -outform DER 2>/dev/null | openssl base64 -A >update-key.pub
    fi
}
update_key

build_dir=build
(( ${#idf_args} )) && build_dir=build-debug

case ${1:-build} in
build) idf.py "${idf_args[@]}" build ;;
flash) idf.py "${idf_args[@]}" -p "$(port)" flash ;;
monitor) idf.py "${idf_args[@]}" -p "$(port)" monitor ;;
flash-monitor) idf.py "${idf_args[@]}" -p "$(port)" flash monitor ;;
serve)
    idf.py "${idf_args[@]}" build
    exec python3 ../tools/update/serve.py "$build_dir/solis.bin" update-key.pem
    ;;
*)
    echo "usage: tools/dev/fw.sh build|flash|monitor|flash-monitor|serve" >&2
    exit 2
    ;;
esac
