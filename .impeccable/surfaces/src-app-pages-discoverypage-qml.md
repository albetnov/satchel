---
version: 1
slug: "src-app-pages-discoverypage-qml"
primary_target: "src/app/pages/DiscoveryPage.qml"
related_targets: ["src/app/nexus/NexusModsController.cpp"]
---

# Nexus Mods Discovery — Confirmed Brief

## Job and audience

In Operate mode, RDR 2 players browse published Nexus Mods listings from Satchel, search mod names, and open the source page to inspect and download a mod.

## Interaction and scope

Keep Discovery visible in the sidebar with or without an API key; the public search and trending requests do not require one. Show the top-five trending feed by default, support name search, sorting and cursor pagination, and open each listing on its canonical Nexus page in the system browser. Do not download, install, or update packages in this phase; that remains tracked separately in Dyad TSK-3. Handle loading, empty, validation, rate-limit, restricted, malformed-response, and network-error states without removing existing results during a pagination failure.

## Direction contract

THESIS: A source-first RDR 2 catalog helps players find a mod and continue on Nexus, where its authoritative details and downloads live.

OWN-WORLD: Inherit Satchel's flat charcoal surfaces, warm text, restrained red controls, gold experimental status, condensed headings, divided rows, and familiar Qt interactions.

STORY: Browse the public trending feed, search by name, scan author and summary details, then open the Nexus page.

FIRST VIEWPORT: Keep the existing navigation rail and game header; place the Discovery heading and brief download guidance above a full-width search row, browse/sort controls, and a dense, divided list with thumbnail, mod name, summary, source metadata, and a right-aligned Open Nexus action. At compact desktop widths retain the same task order and allow the list to scroll.

FORM: Code-led local extension of the pinned RDR2-inspired desktop workspace; seed: none (pinned).

FINISH: unreviewed and undocumented is unfinished; this build ends with the finish review, the verdict, DESIGN.md, and every shipping raster carrying its provenance
