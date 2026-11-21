# Conflict Scanner — Confirmed Brief

## Job and audience

In Operate mode, RDR 2 mod users inspect static overlaps and incomplete scan coverage for their selected game installation. The goal is to understand which resources and mods are involved and what evidence the scanner found.

## Interaction and scope

The sidebar opens a read-only scanner workspace. The user starts a scan and selects a finding to inspect its resource, sources, and evidence. Warnings remain visible separately; unresolved mappings and static overlaps do not establish runtime incompatibility. Results are session-only. No mod changes, exports, runtime diagnostics, or inventory links are included.

Use a findings list and detail pane on desktop; show detail as a separate view with Back in compact windows. Preserve selection and filters. Handle initial, scanning, empty, filtered-empty, warning, partial, and error states; support long paths, keyboard navigation, text selection, and visible focus.

## Direction contract

THESIS: A finding-centered workspace makes static resource evidence inspectable without implying runtime failure.

OWN-WORLD: Satchel's flat charcoal shell, warm off-white text, restrained red controls, gold uncertainty, condensed headings, and familiar Qt controls.

STORY: Confirm the selected game folder, run the scan, review findings and scan warnings, and inspect supporting sources and paths.

FIRST VIEWPORT: Existing sidebar and folder header frame a scanner title and scan action. After scanning, a filtered list occupies the left workspace and selected evidence fills the right; compact windows show one view at a time.

FORM: Code-led findings list and detail, selected by the user; seed:425820f7fbc1edf4.

FINISH: unreviewed and undocumented is unfinished; this build ends with the finish review, the verdict, DESIGN.md, and every shipping raster carrying its provenance
