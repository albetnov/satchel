# Satchel — RDR 2 Mod Manager

A Qt 6 Quick desktop application for Linux with Steam/Proton and Windows.

The inventory detects ASI plugins and LML folders in the selected game folder.
Configuration and log associations are filename inferences and can be reassigned
to another scanned root-level `.ini` or `.log` file. The UTF-8 INI editor accepts
files up to 2 MiB, preserves unmodified lines, and writes only when **Save
changes** is pressed. Logs are read-only; the viewer limits display to the last
1 MiB and can open the original.
The Dependencies page can fetch the latest OptiScaler release from GitHub,
and install OptiScaler, ScriptHookRDR2.dll, and LML from selected archives. The
ScriptHook and LML archives are obtained through their official pages. Existing
files are backed up before replacement. Extraction and replacement run off the
GUI thread; the install target is captured when the operation starts. Failed
installs attempt rollback and report when manual recovery is required. Satchel does not yet scan mods or verify
that an installed dependency loads successfully. On first launch, Satchel checks
Steam library locations for the game and asks you to confirm the detected folder
or choose one manually. It remembers the validated folder in the readable
`satchel.ini` file beside the executable.

After confirming a game folder, Satchel scans for supported dependencies and
mods. It caches both scans in `satchel.ini`; **Rescan** refreshes mods and
dependencies together. Mod detection includes root-level `.asi` files except
`vfs.asi`, followed by immediate mod folders under `lml/`. Root-level `.ini` and
`.log` files with matching base names are suggested as associations. Manual
associations are saved with the game folder's cache. All detected entries and
file links are inferred from paths; Satchel does not verify runtime behavior or
file ownership.

## Development setup

Use C++20, Qt 6.8 or newer with Quick, Quick Controls 2, Qt Quick Dialogs, Concurrent, and
LibArchive development files, plus the tool versions in `mise.toml`. This preview was built on CachyOS with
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
to `bin/`, including multi-configuration builds. QML, the application icon, and
the display font are embedded in the executable. Qt and LibArchive libraries,
standard Qt QML modules, and platform plugins remain dynamically provided by
the host installation. This is not a fully self-contained deployment package.

On a CachyOS/Arch machine missing development dependencies:

```sh
sudo pacman -Syu --needed base-devel qt6-base qt6-declarative qt6-wayland libarchive
```

## Development tasks

Mise is the command entry point; CMake and Ninja handle compilation. Run
`mise tasks` to discover the commands.

| Command | Purpose |
| --- | --- |
| `mise run configure` | Generate the development build and compilation database. |
| `mise run build` | Configure and compile the executable into `bin/`. |
| `mise run run` | Build and launch the app using the platform's executable path. |
| `mise run lint:cpp` | Build, then analyze application C++ with clang-tidy. |
| `mise run lint:qml` | Build, then check QML types, bindings, and deprecated features. |
| `mise run lint` | Run both linters in sequence. |
| `mise run format` | Rewrite application C++ and QML using their formatters. |
| `mise run format:check` | Report formatting differences without changing source. |
| `mise run test` | Build and run backend behavior tests. |
| `mise run check` | Build, run both linters and backend tests, and check formatting. |
| `mise run capture` | Build and capture the sample screens with an offscreen renderer. |

Use `mise run check` before submitting changes. It stops on failures and does
not reformat source. The check task includes build, static analysis, and backend behavior tests. Aggregate tasks execute checks sequentially so multiple Ninja
processes do not compete over the same build directory.

Clang-tidy and clang-format must be available on `PATH`; qmlformat comes from
the detected Qt SDK. They are host dependencies, not downloaded by these tasks.
On CachyOS/Arch, install the `clang` package if the Clang tools are missing.
Qt locates its own formatter, so `/usr/lib/qt6/bin` need not be on `PATH`.

The application enables compiler warnings and treats deprecated API use as a
build error. `.clang-tidy` enables analyzer, bug-prone, performance, and selected
modernization checks, with reported findings treated as errors. Only authored
C++ listed in `APP_CPP_SOURCES` is analyzed; generated Qt sources stay excluded.
Formatting covers `.cpp`, `.h`, `.hpp`, and `.qml` files recursively under `src/`.
The GCC compilation database is retained; an analysis-only copy omits the
Qt kit's GCC-only `-mno-direct-extern-access` flag when running Clang.

## Review the shell

- Search and filter detected ASI and LML entries, then select a mod.
- Explore Overview, Configuration, and Logs for detected mods.
- Edit recognized INI settings in sectioned form or raw text, then Save or Revert. The form
  recognizes only `[group]` headers and `key=value` lines inside a group; comment lines and
  other syntax remain available in raw text and are omitted from the form.
  Comments and unrecognized lines are preserved. External changes are detected
  before saving, and unsaved edits require a choice before switching mods.
- Search associated logs in the read-only viewer; large files show their last
  1 MiB, with an action to open the full original.
- Drag the inventory divider at wide sizes. Below 1120 px, use the list and Back navigation.
- Review inferred INI/log links and use **Change** or **Associate** to select a scanned root-level file. **Reset** restores filename inference.
- Open Dependencies to fetch the latest OptiScaler release or install downloaded
  ScriptHook/LML archives. Satchel writes only to the selected game directory and
  keeps replaced files in its application data backup folder.
- Choose the game folder, then install OptiScaler directly or open the official
  ScriptHook/LML page, download an archive, and select it in Satchel. OptiScaler
  defaults to the Vulkan loader; choose DirectX when that is the game's API.

Generate deterministic render captures without a running desktop session:

```sh
mise run capture
```

Captures cover configuration, logs, dependencies, overview, compact layout,
and an empty search result. They are local review artifacts, not application assets.
Backend behavior tests cover file replacement, rollback failures, unsafe destinations,
asynchronous installation, overlapping install requests, and dependency scan
cache isolation. Run them with
`ctest --test-dir build/dev --output-on-failure` after building. Qt Test is
required when `BUILD_TESTING` is enabled (the default); use
`-DBUILD_TESTING=OFF` for an application-only build.

## Source layout and style

`src/app/main.cpp` boots Qt and supports review captures. The `src/app/game/`
feature owns game discovery, path validation, setup coordination, and related
settings. `src/app/dependencies/` owns dependency scanning and installation
helpers; `src/app/dependencies/DependencyInstaller` coordinates installs on a worker,
exposing busy state and completion to QML. `DependencyController` owns dependency
scan state, with `DependencyScanStore` persisting its cache. `src/app/Main.qml`
contains first-run setup and the app shell; `src/app/pages/InventoryPage.qml`
contains the detected inventory, inferred file links, INI editor, and log viewer;
`src/app/pages/DependenciesPage.qml` owns the dependency workflow UI. `Theme.qml`
and `ActionButton.qml` hold shared visual styles.
`src/app/mods/` detects ASI plugins and LML folders, infers file associations,
and persists scan results and manual associations in `satchel.ini`.
`ModFileController` loads associated INIs and logs, protects unsaved edits, and
performs explicit atomic INI saves.
`assets/fonts/` includes the embedded Fira Sans Condensed font and its SIL Open
Font License.

Use four-space indentation. Run `mise run format` to apply formatting and
`mise run check` to validate changes. The underlying CMake targets remain
available for development environments without mise.
See `PRODUCT.md`, `DESIGN.md`, and `.impeccable/surfaces/main-application.md`
for product and visual guidance. Module boundaries are documented in `ARCH.md`;
build/output requirements live in `AGENTS.md`.
