# Satchel — RDR 2 Mod Manager

Satchel is a Qt Quick desktop app for managing a Red Dead Redemption 2 mod
collection on Linux (including Steam/Proton) and Windows. It detects ASI and LML
mods, lets you enable or disable them, filter the inventory, and review
associated INI and log files.

Backups are stored in `~/.local/share/Satchel/backups/` on Linux and
`%LOCALAPPDATA%/Satchel/backups/` on Windows.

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

The executable is written to `bin/`.

## Common tasks

| Command | Purpose |
| --- | --- |
| `mise run run` | Build and launch Satchel. |
| `mise run build` | Build the desktop app. |
| `mise run check` | Build, run linters and behavior checks, and check formatting. |
| `mise run test:asan` | Run backend tests with AddressSanitizer (GCC or Clang). |
| `mise run format` | Format C++ and QML sources. |

Run `mise tasks` to see all available development commands.

## License

Satchel is available under the [MIT License](LICENSE). Third-party license notices are
available in the app's About page.
