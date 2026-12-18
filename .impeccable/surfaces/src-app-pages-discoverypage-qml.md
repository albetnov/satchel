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

Selecting a result opens an in-app mod detail view. Back returns to the same browse query, sort, and list position. Fetch mod metadata and the file groups from the Nexus API; load a file group's versions only when the user expands it. Show the primary image and gallery, description, author/uploader, category, tags, current version, engagement counts, and file-version name/category/date/size/security-scan status where supplied. Render descriptions as sanitized rich text converted from BBCode: headings, bold/italic/underline, lists, quotes, code, and validated external links are preserved with clickable links opening in the browser; author colors, embedded images, scripts, and unsafe URLs are dropped, and all author text is HTML-escaped before rendering. Blur adult-content images. Keep **Open Nexus** as the download handoff; detail must not download, install, or update a package.

## Direction contract

THESIS: A source-first RDR 2 catalog helps players find a mod and continue on Nexus, where its authoritative details and downloads live.

OWN-WORLD: Inherit Satchel's flat charcoal surfaces, warm text, restrained red controls, gold experimental status, condensed headings, divided rows, and familiar Qt interactions.

STORY: Browse the public trending feed, search by name, inspect a listing inside Satchel, then open its Nexus page to download.

FIRST VIEWPORT: Keep the existing navigation rail and game header; place the Discovery heading and brief download guidance above a full-width search row, browse/sort controls, and a dense, divided list with thumbnail, mod name, summary, source metadata, and a right-aligned View details action. Selecting a row replaces the results with a scrollable detail view, Back to results, and Open Nexus. At compact desktop widths retain the task order, preserve browse state on return, and allow both results and detail content to scroll.

FORM: Code-led local extension of the pinned RDR2-inspired desktop workspace; seed: none (pinned).

FINISH: unreviewed and undocumented is unfinished; this build ends with the finish review, the verdict, DESIGN.md, and every shipping raster carrying its provenance
