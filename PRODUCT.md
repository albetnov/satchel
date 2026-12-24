# Satchel — RDR 2 Mod Manager

<!-- impeccable:product-schema 1 -->

## Platform

adaptive

## Stack

- C++20 with Qt 6 Quick and QML.
- Mise for development tools where practical; document required system dependencies.
- The inventory detects root-level ASI plugins and immediate mod folders under `lml/`, with ASI entries listed first. It reads LML enabled states from `lml/mods.xml` and supports reversible ASI filename toggles using the `.asi.disabled` suffix. Mod scan results and user-selected file associations are cached in QSettings. Associated INI files can be edited and saved explicitly; associated logs are read-only and bounded in the viewer.

## Users

People managing Red Dead Redemption 2 mods on Linux with Steam/Proton or Windows. They need to locate their game installation, understand its mod-related files, and install the dependencies needed for modding.

## Product Purpose

Provide a GUI for inspecting an RDR 2 mod installation and installing built-in modding dependencies. Initial success means the user can select the correct game folder, inspect supported files, and complete dependency installation with a clear result.

## Operating Context

- Attempt automatic game installation detection on each supported platform.
- Always provide manual installation-folder selection when automatic detection fails or the user needs another location.
- Support game installations used through Steam/Proton on Linux and directly on Windows.
- Do not assume a single fixed game path or Proton prefix.

## Capabilities and Constraints

### Initial scope

- Prioritize a mod inventory rather than a flat file browser. Selecting a mod opens a folder-like workspace for its associated files.
- Detect root-level ASI plugins and immediate directories under `lml/`, with ASI entries first. Infer `.ini` / `.log` links only when the base filename has one unambiguous match; let users select another scanned root-level `.ini` or `.log` file and persist the choice.
- Enable and disable root-level ASI plugins by reversible filename rename and LML mods by changing their existing enabled state in `lml/mods.xml`. Put the Enable/Disable action in the selected mod's detail pane, and mirror it as a per-claiming-source quick action in the Conflict Scanner detail pane (with a Go to mod overview link), resolved by structured source identity rather than display name. Keep disabled mods visible but muted, with no extra enabled-state marker for active mods; provide search, type, and enabled-state filters. Never rewrite or guess an unlisted, ambiguous, or malformed LML state. State changes take effect on the next game launch.
- Provide a sectioned INI editor with labeled fields and raw-text access, plus a log viewer, inside the selected mod's workspace. The form recognizes only `[group]` headers and `key=value` lines inside a group; comments and other syntax stay intact in raw text and are omitted from the form. Files are reached through their mod rather than being the primary navigation entries.
- Provide built-in automatic installation workflows for Ultimate ASI Loader (`dinput8.dll`, fetched from the x64-latest GitHub release or a selected archive), OptiScaler via ASI, ScriptHook V2, and LML. ScriptHook V2 installs keep an existing root `dinput8.dll` rather than replacing it with ScriptHook's bundled ASI loader, so Ultimate ASI Loader is preserved; an explicit Ultimate ASI Loader install replaces `dinput8.dll` after backing it up. For Vulkan, install OptiScaler as `OptiScaler.asi`, fetch `OptiPatcher.asi` into `plugins/`, and block the install with explicit guidance when no root `dinput8.dll` ASI loader is detected — that loader can come from Ultimate ASI Loader or ScriptHook V2's bundled loader. Keep the DirectX `dxgi.dll` layout available without an ASI loader requirement.
- Launch the Steam installation through Steam. For non-Steam installations, save an executable launch profile per game folder; run it directly on Windows and through detected UMU Launcher / Proton on Linux. Keep Proton version, prefix, arguments, and working-directory controls available in the launch setup.
- Save packages explicitly as Plugin-type mods, stored in Satchel's plugin library rather than installed. During install review, users select one or more target mods from a searchable, expandable target list and manually drag source files or folders from a left source tree onto a right destination tree. Adding the plugin copies mapped files into every selected target; replacement versus addition is detected from whether the destination file exists, with backups for replaced files. Mappings and source tiles are marked Copies when a file is written to more than one target or destination. Plugins and modified target mods carry a PLUGIN badge in Inventory. The plugin workspace supports editing mappings, re-apply, and revert; target mods list applied plugins and applied state blocks unsafe deletion. Updating a Plugin preserves targets/mappings/backups and re-applies.
- Add mods from local directories or archives using the in-app browser. Preview source files, include all files except `.md`/`.txt` documentation by default, adjust file and folder inclusion against the destination tree, and read `.md` or `.txt` package instructions before installing. Packages carrying a FOMOD `fomod/moduleconfig.xml` get guided option choices in the same review: required, selected, and flag-conditional files install to their configured destinations, unmet file dependencies are shown as warnings without blocking, and malformed FOMOD configurations fall back to manual review.
- Browse Nexus Mods listings in Discovery, inspect mod details and file versions, and stage supported downloads for the existing package review and install flow. Preserve the source association so Inventory can check for newer files. Discovery does not bypass package review or the existing backup behavior.
- Manage Nexus downloads from the Downloads page: a sequential queue (one active download, the rest waiting), a persistent on-device library of downloaded archives that can be re-reviewed or deleted without downloading again, failed downloads with Retry, and manual update checks across Nexus-linked installed mods that badge Inventory rows and list available versions. Navigating away never cancels a download.
- Let users permanently delete any detected ASI/LML mod. Select the core mod target by default, offer associated INI/log files as optional selections, and require a confirmation dialog with an irreversible-action warning.
- Clearly distinguish detected files and dependencies from installation actions and their results.

File detection, associations, INI editing, log viewing, and mod deletion are implemented. Their presence does not establish that a mod or dependency works in game.

### Later scope

Mod installation covers archive and directory imports with an editable file-inclusion preview, including Nexus downloads. Broader mod lifecycle workflows and log clearing remain outside the current milestone. Persistent indexing is not required for the current path-keyed scan cache; SQLite remains deferred unless later workflows need it.

### Open decisions

- Validate upstream package layout changes and compatibility behavior for the built-in integrations; ScriptHook is obtained from its Nexus page without Nexus API access.
- Platform-specific compatibility, Proton prefix handling, and dependency requirements.
- Compatibility of user-selected non-Steam executables and existing Proton prefixes varies by storefront and has not been verified in game.
- Handling existing installations, conflicting files, backups, rollback, and partial installation failures.
- Association rules beyond exact base-name matching, and treatment of orphaned files and shared configuration files.
- Managing LML folders missing from `mods.xml` or entries whose enabled state cannot be read; these remain visible as unlisted/unknown and cannot be toggled.
- Additional INI dialects and encoding behavior beyond UTF-8, and behavior for files larger than the editor limit.

## Brand Commitments

The product name is **Satchel**; its descriptor is **RDR 2 Mod Manager**. The user selected an **RDR2-inspired desktop UI**: charcoal surfaces, restrained red accents, warm off-white text, and condensed headings, with familiar desktop controls and readable editors. The supplied satchel icon is the application brand asset. The main application's composition and interaction details live in its surface brief.

## Product Principles

- Make the selected game installation explicit before operating on its files.
- Keep inspection and installation actions understandable and their outcomes visible.
- Provide manual folder selection alongside automatic detection.
- Establish reliable dependency installation before expanding general mod management.
- Treat Linux/Steam-Proton and Windows as supported product targets.

## Evidence on Hand

The scope and stack are confirmed by the user. Dependency installations, ASI/LML detection and toggling, inventory filters, cached file associations, explicit INI editing, and read-only log viewing are implemented. No runtime compatibility or successful game loading has been verified.
