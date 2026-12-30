#!/bin/zsh
# Sets up everything solis needs on an Apple Silicon Mac, then builds and tests.
# Safe to run again: it only installs what's missing and never upgrades what you
# already have.
#
#   tools/dev/setup.sh              tools, ESP-IDF, simulator build + tests, firmware build
#   tools/dev/setup.sh --no-idf     skip ESP-IDF and the firmware (simulator only)
#
# Needs: Xcode command line tools and Homebrew in /opt/homebrew.
set -euo pipefail
cd "${0:A:h}/../.."

IDF_VERSION=v5.5.7
IDF_PATH=${IDF_PATH:-$HOME/esp/esp-idf}
with_idf=true
[[ ${1:-} == --no-idf ]] && with_idf=false

step() { print -P "\n%F{cyan}==>%f %B$1%b"; }
ok() { print -P "    %F{green}✓%f $1"; }
fail() { print -P "\n%F{red}✗%f $1" >&2; exit 1; }

# ---- prerequisites ----
step "Checking the Mac"
[[ $(uname -m) == arm64 ]] || fail "solis's setup expects an Apple Silicon Mac."
xcode-select -p >/dev/null 2>&1 || fail "Install the Xcode command line tools first: xcode-select --install"
ok "Xcode command line tools"
[[ -x /opt/homebrew/bin/brew ]] || fail "Install Homebrew first (https://brew.sh), then run this again."
ok "Homebrew"
export PATH="/opt/homebrew/bin:$PATH"

# ---- Homebrew packages: only the missing ones ----
step "Homebrew packages"
wanted=(cmake ninja sdl2 watchexec python@3.12)
$with_idf && wanted+=(dfu-util ccache libusb)
# Ask Homebrew per package: `brew list` resolves aliases (sdl2 is really sdl2-compat).
missing=()
for formula in $wanted; do
    brew list --formula "$formula" >/dev/null 2>&1 || missing+=($formula)
done
if (( ${#missing} )); then
    brew install "${missing[@]}"
else
    ok "all present: ${(j:, :)wanted}"
fi

# Node.js generates the icon fonts. Use any Node already installed (Homebrew,
# nvm, vite-plus, ...); only install Homebrew's if there's none.
if command -v node >/dev/null || [[ -x $HOME/.vite-plus/bin/node ]]; then
    ok "Node.js: $(command -v node || echo $HOME/.vite-plus/bin/node)"
else
    brew install node
fi

# ---- ESP-IDF ----
if $with_idf; then
    step "ESP-IDF $IDF_VERSION in $IDF_PATH"
    if [[ -d $IDF_PATH/.git ]]; then
        have=$(git -C "$IDF_PATH" describe --tags 2>/dev/null || echo unknown)
        ok "already cloned ($have)"
        [[ $have == $IDF_VERSION* ]] || print -P "    %F{yellow}!%f solis is developed with $IDF_VERSION; you have $have (5.5.5 or newer works)"
    else
        mkdir -p "${IDF_PATH:h}"
        git clone -b "$IDF_VERSION" --recursive --depth 1 --shallow-submodules \
            https://github.com/espressif/esp-idf.git "$IDF_PATH"
    fi

    # install.sh fetches the ESP32-S3 compiler and builds a Python environment.
    # Skip it when both are already there.
    py_env=($HOME/.espressif/python_env/idf5.5_py3.12_env(N))
    xtensa=($HOME/.espressif/tools/xtensa-esp-elf/*/xtensa-esp-elf/bin/xtensa-esp32s3-elf-gcc(N))
    if (( ${#py_env} && ${#xtensa} )); then
        ok "toolchain and Python environment installed"
    else
        PATH="/opt/homebrew/opt/python@3.12/libexec/bin:$PATH" "$IDF_PATH/install.sh" esp32s3
    fi
fi

# ---- build and test ----
step "Simulator: build and test (the first build downloads LVGL, about 10 minutes)"
tools/dev/sim.sh test

if $with_idf; then
    step "Firmware: build"
    IDF_PATH=$IDF_PATH tools/dev/fw.sh build
fi

step "Done"
print "    Simulator:   tools/dev/sim.sh run        (or: watch, for hot reload)"
$with_idf && print "    Board:       tools/dev/fw.sh flash-monitor"
print "    Docs:        docs/wiki/Home.md, or the project wiki on GitHub"
