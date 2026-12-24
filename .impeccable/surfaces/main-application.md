# Main Application — Confirmed Brief

## Job and Audience

RDR 2 players on Linux with Steam/Proton and Windows inspect their installation, configure mods, read logs, and install supported modding dependencies. This surface operates in **Operate** mode: task clarity, familiar desktop controls, and visible results lead.

## Outcome and Scope

The primary surface is a mod inventory. Selecting an ASI or LML mod opens a folder-like workspace containing its associated files. The surface includes search, type and enabled-state filters, per-mod enable/disable, an INI editor, a log viewer, built-in dependency installation, and archive or directory mod imports with editable inclusion review. Mod removal and log clearing remain deferred.

## Selected Direction

**RDR2-inspired desktop UI:** charcoal surfaces, restrained red accents, warm off-white text, and condensed headings. Use readable system sans-serif text for controls and editor fields, and monospace for raw configuration, paths, and logs. Preserve familiar Qt desktop navigation, controls, and keyboard behavior. The mod inventory and associated-file workspace remain the structural focus; the game's visual influence must support rather than obscure inspection and editing.

The user explicitly selected this direction after reviewing the slate proposal, which it replaces. The compact association list labels inferred file relationships beside the selected mod. Use red deliberately for selection and primary actions, with distinct text and icon cues for errors. Avoid decorative weathering in controls or editor content. No incumbent visual implementation or supplied game assets exist; this brief does not presume access to proprietary fonts or artwork. Implementation workflow is code-first. Exact tokens and font assets remain implementation decisions within the confirmed direction.

## Interaction and Layout

- Keep the selected game folder visible in the header, with Change folder and Rescan actions. Detect automatically; offer a folder picker when detection fails or finds multiple candidates.
- Provide Inventory and Dependencies navigation. Inventory is the default after game selection.
- Place search, type, and enabled-state filters above the mod list. Keep disabled mods visible with muted row text; do not add an enabled-state marker to active rows. Put the Enable/Disable action in the selected mod's detail header, with a Disabled badge only when needed. Selecting a mod opens Overview, Configuration, and Logs tabs in the main workspace.
- Change LML state through the matching entry in `lml/mods.xml`, preserving load order. Change ASI state with a reversible `.asi.disabled` filename. Changes take effect on the next game launch. Keep unlisted or unreadable LML entries visible as Unknown/Unlisted and do not toggle them. Bundled mods with multiple ASI/LML components offer a header Enable all / Disable all action for the manageable components, while individual component controls stay available. Files imported into LML’s direct `lml/replace` and `lml/stream` folders are tracked as `REPLACE`/`STREAM` bundle components, toggled with a `.disabled` suffix, and included in deletion so disabling or removing a bundle does not leave active direct files behind.
- Group associated files under the selected mod, with a file selector when several INI or log files apply. Label filename matches as Inferred; do not imply verified ownership.
- Provide a sectioned INI editor with labeled value fields and raw-text access for unsupported syntax, as confirmed by the user. Preserve comments and unknown settings. Show unsaved changes and explicit Save/Revert actions; warn before leaving a dirty editor.
- Logs are read-only, searchable, and bounded for large files; disclose truncated content and offer opening the original externally.
- Dependencies installs Ultimate ASI Loader (`dinput8.dll`, fetched from GitHub or a selected archive) and OptiScaler from GitHub, plus ScriptHook/LML from archives users obtain from their official pages. ScriptHook installs preserve an existing `dinput8.dll` so Ultimate ASI Loader is not replaced by ScriptHook's bundled ASI loader. Vulkan OptiScaler installs `OptiScaler.asi` and are blocked with explicit guidance when no `dinput8.dll` ASI loader is detected — Ultimate ASI Loader or ScriptHook V2's bundled loader both satisfy it; DirectX installs `dxgi.dll` without that requirement. Show the selected graphics API (Vulkan by default), archive selection, backup behavior, progress, conflicts, and actionable failures. Do not equate file presence with a verified working installation.
- Save Manager imports local `SRDR3…` saves and supported archives through a temporary staging panel; archives are safely extracted, docs ignored, multiple saves are user-selectable, and the destination defaults to the first empty slot. Replacing an occupied slot is labeled explicitly, offers a **Replace with import** action on that save row while staging, and always opens a replacement confirmation before backing up and installing. Nexus save-game NXM links (mod tag `1040` / “Saved games”) download into the shared Downloads queue/library labeled as save files with **Install save** routing to Save Manager rather than mod package review. Save archives stay in the library until explicitly deleted.
- In Overview, when the selected mod has a Nexus page association, fetch its public Nexus details and render the linked mod's title, author/category/version metadata, and sanitized rich-text description inline using the shared Nexus reader component. Keep loading, error, and retry states explicit, keep local source management and associated files available, and never block the rest of the overview on the fetch.
- Downloads is its own rail page with two tabs: Downloads (state filter All / Downloading / Finished over the Queue — active download with worded state and progress, queued items with position — and the persistent Downloaded archive library with size/date/state words, Review & install, Retry for failures, two-step Delete) and Updates (manual check-all with progress, last-checked time, available versions with Review update, per-mod check failures in gold; tab label carries the available count). A count badge on the rail item surfaces queue/update activity. Downloading continues while navigating elsewhere; starting a download never blocks browsing. Duplicate downloads are detected per Nexus mod/file version across the active job, queue, and existing downloaded library; duplicates open a worded dialog with **Review downloads**, which navigates to Downloads and highlights the matching library entry instead of enqueueing another copy.
- Let users add a mod from a local directory or archive through a shared in-app browser. Show the full source tree in a separate explorer with `.md` and `.txt` previews; show the destination-mapped tree in the install review. Include all files except `.md`/`.txt` documentation by default, let users change inclusion per file or folder, and provide separate visibility filters for included and excluded entries. FOMOD packages (`fomod/moduleconfig.xml`) show their steps, groups, and options (radio for single-choice groups, checkboxes otherwise, small thumbnails when shipped) as a flat section above the destination tree in the same dialog; selections live-update the tree, unmet dependencies are gold warnings with words, and a malformed configuration falls back to manual review.
- Use a resizable list/detail split on desktop. At narrow widths, open details as a separate view with Back; retain selection and filter state.

## States and Data Ranges

Handle first run, no mods, no filter matches, scanning, unreadable paths, missing associations, ambiguous matches, disabled mods, unlisted or malformed LML state, unsaved edits, external file changes, unavailable downloads, conflicts, partial installations, and successful installation. Package review also handles empty inclusion sets, hidden included/excluded groups, ambiguous folder layouts, and unreadable or oversized text previews. Design for one mod through hundreds of entries, long paths, multiple related files, and large logs; these are design test ranges, not measured usage claims.

## Direction contract

THESIS: A mod-centered desktop workspace that makes inferred configuration and log ownership inspectable; files belong inside a selected mod rather than leading navigation.

OWN-WORLD: Charcoal shell, warm off-white content, restrained red selection and action states, embedded Fira Sans Condensed Bold headings, readable sans-serif controls, and monospace raw file content. Flat surfaces and standard Qt controls.

STORY: Identify the game folder, find and toggle a mod, inspect its associated files, and configure or inspect logs. Visual-review captures use sample data; normal inventory and file operations use the selected game folder.

FIRST VIEWPORT: A narrow navigation rail, game-location header, searchable mod column, and expansive tabbed mod workspace. The configuration view exposes sectioned settings and a visible save action; inferred files remain labeled. Dependencies gets its own view.

FORM: User-pinned “RDR2 inspired desktop ui” applied to the confirmed inventory and tabbed workspace; seed: none (pinned). Code-first with fictional sample data authorized by the user.

FINISH: unreviewed and undocumented is unfinished; this build ends with the finish review, the verdict, DESIGN.md, and every shipping raster carrying its provenance

## Implementation Constraints

Use Qt Quick Controls, keyboard navigation, visible focus, accessible names, scalable text, and state labels that do not rely solely on color. Build/output requirements live in `AGENTS.md`.

Start with a rebuildable in-memory scan index as a proposal. SQLite is not required for this pass; persist associations and provenance when later workflows need them. Do not infer an INI value's type solely from its spelling or overwrite uncertain file relationships.

The RDR2-inspired desktop direction and structured INI editor with raw-text access are confirmed. Before implementing installation, resolve exact upstream identities, versions, sources, platform compatibility, backup behavior, and overwrite handling.

## Implementation and Review

The visual shell is implemented in `src/app/Main.qml`, with theme tokens and buttons in adjacent QML files. Fictional fixtures are in memory only. CMake embeds QML and the licensed display font in the executable under `bin/`. Qt remains dynamically linked.

The finish reviewer returned **ship for the visual-shell milestone**, scoring both requested fixes resolved: a resizable inventory split and one shared sample draft for structured/raw editing. Full and compact captures, log/dependency/overview/empty states, dirty editor, resized split, and editor transitions were reviewed. A temporary Qt Quick Test harness passed six interaction cases plus setup/cleanup. This is not full keyboard, Windows, production INI, or installation validation. No HTML/CSS detector ran because the artifact is native Qt Quick. `DESIGN.md` and `.impeccable/design.json` document the implemented system.
