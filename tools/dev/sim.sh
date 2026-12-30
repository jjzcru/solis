#!/bin/zsh
# Simulator tasks, for any editor or terminal (VS Code and Zed tasks call this).
#
#   tools/dev/sim.sh build              configure if needed, then build
#   tools/dev/sim.sh run [app]          build and open the simulator (optionally inside an app)
#   tools/dev/sim.sh run-app [app]      the same, asking for the app if none is given
#   tools/dev/sim.sh watch [app]        hot reload: the window stays open, ui/ swaps in on save
#   tools/dev/sim.sh watch-app [app]    the same, asking for the app if none is given
#   tools/dev/sim.sh test               build and run the tests
#   tools/dev/sim.sh reconfigure        rerun CMake
#
# Runs under zsh whatever shell calls it; uses Homebrew's arm64 tools.
set -euo pipefail
cd "${0:A:h}/../.."
export PATH="/opt/homebrew/bin:$PATH"

command=${1:-run}
app=${2:-}

build() {
    [[ -f build/build.ninja ]] || cmake -G Ninja -B build
    cmake --build build
}

app_args=()
if [[ ($command == run-app || $command == watch-app) && -z $app ]]; then
    apps=(ui/apps/*/(N:t))
    read "app?App to open (${(j:, :)apps}): "
fi
[[ -n $app ]] && app_args=(--app "$app")

case $command in
build)
    build
    ;;
run | run-app)
    build
    exec ./build/simulator/solis_sim "${app_args[@]}"
    ;;
watch | watch-app)
    build
    if ! command -v watchexec >/dev/null; then
        echo "watch needs watchexec: brew install watchexec" >&2
        exit 1
    fi
    # The simulator reloads ui/ whenever watchexec rebuilds it. Closing the
    # window, or stopping this script, stops both.
    ./build/simulator/solis_sim_hot "${app_args[@]}" &
    sim=$!
    watchexec --shell=zsh -e c,h,txt -w ui -- 'cmake --build build --target solis_ui_hot' &
    watch=$!
    trap 'kill $sim $watch 2>/dev/null' EXIT INT TERM HUP
    wait $sim
    ;;
test)
    build
    ctest --test-dir build --output-on-failure
    ;;
reconfigure)
    cmake -G Ninja -B build
    ;;
*)
    echo "usage: tools/dev/sim.sh build|run|run-app|watch|watch-app|test|reconfigure [app]" >&2
    exit 2
    ;;
esac
