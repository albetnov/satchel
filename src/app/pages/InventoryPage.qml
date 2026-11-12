pragma ComponentBehavior: Bound

import QtQuick
import QtQuick.Controls
import QtQuick.Layouts

Item {
    id: page
    required property var host
    required property var theme
    readonly property bool compact: page.host.compact

    function loadSelectedFiles() {
        const mod = page.host.selectedMod;
        modFileController.loadIni(page.host.gamePath, mod.key ? (mod.iniPath || "") : "");
        modFileController.loadLog(page.host.gamePath, mod.key ? (mod.logPath || "") : "");
    }
    function associatedRows() {
        const mod = page.host.selectedMod;
        if (!mod.key)
            return [];
        const rows = [
            {
                label: mod.path,
                detail: mod.type === "ASI" ? "ASI plugin · inferred" : "LML folder · inferred",
                kind: "entry"
            }
        ];
        for (const kind of ["ini", "log"]) {
            const path = mod[kind + "Path"] || "";
            if (path)
                rows.push({
                    label: path,
                    detail: (mod[kind + "Source"] === "manual" ? "Manually associated" : "Filename match · inferred") + (kind === "ini" ? " · configuration" : " · log"),
                    kind: kind,
                    source: mod[kind + "Source"]
                });
        }
        return rows;
    }

    component Heading: Text {
        color: page.theme.text
        font.family: page.theme.heading
        font.weight: Font.Bold
        font.pixelSize: 28
        renderType: Text.QtRendering
    }
    component Caption: Text {
        color: page.theme.muted
        font.pixelSize: 12
        wrapMode: Text.WordWrap
    }
    component Rule: Rectangle {
        Layout.fillWidth: true
        implicitHeight: 1
        color: page.theme.line
    }
    component Field: TextField {
        color: page.theme.text
        placeholderTextColor: page.theme.muted
        selectByMouse: true
        font.pixelSize: 13
        leftPadding: 12
        implicitHeight: 38
        background: Rectangle {
            radius: 3
            color: page.theme.field
            border.color: parent.activeFocus ? page.theme.gold : page.theme.line
        }
    }
    component Tag: Rectangle {
        property string text
        property color ink: page.theme.muted
        implicitWidth: tagText.implicitWidth + 14
        implicitHeight: 24
        radius: 3
        color: "transparent"
        border.color: page.theme.line
        Text {
            id: tagText
            anchors.centerIn: parent
            text: parent.text
            color: parent.ink
            font.pixelSize: 11
            font.weight: Font.DemiBold
        }
    }

    Dialog {
        id: associationDialog
        anchors.centerIn: parent
        modal: true
        title: "Associate " + (associationKind === "ini" ? "configuration file" : "log file")
        standardButtons: Dialog.Ok | Dialog.Cancel
        property string associationKind: "ini"
        property var associationCandidates: []
        onAccepted: {
            if (filePicker.currentIndex >= 0)
                modController.associateFile(page.host.selectedMod.key, associationKind, associationCandidates[filePicker.currentIndex].path);
        }
        contentItem: ColumnLayout {
            spacing: 12
            Label {
                text: "Choose a scanned file. Satchel will save this association for the selected game folder."
                color: page.theme.text
                wrapMode: Text.WordWrap
                Layout.fillWidth: true
            }
            ComboBox {
                id: filePicker
                Layout.fillWidth: true
                textRole: "path"
                model: associationDialog.associationCandidates
                enabled: count > 0
                Accessible.name: "Scanned files to associate"
            }
            Label {
                visible: associationDialog.associationCandidates.length === 0
                text: "No matching files were found. Rescan after adding the file."
                color: page.theme.muted
                wrapMode: Text.WordWrap
                Layout.fillWidth: true
            }
        }
    }

    SplitView {
        id: inventorySplit
        objectName: "inventorySplit"
        anchors.fill: parent
        orientation: Qt.Horizontal
        handle: Rectangle {
            objectName: "inventoryDivider"
            implicitWidth: 5
            color: SplitHandle.pressed || SplitHandle.hovered ? page.theme.red : page.theme.line
            visible: !page.host.compact
        }
        Rectangle {
            id: inventoryPane
            objectName: "inventoryPane"
            SplitView.minimumWidth: page.host.compact ? 0 : 240
            SplitView.maximumWidth: page.host.compact ? Infinity : 440
            SplitView.preferredWidth: 306
            SplitView.fillWidth: page.host.compact
            visible: !page.host.compact || !page.host.compactDetail
            color: page.theme.panel
            ColumnLayout {
                anchors.fill: parent
                spacing: 0
                ColumnLayout {
                    Layout.fillWidth: true
                    Layout.margins: 22
                    spacing: 16
                    RowLayout {
                        Layout.fillWidth: true
                        Heading {
                            text: "Inventory"
                            font.pixelSize: 28
                        }
                        Item {
                            Layout.fillWidth: true
                        }
                        Caption {
                            text: page.host.mods.length + " mods"
                        }
                    }
                    Field {
                        Layout.fillWidth: true
                        placeholderText: "Search mods…"
                        text: page.host.searchQuery
                        onTextEdited: page.host.searchQuery = text
                        Accessible.name: "Search detected mods"
                    }
                    RowLayout {
                        spacing: 6
                        Repeater {
                            model: ["All", "ASI", "LML"]
                            ActionButton {
                                required property int index
                                required property string modelData
                                text: modelData
                                implicitHeight: 30
                                leftPadding: 14
                                rightPadding: 14
                                primary: page.host.typeFilter === index
                                onClicked: page.host.typeFilter = index
                            }
                        }
                    }
                    Caption {
                        text: modController.error || (modController.scannedAt ? "Scanned " + modController.scannedAt + " · inferred entries" : "Mods have not been scanned yet.")
                        color: modController.error ? page.theme.gold : page.theme.muted
                        Layout.fillWidth: true
                    }
                }
                Rule {}
                ScrollView {
                    Layout.fillWidth: true
                    Layout.fillHeight: true
                    clip: true
                    contentWidth: availableWidth
                    Column {
                        width: parent.width
                        Repeater {
                            model: page.host.mods
                            delegate: Button {
                                id: modButton

                                required property var modelData
                                required property int index
                                width: parent.width
                                height: visible ? 88 : 0
                                visible: page.host.matches(modButton.modelData)
                                hoverEnabled: true
                                onClicked: page.host.selectMod(modButton.index)
                                background: Rectangle {
                                    color: page.host.selectedIndex === modButton.index ? page.theme.selected : modButton.hovered ? page.theme.field : "transparent"
                                    border.width: modButton.visualFocus ? 1 : 0
                                    border.color: page.theme.gold
                                    Rectangle {
                                        anchors.bottom: parent.bottom
                                        width: parent.width
                                        height: 1
                                        color: page.theme.line
                                        opacity: 0.45
                                    }
                                }
                                contentItem: ColumnLayout {
                                    anchors.fill: parent
                                    anchors.margins: 22
                                    spacing: 6
                                    RowLayout {
                                        Layout.fillWidth: true
                                        Text {
                                            text: modButton.modelData.name
                                            color: page.theme.text
                                            font.pixelSize: 14
                                            font.weight: Font.DemiBold
                                            Layout.fillWidth: true
                                            elide: Text.ElideRight
                                        }
                                        Text {
                                            text: modButton.modelData.type
                                            color: page.host.selectedIndex === modButton.index ? "#eea39a" : page.theme.muted
                                            font.pixelSize: 10
                                            font.weight: Font.Bold
                                        }
                                    }
                                    Caption {
                                        text: modButton.modelData.type === "ASI" ? "ASI plugin · inferred" : "LML folder · inferred"
                                        Layout.fillWidth: true
                                        maximumLineCount: 1
                                        elide: Text.ElideRight
                                    }
                                }
                                Accessible.name: modButton.modelData.name + ", " + modButton.modelData.type
                            }
                        }
                        Label {
                            width: parent.width - 44
                            x: 22
                            topPadding: 30
                            visible: page.host.mods.filter(mod => page.host.matches(mod)).length === 0
                            text: page.host.mods.length === 0 ? "No mods detected yet.\nUse Rescan to check this game folder." : "No matching mods.\nTry another name or choose All."
                            color: page.theme.muted
                            wrapMode: Text.WordWrap
                            lineHeight: 1.5
                        }
                    }
                }
                Caption {
                    text: "ASI and LML entries are detected from filenames and folders."
                    Layout.margins: 22
                    Layout.fillWidth: true
                }
            }
            Rectangle {
                anchors.right: parent.right
                height: parent.height
                width: 1
                color: page.theme.line
            }
        }
        ColumnLayout {
            SplitView.fillWidth: true
            SplitView.minimumWidth: page.host.compact ? 0 : 460
            spacing: 0
            visible: page.host.mods.length > 0 && (!page.host.compact || page.host.compactDetail)
            ColumnLayout {
                Layout.fillWidth: true
                Layout.margins: page.host.compact ? 24 : 32
                spacing: 12
                ActionButton {
                    text: "Back to inventory"
                    visible: page.host.compact
                    quiet: true
                    onClicked: page.host.compactDetail = false
                }
                RowLayout {
                    Layout.fillWidth: true
                    spacing: 12
                    Heading {
                        text: page.host.selectedMod.name
                        font.pixelSize: 36
                        Layout.fillWidth: true
                        elide: Text.ElideRight
                    }
                    Tag {
                        text: page.host.selectedMod.type
                        ink: page.theme.text
                    }
                }
                Caption {
                    text: page.host.selectedMod.path
                    Layout.fillWidth: true
                    font.pixelSize: 13
                }
                RowLayout {
                    Layout.topMargin: 4
                    spacing: 8
                    Tag {
                        text: "Detected entry"
                    }
                    Tag {
                        text: "Associations inferred"
                        ink: page.theme.gold
                    }
                }
            }
            TabBar {
                id: workspaceTabs
                Layout.fillWidth: true
                Layout.leftMargin: page.host.compact ? 24 : 32
                Layout.rightMargin: page.host.compact ? 24 : 32
                currentIndex: page.host.activeTab
                onCurrentIndexChanged: page.host.activeTab = currentIndex
                background: Rectangle {
                    color: "transparent"
                    Rectangle {
                        anchors.bottom: parent.bottom
                        width: parent.width
                        height: 1
                        color: page.theme.line
                    }
                }
                Repeater {
                    model: ["Overview", "Configuration", "Logs"]
                    TabButton {
                        id: tabButton

                        required property string modelData
                        text: modelData
                        width: implicitWidth + 24
                        implicitHeight: 44
                        contentItem: Text {
                            text: tabButton.text
                            color: tabButton.checked ? page.theme.text : page.theme.muted
                            font.pixelSize: 13
                            horizontalAlignment: Text.AlignHCenter
                            verticalAlignment: Text.AlignVCenter
                        }
                        background: Rectangle {
                            color: tabButton.hovered ? page.theme.field : "transparent"
                            border.width: tabButton.visualFocus ? 1 : 0
                            border.color: page.theme.gold
                            Rectangle {
                                anchors.bottom: parent.bottom
                                width: parent.width
                                height: 2
                                color: tabButton.checked ? page.theme.redHover : "transparent"
                            }
                        }
                    }
                }
            }
            StackLayout {
                currentIndex: page.host.activeTab
                Layout.fillWidth: true
                Layout.fillHeight: true
                ScrollView {
                    clip: true
                    contentWidth: availableWidth
                    ColumnLayout {
                        width: parent.width
                        spacing: 18
                        Item {
                            implicitHeight: 8
                        }
                        Heading {
                            text: "Associated files"
                            font.pixelSize: 23
                            Layout.leftMargin: 32
                        }
                        Caption {
                            text: "Filename matches are inferred. Review and adjust file links when needed."
                            Layout.leftMargin: 32
                            Layout.rightMargin: 32
                            Layout.fillWidth: true
                        }
                        Repeater {
                            model: page.associatedRows()
                            delegate: RowLayout {
                                id: fileRow

                                required property var modelData
                                Layout.fillWidth: true
                                Layout.leftMargin: 32
                                Layout.rightMargin: 32
                                Layout.bottomMargin: 10
                                ColumnLayout {
                                    Layout.fillWidth: true
                                    spacing: 6
                                    Text {
                                        text: fileRow.modelData.label
                                        font.family: page.theme.mono
                                        font.pixelSize: 13
                                        color: page.theme.text
                                        elide: Text.ElideMiddle
                                        Layout.fillWidth: true
                                    }
                                    Caption {
                                        text: fileRow.modelData.detail
                                    }
                                }
                                ActionButton {
                                    visible: fileRow.modelData.kind === "ini" || fileRow.modelData.kind === "log"
                                    enabled: !modFileController.iniDirty
                                    text: fileRow.modelData.source === "manual" ? "Reset" : "Change"
                                    onClicked: {
                                        if (fileRow.modelData.source === "manual")
                                            modController.clearAssociation(page.host.selectedMod.key, fileRow.modelData.kind);
                                        else {
                                            associationDialog.associationKind = fileRow.modelData.kind;
                                            associationDialog.associationCandidates = modController.candidateFiles.filter(file => file.kind === fileRow.modelData.kind);
                                            associationDialog.open();
                                        }
                                    }
                                }
                            }
                        }
                        Rule {
                            Layout.leftMargin: 32
                            Layout.rightMargin: 32
                        }
                        Caption {
                            text: "Associations are inferred from matching filenames unless you choose a file manually."
                            Layout.leftMargin: 32
                            Layout.rightMargin: 32
                            Layout.bottomMargin: 24
                            Layout.fillWidth: true
                        }
                        RowLayout {
                            Layout.leftMargin: 32
                            Layout.rightMargin: 32
                            ActionButton {
                                text: "Associate INI"
                                visible: !page.host.selectedMod.iniPath
                                enabled: !modFileController.iniDirty
                                onClicked: {
                                    associationDialog.associationKind = "ini";
                                    associationDialog.associationCandidates = modController.candidateFiles.filter(file => file.kind === "ini");
                                    associationDialog.open();
                                }
                            }
                            ActionButton {
                                text: "Associate log"
                                visible: !page.host.selectedMod.logPath
                                enabled: !modFileController.iniDirty
                                onClicked: {
                                    associationDialog.associationKind = "log";
                                    associationDialog.associationCandidates = modController.candidateFiles.filter(file => file.kind === "log");
                                    associationDialog.open();
                                }
                            }
                        }
                    }
                }
                ColumnLayout {
                    spacing: 0
                    RowLayout {
                        Layout.fillWidth: true
                        Layout.margins: page.host.compact ? 24 : 32
                        spacing: 12
                        ColumnLayout {
                            Layout.fillWidth: true
                            spacing: 5
                            Text {
                                text: modFileController.iniPath || "No INI file associated"
                                color: page.theme.text
                                font.pixelSize: 12
                                font.family: page.theme.mono
                                elide: Text.ElideMiddle
                                Layout.fillWidth: true
                            }
                            Caption {
                                text: modFileController.iniError || (modFileController.iniDirty ? "Unsaved changes" : "Changes are saved explicitly")
                                color: modFileController.iniError ? page.theme.gold : modFileController.iniDirty ? page.theme.gold : page.theme.muted
                            }
                        }
                        ActionButton {
                            objectName: "editorMode"
                            text: page.host.rawMode ? "Form view" : "Raw text"
                            visible: !!modFileController.iniPath && !modFileController.iniError
                            onClicked: page.host.rawMode = !page.host.rawMode
                        }
                        ActionButton {
                            text: "Reload"
                            visible: !!modFileController.iniError && !!modFileController.iniPath
                            onClicked: modFileController.reloadIni()
                        }
                    }
                    ScrollView {
                        visible: !!modFileController.iniPath && !modFileController.iniError && !page.host.rawMode
                        Layout.fillWidth: true
                        Layout.fillHeight: true
                        clip: true
                        contentWidth: availableWidth
                        ColumnLayout {
                            width: parent.width
                            spacing: 0
                            Repeater {
                                model: modFileController.iniSections
                                delegate: ColumnLayout {
                                    required property var modelData
                                    Layout.fillWidth: true
                                    Layout.topMargin: 12
                                    Heading {
                                        text: modelData.name
                                        font.pixelSize: 23
                                        Layout.leftMargin: 32
                                        Layout.rightMargin: 32
                                        Layout.bottomMargin: 8
                                    }
                                    Repeater {
                                        model: modelData.entries
                                        delegate: RowLayout {
                                            id: entryRow
                                            required property var modelData
                                            Layout.fillWidth: true
                                            Layout.leftMargin: 32
                                            Layout.rightMargin: 32
                                            Layout.bottomMargin: 10
                                            spacing: 0
                                            ColumnLayout {
                                                Layout.fillWidth: true
                                                spacing: 4
                                                RowLayout {
                                                    Layout.fillWidth: true
                                                    spacing: 20
                                                    Label {
                                                        text: entryRow.modelData.key
                                                        color: page.theme.text
                                                        font.pixelSize: 14
                                                        Layout.fillWidth: true
                                                        elide: Text.ElideRight
                                                    }
                                                    Field {
                                                        text: entryRow.modelData.value
                                                        Layout.preferredWidth: Math.min(260, Math.max(120, parent.width * 0.36))
                                                        onEditingFinished: modFileController.setIniValue(entryRow.modelData.lineIndex, text)
                                                        Accessible.name: entryRow.modelData.key + " value"
                                                    }
                                                }
                                                Text {
                                                    visible: entryRow.modelData.comment.length > 0
                                                    text: entryRow.modelData.comment
                                                    color: page.theme.muted
                                                    font.family: page.theme.mono
                                                    font.pixelSize: 12
                                                    wrapMode: Text.WrapAtWordBoundaryOrAnywhere
                                                    Layout.fillWidth: true
                                                    Accessible.name: entryRow.modelData.key + " inline comment"
                                                }
                                            }
                                        }
                                    }
                                    Rule {
                                        Layout.leftMargin: 32
                                        Layout.rightMargin: 32
                                        Layout.topMargin: 8
                                        Layout.bottomMargin: 12
                                    }
                                }
                            }
                            Caption {
                                text: "Comments and unrecognized lines are preserved when you edit a value."
                                Layout.leftMargin: 32
                                Layout.rightMargin: 32
                                Layout.bottomMargin: 24
                                Layout.fillWidth: true
                            }
                        }
                    }
                    ScrollView {
                        visible: !!modFileController.iniPath && !modFileController.iniError && page.host.rawMode
                        Layout.fillWidth: true
                        Layout.fillHeight: true
                        Layout.leftMargin: 32
                        Layout.rightMargin: 32
                        clip: true
                        contentWidth: availableWidth
                        TextArea {
                            id: rawEditor
                            objectName: "rawEditor"
                            text: modFileController.iniText
                            color: page.theme.text
                            font.family: page.theme.mono
                            font.pixelSize: 13
                            selectByMouse: true
                            wrapMode: TextEdit.NoWrap
                            width: parent.width
                            height: Math.max(parent.height, implicitHeight)
                            onTextChanged: if (activeFocus)
                                modFileController.setIniText(text)
                            background: Rectangle {
                                color: page.theme.field
                            }
                            Accessible.name: "Raw INI configuration"
                        }
                    }
                    ColumnLayout {
                        visible: !modFileController.iniPath && !modFileController.iniError
                        Layout.fillWidth: true
                        Layout.fillHeight: true
                        Layout.margins: 32
                        spacing: 12
                        Heading {
                            text: "No configuration associated"
                            font.pixelSize: 24
                            Layout.fillWidth: true
                        }
                        Caption {
                            text: "Use Overview to choose a scanned INI file. Filename matches are suggestions, not verified ownership."
                            Layout.fillWidth: true
                        }
                        Item {
                            Layout.fillHeight: true
                        }
                    }
                    Rectangle {
                        visible: !!modFileController.iniPath
                        Layout.fillWidth: true
                        implicitHeight: 76
                        color: page.theme.panel
                        RowLayout {
                            anchors.fill: parent
                            anchors.leftMargin: 32
                            anchors.rightMargin: 32
                            spacing: 10
                            Caption {
                                text: modFileController.iniDirty ? "Unsaved changes" : "No unsaved changes"
                                Layout.fillWidth: true
                            }
                            ActionButton {
                                objectName: "revertChanges"
                                text: "Revert"
                                enabled: modFileController.iniDirty
                                onClicked: modFileController.revertIni()
                            }
                            ActionButton {
                                objectName: "saveChanges"
                                text: "Save changes"
                                primary: true
                                enabled: modFileController.iniDirty && !modFileController.iniError
                                onClicked: modFileController.saveIni()
                            }
                        }
                    }
                }
                Item {
                    Layout.fillWidth: true
                    Layout.fillHeight: true
                    ColumnLayout {
                        anchors.fill: parent
                        anchors.margins: page.host.compact ? 24 : 32
                        spacing: 12
                        RowLayout {
                            Layout.fillWidth: true
                            spacing: 12
                            Text {
                                text: modFileController.logPath || "No log file associated"
                                color: page.theme.text
                                font.family: page.theme.mono
                                font.pixelSize: 13
                                Layout.fillWidth: true
                                elide: Text.ElideMiddle
                            }
                            ActionButton {
                                text: "Open original"
                                visible: !!modFileController.logPath && !modFileController.logError
                                onClicked: modFileController.openLogExternally()
                            }
                        }
                        Label {
                            visible: modFileController.logTruncated
                            text: "Showing the last 1 MiB of this log. Open the original to view the full file."
                            color: page.theme.gold
                            wrapMode: Text.WordWrap
                            Layout.fillWidth: true
                        }
                        Label {
                            visible: !!modFileController.logError
                            text: modFileController.logError
                            color: page.theme.gold
                            wrapMode: Text.WordWrap
                            Layout.fillWidth: true
                        }
                        Field {
                            id: logSearch
                            objectName: "logSearch"
                            visible: !!modFileController.logPath && !modFileController.logError
                            Layout.fillWidth: true
                            placeholderText: "Find in log…"
                            Accessible.name: "Search log file"
                        }
                        ScrollView {
                            visible: !!modFileController.logPath && !modFileController.logError
                            Layout.fillWidth: true
                            Layout.fillHeight: true
                            clip: true
                            contentWidth: availableWidth
                            TextArea {
                                readOnly: true
                                selectByMouse: true
                                color: page.theme.muted
                                font.family: page.theme.mono
                                font.pixelSize: 12
                                wrapMode: TextEdit.Wrap
                                text: modFileController.logText.split("\n").filter(line => line.toLowerCase().includes(logSearch.text.toLowerCase())).join("\n")
                                background: Rectangle {
                                    color: page.theme.rail
                                    radius: 3
                                }
                                padding: 18
                                Accessible.name: "Read-only log contents"
                            }
                        }
                        ColumnLayout {
                            visible: !modFileController.logPath && !modFileController.logError
                            Layout.fillWidth: true
                            Layout.fillHeight: true
                            spacing: 12
                            Heading {
                                text: "No log associated"
                                font.pixelSize: 24
                            }
                            Caption {
                                text: "Use Overview to choose a scanned log file. Logs are read-only in Satchel."
                                Layout.fillWidth: true
                            }
                            Item {
                                Layout.fillHeight: true
                            }
                        }
                        Caption {
                            visible: !!modFileController.logPath && !modFileController.logError
                            text: "Read-only · " + modFileController.logPath
                        }
                    }
                }
            }
        }
        ColumnLayout {
            SplitView.fillWidth: true
            visible: page.host.mods.length === 0 && (!page.host.compact || page.host.compactDetail)
            Layout.alignment: Qt.AlignCenter
            Layout.leftMargin: 32
            Layout.rightMargin: 32
            Heading {
                text: "No mods detected"
                font.pixelSize: 28
            }
            Caption {
                text: modController.scannedAt ? "No root ASI plugins or LML mod folders were found. Rescan after changing the game folder." : "Rescan the selected game folder to look for ASI plugins and LML mod folders."
                Layout.fillWidth: true
                Layout.maximumWidth: 420
            }
        }
    }
}
