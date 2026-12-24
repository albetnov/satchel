---
name: Satchel
description: A charcoal desktop workspace for inspecting mods and their associated files.
colors:
  background: "#171716"
  rail: "#121211"
  panel: "#1d1d1b"
  field: "#242421"
  hover: "#30302b"
  line: "#393933"
  text: "#eee9df"
  muted: "#b8b3a8"
  red: "#bd3935"
  red-hover: "#d34741"
  selected: "#3b2522"
  gold: "#d6b477"
  green: "#a9c59d"
  red-pressed: "#982e2b"
  selected-type: "#eea39a"
typography:
  display:
    fontFamily: "Fira Sans Condensed"
    fontSize: "36px"
    fontWeight: 700
  headline:
    fontFamily: "Fira Sans Condensed"
    fontSize: "28px"
    fontWeight: 700
  section:
    fontFamily: "Fira Sans Condensed"
    fontSize: "23px"
    fontWeight: 700
  body:
    fontFamily: "sans-serif"
    fontSize: "13px"
  setting-label:
    fontFamily: "sans-serif"
    fontSize: "14px"
  caption:
    fontFamily: "sans-serif"
    fontSize: "12px"
  tag:
    fontFamily: "sans-serif"
    fontSize: "11px"
    fontWeight: 600
  editor:
    fontFamily: "Consolas, monospace"
    fontSize: "13px"
  log:
    fontFamily: "Consolas, monospace"
    fontSize: "12px"
rounded:
  control: "3px"
  switch-track: "12px"
  switch-thumb: "9px"
spacing:
  tight: "6px"
  small: "8px"
  control-gap: "12px"
  medium: "16px"
  rail-inset: "20px"
  list-inset: "22px"
  compact-inset: "24px"
  header-inset: "28px"
  workspace-inset: "32px"
components:
  button-primary:
    backgroundColor: "{colors.red}"
    textColor: "{colors.text}"
    rounded: "{rounded.control}"
    padding: "0px 16px"
    height: "36px"
    typography: "{typography.body}"
  button-primary-hover:
    backgroundColor: "{colors.red-hover}"
  button-primary-active:
    backgroundColor: "{colors.red-pressed}"
  button-secondary:
    backgroundColor: "{colors.field}"
    textColor: "{colors.text}"
    rounded: "{rounded.control}"
    padding: "0px 16px"
    height: "36px"
  button-quiet:
    backgroundColor: "transparent"
    textColor: "{colors.text}"
    rounded: "{rounded.control}"
    padding: "0px 16px"
    height: "36px"
  field:
    backgroundColor: "{colors.field}"
    textColor: "{colors.text}"
    rounded: "{rounded.control}"
    height: "38px"
    typography: "{typography.body}"
  navigation-selected:
    backgroundColor: "{colors.selected}"
    textColor: "{colors.text}"
    rounded: "{rounded.control}"
    height: "42px"
  tag:
    backgroundColor: "transparent"
    textColor: "{colors.muted}"
    rounded: "{rounded.control}"
    height: "24px"
    typography: "{typography.tag}"
  log-pane:
    backgroundColor: "{colors.rail}"
    textColor: "{colors.muted}"
    rounded: "{rounded.control}"
    padding: "18px"
    typography: "{typography.log}"
---

# Design System: Satchel — RDR 2 Mod Manager

## Overview

**Creative North Star: "The frontier workshop"**

The frontier workshop: a restrained RDR2-inspired desktop environment built from charcoal surfaces, warm off-white text, deliberate red accents, and condensed headings. Familiar Qt controls carry the work; the game influence lives in palette and typography rather than decorative weathering.

The inventory, configuration editor, and log viewer operate on the selected game folder; visual-review captures use fictional sample data. ASI and LML enabled states are surfaced in the inventory, where changes apply on the next game launch. The Dependencies page fetches Ultimate ASI Loader (`dinput8.dll`) and OptiScaler from GitHub and installs selected Ultimate ASI Loader/ScriptHook/LML archives into the chosen game folder with backups; ScriptHook installs keep an existing `dinput8.dll`. Installation status is not a compatibility check. The native QML implementation is authoritative; HTML/CSS snippets in the sidecar represent native controls for documentation and previews, not shipping application code.

**Key Characteristics:**

- Flat charcoal surfaces with warm readable text.
- Condensed headings above familiar desktop controls.
- Restrained red selection and action states; explicit status language.
- Mod-centered inventory with associated files inside the selected workspace.

## Colors

The palette is warm, low-gloss charcoal with a single red action accent. The frontmatter is normative; values come from `src/app/Theme.qml`, with pressed-button and selected-type colors extracted from the controls.

### Primary

- **Frontier red** (`red`): primary actions, selected type filters, and enabled switches.
- **Bright red** (`red-hover`): primary hover, active tab underline, and the product wordmark.
- **Pressed red** (`red-pressed`): held primary buttons.
- **Ember selection** (`selected`): selected navigation and inventory rows, transient notices.
- **Warm selected type** (`selected-type`): the ASI/LML abbreviation inside a selected inventory row.

### Neutral

- **Charcoal workspace** (`background`): main detail area.
- **Deep charcoal** (`rail`): navigation, footer, and log background.
- **Panel charcoal** (`panel`): game-location header, inventory, and save footer.
- **Field charcoal** (`field`): text input and secondary controls.
- **Hover charcoal** (`hover`): button hover response.
- **Warm rule** (`line`): separators, input outlines, and inactive switches.
- **Warm off-white** (`text`): primary content and control labels.
- **Stone text** (`muted`): descriptions, metadata, and read-only logs.

Gold (`gold`) marks keyboard focus, inferred relationships, unsaved edits, setup guidance, and unknown mod state. Sage (`green`) marks a dependency installed by Satchel in the current session; it does not prove compatibility or successful loading. These are functional status inks, not additional decorative accents.

**The Status Has Words Rule.** Pair every state color with a readable label; filename inference, sample data, and install results must remain explicit.

## Typography

Embedded Fira Sans Condensed Bold supplies headings; `assets/fonts/FiraSansCondensed-Bold.ttf` is distributed under its accompanying OFL license. Controls use Qt's system sans-serif. Raw configuration, paths, filenames, and logs use Consolas on Windows and the platform monospace face elsewhere. The portable editor font stack in the frontmatter describes that platform choice, not a newly bundled font.

The display, headline, and section roles are extracted from the selected-mod title, Inventory title, and General/World headings. The product wordmark additionally uses (39px), its subtitle (17px) with (0.7px) letter spacing, and dependency titles (25px). Body controls remain at the body role; settings labels are slightly larger. No universal line-height is imposed: QML uses native metrics, with selected explanatory captions using (1.4–1.5) multipliers.

**The Readable Work Rule.** Reserve condensed bold for headings; use ordinary sans-serif for control labels and monospace for file content.

## Layout

The visual review window starts at (1440 × 900), with a minimum of (760 × 620). A navigation rail and game-location header frame the workspace. The desktop rail is (192px) wide; the header is (80px) high. Main margins use the workspace-inset token, inventory uses list-inset, and the rail uses rail-inset. Settings rows have a minimum height of (76px), with (20px) between label and control.

The actual desktop `SplitView` has an inventory preferred width of (306px), minimum (240px), maximum (440px), and a detail minimum of (460px). Its (5px) handle changes from line to red when hovered or pressed. Preserve user resizing. At widths below (1120px), the rail becomes (155px), and inventory/detail become separate views with Back to inventory. Selection and filters persist in memory. Compact workspace margins use compact-inset where implemented; some interior editor sections retain workspace-inset. Vertical content scrolls while the save actions remain at the configuration footer.

This is a native desktop shell; the compact threshold is a window-width adaptation, not a mobile breakpoint or web layout target.

## Elevation & Depth

No shadows. Depth comes from adjacent charcoal tones, thin warm rules, selected backgrounds, and spacing. Depend on these relationships rather than floating surfaces or atmospheric effects.

**The Flat Workshop Rule.** Keep containers flush; communicate hierarchy through tone, typography, spacing, and one-pixel rules.

## Shapes

Most controls and tags use the control radius. Inventory rows are rectangular and edge-aligned. Fields use a one-pixel line border that changes to gold on focus. Buttons use a two-pixel gold outline on visible keyboard focus; navigation and list rows use a one-pixel gold focus outline. Tags remain transparent with line borders. Only the switch uses pill geometry: (46 × 24px) track, (18 × 18px) thumb, with the track and thumb radii recorded above.

## Components

### Buttons

`ActionButton.qml` supplies primary, secondary, and quiet variants. Primary uses red, brighter hover, and darker press. Secondary uses field with a line border; quiet starts transparent. Both non-primary variants use hover on pointer hover. Disabled text becomes muted at (0.5) opacity; the background uses (0.45) opacity. Color changes animate for (120ms), using the default QML animation easing. No transform or shadow is added. Filter buttons reuse these variants at (30px) height with (14px) horizontal padding.

### Fields

The shared text field is selectable, uses the field surface, and has (12px) left padding. The border shifts to gold on active focus. Numeric sample controls are (86px) wide, right aligned. Raw editor content remains monospace on field charcoal; it is not an HTML editor.

### Navigation and inventory

The rail uses two text buttons, with selected ember backgrounds and semibold selected labels. Inventory rows are (88px) high with a mod name, type, and subtitle. Disabled rows stay visible with muted text; enabled rows have no state marker. The selected mod's detail header owns the Enable/Disable action and shows a Disabled tag only when disabled. Unknown or unlisted LML state appears in the detail header with a brief explanation and no toggle. Search, type, and state filters combine without removing disabled mods from the inventory. Workspace tabs are (44px) high with a (2px) bright-red active underline and a one-pixel base rule. Keep text labels; color alone does not name the current location. In Overview, a mod linked to a Nexus page shows the fetched Nexus title, author/category/version metadata, and the same sanitized rich-text description reader used by Discovery, with explicit loading and retry states; source controls and associated files remain in place. Bundled ASI/LML mods expose a header-wide Enable all / Disable all action that changes manageable ASI, LML, and imported direct `lml/replace`/`lml/stream` file components; individual component controls remain in the bundle list. Imported direct LML files are shown as `REPLACE` or `STREAM` components, toggled with a `.disabled` filename suffix, and removed when the mod is deleted.

### Plugin workspace

Plugin-type mods replace the Overview/Configuration/Logs tab workspace with a single scrolling mapping workspace: **Target mods** using the shared searchable selector with the **Show more** action below the list, **Destination mapping** using a left plugin source tree dragged onto a right target destination tree (both expandable/collapsible), and **Applied targets** with status tags and Revert target actions. The same selector and mapping editor appear during package install when the Plugin target is chosen, so target mods are selected and mapped during install and applied immediately. Mapping rows show the source, editable destination, detected Replace/Add action (with per-target detail in a tooltip), a **Copies** marker when a source file is copied to more than one target or destination, and Remove. Source tree rows also carry a Copies marker. Source trees support Ctrl-click multi-select and pane-scoped Ctrl+A, plus destination autocomplete. When mappings/targets are present and dirty or not yet applied, the workspace keeps a Discord-style floating bottom apply bar visible over the scrolling content with current applied/unsaved status and the Apply/Re-apply action; it hides when fields are empty or everything is applied. External archive drop handling is disabled while the install dialog is open and ignores internal mapping drags. Use flat rows, existing headings, captions, tags, rules, fields, and action buttons; do not add Inject/Replace pickers or turn rows into cards. Plugins and modified target mods show a **PLUGIN** badge in Inventory and the detail header. Target mod Overviews retain a compact **Modified by plugins** list with Open plugin actions.

### Tags

Tags are compact outlined labels with horizontal space derived from text width plus (14px). Use muted for disabled state, gold for inferred relationships or unknown state, and sage for a dependency installed by Satchel in the current session. A tag reports information; it does not imply verified ownership or compatibility.

### Settings and switches

Each settings row puts a label and explanation to the left and its control to the right. Switches show off-white thumbs on line or red tracks. Thumb movement takes (140ms) with Qt `Easing.OutCubic`; the sidecar approximates this with the equivalent cubic easing curve. Preserve gold visible focus and an accessible name.

### Read-only logs and dependency rows

Logs use the log-pane token, selectable monospace text, search, and an explicit read-only/sample caption. Dependencies are flat divided rows with a condensed name, source guidance, current-session status, and install action. OptiScaler exposes a Vulkan/DirectX selector, defaulting to Vulkan; the Vulkan install action is disabled with a gold explanation and recovery step when no `dinput8.dll` ASI loader (Ultimate ASI Loader or ScriptHook V2's bundled loader) is detected, and the backend rejects the install as well. Nexus and RDR2Mods downloads are user-initiated in a browser, then selected as archives; OptiScaler is fetched from its latest GitHub release. Progress and failures use native Qt controls. Do not invent a card grid.

### Save Manager

Save Manager lists local Story Mode saves in a flat table and supports importing an `SRDR3…` save or a supported archive. Nexus NXM links whose mod has the `Saved games` tag are classified as save downloads, stay in the shared Downloads queue/library with a **Save file** label, and use **Install save** instead of mod review. Save archives are extracted into a temporary staging folder; docs are ignored, multiple `SRDR3…` files require choosing one, and a missing save reports explicit guidance. A flat pending-import panel shows the source, staged-only notice, candidate picker, destination slot, and backup expectation. The destination defaults to the first empty slot; occupied slots are marked “Replaces existing save” and trigger a replacement confirmation before the existing save is backed up. While an import is pending, occupied save rows offer **Replace with import** and mark the current replacement target. Nothing is written until installation is confirmed; successful installation clears the staging panel, records the backup when replacing, and leaves the archive in the library until explicitly deleted.

Downloads prevents duplicate work: a download matching the active or queued job, or a file already present in the downloaded library, opens a worded dialog instead of enqueueing another copy. The dialog offers **Review downloads**, which navigates to Downloads and briefly highlights the matching library entry.

### Nexus Mods Discovery

Discovery is a source-first catalog for RDR 2 mods. Keep it in the rail regardless of API-key availability; public trending and name-search requests are browsable without a key. The first view places a concise heading and external-download guidance above the search field, Trending/Search results controls, sort and result count, then a vertically scrollable list. Use flat, divided rows with a vertically centered thumbnail, condensed mod name, wrapping summary, readable author/category/version and download/endorsement metadata, and a right-aligned View details action. At compact desktop widths preserve this order and let the results scroll. Keep loading, validation, empty, restricted, rate-limit, malformed-response, network-error, and pagination-failure states explicit. Visual-review captures use clearly labeled fictional sample listings and are not shipping catalog data.

Selecting a result replaces the list with a scrollable detail view. Keep Back to results and Open Nexus visible above the detail content, and preserve the prior query, sort, and list position. Lead with the mod name, author, category, and current version, followed by the primary image/gallery, tags and engagement counts, a sanitized rich-text description converted from BBCode (headings, emphasis, lists, quotes, and external links preserved; author colors, embedded images, and unsafe URLs dropped), then divided file groups. Load each group's versions on demand; show version, category, upload date, archive size, primary marker, and scan status when available. Blur adult-content images. Open Nexus is the only download action; this view does not install or update packages. At compact desktop widths keep the same order and allow the detail content to scroll independently.

### Draft and feedback behavior

The four sample fields and raw text share one in-memory draft during visual review. Mode switches require Save or Revert while dirty; switching back to form checks the four fixture keys. This is a prototype safeguard, not a general INI round-trip guarantee. Mod selection offers a discard dialog when dirty, and enable/disable actions are unavailable until the draft is saved or reverted. LML toggles update the matching enabled state in `lml/mods.xml` while retaining load order; ASI toggles append or remove `.disabled` from the plugin filename. Both apply on the next game launch. Dependency installs back up replaced files, reject symlinked destination paths, and limit expanded archives to 2 GiB. Inline/footer notices identify sample behavior and operation results; they can be dismissed.

## Do's and Don'ts

### Do:

- Do use Theme.qml as the palette source and keep bundled headings distinct from readable controls.
- Do label filename associations as inferred, visual-review fixtures as fictional, and dependency install status as session-only.
- Do label disabled, unlisted, and unknown states. Do not add an enabled-state badge.
- Do retain visible gold keyboard focus and text labels alongside status colors.
- Do preserve the resizable desktop split and the compact Back-to-inventory route.
- Do keep form and raw views on one sample draft; require Save or Revert before changing editor mode.

### Don't:

- Don't introduce shadows, decorative weathering, or proprietary game artwork.
- Don't use red as the only cue for a warning or selected state.
- Don't turn dependency rows or settings into floating dashboard cards.
- Don't present visual-review sample content as connected to live game files.
- Don't present dependency installation as proof that the game loads or supports the installed tool.
