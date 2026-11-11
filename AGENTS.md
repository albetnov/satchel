# Repository Guidelines

## Project Structure & Module Organization

This project is a desktop RDR 2 mod manager using C++20, Qt 6 Quick, and QML. `src/app/` contains the visual shell, reusable controls, theme tokens, and C++ entry point. `assets/fonts/` contains the embedded display font and license. Read `PRODUCT.md` for scope and `DESIGN.md` for implemented visual guidance.

Introduce backend modules under `src/` and persistent automated checks under `tests/` when needed. Keep the actual layout documented in `README.md`.

## Build, Test, and Development Commands

Use C++20 with Qt 6 Quick and QML. Compile the application as one executable into this repository's `bin/` directory, including on multi-configuration builds. Embed application QML and bundled assets in the executable. Dynamically linked Qt libraries are allowed; a fully static or self-contained distribution is not required. Keep intermediate build files in `build/` and exclude both generated directories from version control.

Run `mise install`, then `mise run build` or `mise run run`. Alternatively, use `cmake --preset dev` and `cmake --build --preset dev`. The executable is `bin/rdr2-mod-manager` (`.exe` on Windows). Qt 6.8+ and a compatible system compiler are required separately.

When adding the build system, document exact commands for dependency setup, local builds, application launch, and tests in `README.md`. Include required toolchain and framework versions. Keep generated build output in a dedicated directory such as `build/`, and exclude it from version control.

## Coding Style & Naming Conventions

Use four spaces, PascalCase types/QML files, and camelCase functions/properties. Format C++ using `.clang-format`; use Qt's `qmlformat` for QML. Reuse `Theme.qml` and `ActionButton.qml` for consistent colors and control states.

## Testing Guidelines

No production backend test suite or coverage threshold is established. Use the `--capture <directory>` option with Qt's offscreen software renderer for visual checks, as documented in `README.md`. Verify interactions and both full and compact desktop layouts. Keep sample data clearly labeled; preview controls must not modify game files. Add behavior-focused tests when implementing the backend.

## Commit & Pull Request Guidelines

Git history is unavailable in this workspace, so no existing commit convention can be verified. Use concise, imperative commit subjects, such as `Add mod directory validation`.

Pull requests should explain the change, link relevant issues, and report validation performed or why it was unavailable. Include screenshots for user-visible interface changes. Keep credentials, local configuration, and generated files out of contributions.
