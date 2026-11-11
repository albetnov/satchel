# RDR 2 Mod Manager

A Qt 6 Quick desktop application for Linux with Steam/Proton and Windows.

The current implementation is an **interactive visual preview**. All mods, settings,
file associations, and logs are fictional. Dependency installation is simulated.
The folder picker changes the displayed path only. No game files are scanned,
downloaded, installed, or modified.

## Development setup

Use C++20, Qt 6.8 or newer with Quick, Quick Controls 2, and Qt Quick Dialogs,
and the tool versions in `mise.toml`. This preview was built on CachyOS with
GCC 16.2.1 and Qt 6.12.0. The Windows build has not been verified yet.

```sh
mise install
mise run build
./bin/rdr2-mod-manager
```

Alternatively, from a shell with CMake and Ninja available:

```sh
cmake --preset dev
cmake --build --preset dev
./bin/rdr2-mod-manager
```

On Windows, run `bin/rdr2-mod-manager.exe` from a shell configured for your Qt
SDK and its matching compiler. Set `CMAKE_PREFIX_PATH` to the Qt kit if CMake
cannot find it. Building on Linux does not produce a Windows executable.

CMake writes intermediate files to `build/dev/` and the application executable
to `bin/`, including multi-configuration builds. QML and the display font are
embedded in the executable. Qt libraries, standard Qt QML modules, and platform
plugins remain dynamically provided by the host Qt installation. This is not a
fully self-contained deployment package.

On a CachyOS/Arch machine missing development dependencies:

```sh
sudo pacman -Syu --needed base-devel qt6-base qt6-declarative qt6-wayland
```

## Review the shell

- Search and filter the sample mod inventory, then select a mod.
- Explore Overview, Configuration, and Logs. Some samples have no INI or log.
- Edit sample values, Save or Revert, and switch between form and raw text.
  Four fictional settings share one in-memory draft; this is not a general INI parser.
  Selecting another mod resets the sample settings; unsaved changes require confirmation.
- Drag the inventory divider at wide sizes. Below 1120 px, use the list and Back navigation.
- Open Dependencies and use Preview install to see simulated progress.

Generate deterministic render captures without a running desktop session:

```sh
QT_QPA_PLATFORM=offscreen QT_QUICK_BACKEND=software \
  ./bin/rdr2-mod-manager --capture .impeccable/review
```

Captures cover configuration, logs, dependencies, overview, compact layout,
and an empty search result. They are local review artifacts, not application assets.
There is no production backend test suite yet.

## Source layout and style

`src/app/main.cpp` boots Qt and supports review captures. `Main.qml` contains the
preview shell and in-memory fixtures. `Theme.qml` holds shared visual tokens;
`ActionButton.qml` holds button states. `assets/fonts/` includes the embedded
Fira Sans Condensed font and its SIL Open Font License.

Use four-space indentation. Format C++ with `clang-format -i src/app/main.cpp`
and QML with `qmlformat -i src/app/*.qml` (on Arch: `/usr/lib/qt6/bin/qmlformat`).
After configuring, lint QML with `cmake --build build/dev --target all_qmllint`.
See `PRODUCT.md`, `DESIGN.md`, and `.impeccable/surfaces/main-application.md`
for product and visual guidance. Build/output requirements live in `AGENTS.md`.
