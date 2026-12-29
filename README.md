# Satchel — RDR 2 Mod Manager

Qt Quick desktop app for managing Red Dead Redemption 2 mods (ASI and LML) on Linux (Steam/Proton and non-Steam via UMU) and Windows. Supports enable/disable toggles, filtering, INI/log inspection, backups, Nexus downloads, conflict scanning, and local crash-report review.

## Launching

- **Steam:** Click **Run** in the game header.
- **Non-Steam:** **Run options → Non-Steam launch…**
  - **Windows:** Launches the executable directly.
  - **Linux:** Requires [UMU Launcher](https://github.com/Open-Wine-Components/umu-launcher) (`umu-run`). Satchel checks for it before enabling setup, then uses UMU's default Proton and a per-game prefix. You can adjust Proton, prefix, args, and working directory in the setup dialog. If missing, install it via your distro and hit **Check again**.
- **Safe Mode:** Disables enabled ASI/LML mods until you **Restore saved mod states**.
- **Crash & exit monitoring:** Satchel watches the process, though an exit isn't necessarily a crash. It flags a report prompt (and recommends Safe Mode) on a Windows exception exit code, new game dump, Proton crash report, or possible unhandled exception in a fresh Proton log. Proton log hits can come from helpers, dump stack traces aren't decoded, and without evidence it just says the game closed. Use **Options → Stop waiting for RDR 2** to drop monitoring without killing Steam.
- **Proton logs & crash dumps:** Add `PROTON_LOG=1 %command%` to Steam launch options (also viewable from the footer after exit). For crash reports, add `PROTON_CRASH_REPORT_DIR=/path/to/crash-reports`; Satchel picks up new files from the session, and Proton won't clean the folder for you.

Backups live in `~/.local/share/Satchel/backups/` (Linux) and `%LOCALAPPDATA%/Satchel/backups/` (Windows). Logs are written to `satchel.log` in the same app-data folder (`~/.local/share/Satchel/` on Linux, `%LOCALAPPDATA%/Satchel/` on Windows). Windows builds are GUI-subsystem apps, so PowerShell returns immediately; run `satchel.exe --console` to attach to the parent console for stderr output.

## Adding Mods

- **Local files:** **Inventory → Add mod** accepts folders, `.zip`, `.7z`, and `.rar`. Everything is included by default except `.md`, `.pdf`, and root-level `.txt` or extensionless files; nested `.txt` and extensionless files stay included so config files are not dropped. Use the destination tree toggles/filters or **View source tree** to inspect docs. Existing files are backed up before replacement.
- **FOMOD:** `fomod/moduleconfig.xml` installers open in the review dialog. Missing dependencies warn without blocking selection; malformed configs fall back to manual review.
- **Plugins (`Plugin · map into other mods`):** Stored in Satchel's `plugins` app-data folder rather than the game root. Pick target mods, drag source entries onto the target destination tree, and apply. Copies to multiple targets/destinations are marked **Copies**; affected entries get a **PLUGIN** badge, and target Overviews list them under **Modified by plugins**.
  - Editing/updating a plugin keeps mappings and backups and re-applies changes.
  - Reverting restores replaced files and removes added ones. Neither a plugin with applied targets nor a target mod with applied plugins can be deleted until reverted.
- **Discovery & Nexus:** Browse without a key, or paste a Nexus Mods API key at the top of **Discovery** and click **Save and check** (stored in your operating system's keychain). Otherwise download in your browser and pick the archive from the listing. Downloads run one at a time in **Downloads** (kept in `downloads` under app-data, with Retry on failure). Use **Check for updates** there, or **Update** in Inventory for one mod.

## Dependencies

**Dependencies** installs the modding foundations (backing up existing files first):

- **Ultimate ASI Loader:** Fetches `dinput8-x64.zip` from [ThirteenAG/Ultimate-ASI-Loader](https://github.com/ThirteenAG/Ultimate-ASI-Loader/releases) or installs a selected archive, writing `dinput8.dll`. ScriptHook V2's bundled `dinput8.dll` provides the same ASI loader; installing Ultimate ASI Loader replaces it after backing it up.
- **ScriptHook V2:** Installs `ScriptHookRDR2.dll` and, when included in the archive, its bundled `dinput8.dll` ASI loader only if no `dinput8.dll` exists yet. An existing Ultimate ASI Loader is never replaced.
- **Lenny's Mod Loader:** Installs the contents of the archive's `ModLoader` folder.
- **OptiScaler:** Fetches the latest release for Vulkan or DirectX.
  - **Vulkan:** Installs `OptiScaler.asi` and puts `OptiPatcher.asi` in `plugins/`. Requires a `dinput8.dll` ASI loader at the game root, supplied by either Ultimate ASI Loader or ScriptHook V2's bundled loader; Satchel blocks the install and explains the requirement when none is found.
  - **DirectX:** Installs `dxgi.dll`.

## Diagnostics (Experimental)

- **Conflict Scanner:** Read-only static scan of the game folder. Check **Scan notes** for skipped files/mappings. Overlaps aren't guaranteed runtime incompatibilities, and clean scans aren't proof.
- **Exception Reporter:** Collects logs and crash artifacts locally for runtime findings; exported JSON includes the static scan as context. Nothing is uploaded automatically—scrub before sharing.

## Building

Requires Qt 6.8+ (`Quick`, `Quick Controls`, `Dialogs`, `Network`, `XML`, `Concurrent`, `Sql`), QtKeychain (system package such as `qtkeychain-qt6-dev` on Debian/Ubuntu, or fetched automatically by CMake), a C++20 compiler, CMake, Ninja, LibArchive, Python 3 (for C++ lint), and the tools in `mise.toml`.

```sh
mise install
mise run run        # build and launch
mise run build      # output in bin/
mise run build:release
mise run build:appimage # requires ImageMagick (convert); writes satchel-x86_64.AppImage
```

**Windows:** set `QT_DIR` to your Qt 6.8+ MSVC install prefix and ensure
`VCPKG_ROOT` points at your vcpkg checkout (both are consumed by the
`dev-windows`/`release-windows` presets: Qt via `CMAKE_PREFIX_PATH`, vcpkg via
its toolchain file, which applies `vcpkg.json` — LibArchive + libwebp — in
manifest mode; QtKeychain is fetched automatically by CMake). Also install Qt's optional **Qt Image Formats** addon
(MaintenanceTool) — it provides `qwebp.dll`, without which WebP thumbnails
fail to load. Then `mise run build` (or `cmake --preset dev-windows`) works —
mold is skipped on MSVC (see `mise.toml`/`CMakePresets.json`). Windows builds
output under `build/<preset>/bin`. To package a runnable folder, run
`packaging\windows\deploy.ps1` (or
`cmake --install build/release --prefix C:\path\to\dist`, using an absolute
prefix): the install step deploys Qt, installs non-Qt runtime dependencies, and
verifies that every installed binary resolves its runtime DLLs.
