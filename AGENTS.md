# Repository Guidelines

## Project Structure & Module Organization

This project is a desktop RDR 2 mod manager using C++20, Qt 6 Quick, and QML. `src/app/` contains the visual shell, reusable controls, theme tokens, and C++ entry point. `assets/fonts/` contains the embedded display font and license. Read `PRODUCT.md` for scope and `DESIGN.md` for implemented visual guidance.

Introduce backend modules under `src/` and persistent automated checks under `tests/` when needed. See `ARCH.md` for the source layout.

## Build, Test, and Development Commands

Use C++20 with Qt 6 Quick and QML. Compile the application as one executable into this repository's `bin/` directory, including on multi-configuration builds. Embed application QML and bundled assets in the executable. Dynamically linked Qt libraries are allowed; a fully static or self-contained distribution is not required. Keep intermediate build files in `build/` and exclude both generated directories from version control.

Run `mise install`, then `mise run build` or `mise run run`. Alternatively, use `cmake --preset dev` and `cmake --build --preset dev`. The executable is `bin/rdr2-mod-manager` (`.exe` on Windows). Qt 6.8+ and a compatible system compiler are required separately.

Use `mise run check` before submitting changes: it builds, runs clang-tidy and qmllint, and checks formatting without editing source. `mise run lint:cpp` and `mise run lint:qml` run individual linters; `mise run capture` generates review screenshots. Update the README when visitor-facing setup or usage changes; keep implementation details in developer documentation. CMake helper scripts live in `cmake/`.

## Coding Style & Naming Conventions

Use four spaces, PascalCase types/QML files, and camelCase functions/properties. Apply formatting with `mise run format`; check it with `mise run format:check`. Follow `.clang-format` and `.clang-tidy`, and keep authored C++ in `APP_CPP_SOURCES` for analysis. Deprecated API use fails compilation. Reuse `Theme.qml` and `ActionButton.qml` for visual consistency.

### QML component boundaries

Extract a QML component around a cohesive UI feature or isolated state, or when declarations are duplicated and differ only by text or content. Keep the controls and content that make a feature work together in its component, including stateless controls that launch or operate the feature. Keep state at the nearest common parent when sibling components interact through it. Pass shared state into components through properties and report actions through signals. Put reusable components in `src/app/components/` and page-specific components in `src/app/pages/<page>/components/`.

## Testing Guidelines

No coverage threshold is established. Use `mise run capture` or the `--capture <directory>` option with Qt's offscreen software renderer for visual checks. Verify interactions and both full and compact desktop layouts. Keep sample data clearly labeled; preview controls must not modify game files. Add behavior-focused tests when implementing the backend.

## Commit & Pull Request Guidelines

Git history is unavailable in this workspace, so no existing commit convention can be verified. Use concise, imperative commit subjects, such as `Add mod directory validation`.

Pull requests should explain the change, link relevant issues, and report validation performed or why it was unavailable. Include screenshots for user-visible interface changes. Keep credentials, local configuration, and generated files out of contributions.
