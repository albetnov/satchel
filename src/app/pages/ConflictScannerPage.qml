pragma ComponentBehavior: Bound

import QtQuick
import QtQuick.Controls
import QtQuick.Layouts

Item {
    id: page
    objectName: "conflictScannerPage"

    // Kept writable so capture mode can inject a labelled synthetic controller.
    property var controller: null
    required property string gamePath
    required property bool compact
    property int selectedIndex: 0
    property string selectedFindingKey: ""
    property bool compactDetail: false
    property bool suppressListSelection: false
    property string query: ""
    property string categoryFilter: "All categories"
    property var filteredFindings: []
    property bool warningsOpen: false
    property var mods: []
    property bool sourceActionsEnabled: false
    property var currentClaimingSources: []
    property bool resultsStale: false

    signal backRequested
    signal openModRequested(int modIndex)
    signal sourceToggleRequested(var source)

    Theme {
        id: theme
    }

    function findings() {
        return controller && controller.result && controller.result.findings ? controller.result.findings : [];
    }

    function findingKey(item) {
        if (!item)
            return "";
        return JSON.stringify([item.category || "", item.resourceId || "", item.description || "", item.sourceModIds || [], item.evidencePaths || []]);
    }

    function selectFinding(item, index, openCompactDetail) {
        selectedFindingKey = findingKey(item);
        selectedIndex = index;
        if (openCompactDetail && compact)
            compactDetail = true;
    }

    function moveSelection(delta) {
        if (filteredFindings.length === 0)
            return;
        const nextIndex = Math.max(0, Math.min(filteredFindings.length - 1, Math.max(0, selectedIndex) + delta));
        selectFinding(filteredFindings[nextIndex], nextIndex, false);
        findingList.positionViewAtIndex(nextIndex, ListView.Contain);
        Qt.callLater(() => {
            const nextRow = findingList.itemAtIndex(nextIndex);
            if (nextRow)
                nextRow.forceActiveFocus();
        });
    }

    function stateLabelFor(state) {
        if (!state)
            return "Unknown";
        return state.charAt(0).toUpperCase() + state.substring(1);
    }

    // Scanner source ids (asi:<file>, lml:<folder>) map deterministically onto
    // Inventory component keys (ASI:<file without .disabled>, LML:lml/<folder>).
    // Display names are never used for matching: they collide across kinds and
    // ignore user renames.
    function componentKeyForSourceId(id) {
        if (!id)
            return "";
        const lower = String(id).toLowerCase();
        if (lower.startsWith("asi:")) {
            let rest = lower.substring(4);
            if (rest.endsWith(".disabled"))
                rest = rest.substring(0, rest.length - 9);
            return "ASI:" + rest;
        }
        if (lower.startsWith("lml:"))
            return "LML:lml/" + lower.substring(4);
        return "";
    }

    function displaySourceName(source) {
        let name = source.name || source.id || "";
        const lower = name.toLowerCase();
        if (lower.startsWith("asi:") || lower.startsWith("lml:"))
            name = name.substring(4);
        return name;
    }

    function resolveClaimingSource(source) {
        const enriched = {
            id: source.id || "",
            name: displaySourceName(source),
            activation: source.activation || "unknown",
            kind: source.kind || "",
            synthetic: !!source.synthetic,
            path: source.path || "",
            resolved: false,
            actionable: false,
            modIndex: -1,
            modKey: "",
            componentKey: "",
            modName: "",
            type: "",
            enabled: false,
            state: source.activation || "unknown",
            stateLabel: stateLabelFor(source.activation || "unknown"),
            hint: ""
        };
        const targetKey = componentKeyForSourceId(enriched.id);
        const matches = [];
        if (targetKey.length > 0) {
            for (let modIndex = 0; modIndex < page.mods.length; modIndex++) {
                const mod = page.mods[modIndex];
                const components = mod.components && mod.components.length > 0 ? mod.components : [mod];
                for (const component of components) {
                    if (component.key && component.key.toLowerCase() === targetKey.toLowerCase())
                        matches.push({
                            modIndex: modIndex,
                            mod: mod,
                            component: component
                        });
                }
            }
        }
        if (matches.length === 1) {
            const match = matches[0];
            const component = match.component;
            enriched.resolved = true;
            enriched.modIndex = match.modIndex;
            enriched.modKey = match.mod.key || "";
            enriched.componentKey = component.key || "";
            enriched.modName = match.mod.name || enriched.name;
            enriched.type = component.type || "";
            enriched.state = component.state || (component.enabled ? "enabled" : "disabled");
            enriched.enabled = enriched.state === "enabled";
            enriched.stateLabel = stateLabelFor(enriched.state);
            if (component.canToggle) {
                enriched.actionable = true;
            } else {
                enriched.hint = component.toggleHint || "This mod's enabled state cannot be changed from here.";
            }
        } else if (matches.length > 1) {
            enriched.hint = "Multiple Inventory mods match this source.";
        } else if (enriched.synthetic) {
            enriched.hint = "LML system folder — not an Inventory mod.";
        } else if (enriched.state === "missing") {
            enriched.hint = "Registered in LML, but this mod folder is missing.";
        } else if (enriched.state === "unlisted") {
            enriched.hint = "No matching entry exists in lml/mods.xml.";
        } else if (enriched.state === "unknown") {
            enriched.hint = targetKey.length > 0 ? "Not found in Inventory for this game folder." : "This source's enabled state could not be read.";
        } else {
            enriched.hint = "Not found in Inventory for this game folder.";
        }
        return enriched;
    }

    function claimingSourcesFor(finding) {
        if (!finding)
            return [];
        const structured = finding.sources || [];
        if (structured.length > 0)
            return structured.map(source => resolveClaimingSource(source));
        return (finding.sourceModIds || []).map(name => resolveClaimingSource({
                id: "",
                name: name,
                activation: "unknown",
                kind: "",
                synthetic: false,
                path: ""
            }));
    }

    function selectedFinding() {
        if (filteredFindings.length === 0)
            return ({});
        return filteredFindings[Math.max(0, Math.min(selectedIndex, filteredFindings.length - 1))];
    }

    function refreshClaimingSources() {
        currentClaimingSources = claimingSourcesFor(selectedFinding());
    }

    function warnings() {
        return controller && controller.result && controller.result.warnings ? controller.result.warnings : [];
    }

    function rebuildFilteredFindings() {
        const all = findings();
        const selectedStillExists = selectedFindingKey.length === 0 || all.some(item => findingKey(item) === selectedFindingKey);
        if (!selectedStillExists)
            selectedFindingKey = "";
        const needle = query.trim().toLowerCase();
        filteredFindings = all.filter(item => {
            const categoryMatches = categoryFilter === "All categories" || item.category === categoryFilter;
            const text = [item.category, item.description, item.resourceId, ...(item.sourceModIds || []), ...(item.evidencePaths || [])].join(" ").toLowerCase();
            return categoryMatches && (!needle || text.includes(needle));
        });

        let nextIndex = selectedFindingKey.length > 0 ? filteredFindings.findIndex(item => findingKey(item) === selectedFindingKey) : -1;
        if (nextIndex < 0 && selectedFindingKey.length === 0 && filteredFindings.length > 0) {
            nextIndex = 0;
            selectedFindingKey = findingKey(filteredFindings[0]);
        }

        // A filter may hide the selected row. Move the list cursor to a visible
        // row while keeping the selection key so clearing the filter restores it.
        suppressListSelection = true;
        selectedIndex = nextIndex >= 0 ? nextIndex : filteredFindings.length > 0 ? 0 : -1;
        Qt.callLater(() => page.suppressListSelection = false);
        refreshClaimingSources();
    }

    function categoryOptions() {
        const values = ["All categories"];
        findings().forEach(item => {
            if (item.category && values.indexOf(item.category) === -1)
                values.push(item.category);
        });
        return values;
    }

    function displayCategory(value) {
        if (!value || value === "All categories")
            return value || "Conflict";
        return value.replace(/([a-z])([A-Z])/g, "$1 $2").replace(/[_-]+/g, " ").replace(/\b\w/g, letter => letter.toUpperCase());
    }

    function categoryLabels() {
        return categoryOptions().map(value => displayCategory(value));
    }

    onQueryChanged: rebuildFilteredFindings()
    onCategoryFilterChanged: rebuildFilteredFindings()
    onModsChanged: refreshClaimingSources()
    onSelectedIndexChanged: refreshClaimingSources()
    onCompactChanged: if (!compact)
        compactDetail = false
    Component.onCompleted: rebuildFilteredFindings()

    Connections {
        target: page.controller
        function onResultChanged() {
            page.resultsStale = false;
            page.rebuildFilteredFindings();
            if (!page.controller || !page.controller.hasResult)
                page.warningsOpen = false;
        }
    }

    onGamePathChanged: {
        warningsOpen = false;
        resultsStale = false;
    }

    ColumnLayout {
        anchors.fill: parent
        spacing: 0

        ScrollView {
            id: pageScroll
            Layout.fillWidth: true
            Layout.fillHeight: true
            contentWidth: availableWidth
            clip: true
            ScrollBar.vertical.policy: ScrollBar.AsNeeded

            ColumnLayout {
                width: pageScroll.availableWidth
                spacing: 0

                RowLayout {
                    Layout.fillWidth: true
                    Layout.leftMargin: page.compact ? 24 : 32
                    Layout.rightMargin: page.compact ? 24 : 32
                    Layout.topMargin: 24
                    Layout.bottomMargin: 8
                    spacing: 16

                    ColumnLayout {
                        Layout.fillWidth: true
                        spacing: 5
                        Text {
                            text: page.compact && page.compactDetail ? "Conflict finding" : "Conflict scanner"
                            color: theme.text
                            font.family: theme.heading
                            font.pixelSize: 36
                            font.weight: Font.Bold
                        }
                        Caption {
                            Layout.fillWidth: true
                            text: "Read-only inspection of mod files and resource entries in the selected game folder."
                            wrapMode: Text.WordWrap
                        }
                    }
                    ActionButton {
                        visible: page.compact && page.compactDetail
                        text: "Back to findings"
                        quiet: true
                        Accessible.name: "Back to conflict findings"
                        onClicked: page.compactDetail = false
                    }
                    ActionButton {
                        text: page.controller && page.controller.scanning ? "Scanning…" : "Scan conflicts"
                        primary: true
                        enabled: !!page.controller && !!page.gamePath && !page.controller.scanning
                        Accessible.name: page.controller && page.controller.scanning ? "Scanning for conflicts" : "Scan game folder for conflicts"
                        onClicked: page.controller.scanAsync()
                    }
                }

                RowLayout {
                    visible: !!page.controller && page.controller.hasResult
                    Layout.fillWidth: true
                    Layout.leftMargin: page.compact ? 24 : 32
                    Layout.rightMargin: page.compact ? 24 : 32
                    Layout.bottomMargin: 12
                    ActionButton {
                        id: scanNotesButton
                        objectName: "scanNotesButton"
                        z: 2
                        Layout.preferredWidth: 150
                        Layout.preferredHeight: 36
                        Layout.alignment: Qt.AlignRight
                        text: "Scan notes (" + page.warnings().length + ")"
                        quiet: true
                        Accessible.name: "Open scan notes, " + page.warnings().length + (page.warnings().length === 1 ? " note" : " notes")
                        onClicked: page.warningsOpen = true
                    }
                }

                RowLayout {
                    Layout.fillWidth: true
                    Layout.leftMargin: page.compact ? 24 : 32
                    Layout.rightMargin: page.compact ? 24 : 32
                    Layout.bottomMargin: 20
                    spacing: 8
                    Text {
                        text: page.gamePath || "Select a game folder to scan."
                        color: theme.muted
                        font.family: theme.mono
                        font.pixelSize: 11
                        elide: Text.ElideMiddle
                        Layout.fillWidth: true
                        Accessible.name: "Selected game folder: " + (page.gamePath || "none")
                    }
                    Text {
                        visible: !!page.controller && page.controller.hasResult
                        text: page.controller && page.controller.result ? page.controller.result.sourceCount + " sources · " + page.controller.result.claimCount + " resource entries" : ""
                        color: theme.muted
                        font.pixelSize: 12
                        Accessible.name: text
                    }
                }

                Rectangle {
                    Layout.fillWidth: true
                    Layout.leftMargin: page.compact ? 24 : 32
                    Layout.rightMargin: page.compact ? 24 : 32
                    Layout.bottomMargin: 16
                    implicitHeight: limitation.implicitHeight + 20
                    color: theme.panel
                    border.color: theme.line
                    border.width: 1
                    Text {
                        id: limitation
                        anchors.fill: parent
                        anchors.margins: 10
                        text: "A reported overlap is evidence of competing file claims, not proof of what the game loads. Runtime scripts, load order, and game behavior are not evaluated."
                        color: theme.muted
                        font.pixelSize: 12
                        wrapMode: Text.WordWrap
                        verticalAlignment: Text.AlignVCenter
                    }
                }

                Label {
                    visible: !!page.controller && page.controller.error.length > 0
                    Layout.fillWidth: true
                    Layout.leftMargin: page.compact ? 24 : 32
                    Layout.rightMargin: page.compact ? 24 : 32
                    Layout.bottomMargin: 16
                    text: "Scan failed: " + (page.controller ? page.controller.error : "")
                    color: theme.gold
                    wrapMode: Text.WordWrap
                    Accessible.name: text
                }

                RowLayout {
                    visible: !!page.controller && page.controller.hasResult && !page.compactDetail
                    Layout.fillWidth: true
                    Layout.leftMargin: page.compact ? 24 : 32
                    Layout.rightMargin: page.compact ? 24 : 32
                    Layout.bottomMargin: 12
                    spacing: 10
                    TextField {
                        id: searchField
                        objectName: "conflictSearch"
                        Layout.fillWidth: true
                        Layout.preferredHeight: 38
                        placeholderText: "Search findings, resources, sources, or paths"
                        Accessible.name: "Search conflict findings"
                        selectByMouse: true
                        onTextChanged: page.query = text
                        background: Rectangle {
                            color: theme.field
                            border.width: searchField.activeFocus ? 2 : 1
                            border.color: searchField.activeFocus ? theme.gold : theme.line
                            radius: 3
                        }
                    }
                    ComboBox {
                        id: categoryBox
                        objectName: "conflictCategoryFilter"
                        Layout.preferredWidth: page.compact ? 150 : 190
                        Layout.preferredHeight: 38
                        model: page.categoryLabels()
                        currentIndex: Math.max(0, page.categoryOptions().indexOf(page.categoryFilter))
                        Accessible.name: "Filter findings by category"
                        onActivated: page.categoryFilter = page.categoryOptions()[currentIndex]
                    }
                }

                Label {
                    visible: !!page.controller && page.controller.scanning
                    Layout.fillWidth: true
                    Layout.margins: 32
                    text: "Inspecting files and resource claims…"
                    color: theme.gold
                    Accessible.name: text
                }

                Label {
                    visible: !page.controller || (!page.controller.hasResult && !page.controller.scanning && (!page.controller.error || page.controller.error.length === 0))
                    Layout.fillWidth: true
                    Layout.leftMargin: page.compact ? 24 : 32
                    Layout.rightMargin: page.compact ? 24 : 32
                    Layout.topMargin: 24
                    Layout.bottomMargin: 24
                    text: page.gamePath ? "No scan yet. Run a read-only scan to inspect mod resource claims." : "Choose a game folder before scanning its mods."
                    color: theme.muted
                    wrapMode: Text.WordWrap
                }

                Label {
                    visible: !!page.controller && page.controller.hasResult && page.filteredFindings.length === 0 && !page.compactDetail
                    Layout.fillWidth: true
                    Layout.leftMargin: page.compact ? 24 : 32
                    Layout.rightMargin: page.compact ? 24 : 32
                    Layout.topMargin: 20
                    Layout.bottomMargin: 20
                    text: page.findings().length === 0 ? "No conflicts detected. Scan notes may still list missing files or resources the scanner could not resolve. Notes do not confirm compatibility or runtime behavior." : "No findings match this search or category."
                    color: theme.muted
                    wrapMode: Text.WordWrap
                }

                SplitView {
                    id: resultsSplit
                    visible: !!page.controller && page.controller.hasResult && page.filteredFindings.length > 0
                    Layout.fillWidth: true
                    Layout.preferredHeight: page.compact ? 500 : Math.max(430, page.height - 330)
                    Layout.leftMargin: page.compact ? 24 : 32
                    Layout.rightMargin: page.compact ? 24 : 32
                    orientation: page.compact ? Qt.Vertical : Qt.Horizontal
                    handle: Rectangle {
                        implicitWidth: resultsSplit.orientation === Qt.Horizontal ? 5 : parent.width
                        implicitHeight: resultsSplit.orientation === Qt.Vertical ? 5 : parent.height
                        color: SplitHandle.pressed ? theme.red : SplitHandle.hovered ? theme.redHover : theme.line
                    }

                    Item {
                        SplitView.preferredWidth: page.compact ? resultsSplit.width : 350
                        SplitView.minimumWidth: page.compact ? 0 : 250
                        SplitView.minimumHeight: page.compact ? 180 : 0
                        SplitView.fillWidth: !page.compact
                        SplitView.fillHeight: page.compact
                        visible: !page.compact || !page.compactDetail
                        ListView {
                            id: findingList
                            objectName: "conflictFindingList"
                            anchors.fill: parent
                            clip: true
                            model: page.filteredFindings
                            currentIndex: Math.max(0, page.selectedIndex)
                            boundsBehavior: Flickable.StopAtBounds
                            ScrollBar.vertical: ScrollBar {
                                policy: ScrollBar.AsNeeded
                            }
                            delegate: ConflictFindingRow {
                                required property int index
                                required property var modelData
                                width: findingList.width
                                finding: modelData
                                selected: index === page.selectedIndex
                                objectName: "conflictFinding_" + index
                                onClicked: {
                                    page.selectFinding(modelData, index, true);
                                }
                                Keys.onPressed: event => {
                                    if (event.key === Qt.Key_Up || event.key === Qt.Key_Down) {
                                        page.moveSelection(event.key === Qt.Key_Up ? -1 : 1);
                                        event.accepted = true;
                                    } else if (event.key === Qt.Key_Return || event.key === Qt.Key_Enter || event.key === Qt.Key_Space) {
                                        page.selectFinding(modelData, index, true);
                                        event.accepted = true;
                                    }
                                }
                            }
                            onCurrentIndexChanged: {
                                if (page.suppressListSelection || currentIndex < 0 || currentIndex >= page.filteredFindings.length)
                                    return;
                                const item = page.filteredFindings[currentIndex];
                                const key = page.findingKey(item);
                                if (key !== page.selectedFindingKey)
                                    page.selectFinding(item, currentIndex, false);
                            }
                            Keys.onPressed: event => {
                                if (event.key === Qt.Key_Up || event.key === Qt.Key_Down) {
                                    page.moveSelection(event.key === Qt.Key_Up ? -1 : 1);
                                    event.accepted = true;
                                }
                            }
                        }
                    }

                    ConflictFindingDetail {
                        SplitView.preferredWidth: page.compact ? resultsSplit.width : 600
                        SplitView.minimumWidth: page.compact ? 0 : 360
                        SplitView.fillWidth: true
                        SplitView.fillHeight: true
                        visible: !page.compact || page.compactDetail
                        finding: page.filteredFindings.length > 0 ? page.filteredFindings[Math.max(0, Math.min(page.selectedIndex, page.filteredFindings.length - 1))] : ({})
                        claimingSources: page.currentClaimingSources
                        sourceActionsEnabled: page.sourceActionsEnabled
                        stale: page.resultsStale
                        sourceCount: page.controller && page.controller.result ? page.controller.result.sourceCount || 0 : 0
                        claimCount: page.controller && page.controller.result ? page.controller.result.claimCount || 0 : 0
                        onToggleSourceRequested: source => page.sourceToggleRequested(source)
                        onOpenSourceRequested: source => page.openModRequested(source.modIndex)
                    }
                }
            }
        }
    }

    ConflictWarningList {
        id: warningSheet
        objectName: "scanNotesSheet"
        anchors.left: parent.left
        anchors.right: parent.right
        anchors.bottom: parent.bottom
        anchors.leftMargin: page.compact ? 12 : 24
        anchors.rightMargin: page.compact ? 12 : 24
        warnings: page.warnings()
        opened: page.warningsOpen
        onCloseRequested: {
            page.warningsOpen = false;
            Qt.callLater(() => scanNotesButton.forceActiveFocus());
        }
    }
}
