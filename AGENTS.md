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

<!-- dyad:begin -->
## Dyad

Dyad is a local project task ledger using MCP contract v2.
V2 no longer exposes create_tasks, update_tasks, delete_tasks, complete_tasks, or get_records; use the single-record tools instead.
1. Use `search` for prior decisions and open questions.
   For lists, use the narrowest lifecycle filters: `list_tasks` with statuses for active work (unassigned, in_progress, awaiting_review, blocked) or status for one state; completed tasks require status=done. Results put non-done and newer tasks first. List pages default to 10 (max 100); follow next_cursor only when more results are needed.
   Use `list_decisions` with status=accepted for current guidance or status=proposed to review pending ADRs; results order accepted, proposed, rejected, superseded, newest first within each status. Use `list_questions` with status=open for unresolved questions; unfiltered results put open before resolved, and open questions sort critical to low priority, newest first within priority. Use `list_releases` with status=planned for upcoming milestones, and `list_attachments` with include_superseded=true only for revision history.
2. Use `start_task` with a stable request_id to claim work and receive its execution context. Claims are advisory; set takeover=true to replace another claimant. Explicit task decision references appear with their effective decisions in the bundle; use `search` or `list_decisions` to find others. Use `get_task_execution_bundle` to refresh context.
3. Record meaningful tasks with acceptance criteria. Create additional tasks only for independent ownership, persistent visibility, or a separate completion contract; use parent relationships when helpful. Keep implementation steps in your own plan. Load the `dyad-planning` and `dyad-migration` skills when applicable.
4. Use `raise_open_question` for ambiguity and `update_task_status` to block work when an answer is required.
5. Use `record_decision` with a stable request_id for consequential architectural decisions and supersede stale constraints when appropriate. Routine implementation choices and deferrals need no ADR; use task summaries for remaining work.
6. Use `attach_file` for evidence and `get_attachment` to read it.
7. Use `update_task_status` to report progress. Once every acceptance criterion is satisfied, use `complete_task` with a stable request_id and a summary naming decisions, verification, and deferred scope.
<!-- dyad:end -->
