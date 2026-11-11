# Satchel — RDR 2 Mod Manager

<!-- impeccable:product-schema 1 -->

## Platform

Native desktop application for Linux with Steam/Proton and Windows. The skill's web/iOS/Android platform categories do not describe this product; preserve the desktop target.

## Stack

- C++20 with Qt 6 Quick and QML.
- Mise for development tools where practical; document required system dependencies.
- The repository contains an interactive visual shell with fictional sample data. Production scanning, mod-file operations, and dependency installation are not implemented.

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
- Inspect LML mods and ASI files. Infer associations between an ASI mod and `.ini` / `.log` files from matching filenames first; inferred associations must remain distinguishable from confirmed ownership.
- Provide a sectioned INI editor with labeled fields and raw-text access, plus a log viewer, inside the selected mod's workspace. Preserve comments and unknown settings. Files are reached through their mod rather than being the primary navigation entries.
- Provide built-in automatic installation workflows for OptiScaler via ASI, ScriptHook V2, and LML.
- Clearly distinguish detected files and dependencies from installation actions and their results.

These are planned capabilities, not claims of existing implementation or verified compatibility.

### Later scope

General mod installation, enabling/disabling, removal, and log clearing are outside the initial milestone. Persistent indexing (potentially SQLite) and automatic association tracking for mods installed through the app are deferred to the next pass. SQLite is a candidate, not a selected requirement.

### Open decisions

- Exact upstream projects, supported versions, distribution permissions, download sources, and installation procedures for the built-in integrations. Preserve the user's term “ScriptHook V2” until its precise upstream identity is confirmed.
- Platform-specific compatibility, Proton prefix handling, and dependency requirements.
- Handling existing installations, conflicting files, backups, rollback, and partial installation failures.
- Association rules beyond matching filenames, ambiguity resolution, and treatment of orphaned files and shared configuration files.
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

The scope and stack are confirmed by the user. A runnable Qt Quick visual shell demonstrates the confirmed direction using fictional mods and settings. No working game integrations, compatibility results, or upstream integration references are present yet.
