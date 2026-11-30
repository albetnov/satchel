pragma ComponentBehavior: Bound

import QtQuick
import QtQuick.Controls
import QtQuick.Dialogs
import QtQuick.Layouts

Item {
    id: page
    objectName: "exceptionReporterPage"

    property var controller: null
    required property string gamePath
    required property bool compact
    property string selectedFindingId: ""
    property bool compactDetail: false
    property bool notesOpen: false

    signal backRequested

    Theme {
        id: theme
    }

    function report() {
        return controller && controller.result ? controller.result : ({});
    }
    function allFindings() {
        return report().runtimeFindings || [];
    }
    function collectionNotes() {
        return (report().warnings || []).filter(note => note.category === "COLLECTION_NOTE");
    }
    function addPaths(current, urls) {
        const next = current ? current.slice() : [];
        urls.forEach(url => {
            const path = url.toLocalFile ? url.toLocalFile() : url.toString();
            if (next.indexOf(path) < 0)
                next.push(path);
        });
        return next;
    }
    function findingTitle(item) {
        return item.title || item.category || "Diagnostic finding";
    }
    function selectFinding(item) {
        selectedFindingId = item.id || "";
        if (compact)
            compactDetail = true;
    }
    function selectedFinding() {
        const rows = allFindings();
        return rows.find(item => item.id === selectedFindingId) || rows[0] || ({});
    }
    function selectedFindingIndex() {
        return allFindings().findIndex(item => item.id === selectedFindingId);
    }
    function moveFindingSelection(delta) {
        const rows = allFindings();
        if (rows.length === 0)
            return;
        const current = Math.max(0, selectedFindingIndex());
        const next = Math.max(0, Math.min(rows.length - 1, current + delta));
        selectedFindingId = rows[next].id || "";
        findingList.positionViewAtIndex(next, ListView.Contain);
        Qt.callLater(() => {
            const row = findingList.itemAtIndex(next);
            if (row)
                row.forceActiveFocus();
        });
    }
    onCompactChanged: if (!compact)
        compactDetail = false
    onCompactDetailChanged: if (compact && compactDetail)
        Qt.callLater(() => scroll.contentItem.contentY = 0)
    onGamePathChanged: if (controller)
        controller.gamePath = gamePath

    function clearAttachments() {
        if (!controller)
            return;
        controller.lmlLogPaths = [];
        controller.protonLogPaths = [];
        controller.protonCrashFilePaths = [];
        controller.crashFilePaths = [];
    }

    FileDialog {
        id: lmlPicker
        title: "Add LML log files"
        fileMode: FileDialog.OpenFiles
        nameFilters: ["Log files (*.log *.txt)", "All files (*)"]
        onAccepted: if (page.controller)
            page.controller.lmlLogPaths = page.addPaths(page.controller.lmlLogPaths, selectedFiles)
    }
    FileDialog {
        id: protonPicker
        title: "Add Proton log files"
        fileMode: FileDialog.OpenFiles
        nameFilters: ["Log files (*.log *.txt)", "All files (*)"]
        onAccepted: if (page.controller)
            page.controller.protonLogPaths = page.addPaths(page.controller.protonLogPaths, selectedFiles)
    }
    FileDialog {
        id: crashPicker
        title: "Add crash artifacts"
        fileMode: FileDialog.OpenFiles
        nameFilters: ["Crash and dump files (*.dmp *.mdmp *.log *.txt)", "All files (*)"]
        onAccepted: if (page.controller)
            page.controller.crashFilePaths = page.addPaths(page.controller.crashFilePaths, selectedFiles)
    }
    FileDialog {
        id: exportPicker
        title: "Export diagnostic report"
        fileMode: FileDialog.SaveFile
        defaultSuffix: "json"
        nameFilters: ["JSON report (*.json)"]
        onAccepted: if (page.controller)
            page.controller.exportJson(selectedFile.toString())
    }

    Connections {
        target: page.controller
        function onResultChanged() {
            const rows = page.allFindings();
            if (rows.length > 0 && !rows.some(item => item.id === page.selectedFindingId))
                page.selectedFindingId = rows[0].id || "";
            else if (rows.length === 0)
                page.selectedFindingId = "";
        }
        function onExportFinished(success, path, error) {
            page.exportMessage = success ? "Report exported to " + path : "Export failed: " + error;
        }
    }
    property string exportMessage: ""

    ColumnLayout {
        anchors.fill: parent
        spacing: 0
        ScrollView {
            id: scroll
            Layout.fillWidth: true
            Layout.fillHeight: true
            contentWidth: availableWidth
            clip: true
            ScrollBar.vertical.policy: ScrollBar.AsNeeded
            ColumnLayout {
                width: scroll.availableWidth
                spacing: 0
                RowLayout {
                    Layout.fillWidth: true
                    Layout.leftMargin: page.compact ? 24 : 32
                    Layout.rightMargin: page.compact ? 24 : 32
                    Layout.topMargin: 24
                    Layout.bottomMargin: 10
                    spacing: 16
                    ColumnLayout {
                        Layout.fillWidth: true
                        spacing: 4
                        Text {
                            text: page.compact && page.compactDetail ? "Report finding" : "Exception reporter"
                            color: theme.text
                            font.family: theme.heading
                            font.pixelSize: 36
                            font.weight: Font.Bold
                        }
                        Caption {
                            Layout.fillWidth: true
                            text: "Collect local logs and inspect evidence linked to this game folder."
                            wrapMode: Text.WordWrap
                        }
                    }
                    ActionButton {
                        visible: page.compact && page.compactDetail
                        text: "Back to report"
                        quiet: true
                        Accessible.name: "Back to diagnostic report"
                        onClicked: {
                            page.compactDetail = false;
                            Qt.callLater(() => {
                                const row = findingList.itemAtIndex(Math.max(0, page.selectedFindingIndex()));
                                if (row)
                                    row.forceActiveFocus();
                            });
                        }
                    }
                    ActionButton {
                        text: page.controller && page.controller.collecting ? "Creating report…" : "Create report"
                        primary: true
                        visible: !page.compact || !page.compactDetail
                        enabled: !!page.controller && !!page.gamePath && !page.controller.collecting
                        Accessible.name: page.controller && page.controller.collecting ? "Creating diagnostic report" : "Create diagnostic report"
                        onClicked: {
                            page.controller.gamePath = page.gamePath;
                            page.controller.collectAsync();
                        }
                    }
                }

                Flow {
                    visible: !page.compact || !page.compactDetail
                    Layout.fillWidth: true
                    Layout.leftMargin: page.compact ? 24 : 32
                    Layout.rightMargin: page.compact ? 24 : 32
                    Layout.bottomMargin: 14
                    spacing: 8
                    ActionButton {
                        text: "Add LML logs"
                        onClicked: lmlPicker.open()
                    }
                    ActionButton {
                        text: "Add Proton logs"
                        onClicked: protonPicker.open()
                    }
                    ActionButton {
                        text: "Add crash files"
                        onClicked: crashPicker.open()
                    }
                    ActionButton {
                        visible: !!page.controller && !!page.controller.hasResult
                        text: "Export JSON"
                        quiet: true
                        onClicked: exportPicker.open()
                    }
                    ActionButton {
                        visible: page.controller && (page.controller.lmlLogPaths.length + page.controller.protonLogPaths.length + page.controller.protonCrashFilePaths.length + page.controller.crashFilePaths.length) > 0
                        text: "Clear attachments"
                        quiet: true
                        Accessible.name: "Clear all attached diagnostic files"
                        onClicked: page.clearAttachments()
                    }
                }

                Label {
                    visible: (!page.compact || !page.compactDetail) && !!page.controller && (page.controller.status.length > 0 || page.controller.error.length > 0)
                    Layout.fillWidth: true
                    Layout.leftMargin: page.compact ? 24 : 32
                    Layout.rightMargin: page.compact ? 24 : 32
                    Layout.bottomMargin: 10
                    text: page.controller && page.controller.error.length ? "Report failed: " + page.controller.error : (page.controller ? page.controller.status : "")
                    color: page.controller && page.controller.error.length ? theme.gold : theme.muted
                    wrapMode: Text.WordWrap
                }
                Label {
                    visible: (!page.compact || !page.compactDetail) && page.exportMessage.length > 0
                    Layout.fillWidth: true
                    Layout.leftMargin: page.compact ? 24 : 32
                    Layout.rightMargin: page.compact ? 24 : 32
                    Layout.bottomMargin: 10
                    text: page.exportMessage
                    color: theme.gold
                    wrapMode: Text.WordWrap
                }

                Rectangle {
                    visible: !page.compact || !page.compactDetail
                    Layout.fillWidth: true
                    Layout.leftMargin: page.compact ? 24 : 32
                    Layout.rightMargin: page.compact ? 24 : 32
                    Layout.bottomMargin: 18
                    implicitHeight: limitText.implicitHeight + 20
                    color: theme.panel
                    border.color: theme.line
                    border.width: 1
                    Text {
                        id: limitText
                        anchors.fill: parent
                        anchors.margins: 10
                        text: "Reports contain only the selected game context and attached artifacts. Runtime findings are based on available diagnostic evidence and do not establish cause or compatibility. Static overlaps are shown in Conflict Scanner and included in exported reports. Proton log discovery is limited to the standard Proton log location or configured log directory. Crash files are included when selected or when a crash directory is configured."
                        color: theme.muted
                        font.pixelSize: 12
                        wrapMode: Text.WordWrap
                        verticalAlignment: Text.AlignVCenter
                    }
                }

                RowLayout {
                    visible: !!page.controller && !!page.controller.hasResult && !page.compactDetail
                    Layout.fillWidth: true
                    Layout.leftMargin: page.compact ? 24 : 32
                    Layout.rightMargin: page.compact ? 24 : 32
                    Layout.bottomMargin: 12
                    spacing: 8
                    Label {
                        Layout.fillWidth: true
                        text: (page.report().artifacts || []).length + " artifacts · " + (page.report().events || []).length + " recorded log lines · " + page.allFindings().length + " findings"
                        color: theme.muted
                        Accessible.name: text
                    }
                    ActionButton {
                        text: "Notes (" + page.collectionNotes().length + ")"
                        quiet: true
                        onClicked: notesDialog.open()
                    }
                }

                RowLayout {
                    visible: (!page.compact || !page.compactDetail) && (!page.controller || !page.controller.hasResult)
                    Layout.fillWidth: true
                    Layout.leftMargin: page.compact ? 24 : 32
                    Layout.rightMargin: page.compact ? 24 : 32
                    Layout.bottomMargin: 16
                    spacing: 8
                    Text {
                        Layout.fillWidth: true
                        text: "Attached files\n" + (page.controller ? [...page.controller.lmlLogPaths, ...page.controller.protonLogPaths, ...page.controller.protonCrashFilePaths, ...page.controller.crashFilePaths].join("\n") : "None")
                        color: theme.muted
                        wrapMode: Text.WordWrap
                        font.family: theme.mono
                        font.pixelSize: 11
                        Layout.maximumWidth: page.compact ? 300 : 600
                        Accessible.name: text
                    }
                    Label {
                        text: page.gamePath || "Choose a game folder before creating a report."
                        color: theme.muted
                        font.family: theme.mono
                        font.pixelSize: 11
                        elide: Text.ElideMiddle
                        Layout.maximumWidth: page.compact ? 200 : 360
                        Accessible.name: "Selected game folder: " + (page.gamePath || "none")
                    }
                }
                Label {
                    visible: (!page.compact || !page.compactDetail) && !!page.controller && !!page.controller.hasResult
                    Layout.fillWidth: true
                    Layout.leftMargin: page.compact ? 24 : 32
                    Layout.rightMargin: page.compact ? 24 : 32
                    Layout.bottomMargin: 14
                    text: (page.controller.protonLogDir ? "Proton log directory: " + page.controller.protonLogDir : Qt.platform.os === "linux" ? "Proton log: standard home location checked on Linux" : "Proton log: configured directory only") + " · " + (page.controller.protonCrashDir ? "Crash directory: " + page.controller.protonCrashDir : "Crash directory checked only when configured")
                    color: theme.muted
                    font.family: theme.mono
                    font.pixelSize: 11
                    wrapMode: Text.WrapAnywhere
                    Accessible.name: text
                }

                ColumnLayout {
                    visible: (!page.compact || !page.compactDetail) && !!page.controller && !!page.controller.hasResult
                    Layout.fillWidth: true
                    Layout.leftMargin: page.compact ? 24 : 32
                    Layout.rightMargin: page.compact ? 24 : 32
                    Layout.bottomMargin: 16
                    spacing: 0
                    Label {
                        text: "Collected artifacts"
                        color: theme.text
                        font.family: theme.heading
                        font.pixelSize: 23
                        font.weight: Font.Bold
                        Layout.bottomMargin: 6
                    }
                    Repeater {
                        model: page.report().artifacts || []
                        delegate: ColumnLayout {
                            required property var modelData
                            Layout.fillWidth: true
                            spacing: 3
                            Label {
                                text: (modelData.type || "Artifact") + (modelData.format ? " · " + modelData.format : "") + (modelData.size ? " · " + modelData.size + " bytes" : "")
                                color: theme.text
                                font.pixelSize: 13
                                Layout.fillWidth: true
                                wrapMode: Text.WordWrap
                            }
                            Text {
                                text: modelData.path || modelData.location || "Location unavailable"
                                color: theme.muted
                                font.family: theme.mono
                                font.pixelSize: 11
                                wrapMode: Text.WrapAnywhere
                                Layout.fillWidth: true
                                Accessible.name: "Artifact location: " + text
                            }
                            Rule {
                                Layout.fillWidth: true
                                Layout.topMargin: 5
                                Layout.bottomMargin: 5
                            }
                        }
                    }
                    Label {
                        visible: (page.report().artifacts || []).length === 0
                        text: "No readable artifacts were collected."
                        color: theme.muted
                    }
                    Caption {
                        Layout.fillWidth: true
                        Layout.topMargin: 5
                        text: "Artifact paths are shown locally for review. ScriptHookRDR2.log is collected from the selected game folder when present; exported traces redact file paths."
                        wrapMode: Text.WordWrap
                    }
                }

                ColumnLayout {
                    visible: (!page.compact || !page.compactDetail) && !!page.controller && !!page.controller.hasResult && (page.report().traceExcerpts || []).length > 0
                    Layout.fillWidth: true
                    Layout.leftMargin: page.compact ? 24 : 32
                    Layout.rightMargin: page.compact ? 24 : 32
                    Layout.bottomMargin: 18
                    spacing: 6
                    Label {
                        text: "ScriptHookRDR2.log traces"
                        color: theme.text
                        font.family: theme.heading
                        font.pixelSize: 23
                        font.weight: Font.Bold
                    }
                    Repeater {
                        model: page.report().traceExcerpts || []
                        delegate: ColumnLayout {
                            required property var modelData
                            Layout.fillWidth: true
                            spacing: 4
                            Caption {
                                text: modelData.source + " · recent captured trace, bounded to 100 lines"
                            }
                            ScrollView {
                                Layout.fillWidth: true
                                Layout.preferredHeight: Math.min(220, Math.max(84, (modelData.text || "").split("\n").length * 16 + 18))
                                clip: true
                                ScrollBar.vertical.policy: ScrollBar.AsNeeded
                                TextArea {
                                    text: modelData.text || "No trace lines were captured."
                                    readOnly: true
                                    selectByMouse: true
                                    wrapMode: TextEdit.NoWrap
                                    font.family: theme.mono
                                    font.pixelSize: 11
                                    color: theme.muted
                                    background: Rectangle {
                                        color: theme.rail
                                        radius: 3
                                        border.color: theme.line
                                        border.width: 1
                                    }
                                    Accessible.name: "Read-only ScriptHook log trace"
                                }
                            }
                        }
                    }
                }

                Label {
                    visible: (!page.compact || !page.compactDetail) && !!page.controller && !!page.controller.hasResult && page.allFindings().length === 0
                    Layout.fillWidth: true
                    Layout.leftMargin: page.compact ? 24 : 32
                    Layout.rightMargin: page.compact ? 24 : 32
                    Layout.topMargin: 16
                    Layout.bottomMargin: 16
                    text: "No runtime findings matched the recognized error patterns. Collected ScriptHook traces remain available above for inspection."
                    color: theme.muted
                    wrapMode: Text.WordWrap
                }

                SplitView {
                    id: findingsSplit
                    visible: !!page.controller && !!page.controller.hasResult && page.allFindings().length > 0
                    Layout.fillWidth: true
                    Layout.leftMargin: page.compact ? 24 : 32
                    Layout.rightMargin: page.compact ? 24 : 32
                    Layout.bottomMargin: 20
                    Layout.preferredHeight: page.compact ? (page.compactDetail ? 480 : Math.min(320, Math.max(96, page.allFindings().length * 76))) : Math.max(410, page.height - 350)
                    orientation: page.compact ? Qt.Vertical : Qt.Horizontal
                    handle: Rectangle {
                        implicitWidth: findingsSplit.orientation === Qt.Horizontal ? 5 : parent.width
                        implicitHeight: findingsSplit.orientation === Qt.Vertical ? 5 : parent.height
                        color: SplitHandle.pressed ? theme.red : SplitHandle.hovered ? theme.redHover : theme.line
                    }
                    ListView {
                        id: findingList
                        SplitView.preferredWidth: page.compact ? findingsSplit.width : 340
                        SplitView.minimumWidth: page.compact ? 0 : 230
                        SplitView.minimumHeight: 0
                        SplitView.preferredHeight: page.compact && !page.compactDetail ? Math.min(320, Math.max(96, page.allFindings().length * 76)) : 0
                        SplitView.fillHeight: !page.compact
                        clip: true
                        visible: !page.compact || !page.compactDetail
                        model: page.allFindings()
                        currentIndex: Math.max(0, page.selectedFindingIndex())
                        boundsBehavior: Flickable.StopAtBounds
                        ScrollBar.vertical: ScrollBar {
                            policy: ScrollBar.AsNeeded
                        }
                        delegate: Rectangle {
                            required property int index
                            required property var modelData
                            width: findingList.width
                            height: rowContent.implicitHeight + 24
                            color: rowMouse.pressed ? theme.selected : modelData.id === page.selectedFindingId ? theme.selected : rowMouse.containsMouse ? theme.hover : "transparent"
                            border.width: modelData.id === page.selectedFindingId || activeFocus ? 1 : 0
                            border.color: theme.gold
                            Column {
                                id: rowContent
                                anchors.fill: parent
                                anchors.margins: 12
                                spacing: 5
                                Text {
                                    text: page.findingTitle(modelData)
                                    color: theme.text
                                    font.pixelSize: 14
                                    font.weight: Font.DemiBold
                                    wrapMode: Text.WordWrap
                                    width: parent.width
                                }
                                Text {
                                    id: rowText
                                    text: (modelData.severity || "info") + " · " + (modelData.category || "finding") + (modelData.evidenceStrength ? " · " + modelData.evidenceStrength : "")
                                    color: theme.muted
                                    font.pixelSize: 12
                                    wrapMode: Text.WordWrap
                                    width: parent.width
                                }
                            }
                            MouseArea {
                                id: rowMouse
                                anchors.fill: parent
                                hoverEnabled: true
                                onClicked: {
                                    page.selectFinding(modelData);
                                    parent.forceActiveFocus();
                                }
                                cursorShape: Qt.PointingHandCursor
                            }
                            Accessible.role: Accessible.ListItem
                            Accessible.name: page.findingTitle(modelData) + ", " + rowText.text
                            Accessible.focusable: true
                            activeFocusOnTab: true
                            Keys.onReturnPressed: page.selectFinding(modelData)
                            Keys.onEnterPressed: page.selectFinding(modelData)
                            Keys.onPressed: event => {
                                if (event.key === Qt.Key_Up || event.key === Qt.Key_Down) {
                                    page.moveFindingSelection(event.key === Qt.Key_Up ? -1 : 1);
                                    event.accepted = true;
                                }
                            }
                        }
                    }
                    ExceptionFindingDetail {
                        SplitView.preferredWidth: page.compact ? findingsSplit.width : 600
                        SplitView.minimumWidth: page.compact ? 0 : 340
                        SplitView.fillWidth: true
                        SplitView.fillHeight: true
                        visible: !page.compact || page.compactDetail
                        finding: page.selectedFinding()
                    }
                }
                Label {
                    visible: !!page.controller && !!page.controller.hasResult && !page.compactDetail
                    Layout.fillWidth: true
                    Layout.leftMargin: page.compact ? 24 : 32
                    Layout.rightMargin: page.compact ? 24 : 32
                    Layout.bottomMargin: 24
                    text: "Report " + (page.report().reportId || "") + " · generated " + (page.report().generatedAt || "") + " · " + (page.report().platform || "")
                    color: theme.muted
                    font.pixelSize: 11
                    wrapMode: Text.WordWrap
                }
            }
        }
    }

    Dialog {
        id: notesDialog
        anchors.centerIn: Overlay.overlay
        width: Math.min(page.width - 32, 600)
        height: Math.min(page.height - 32, 480)
        modal: true
        title: "Collection notes"
        standardButtons: Dialog.Close
        onClosed: page.notesOpen = false
        onOpened: notesList.forceActiveFocus()
        contentItem: ColumnLayout {
            spacing: 10
            ListView {
                id: notesList
                Layout.fillWidth: true
                Layout.fillHeight: true
                clip: true
                focus: true
                model: page.collectionNotes()
                delegate: Label {
                    required property var modelData
                    width: ListView.view.width
                    padding: 10
                    text: (modelData.category || "Note") + ": " + (modelData.message || "") + (modelData.detail ? "\n" + modelData.detail : "")
                    color: theme.muted
                    wrapMode: Text.WordWrap
                }
            }
            Label {
                visible: (page.report().suggestedActions || []).length > 0
                text: "Suggested actions: " + (page.report().suggestedActions || []).join(" · ")
                color: theme.gold
                wrapMode: Text.WordWrap
                Layout.fillWidth: true
            }
        }
    }
}
