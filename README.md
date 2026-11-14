# Satchel — RDR 2 Mod Manager

Satchel is a Qt Quick desktop app for managing a Red Dead Redemption 2 mod
collection on Linux (including Steam/Proton) and Windows. It detects ASI and LML
mods, lets you enable or disable them, filter the inventory, and review
associated INI and log files. Add Mod imports a folder or `.zip`, `.7z`, or
`.rar` archive as one grouped entry, preserving package paths, detecting an
outer `lml/` folder as an LML package, and backing up replaced files. LML state
is read from `lml/mods.xml`; ASI state uses a reversible `.asi.disabled`
filename. The suggested mod name comes from the `.asi` filename or the folder
inside `lml/`. Ambiguous archives let you select a nested folder and rerun
detection. Inventory mod names can be customized and reset to their detected
names without changing installed files. It also provides setup for
OptiScaler, ScriptHook V2, and Lenny’s Mod Loader. Dependency installs back up
files before replacing them.

Backups are stored under Satchel's local application data directory: typically
`~/.local/share/Satchel/backups/` on Linux and `%LOCALAPPDATA%/Satchel/backups/`
on Windows. Backups created by older versions remain in the previous
`Rdr2ModManager/Satchel/backups/` directory.

## Development setup

Install Qt 6.8 or newer with Qt Quick, Quick Controls, Dialogs, Network, XML,
and Concurrent, plus a C++20 compiler, CMake, Ninja, LibArchive, and the tools
in `mise.toml`.
Python 3 is also required for the C++ lint task.

```sh
mise install
mise run run
```

To build without launching:

```sh
mise run build
```

The executable is written to `bin/`; intermediate build files go in `build/`.
QML and bundled visual assets are embedded in the executable. Qt and other
runtime libraries are provided by the host system.

## Common tasks

| Command | Purpose |
| --- | --- |
| `mise run run` | Build and launch Satchel. |
| `mise run build` | Build the desktop app. |
| `mise run check` | Build, run linters and behavior checks, and check formatting. |
| `mise run lint:cpp:full` | Run C++ lint without using cached results. |
| `mise run format` | Format C++ and QML sources. |
| `mise run capture` | Capture app screens for visual review. |

Run `mise tasks` to see all available commands. `mise run check` validates
without rewriting source files.
The C++ lint task runs up to four files in parallel and caches successful results
under `build/dev/clang-tidy/`. It invalidates results when compiler-reported
dependencies, compile commands, or the linter change. Dependency discovery is
currently supported for GCC and Clang on Unix; on Windows, or if discovery
fails, the affected source is checked each time. Use `lint:cpp:full` for a fresh
analysis of all application sources.

## Project guidance

- `AGENTS.md` contains repository and coding guidelines.
- `ARCH.md` describes the source layout and component boundaries.
- `PRODUCT.md` and `DESIGN.md` describe product scope and visual direction.

The QML app shell is in `src/app/Main.qml`. Shared QML components live in
`src/app/components/`; page components live under
`src/app/pages/<page>/components/`.
