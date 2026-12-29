# Architecture

Satchel is a Qt Quick desktop application. QML owns presentation, navigation, and user interaction. C++ feature modules own filesystem access, integration logic, persistence, downloads, archive handling, and file transactions.

## Feature-based source layout

```text
src/app/
  Main.qml, main.cpp       Application shell and composition root
  Theme.qml                Shared visual tokens
  components/              ActionButton, Sidebar, shared text/field/tag/rule
                            controls, game setup, and unsaved-edit dialog
  pages/
    InventoryPage.qml      Inventory layout, search/filter, compact detail,
                            and active-tab state
    inventory/components/  Mod item tile, Overview, Configuration, and Logs
    DependenciesPage.qml   Dependency workflow and install coordination
    dependencies/components/
                            Ultimate ASI Loader, OptiScaler, ScriptHook V2, LML,
                            shared card layout
  game/                    Game discovery, setup, validation, and related settings
  dependencies/            Dependency detection, installation, and file operations
```

Feature code belongs in its feature directory, even when a C++ class is exposed to QML. Keep only application-wide composition and genuinely shared UI pieces in `src/app/`; reusable QML controls belong in `src/app/components/`, and page-specific controls belong in `src/app/pages/<page>/components/`. Avoid flat, cross-feature collections of backend files. `main.cpp` includes each feature's public QML-facing type from its feature folder.

Persistence is split by purpose. `storage/` is the explicit common module for the shared SQLite connection, schema, legacy migration, and OS keychain access; feature stores (`mods/ModCatalogStore`, `dependencies/DependencyScanStore`, `nexus/DownloadLibraryStore`) own their tables through an injected `AppDatabase&`. User preferences stay in QSettings (`satchel.ini`) via `game/AppSettings`, except the Nexus API key, which is stored in the OS keychain through `storage/SecretStore`.

QML component boundaries follow a simple rule: extract a component when it owns isolated state, or when declarations are duplicated and differ only by text or content. Keep state at the nearest common parent when sibling components interact through it. Pass shared state through properties and report actions through signals. `Main.qml` owns app-wide navigation, selected game, and mod selection state; page roots own state coordinated across their page; isolated editors, dialogs, filters, and controls own their local state.

## Module ownership

### `game/`

- `GameSetup` is the QML-facing coordinator. Keep its invokable surface small; delegate implementation to feature services.
- `GameLocator` owns platform-aware Steam discovery and game-folder validation.
- `AppSettings` owns QSettings persistence for preferences only: the selected
  game path and setup flag, the archive cleanup mode, and the per-game non-Steam
  launch configuration. The Nexus API key is stored in the OS keychain through
  `SecretStore` (never in `satchel.ini`). `AppSettings::defaultFilePath()`
  resolves `satchel.ini` under `AppConfigLocation` (never beside the executable,
  which is read-only inside an AppImage mount) and copies a legacy beside-executable
  file there on first use; `AppSettings::defaultDatabaseFilePath()` resolves
  `satchel.sqlite` in the same folder.

### `storage/`

- `SecretStore` is the credential-store boundary. `KeychainSecretStore` uses
  QtKeychain (`QKeychain`) with the `Satchel` service and never enables its
  plaintext fallback; missing backends and keychain errors are reported to the
  caller. Tests inject a fake store.
- `AppDatabase` owns the single SQLite connection (`QSqlDatabase` with the
  `QSQLITE` driver), enables WAL, `busy_timeout`, `synchronous=NORMAL`, and
  foreign keys, and creates/migrates the schema using `PRAGMA user_version`.
- `LegacyIniMigration` runs once at startup: it backs up `satchel.ini` to
  `satchel.ini.pre-sqlite.bak`, imports only data keys (`Mods/*`,
  `Dependencies/*`, `Downloads/library`) into SQLite in one transaction, moves a
  legacy `Nexus/apiKey` into the OS keychain, and strips those keys after
  commit. Preferences remain untouched. Re-running is a no-op, and failures
  leave the legacy ini intact (a failed keychain write keeps `Nexus/apiKey` in
  the ini and reports the error).
- Data keys are normalized into indexed tables (`mods`, `mod_components`,
  `mod_members`, `mod_files`, `mod_overrides`, `imported_mods`, `presets`,
  `preset_mods`, `safe_mode_snapshots`, `dependency_scans`,
  `dependency_evidence`, `dependency_installs`, `download_entries`). Full
  `payload_json` columns preserve QML-facing record fidelity while indexed
  columns (`search_text`, types, states, paths, game path) support querying.

### `dependencies/`

- `DependencyController` owns the selected dependency scan and reports errors. `DependencyScanStore` persists the scan cache and recorded installed OptiScaler version in SQLite through an injected `AppDatabase&`. Game setup does not own dependency state.
- `DependencyScanner` reads known game-folder files and returns detection plus evidence. It must not install, modify, or remove game files.
- `DependencyInstaller` coordinates dependency installation. Download (`OptiScalerReleaseDownloader`, `UltimateAsiLoaderDownloader`), archive extraction, package layout, and replacement transactions remain focused helpers in this feature. ScriptHook archive installs preserve an existing root `dinput8.dll` so Ultimate ASI Loader is not replaced by ScriptHook's bundled ASI loader. Extraction and file transactions run through Qt Concurrent; backend busy state prevents overlapping operations and inputs are captured before dispatch. Closing the application waits for an active transaction to finish.
- `FileTransaction` returns success, backup location, and recovery status. Rollback failures must be reported as requiring manual recovery. Injectable file operations allow deterministic failure tests.
- Keep detected presence, installation performed by Satchel, and runtime compatibility as separate facts. A scan does not prove a dependency loads successfully.

### `mods/`

- `ModController` is the QML-facing facade and coordinates scan state, inventory edits, and operation results. Keep its QML properties, invokables, and signals stable when changing internal collaborators.
- `ModPackageService` owns package staging, layout analysis, previews, destination mapping, and install operations. `ModDeletionService` owns deletion validation and filesystem transactions. `ModCatalogStore` owns SQLite-backed scan-cache persistence, presets, safe-mode snapshots, imported metadata/override merging, and the indexed `matchingModKeys` text/type/state query. `ModController` exposes `filteredMods` and `setModFilters` so the inventory list filters through SQL instead of QML-side loops.
- `FomodInstaller` is a focused, QML-free parser/evaluator for `fomod/moduleconfig.xml` (steps, groups, plugins, flags, dependencies, conditional files); `ModPackageService` owns staged-package detection, selection state, and resolving FOMOD entries to destinations.
- `PluginService` owns Plugin-type mod behavior: target-root resolution, target file listing for destination trees, mapping validation and expansion, applying mappings with backups, reverting a target, and migrating plugin mappings/backups on package updates. Mapping actions are auto-detected at apply time: an existing destination is backed up and replaced, a missing one is added. Plugin payloads live under the app-data `plugins` folder, not the game folder, and applied state is stored in the imported plugin record (persisted with the per-game catalog). `ModController` exposes plugin target files, target, mapping, apply, and revert invokables; `importPackage` accepts install-time `pluginTargets`/`pluginMappings` metadata and applies them after adding the plugin. It enriches mod records with `pluginTargetRoot` and `modifiedByPlugins`; `ModPackageService` only stores the payload when the import target is `PLUGIN`. QML uses shared `ModTargetSelector` (searchable, Show more below) and `PluginMappingEditor` (draggable source tiles, destination tree drop areas, per-target detection and Copies hints) in both install review and `PluginWorkspace`.
- Keep asynchronous UI state and catalog updates in the facade; pass explicit inputs and value results to the package and deletion services.

## Cross-feature rules

- QML presents backend results and gathers input; it does not traverse game files or parse persistent settings.
- Feature modules should not reach into another feature's implementation files. Share a narrow interface or move a genuinely shared concept to an explicit common module only when there is a concrete second consumer.
- Prefer explicit inputs and outputs and deterministic services. Avoid generic utility buckets and oversized coordinators.
- Put platform-specific behavior inside the owning feature, with a focused helper when it grows beyond a small conditional.
- Register authored C++ sources and headers in `APP_CPP_SOURCES` for building and static analysis. Keep resources and QML registration in their existing CMake sections.

## Adding features

Create `src/app/<feature>/` when adding a user-facing capability with its own domain behavior or persistence. Organize internals by responsibility once there are multiple cooperating implementation files; do not create folders solely to mirror class names. Keep page QML in `pages/` and shared presentational components at app scope only when multiple features use them.

Add persistent behavior-focused checks under `tests/` when backend behavior becomes substantial. Prefer temporary filesystem fixtures and injectable paths over dependence on the developer's installed game or Steam libraries. Backend tests live under `tests/` and run through CTest.

## Dependency scan contract

OptiScaler is detected through `OptiScaler.ini`. LML requires both `lml/` and `vfs.asi`; `lml.ini` is optional evidence. ScriptHook is detected through `ScriptHookRDR2.dll`; `ScriptHookConfig.ini` is optional evidence. The `dinput8.dll` ASI loader slot is detected through `dinput8.dll` without identifying which loader provided it. Results are cached in SQLite (`dependency_scans` / `dependency_evidence`) for the selected game path, reused on later launches, and refreshed through the Dependencies page. The recorded OptiScaler release version lives in `dependency_installs`. A scan for one game path must never be reused for another.

## Documentation and style

Update `README.md` when visitor-facing setup or usage changes. Keep module boundaries here, product scope in `PRODUCT.md`, and visual guidance in `DESIGN.md` and `.impeccable/surfaces/`. Use four-space indentation and the repository format/build tasks. Build/output requirements are in `AGENTS.md`.

Third-party license files under `assets/licenses/<component>/` are embedded and listed in About. The Qt LGPL 3 and GPL 3 texts and libarchive notices are baseline material, not a complete distribution inventory; release packaging must review the actual Qt modules, plugins, transitive dependencies, notices, and applicable obligations. The libarchive notices came from the installed Arch package.

### `conflicts/`

- `ConflictScanner` coordinates read-only static resource analysis and returns typed results. Discovery, manifest parsing, resource resolution, and classification are focused helpers. `ConflictController` exposes session-only results to QML, runs scans off the UI thread, and discards results when the selected game folder changes.
- `mods/LmlCatalog` is the narrow shared read-only interface for LML registration state and order; the inventory facade retains ownership of UI state and edits.
- The `--scan-conflicts` developer entry point uses the same service without starting QML. See `docs/conflict-scanner.md` for supported behavior and limitations.

### `diagnostics/`

- `ExceptionReporter` coordinates offline artifact collection, a value snapshot of the public conflict scan, and evidence-based correlation. Collectors and JSON serialization are independent of QML. Run collection off the UI thread.
- `ExceptionReporterController` exposes session-only collection state to QML. The Exception Reporter page gathers local logs and crash artifacts for review and JSON export; it does not upload reports.
- The `--diagnostic-report` developer entry point provides local JSON export. See `docs/exception-reporter.md` for supported inputs and limitations.
