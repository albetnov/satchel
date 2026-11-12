# Satchel — RDR 2 Mod Manager

<!-- impeccable:product-schema 1 -->

## Platform

Native desktop application for Linux with Steam/Proton and Windows. The skill's web/iOS/Android platform categories do not describe this product; preserve the desktop target.

## Stack

- C++20 with Qt 6 Quick and QML.
- Mise for development tools where practical; document required system dependencies.
- The inventory detects root-level ASI plugins and immediate mod folders under `lml/`, with ASI entries listed first. Mod scan results and user-selected file associations are cached in QSettings. INI/log editing and reading remain sample previews and do not access those files.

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
- Provide a sectioned INI editor with labeled fields and raw-text access, plus a log viewer, inside the selected mod's workspace. Preserve comments and unknown settings. Files are reached through their mod rather than being the primary navigation entries.
- Provide built-in automatic installation workflows for OptiScaler via ASI, ScriptHook V2, and LML.
- Clearly distinguish detected files and dependencies from installation actions and their results.

These are planned capabilities, not claims of existing implementation or verified compatibility.

### Later scope

General mod installation, enabling/disabling, removal, log clearing, and live INI/log editing remain outside the initial milestone. Persistent indexing is not required for the current path-keyed scan cache; SQLite remains deferred unless later workflows need it.

### Open decisions

- Validate upstream package layout changes and compatibility behavior for the built-in integrations; ScriptHook is obtained from its Nexus page without Nexus API access.
- Platform-specific compatibility, Proton prefix handling, and dependency requirements.
- Handling existing installations, conflicting files, backups, rollback, and partial installation failures.
- Association rules beyond exact base-name matching, and treatment of orphaned files and shared configuration files.
- Exact INI parsing and save behavior, including round-trip formatting and handling external changes.

## Brand Commitments

The product name is **Satchel**; its descriptor is **RDR 2 Mod Manager**. The user selected an **RDR2-inspired desktop UI**: charcoal surfaces, restrained red accents, warm off-white text, and condensed headings, with familiar desktop controls and readable editors. The supplied satchel icon is the application brand asset. The main application's composition and interaction details live in its surface brief.

## Product Principles

- Make the selected game installation explicit before operating on its files.
- Keep inspection and installation actions understandable and their outcomes visible.
- Provide manual folder selection alongside automatic detection.
- Establish reliable dependency installation before expanding general mod management.
- Treat Linux/Steam-Proton and Windows as supported product targets.

## Evidence on Hand

The scope and stack are confirmed by the user. Dependency installations are implemented; ASI/LML detection and cached file associations are implemented as inferred path inspection. No runtime compatibility or successful game loading has been verified.
