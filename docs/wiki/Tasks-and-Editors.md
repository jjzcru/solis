# Tasks and Editors

## The task scripts

Everything you'd run while working lives in three zsh scripts, so the terminal, VS Code and Zed all do exactly the same thing:

```sh
tools/dev/setup.sh [--no-idf]
tools/dev/sim.sh build | run [app] | run-app [app] | watch [app] | watch-app [app] | test | reconfigure
tools/dev/fw.sh  build | flash | monitor | flash-monitor | serve
```

`setup.sh` installs whatever is missing and builds and tests everything once; see [Getting Started](Getting-Started.md).

| Command | Does |
| --- | --- |
| `sim.sh build` | Configures the root CMake build if needed, then builds the simulator and tests |
| `sim.sh run [app]` | Builds and opens the simulator, optionally inside an app (`face`, `counter`, `about`) |
| `sim.sh run-app` | The same, asking which app in the terminal |
| `sim.sh watch [app]` / `watch-app` | [Hot reload](Hot-Reload.md): the window stays open and `ui/` swaps in on every save. Stopping the script closes the window; closing the window stops the script |
| `sim.sh test` | Builds and runs the tests (`ctest`) |
| `sim.sh reconfigure` | Reruns CMake |
| `fw.sh build` | Builds the firmware |
| `fw.sh flash` / `monitor` / `flash-monitor` | Flashes the board, shows its logs, or both |
| `fw.sh serve` | Builds the firmware and offers it to the watch over Wi-Fi ([Updates](Updates.md)) |

The scripts:

- run under zsh whatever shell starts them (they work from Nushell),
- put Homebrew's arm64 tools first on the PATH,
- set up ESP-IDF themselves from `$IDF_PATH` (default `~/esp/esp-idf`), with Homebrew's Python 3.12 first,
- find the board's port, and say so if there's no board or a monitor is holding it.

Everything they need is in the repository, so a fresh clone works on any Apple Silicon Mac set up as in [Getting Started](Getting-Started.md).

## VS Code

Open the repository root. Shared configuration is in `.vscode/` (only `settings.json`, `tasks.json`, `launch.json`, `c_cpp_properties.json` and `extensions.json` are tracked; anything else VS Code writes there is ignored).

- **Extensions:** VS Code offers C/C++ and CMake Tools (`extensions.json`). CMake Tools builds the root `CMakeLists.txt` into `build/`, using Homebrew's cmake.
- **Tasks** (`Tasks: Run Task`, or `Cmd+Shift+B` to build): each calls a script, and each forces `/bin/zsh`. `run app…` and `watch app…` offer a pick-list of apps.
- **Debug** (F5): `Simulator`, `Simulator: open app…` and `UI tests`, with the C/C++ extension's lldb. Each builds first. Breakpoints in `ui/` work.
- **IntelliSense:** `C/C++: Select a Configuration` switches between `Simulator` and `Firmware`, each reading its build's `compile_commands.json`.

## Zed

Open the repository root. Configuration is in `.zed/`.

- **Tasks** (`task: spawn`): the same list as VS Code, from `.zed/tasks.json`, each with `/bin/zsh` as its shell. Zed has no pick-list for inputs, so `run app…` and `watch app…` ask in the terminal.
- **Debug** (`debugger: start`): `.zed/debug.json` has the simulator (plain, in Face, in Counter) and the UI and Face tests, with CodeLLDB. Each builds first.
- **Code intelligence** is clangd:
  - For `ui/` and `simulator/`, clangd finds `build/compile_commands.json` on its own.
  - For `firmware/`, `firmware/.clangd` removes the ESP32 compiler's GCC-only flags (`-mlongcalls` and others) that clang rejects, and `.zed/settings.json` starts clangd with `--query-driver=**/xtensa-esp32s3-elf-gcc`, so it asks that compiler where its headers are. Build the firmware once first so `firmware/build/compile_commands.json` exists.

`firmware/.clangd` also helps any other clangd-based editor; `--query-driver` then has to be added to that editor's clangd arguments.

## From a terminal

The scripts are the terminal interface too. To use ESP-IDF directly (`idf.py menuconfig`, `esptool.py`), set it up in zsh:

```sh
export PATH="/opt/homebrew/opt/python@3.12/libexec/bin:$PATH"
. ~/esp/esp-idf/export.sh
```

ESP-IDF's `export.sh` doesn't support Nushell, and it fails if macOS's Python 3.9 comes first (see [Troubleshooting](Troubleshooting.md)).
